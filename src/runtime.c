#include "runtime.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifdef LAB
#define FB "lab.fb"
#define KEYS "lab.keys"
#else
#define FB "/dev/fb1"
#define KEYS "/dev/input/keypad0"
#endif

static uint32_t original[480][640];
static volatile sig_atomic_t stopped,child;
static void stop(int n){
    (void)n;
    int saved=errno;
    stopped=1;
    if(child>0)kill(child,SIGTERM);
    errno=saved;
}
static uint32_t millis(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint32_t)t.tv_sec*1000u+(uint32_t)t.tv_nsec/1000000;
}
static void present(uint32_t *target){
    // Always repaint the full framebuffer so background phone UI updates
    // (clock/applications menu) are overwritten within one frame (~40 ms).
    for(int y=0;y<240;y++){
        const uint32_t *src=canvas[y];
        uint32_t *row0=target+y*1280;
        uint32_t *row1=row0+640;
        for(int x=0;x<320;x++) {
            uint32_t c=src[x];
            row0[x*2]=row0[x*2+1]=row1[x*2]=row1[x*2+1]=c;
        }
    }
}

static int input(int fd,Input *in,unsigned *pressed,unsigned *held) {
    Key keys[16];
    ssize_t n=read(fd,keys,sizeof keys);
    if(n<0 && errno!=EAGAIN && errno!=EINTR)return -1;
    if(n>0 && n%sizeof(Key))return -1;
    take_input(in,keys,n>0?(int)(n/sizeof(Key)):0,pressed,held);
    return 0;
}
static int grab(int fd,int on);
static int open_keys(void) {
    int fd=open(KEYS,O_RDONLY|O_NONBLOCK);
    if(fd>=0 && grab(fd,1)<0){ close(fd); return -1; }
    return fd;
}
static const char *ensure_rundir(void) {
    static const char *dir = "/tmp/cp9971-arcade";
    struct stat st;
    if (mkdir(dir, 0700) != 0 && errno != EEXIST) return NULL;
    if (lstat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != geteuid()) return NULL;
    if ((st.st_mode & 0777) != 0700 && chmod(dir, 0700) != 0) return NULL;
    return dir;
}
static int launch_gbc(int audio, int gbc_idx) {
    const char *env_bin = getenv("GBC_BIN");
    const char *bin = (env_bin && *env_bin) ? env_bin : "/mnt/flash2/gb/gbc";
    if (access(bin, X_OK) != 0) return 127;
    const char *env_dir = getenv("GBC_SAVEDIR");
    const char *dir = (env_dir && *env_dir) ? env_dir : "/mnt/flash2/gb";
    const GbcTitle *gt = &gbc_titles[gbc_idx];
    char rom_path[256], vol_arg[24], save_arg[72];
    if ((size_t)snprintf(rom_path, sizeof rom_path, "%s/%s", dir, gt->file) >= sizeof rom_path) return 10;
    if (access(rom_path, R_OK) != 0) return 10;
    snprintf(vol_arg, sizeof vol_arg, "--vol=%d", (audio && volume > 0) ? volume : 0);
    snprintf(save_arg, sizeof save_arg, "--save=%s", gt->save);
    pid_t p = fork();
    if (p < 0) return 1;
    if (p == 0) {
        char *args[6];
        int n = 0;
        args[n++] = (char *)bin;
        args[n++] = vol_arg;
        args[n++] = save_arg;
        if (!show_fps) args[n++] = "--nofps";
        args[n++] = rom_path;
        args[n] = NULL;
        execv(bin, args);
        _exit(127);
    }
    int st = 0;
    for (;;) {
        if (stopped) kill(p, SIGTERM);
        pid_t r = waitpid(p, &st, 0);
        if (r == p) return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
        if (r < 0 && errno != EINTR) return 1;
    }
}
static void write_doom_opts(void) {
    const char *rdir = ensure_rundir();
    if (!rdir) return;
    char path[128];
    snprintf(path, sizeof path, "%s/doom-opts", rdir);
    unlink(path);
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0) return;
    dprintf(fd, "warp=%d\nskill=%d\nvol=%d\n", doom_map, doom_skill, has_audio ? volume : 0);
    close(fd);
}
static void clear_vol_sync(void) {
    const char *rdir = ensure_rundir();
    if (!rdir) return;
    char path[128];
    snprintf(path, sizeof path, "%s/arcade.vol", rdir);
    unlink(path);
}
static void sync_vol_back(int audio) {
    const char *rdir = ensure_rundir();
    if (!rdir) return;
    char path[128];
    snprintf(path, sizeof path, "%s/arcade.vol", rdir);
    int fd = open(path, O_RDONLY | O_NOFOLLOW);
    if (fd >= 0) {
        if (audio) {
            char buf[16];
            ssize_t n = read(fd, buf, sizeof(buf) - 1);
            if (n > 0) {
                buf[n] = '\0';
                int v = -1;
                if (sscanf(buf, "%d", &v) == 1 && v >= 0 && v <= 4) volume = v;
            }
        }
        close(fd);
    }
    unlink(path);
}
static int run(uint32_t *target,int keys,int audio,int guard) {
    Input in={0};
    Touch ts;
    touch_open(&ts);
    hw_init();
    uint32_t next=millis(),sample=next;
    unsigned count=0,tick=0;
    init_arcade(next^(uint32_t)time(NULL));
    const char *env_gb = getenv("GBC_SAVEDIR");
    gbc_scan_roms((env_gb && *env_gb) ? env_gb : "/mnt/flash2/gb");
    load_state();
    has_audio=audio;
    hw_led_mute(volume==0);
    if(audio)speaker_start();
    int rc=0;
    while(!stopped && !leave){
        uint32_t now=millis();
        int remaining=(int32_t)(next-now);
        if(remaining>0){
            struct timespec pause={.tv_nsec=remaining*1000000L};
            nanosleep(&pause,NULL);
            continue;
        }
        if(remaining < -80) next=now;
        next+=1000/HZ;
        unsigned p,h;
        if(input(keys,&in,&p,&h)<0){rc=6;break;}
        enum Mode before=mode;
        update(p,h);
        int tx=0,ty=0,tapped=0;
        if(!leave && mode!=LOAD_GBC && mode!=LOAD_FD && touch_poll(&ts,now,&tx,&ty)) {
            touch_tap(tx,ty);
            tapped=1;
        }
        int hk=hw_hook_poll();
        if(hk>0 && mode==PLAY) { mode=PAUSED; hook_paused=1; silence(); tapped=1; }
        else if(hk<0 && mode==PAUSED && hook_paused) { mode=PLAY; hook_paused=0; tapped=1; }
        hw_led_mute(volume==0);
        if(mode!=before) {
            if(mode==SYSINFO) hw_sysinfo_refresh();
            if(mode==SUMMARY) hw_led_event(record ? HW_EVT_RECORD : (won ? HW_EVT_WIN : HW_EVT_LOSE));
            else if(mode==LOBBY || mode==PLAY) hw_led_event(HW_EVT_NONE);
        }
        if(mode==LOAD_GBC) {
            save_state();
            render();
            present(target);
            speaker_close();
            touch_close(&ts);
            hw_close();
            grab(keys,0);
            close(keys);
            clear_vol_sync();
            gbc_result=launch_gbc(audio, is_gbc(chosen) ? chosen - GBC_FIRST : 0);
            if(stopped)break;
            sync_vol_back(audio);
            keys=open_keys();
            if(keys<0){rc=4;break;}
            touch_open(&ts);
            hw_init();
            hw_led_mute(volume==0);
            in=(Input){0};
            mode=gbc_result==0 ? LOBBY : GBC_ERROR;
            fps=count=tick=0;
            next=sample=millis();
            if(audio)speaker_start();
            continue;
        }
        if(mode==LOAD_FD) {
            save_state();
            render();
            present(target);
            speaker_close();
            touch_close(&ts);
            hw_close();
            grab(keys,0);
            close(keys);
            clear_vol_sync();
            write_doom_opts();
            fd_result=launch_freedoom(guard,fd_sound());
            if(stopped)break;
            sync_vol_back(audio);
            keys=open_keys();
            if(keys<0){rc=4;break;}
            touch_open(&ts);
            hw_init();
            hw_led_mute(volume==0);
            // Fresh input descriptor and empty queue: don't replay the key
            // that ended Freedoom. Discard elapsed game time and cached rows.
            in=(Input){0};
            mode=fd_result==FD_DONE ? LOBBY : FD_ERROR;
            fps=count=tick=0;
            next=sample=millis();
            if(audio)speaker_start();
            continue;
        }
        if(mode!=before && (mode==SUMMARY || mode==LOBBY))save_state();
        speaker_tick();
        if(!(tick%2) || before!=mode || p || tapped) {
            render();
            present(target);
            count++;
        }
        tick++;
        if(now-sample>=1000) {
            fps=(count*1000+(now-sample)/2)/(now-sample);
            count=0; sample=now;
        }
    }
    hw_close();
    touch_close(&ts);
    speaker_close();
    save_state();
    return rc;
}
static int geometry(int fd) {
#ifdef LAB
    return lseek(fd,0,SEEK_END)==(off_t)sizeof original;
#else
    // Variable and fixed fbdev structures on the 32-bit ARM ABI.
    uint32_t v[48]={0},f[32]={0};
    return ioctl(fd,0x4600,v)==0 && v[0]==640 && v[1]==480 &&
           v[4]==0 && v[5]==0 && v[6]==32 &&
           ioctl(fd,0x4602,f)==0 && f[11]==640*4 && f[5]>=sizeof original;
#endif
}
static int grab(int fd,int on) {
#ifdef LAB
    return flock(fd,on?LOCK_EX|LOCK_NB:LOCK_UN);
#else
    return ioctl(fd,0x40044590,(void *)(uintptr_t)on);
#endif
}
int main(int argc,char **argv){
    signal(SIGPIPE,SIG_IGN);
    int audio=0;
    if(argc==2 && !strcmp(argv[1],"--touch-info")) return touch_probe();
    if(argc==2 && !strcmp(argv[1],"--xml")){
        int rc=phone_request();
        if(rc<=0)return rc?2:0;
        audio=(rc==2);
    } else if(argc==2 && !strcmp(argv[1],"--sound"))audio=1;
    else if(argc!=1)return 2;
    struct sigaction action={0};
    action.sa_handler=stop;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM,&action,NULL);sigaction(SIGINT,&action,NULL);sigaction(SIGHUP,&action,NULL);
    int fd=open(FB,O_RDWR);
    if(fd<0 || !geometry(fd))return 3;
    uint32_t *target=mmap(NULL,sizeof original,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    if(target==MAP_FAILED)return 3;
    // The keypad alone cannot prevent a second Arcade during the handoff.
    int instance=open("/proc/self/exe",O_RDONLY);
    if(instance>=0 && flock(instance,LOCK_EX|LOCK_NB) && errno==EWOULDBLOCK)return 4;
    int guard=reserve_freedoom();
    if(guard==FREEDOOM_BUSY)return 4;
    int keys=open_keys();
    if(keys<0)return 4;
    // A small parent guards the display even if a game crashes.
    memcpy(original,target,sizeof original);
    pid_t pid=fork();
    if(pid==0)_exit(run(target,keys,audio,guard));
    // The child must be able to release the last open keypad handle.
    close(keys);
    int status=0,rc=5;
    if(pid>0) {
        child=pid;
        for(;;) {
            if(stopped)kill(pid,SIGTERM);
            pid_t done=waitpid(pid,&status,0);
            if(done==pid) { if(WIFEXITED(status))rc=WEXITSTATUS(status); break; }
            if(done<0 && errno!=EINTR)break;
        }
    }
    child=0;
    // The parent's descriptor shares the child's lock. If the child died
    // during the handoff, let the game finish before restoring the phone UI.
    if(guard>=0){
        int rc_lock;
        do rc_lock=flock(guard,LOCK_SH); while(rc_lock && errno==EINTR);
        if(rc_lock)return 5;
    }
    memcpy(target,original,sizeof original);
    if(guard>=0)close(guard);
    munmap(target,sizeof original);
    if(instance>=0)close(instance);
    return rc;
}
