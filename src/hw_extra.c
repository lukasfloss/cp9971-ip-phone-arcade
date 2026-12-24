#include "runtime.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/statvfs.h>
#include <unistd.h>

#ifdef LAB
#define HOOK_DEV "lab.hook"
#else
#define HOOK_DEV "/dev/input/hookswitch0"
#endif

// Cisco CP-9971 /dev/led1 (led.ko): 4-byte command { uint16_t led, uint8_t color, uint8_t mode }
// LEDs:  9=FKEY_LEFT_1, 30=RTLED_MUTE, 33=RTLED_MESSAGE (MWI)
// Color: 0=NO_COLOR (for OFF), 1=GREEN, 2=RED, 3=AMBER
// Mode:  1=OFF, 2=ON, 3=WINK, 4=FLASH
enum {
    LED_FKEY_L1 = 9,
    LED_MUTE    = 30,
    LED_MWI     = 33,
    COL_NONE    = 0,
    COL_GREEN   = 1,
    COL_RED     = 2,
    COL_AMBER   = 3,
    MODE_OFF    = 1,
    MODE_ON     = 2,
    MODE_WINK   = 3,
    MODE_FLASH  = 4
};

static int hook_fd = -1;
static int hook_off = 0;
static int mute_led_state = -1;
static int evt_led_state = -1;

#ifndef LAB
static void set_led(uint16_t led, uint8_t color, uint8_t mode) {
    int fd = open("/dev/led1", O_WRONLY);
    if (fd < 0) return;
    uint8_t cmd[4] = { (uint8_t)(led & 0xffu), (uint8_t)(led >> 8), color, mode };
    ssize_t w = write(fd, cmd, sizeof cmd);
    (void)w;
    close(fd);
}
#endif

void hw_init(void) {
    hook_off = 0;
    mute_led_state = -1;
    evt_led_state = -1;
    int fd = open(HOOK_DEV, O_RDONLY | O_NONBLOCK);
    if (fd >= 0) {
        hook_fd = fd;
        // Drain any stale 4-byte hookswitch events queued before launch
        uint32_t dump[16];
        while (read(fd, dump, sizeof dump) > 0) {}
    }
}

void hw_close(void) {
    hw_led_mute(0);
    hw_led_event(HW_EVT_NONE);
    if (hook_fd >= 0) {
        close(hook_fd);
        hook_fd = -1;
    }
}

void hw_led_mute(int muted) {
    int want = muted ? 1 : 0;
    if (want == mute_led_state) return;
    mute_led_state = want;
#ifndef LAB
    if (want) set_led(LED_MUTE, COL_RED, MODE_ON);
    else set_led(LED_MUTE, COL_NONE, MODE_OFF);
#endif
}

void hw_led_event(int kind) {
    if (kind == evt_led_state) return;
    evt_led_state = kind;
#ifndef LAB
    if (kind == HW_EVT_RECORD || kind == HW_EVT_WIN) {
        set_led(LED_MWI, COL_RED, MODE_FLASH);
        set_led(LED_FKEY_L1, COL_GREEN, MODE_ON);
    } else if (kind == HW_EVT_LOSE) {
        set_led(LED_MWI, COL_NONE, MODE_OFF);
        set_led(LED_FKEY_L1, COL_RED, MODE_WINK);
    } else {
        set_led(LED_MWI, COL_NONE, MODE_OFF);
        set_led(LED_FKEY_L1, COL_NONE, MODE_OFF);
    }
#endif
}

int hw_hook_poll(void) {
    if (hook_fd < 0) return 0;
    // Cisco hookswitch.ko emits 4-byte uint32_t events: 0=OFFHOOK, 1=ONHOOK, 2=FLASH
    uint32_t ev[16];
    ssize_t n = read(hook_fd, ev, sizeof ev);
    if (n <= 0 || (n % (ssize_t)sizeof(uint32_t)) != 0) return 0;
    int cnt = (int)(n / (ssize_t)sizeof(uint32_t));
    int delta = 0;
    for (int i = 0; i < cnt; i++) {
        if (ev[i] == 0u || ev[i] == 1u) {
            int off = (ev[i] == 0u);
            if (off != hook_off) {
                hook_off = off;
                delta = off ? 1 : -1;
            }
        }
    }
    return delta;
}

void hw_sysinfo_refresh(void) {
    sys_flash_kb = 0;
    sys_ram_kb = 0;
    sys_uptime_s = 0;
#ifndef LAB
    struct statvfs st;
    if (statvfs("/mnt/flash2", &st) == 0) {
        unsigned long long free_b = (unsigned long long)st.f_bavail * (unsigned long long)st.f_frsize;
        sys_flash_kb = (uint32_t)(free_b / 1024ULL);
    }
#else
    struct statvfs st;
    if (statvfs(".", &st) == 0) {
        unsigned long long free_b = (unsigned long long)st.f_bavail * (unsigned long long)st.f_frsize;
        sys_flash_kb = (uint32_t)(free_b / 1024ULL);
    }
#endif
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        char line[128];
        unsigned long free_k = 0, buf_k = 0, cache_k = 0;
        while (fgets(line, sizeof line, f)) {
            unsigned long v = 0;
            if (sscanf(line, "MemFree: %lu", &v) == 1) free_k = v;
            else if (sscanf(line, "Buffers: %lu", &v) == 1) buf_k = v;
            else if (sscanf(line, "Cached: %lu", &v) == 1) cache_k = v;
        }
        fclose(f);
        sys_ram_kb = (uint32_t)(free_k + buf_k + cache_k);
    }
    f = fopen("/proc/uptime", "r");
    if (f) {
        unsigned long up = 0;
        if (fscanf(f, "%lu", &up) == 1) sys_uptime_s = (uint32_t)up;
        fclose(f);
    }
}
