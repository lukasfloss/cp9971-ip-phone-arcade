#include "shell.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

// One small record per installation. Write only on change at a menu boundary.
typedef struct {
    uint32_t version,level,show,high[GAMES],check;
} State;
typedef struct {
    uint32_t version,level,show,high[8],check;
} LegacyState;
static State last;
static uint32_t sum_bytes(const void *ptr,size_t len){
    uint32_t h=1;
    const unsigned char *p=(const unsigned char *)ptr;
    for(size_t i=0;i<len;i++)h=h*31+p[i];
    return h;
}
static uint32_t checksum(const State *s){
    return sum_bytes(s,offsetof(State,check));
}
static State snapshot(void) {
    uint32_t dm = (doom_map >= 1 && doom_map <= 32) ? (uint32_t)(doom_map - 1) : 0u;
    uint32_t ds = (doom_skill >= 1 && doom_skill <= 5) ? (uint32_t)(doom_skill - 1) : 1u;
    uint32_t packed = (uint32_t)(show_fps & 1) | ((uint32_t)(fd_audio & 3) << 1) |
                      (dm << 3) | (ds << 8);
    State r={.version=0x43413034,.level=volume,.show=packed};
    memcpy(r.high,best,sizeof best);
    r.check=checksum(&r);
    return r;
}
void load_state(void){
    unsigned char buf[sizeof(State)+1];
    storage_error=0;
    int fd=open("arcade.sav",O_RDONLY|O_NOFOLLOW);
    if(fd>=0) {
        ssize_t n=read(fd,buf,sizeof buf);
        close(fd);
        if(n==(ssize_t)sizeof(State)) {
            State s; memcpy(&s,buf,sizeof s);
            if(s.version==0x43413034 && s.check==checksum(&s) && s.level<=4) {
                uint32_t fa = (s.show >> 1) & 3u;
                uint32_t dm = ((s.show >> 3) & 31u) + 1u;
                uint32_t ds = ((s.show >> 8) & 7u) + 1u;
                if(fa <= 2u && dm >= 1u && dm <= 32u && ds >= 1u && ds <= 5u) {
                    volume=s.level; show_fps=s.show&1; fd_audio=(int)fa;
                    doom_map=(int)dm; doom_skill=(int)ds;
                    memcpy(best,s.high,sizeof best);
                } else storage_error=1;
            } else if(s.version==0x43413033 && s.check==checksum(&s) && s.level<=4 && s.show<=5) {
                volume=s.level; show_fps=s.show&1; fd_audio=s.show>>1;
                memcpy(best,s.high,sizeof best);
            } else storage_error=1;
        } else if(n==(ssize_t)sizeof(LegacyState)) {
            LegacyState o; memcpy(&o,buf,sizeof o);
            if(o.check==sum_bytes(&o,offsetof(LegacyState,check)) && o.level<=4 &&
               ((o.version==0x43413031 && o.show<=1) || (o.version==0x43413032 && o.show<=5))) {
                volume=o.level; show_fps=o.show&1; fd_audio=o.show>>1;
                memcpy(best,o.high,sizeof o.high);
            } else storage_error=1;
        } else storage_error=1;
    } else if(errno!=ENOENT) storage_error=1;
    last=snapshot();
}
void save_state(void) {
    State s=snapshot();
    if(!memcmp(&s,&last,sizeof s)) return;
    char path[]=".arcade-XXXXXX";
    int fd=mkstemp(path);
    if(fd<0) { storage_error=1; return; }
    int ok=write(fd,&s,sizeof s)==sizeof s && fsync(fd)==0;
    if(close(fd)!=0)ok=0;
    if(!ok || rename(path,"arcade.sav")!=0) {
        unlink(path); storage_error=1;
    } else { last=s; storage_error=0; }
}
