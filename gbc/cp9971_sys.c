// SPDX-License-Identifier: GPL-2.0-only
// CP-9971 platform backend for gnuboy (Copyright 2026 Lukas Floss).
// Linked against gnuboy (GPL-2.0, see gbc/core/COPYING).
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "defs.h"
#include "emu.h"
#include "exports.h"
#include "fb.h"
#include "hw.h"
#include "input.h"
#include "lcd.h"
#include "loader.h"
#include "mem.h"
#include "palette.h"
#include "pcm.h"
#include "rc.h"
#include "rckeys.h"
#include "rtc.h"
#include "save.h"
#include "sound.h"
#include "sys.h"

void rtc_save(void);

struct fb fb;
struct pcm pcm;

rcvar_t vid_exports[] = { RCV_END };
rcvar_t joy_exports[] = { RCV_END };
rcvar_t pcm_exports[] = { RCV_END };
rcvar_t menu_exports[] = { RCV_END };

// 160x144 32-bit render buffer populated by gnuboy
static uint32_t gb_buf[144][160];
static uint32_t prev_gb[144][160];
static uint32_t *fb_map = NULL;
static int fb_fd = -1;
static int key_fd = -1;
static int key_grabbed = 0;
static int hook_fd = -1;
static int hook_off = 0;

static int vol_level = 2;
static int saved_vol = 2;
static int vol_banner = 0;
static int mute_flush = 0;
static int show_fps = 1;
static int turbo_held = 0;
static int saved_banner = 0;
static char status_msg[16] = "";
static uint32_t status_col = 0x51f9bb;
static int quit_req = 0;
static int max_frames = 0;
static int rendered_frames = 0;
static int cur_fps = 0;
static uint32_t last_sram_hash = 0;
static int frame_tick = 0;
static int need_full_repaint = 1;
static int last_hud_sig = -1;
static uint64_t last_frame_us = 0;
static int auto_skip = 0;
static char state_path[256] = "";

// G.711 RTP audio state (8 kHz mono, 160 samples = 20 ms)
static byte pcm_buf[160];
static int rtp_fd = -1;
static uint16_t rtp_seq = 0;
static uint32_t rtp_ts = 0, rtp_ssrc = 0;

static volatile sig_atomic_t sig_stop = 0;
static void on_sig(int s) { (void)s; sig_stop = 1; }

// Compact 5x7 font for HUD (FPS, SAVED, controls bar)
static const uint8_t hud_glyph[128][5] = {
    ['A']={126,9,9,9,126},['B']={127,73,73,73,54},['C']={62,65,65,65,34},
    ['D']={127,65,65,34,28},['E']={127,73,73,73,65},['F']={127,9,9,9,1},
    ['G']={62,65,73,73,122},['H']={127,8,8,8,127},['I']={65,65,127,65,65},
    ['K']={127,8,20,34,65},['L']={127,64,64,64,64},['M']={127,2,12,2,127},
    ['N']={127,4,8,16,127},['O']={62,65,65,65,62},['P']={127,9,9,9,6},
    ['R']={127,9,25,41,70},['S']={70,73,73,73,49},['T']={1,1,127,1,1},
    ['U']={63,64,64,64,63},['V']={31,32,64,32,31},['W']={127,32,24,32,127},
    ['0']={62,81,73,69,62},['1']={0,66,127,64,0},['2']={98,81,73,73,70},
    ['3']={34,65,73,73,54},['4']={24,20,18,127,16},['5']={39,69,69,69,57},
    ['6']={62,73,73,73,50},['7']={1,113,9,5,3},['8']={54,73,73,73,54},
    ['9']={38,73,73,73,62},['=']={20,20,20,20,20},['#']={20,127,20,127,20},
    ['*']={20,8,62,8,20},['-']={8,8,8,8,8},['+']={8,8,62,8,8},[' ' ]={0,0,0,0,0},
};

static void draw_rect(int x, int y, int w, int h, uint32_t col) {
    if (!fb_map) return;
    uint32_t c = 0xff000000u | col;
    int x2 = x + w, y2 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x2 > 640) x2 = 640;
    if (y2 > 480) y2 = 480;
    for (int py = y; py < y2; py++) {
        uint32_t *row = fb_map + py * 640;
        for (int px = x; px < x2; px++) row[px] = c;
    }
}

static void draw_text(int x, int y, const char *s, int scale, uint32_t col) {
    if (!fb_map) return;
    uint32_t c = 0xff000000u | col;
    for (; *s; s++, x += 6 * scale) {
        unsigned char ch = (unsigned char)*s;
        if (ch >= 128) continue;
        for (int gx = 0; gx < 5; gx++) {
            uint8_t bits = hud_glyph[ch][gx];
            for (int gy = 0; gy < 7; gy++) {
                if (bits & (1u << gy)) {
                    int bx = x + gx * scale, by = y + gy * scale;
                    for (int dy = 0; dy < scale; dy++) {
                        int py = by + dy;
                        if (py < 0 || py >= 480) continue;
                        uint32_t *row = fb_map + py * 640;
                        for (int dx = 0; dx < scale; dx++) {
                            int px = bx + dx;
                            if (px >= 0 && px < 640) row[px] = c;
                        }
                    }
                }
            }
        }
    }
}

static uint32_t hash_sram(void) {
    if (!ram.sbank || !mbc.ramsize) return 0;
    uint32_t h = 2166136261u;
    const uint8_t *p = (const uint8_t *)ram.sbank;
    size_t n = (size_t)mbc.ramsize * 8192u;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

static void set_status(const char *msg, uint32_t col) {
    snprintf(status_msg, sizeof status_msg, "%s", msg);
    status_col = col;
    saved_banner = 110;
}

static void persist_saves(int force) {
    if (!mbc.batt || !ram.loaded) return;
    uint32_t h = hash_sram();
    if (!force && h == last_sram_hash) return;
    if (sram_save() == 0) {
        rtc_save();
        last_sram_hash = h;
        set_status("SAVED", 0x51f9bb);
    }
}

// Compact PackBits-style RLE for quick save states (~12-28 KiB per CGB game)
static size_t rle_encode(const uint8_t *in, size_t n, uint8_t *out) {
    size_t i = 0, o = 0;
    while (i < n) {
        size_t run = 1;
        while (i + run < n && run < 128 && in[i + run] == in[i]) run++;
        if (run >= 3) {
            out[o++] = (uint8_t)(257 - run);
            out[o++] = in[i];
            i += run;
        } else {
            size_t start = i, lit = 0;
            while (i < n && lit < 128) {
                if (i + 2 < n && in[i] == in[i + 1] && in[i] == in[i + 2]) break;
                i++; lit++;
            }
            out[o++] = (uint8_t)(lit - 1);
            memcpy(out + o, in + start, lit);
            o += lit;
        }
    }
    return o;
}

static int rle_decode(const uint8_t *in, size_t in_len, uint8_t *out, size_t want) {
    size_t i = 0, o = 0;
    while (i < in_len && o < want) {
        uint8_t ctl = in[i++];
        if (ctl < 128) {
            size_t lit = (size_t)ctl + 1;
            if (i + lit > in_len || o + lit > want) return -1;
            memcpy(out + o, in + i, lit);
            i += lit; o += lit;
        } else if (ctl > 128) {
            size_t run = 257 - (size_t)ctl;
            if (i >= in_len || o + run > want) return -1;
            memset(out + o, in[i++], run);
            o += run;
        }
    }
    return o == want ? 0 : -1;
}

static int quick_state_save(void) {
    if (!state_path[0]) return -1;
    // Check free space if creating a new state file (keep >= 128 KiB flash headroom)
    if (access(state_path, F_OK) != 0) {
        struct statvfs st;
        const char *slash = strrchr(state_path, '/');
        char dir[256];
        if (slash && (size_t)(slash - state_path) < sizeof dir) {
            memcpy(dir, state_path, (size_t)(slash - state_path));
            dir[slash - state_path] = '\0';
            if (statvfs(dir, &st) == 0) {
                unsigned long long free_kb = ((unsigned long long)st.f_bavail * st.f_frsize) / 1024ULL;
                if (free_kb < 160ULL) { set_status("FLASH FULL", 0xff586c); return -1; }
            }
        }
    }
    FILE *tf = tmpfile();
    if (!tf) return -1;
    savestate(tf);
    long sz = ftell(tf);
    if (sz <= 0 || sz > 262144) { fclose(tf); return -1; }
    uint8_t *raw = malloc((size_t)sz);
    uint8_t *comp = malloc((size_t)sz + (size_t)sz / 64 + 32);
    if (!raw || !comp) { free(raw); free(comp); fclose(tf); return -1; }
    fseek(tf, 0, SEEK_SET);
    int rd_ok = (fread(raw, 1, (size_t)sz, tf) == (size_t)sz);
    fclose(tf);
    if (!rd_ok) { free(raw); free(comp); return -1; }

    size_t clen = rle_encode(raw, (size_t)sz, comp);
    free(raw);
    char tmp_path[280];
    snprintf(tmp_path, sizeof tmp_path, "%s.tmp", state_path);
    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int ok = 0;
    if (fd >= 0) {
        uint8_t hdr[8] = { 'G', 'S', '1', 0,
            (uint8_t)(sz & 0xff), (uint8_t)((sz >> 8) & 0xff),
            (uint8_t)((sz >> 16) & 0xff), (uint8_t)((sz >> 24) & 0xff) };
        ok = (write(fd, hdr, 8) == 8) && (write(fd, comp, clen) == (ssize_t)clen) && (fsync(fd) == 0);
        if (close(fd) != 0) ok = 0;
    }
    free(comp);
    if (!ok || rename(tmp_path, state_path) != 0) {
        unlink(tmp_path);
        set_status("ST ERR", 0xff586c);
        return -1;
    }
    persist_saves(1);
    set_status("ST SAVED", 0x51f9bb);
    return 0;
}

static int quick_state_load(void) {
    if (!state_path[0]) return -1;
    FILE *f = fopen(state_path, "rb");
    if (!f) { set_status("NO STATE", 0xffd66b); return -1; }
    uint8_t hdr[8];
    if (fread(hdr, 1, 8, f) != 8 || memcmp(hdr, "GS1\0", 4) != 0) {
        fclose(f); set_status("BAD STATE", 0xff586c); return -1;
    }
    uint32_t raw_len = (uint32_t)hdr[4] | ((uint32_t)hdr[5] << 8) |
                       ((uint32_t)hdr[6] << 16) | ((uint32_t)hdr[7] << 24);
    if (raw_len < 4096 || raw_len > 262144) {
        fclose(f); set_status("BAD STATE", 0xff586c); return -1;
    }
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    if (fsz <= 8 || fsz > 300000) { fclose(f); return -1; }
    size_t clen = (size_t)(fsz - 8);
    uint8_t *comp = malloc(clen);
    uint8_t *raw = malloc(raw_len);
    if (!comp || !raw) { free(comp); free(raw); fclose(f); return -1; }
    fseek(f, 8, SEEK_SET);
    int ok = (fread(comp, 1, clen, f) == clen) && (rle_decode(comp, clen, raw, raw_len) == 0);
    fclose(f);
    free(comp);
    if (!ok) { free(raw); set_status("BAD STATE", 0xff586c); return -1; }
    FILE *tf = tmpfile();
    if (!tf) { free(raw); return -1; }
    ok = (fwrite(raw, 1, raw_len, tf) == raw_len);
    free(raw);
    if (ok) {
        fseek(tf, 0, SEEK_SET);
        loadstate(tf);
        vram_dirty();
        pal_dirty();
        sound_dirty();
        mem_updatemap();
        need_full_repaint = 1;
        set_status("ST LOADED", 0x46e0fc);
    }
    fclose(tf);
    return ok ? 0 : -1;
}

// ---- Timing / system helpers ----
static uint64_t mono_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

void *sys_timer(void) {
    struct timeval *tv = malloc(sizeof(struct timeval));
    uint64_t u = mono_us();
    tv->tv_sec = (time_t)(u / 1000000ULL);
    tv->tv_usec = (suseconds_t)(u % 1000000ULL);
    return tv;
}

int sys_elapsed(struct timeval *prev) {
    uint64_t now = mono_us();
    uint64_t old = (uint64_t)prev->tv_sec * 1000000ULL + (uint64_t)prev->tv_usec;
    prev->tv_sec = (time_t)(now / 1000000ULL);
    prev->tv_usec = (suseconds_t)(now % 1000000ULL);
    return (int)(now - old);
}

void sys_sleep(int us) {
    if (turbo_held || us <= 0) return;
    if (us > 50000) us = 50000;
    struct timespec req = { .tv_sec = 0, .tv_nsec = (long)us * 1000L };
    nanosleep(&req, NULL);
}

void sys_checkdir(char *path, int wr) {
    (void)wr;
    if (!path || !*path) return;
    mkdir(path, 0755);
}

void sys_initpath(char *exe) { (void)exe; }
void sys_sanitize(char *s) { (void)s; }

void die(char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    persist_saves(0);
    vid_close();
    pcm_close();
    exit(1);
}

// ---- Video (3x centered on 640x480 /dev/fb1) ----
static int check_fb_geom(int fd, int is_file) {
    if (is_file) {
        return lseek(fd, 0, SEEK_END) == (off_t)(640 * 480 * 4);
    }
    uint32_t v[48] = {0}, f[32] = {0};
    return ioctl(fd, 0x4600, v) == 0 && v[0] == 640 && v[1] == 480 &&
           v[4] == 0 && v[5] == 0 && v[6] == 32 &&
           ioctl(fd, 0x4602, f) == 0 && f[11] == 640 * 4 && f[5] >= 640 * 480 * 4;
}

void vid_preinit(void) {}
void vid_setpal(int i, int r, int g, int b) { (void)i; (void)r; (void)g; (void)b; }
void vid_settitle(char *title) { (void)title; }

void vid_init(void) {
    const char *env_fb = getenv("GBC_FB");
    const char *path = (env_fb && *env_fb) ? env_fb : "/dev/fb1";
    int is_file = (env_fb && *env_fb);
    fb_fd = open(path, O_RDWR);
    if (fb_fd < 0 || !check_fb_geom(fb_fd, is_file)) {
        fprintf(stderr, "cannot open/verify framebuffer %s\n", path);
        exit(3);
    }
    fb_map = mmap(NULL, 640 * 480 * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_map == MAP_FAILED) {
        fb_map = NULL;
        exit(3);
    }
    memset(&fb, 0, sizeof fb);
    fb.w = 160;
    fb.h = 144;
    fb.pelsize = 4;
    fb.pitch = 160 * 4;
    fb.ptr = (byte *)gb_buf;
    fb.indexed = 0;
    fb.cc[0].r = 0; fb.cc[0].l = 16; // R
    fb.cc[1].r = 0; fb.cc[1].l = 8;  // G
    fb.cc[2].r = 0; fb.cc[2].l = 0;  // B
    fb.enabled = 1;
    fb.dirty = 0;
}

void vid_begin(void) {}

static uint64_t fps_sample_t = 0;
static int fps_sample_n = 0;

static void draw_chrome(void) {
    // Full border repaint prevents Cisco UI bleed-through
    draw_rect(0, 0, 640, 24, 0x080f20);
    draw_rect(0, 456, 640, 24, 0x080f20);
    draw_rect(0, 24, 80, 432, 0x080f20);
    draw_rect(560, 24, 80, 432, 0x080f20);

    // Subtle 2px frame around 480x432 GBC viewport
    draw_rect(78, 22, 484, 2, 0x263954);
    draw_rect(78, 456, 484, 2, 0x263954);
    draw_rect(78, 24, 2, 432, 0x263954);
    draw_rect(560, 24, 2, 432, 0x263954);

    // Bottom key legend (two-handed gamepad layout: D-Pad left, keypad right)
    draw_text(56, 463, "DPAD=PAD  6/OK=A  4/BACK=B  9=START  7=SEL  1=LOAD  #=SAVE  *=MENU", 1, 0x94afc8);
}

void vid_end(void) {
    if (!fb_map) return;
    frame_tick++;
    rendered_frames++;

    uint64_t now = mono_us();
    fps_sample_n++;
    if (fps_sample_t == 0) fps_sample_t = now;
    else if (now - fps_sample_t >= 1000000ULL) {
        cur_fps = (int)((uint64_t)fps_sample_n * 1000000ULL / (now - fps_sample_t));
        fps_sample_n = 0;
        fps_sample_t = now;
    }

    int hud_sig = (cur_fps << 8) ^ (show_fps << 4) ^ (turbo_held << 3) ^
                  (vol_level << 1) ^ (vol_banner > 0 ? 1 : 0) ^ (saved_banner > 0 ? 0x40 : 0);
    int full = need_full_repaint || (frame_tick % 25 == 1);

    if (full || hud_sig != last_hud_sig) {
        if (full) draw_chrome();
        else draw_rect(0, 0, 640, 22, 0x080f20);
        if (show_fps) {
            char fbuf[20];
            if (cur_fps > 0) snprintf(fbuf, sizeof fbuf, "%d FPS", cur_fps);
            else snprintf(fbuf, sizeof fbuf, "-- FPS");
            draw_text(10, 5, fbuf, 2, 0x51f9bb);
        }
        if (turbo_held) {
            draw_text(270, 5, "TURBO", 2, 0xffd66b);
        }
        if (vol_banner > 0) {
            if (vol_level <= 0) draw_text(165, 5, "MUTE", 2, 0xff586c);
            else {
                char vbuf[16];
                snprintf(vbuf, sizeof vbuf, "VOL %d", vol_level);
                draw_text(165, 5, vbuf, 2, 0x51f9bb);
            }
        }
        if (saved_banner > 0 && status_msg[0]) {
            draw_text(410, 5, status_msg, 2, status_col);
        }
        last_hud_sig = hud_sig;
    }
    if (vol_banner > 0) vol_banner--;
    if (saved_banner > 0) saved_banner--;

    // Dirty-row 3x scale: 160x144 -> 480x432 at (80, 24)
    if (fb.enabled) {
        for (int y = 0; y < 144; y++) {
            const uint32_t *src = gb_buf[y];
            if (!full && memcmp(prev_gb[y], src, 160 * sizeof(uint32_t)) == 0) continue;
            memcpy(prev_gb[y], src, 160 * sizeof(uint32_t));
            uint32_t *r0 = fb_map + (24 + y * 3) * 640 + 80;
            uint32_t *r1 = r0 + 640;
            uint32_t *r2 = r1 + 640;
            for (int x = 0; x < 160; x++) {
                uint32_t c = 0xff000000u | src[x];
                int dx = x * 3;
                r0[dx] = r0[dx+1] = r0[dx+2] = c;
                r1[dx] = r1[dx+1] = r1[dx+2] = c;
                r2[dx] = r2[dx+1] = r2[dx+2] = c;
            }
        }
        need_full_repaint = 0;
    }

    // Light auto-frameskip on slow frames (disabled during deterministic --frames tests)
    if (max_frames == 0 && !turbo_held) {
        if (last_frame_us > 0 && (now - last_frame_us) > 21000ULL && auto_skip == 0) {
            auto_skip = 1;
            fb.enabled = 0;
        } else {
            auto_skip = 0;
            fb.enabled = 1;
        }
    } else {
        fb.enabled = 1;
    }
    last_frame_us = now;

    // Periodic autosave check every ~30s (only writes if SRAM changed)
    if (frame_tick % 1800 == 0) persist_saves(0);

    if (max_frames > 0 && rendered_frames >= max_frames) {
        quit_req = 1;
        emu_pause(1);
    }
}

static int last_led_mute = -1, last_led_turbo = -1;

static void set_cp_led(uint16_t led, uint8_t color, uint8_t mode) {
    if (getenv("GBC_FB")) return;
    int fd = open("/dev/led1", O_WRONLY);
    if (fd < 0) return;
    uint8_t cmd[4] = { (uint8_t)(led & 0xffu), (uint8_t)(led >> 8), color, mode };
    ssize_t w = write(fd, cmd, 4);
    (void)w;
    close(fd);
}

static void sync_cp_leds(void) {
    int m = (vol_level == 0) ? 1 : 0;
    if (m != last_led_mute) {
        last_led_mute = m;
        set_cp_led(30, m ? 2 : 0, m ? 2 : 1); // RTLED_MUTE red on/off
    }
    int tb = turbo_held ? 1 : 0;
    if (tb != last_led_turbo) {
        last_led_turbo = tb;
        set_cp_led(9, tb ? 3 : 0, tb ? 2 : 1); // FKEY_LEFT_1 amber on/off
    }
}

void vid_close(void) {
    set_cp_led(9, 0, 1);
    set_cp_led(30, 0, 1);
    if (fb_map) {
        munmap(fb_map, 640 * 480 * 4);
        fb_map = NULL;
    }
    if (fb_fd >= 0) {
        close(fb_fd);
        fb_fd = -1;
    }
    if (key_fd >= 0) {
        if (key_grabbed) ioctl(key_fd, 0x40044590, (void *)0);
        close(key_fd);
        key_fd = -1;
        key_grabbed = 0;
    }
    if (hook_fd >= 0) { close(hook_fd); hook_fd = -1; }
}

// ---- Keypad & Hookswitch input ----
typedef struct { uint32_t s, us; uint16_t type, code; int32_t value; } EvKey;

static void ensure_rtp(void);

static void vol_up_act(void) {
    if (vol_level < 4) vol_level++;
    saved_vol = vol_level;
    ensure_rtp();
    vol_banner = 120;
    need_full_repaint = 1;
}

static void vol_dn_act(void) {
    if (vol_level > 0) vol_level--;
    if (vol_level > 0) saved_vol = vol_level;
    else mute_flush = 2;
    vol_banner = 120;
    need_full_repaint = 1;
}

static void mute_toggle_act(void) {
    if (vol_level > 0) {
        saved_vol = vol_level;
        vol_level = 0;
        mute_flush = 2;
    } else {
        vol_level = saved_vol > 0 ? saved_vol : 2;
        ensure_rtp();
    }
    vol_banner = 120;
    need_full_repaint = 1;
}

void kb_init(void) {
    const char *env_k = getenv("GBC_KEYS");
    const char *path = (env_k && *env_k) ? env_k : "/dev/input/keypad0";
    key_fd = open(path, O_RDONLY | O_NONBLOCK);
    if (key_fd < 0) {
        fprintf(stderr, "cannot open keypad %s\n", path);
        vid_close();
        exit(4);
    }
    if (!(env_k && *env_k)) {
        if (ioctl(key_fd, 0x40044590, (void *)1) != 0) {
            fprintf(stderr, "cannot grab keypad %s\n", path);
            vid_close();
            exit(4);
        }
        key_grabbed = 1;
    }
    const char *env_h = getenv("GBC_HOOK");
    const char *hpath = (env_h && *env_h) ? env_h : ((env_k && *env_k) ? NULL : "/dev/input/hookswitch0");
    if (hpath) {
        hook_fd = open(hpath, O_RDONLY | O_NONBLOCK);
        if (hook_fd >= 0 && !(env_h && *env_h)) {
            uint32_t dump[16];
            while (read(hook_fd, dump, sizeof dump) > 0) {}
        }
    }
    sync_cp_leds();
}
void kb_poll(void) {}
void kb_close(void) {}
void joy_init(void) {}
void joy_poll(void) {}
void joy_close(void) {}

static void poll_hook(void) {
    if (hook_fd >= 0) {
        // Cisco hookswitch.ko emits 4-byte uint32_t: 0=OFFHOOK, 1=ONHOOK
        uint32_t hev[8];
        ssize_t n = read(hook_fd, hev, sizeof hev);
        if (n > 0 && (n % (ssize_t)sizeof(uint32_t)) == 0) {
            int cnt = (int)(n / (ssize_t)sizeof(uint32_t));
            for (int i = 0; i < cnt; i++) {
                if (hev[i] == 0u) hook_off = 1;
                else if (hev[i] == 1u) hook_off = 0;
            }
        }
        // Hold emulation paused while handset is lifted (boss-key)
        while (hook_off && !sig_stop && !quit_req) {
            if (fb_map) {
                draw_rect(180, 196, 280, 88, 0x080f20);
                draw_rect(180, 196, 280, 2, 0xffd66b);
                draw_rect(180, 282, 280, 2, 0xffd66b);
                draw_text(260, 214, "PAUSE", 3, 0xffd66b);
                draw_text(236, 252, "HANDSET LIFTED", 1, 0xf5f6ea);
            }
            struct timespec sl = { .tv_sec = 0, .tv_nsec = 40000000L };
            nanosleep(&sl, NULL);
            ssize_t m = read(hook_fd, hev, sizeof hev);
            if (m > 0 && (m % (ssize_t)sizeof(uint32_t)) == 0) {
                int cnt = (int)(m / (ssize_t)sizeof(uint32_t));
                for (int i = 0; i < cnt; i++) {
                    if (hev[i] == 0u) hook_off = 1;
                    else if (hev[i] == 1u) hook_off = 0;
                }
            }
            if (!hook_off) need_full_repaint = 1;
        }
    }
    sync_cp_leds();
}

void ev_poll(int wait) {
    (void)wait;
    if (sig_stop || quit_req) {
        emu_pause(1);
        return;
    }
    poll_hook();
    if (quit_req) return;
    if (key_fd < 0) return;
    EvKey ev[16];
    ssize_t n = read(key_fd, ev, sizeof ev);
    if (n <= 0) return;
    int cnt = (int)(n / (ssize_t)sizeof(EvKey));
    for (int i = 0; i < cnt; i++) {
        if (ev[i].type != 1) continue;
        int down = (ev[i].value != 0);
        int edge = (ev[i].value == 1);
        switch (ev[i].code) {
        // Left hand: physical D-pad (no conflict with right-hand keypad A/B)
        case 0x220:             pad_set(PAD_UP, down); break;
        case 0x222:             pad_set(PAD_DOWN, down); break;
        case 0x223:             pad_set(PAD_LEFT, down); break;
        case 0x224:             pad_set(PAD_RIGHT, down); break;
        // Right hand (and center/back): ergonomic Game Boy layout (B left = 4/Back, A right = 6/5/OK)
        case 0x221: case 0x206: case 0x207: pad_set(PAD_A, down); break;
        case 0x205: case 0x20d:             pad_set(PAD_B, down); break;
        case 0x20a:             pad_set(PAD_START, down); break;
        case 0x208:             pad_set(PAD_SELECT, down); break;
        case 0x204:             turbo_held = down; break;
        case 0x202: if (edge) quick_state_load(); break;
        case 0x201: if (edge) { show_fps = !show_fps; need_full_repaint = 1; } break;
        case 0x21e: if (edge) vol_up_act(); break;
        case 0x21f: if (edge) vol_dn_act(); break;
        case 0x22a: if (edge) mute_toggle_act(); break;
        case 0x20c: if (edge) quick_state_save(); break;
        case 0x20b: case 0x22b:
            if (edge) {
                quit_req = 1;
                emu_pause(1);
                return;
            }
            break;
        default: break;
        }
    }
}

void doevents(void) {
    ev_poll(0);
}

// ---- Audio (8 kHz G.711 u-Law over loopback UDP 20480) ----
static uint8_t ulaw_enc(int v) {
    int sign = v < 0 ? 0x80 : 0;
    if (v < 0) v = -v;
    if (v > 32635) v = 32635;
    v += 132;
    int e = 7;
    while (e > 0 && !(v & (1 << (e + 7)))) e--;
    return (uint8_t)~(sign | (e << 4) | ((v >> (e + 3)) & 15));
}

static void ensure_rtp(void) {
    if (rtp_fd >= 0) return;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return;
    struct sockaddr_in sink = {
        .sin_family = AF_INET,
        .sin_port = htons(20480),
        .sin_addr = { .s_addr = htonl(INADDR_LOOPBACK) }
    };
    if (connect(fd, (struct sockaddr *)&sink, sizeof sink) != 0) {
        close(fd);
        return;
    }
    rtp_ssrc = (uint32_t)time(NULL) ^ ((uint32_t)getpid() << 16);
    rtp_fd = fd;
}

void pcm_init(void) {
    memset(&pcm, 0, sizeof pcm);
    pcm.hz = 8000;
    pcm.stereo = 0;
    pcm.buf = pcm_buf;
    pcm.len = (int)sizeof pcm_buf;
    pcm.pos = 0;
    if (vol_level > 0) {
        saved_vol = vol_level;
        ensure_rtp();
    }
}

int pcm_submit(void) {
    if (rtp_fd >= 0 && (vol_level > 0 || mute_flush > 0) && pcm.pos > 0) {
        uint8_t pkt[172];
        pkt[0] = 0x80; pkt[1] = 0;
        pkt[2] = (uint8_t)(rtp_seq >> 8); pkt[3] = (uint8_t)(rtp_seq & 0xff);
        pkt[4] = (uint8_t)(rtp_ts >> 24); pkt[5] = (uint8_t)(rtp_ts >> 16);
        pkt[6] = (uint8_t)(rtp_ts >> 8);  pkt[7] = (uint8_t)(rtp_ts & 0xff);
        pkt[8] = (uint8_t)(rtp_ssrc >> 24); pkt[9] = (uint8_t)(rtp_ssrc >> 16);
        pkt[10] = (uint8_t)(rtp_ssrc >> 8); pkt[11] = (uint8_t)(rtp_ssrc & 0xff);
        if (vol_level > 0) {
            int gain = vol_level * 48; // 48..192
            for (int i = 0; i < 160; i++) {
                int s = (i < pcm.pos) ? ((int)pcm_buf[i] - 128) * gain : 0;
                pkt[12 + i] = ulaw_enc(s);
            }
        } else {
            memset(pkt + 12, 0xff, 160); // u-Law silence flush on mute
            mute_flush--;
        }
        rtp_seq++;
        rtp_ts += 160;
        (void)send(rtp_fd, pkt, sizeof pkt, MSG_DONTWAIT);
    }
    pcm.pos = 0;
    return 0;
}

void pcm_close(void) {
    if (rtp_fd >= 0) { close(rtp_fd); rtp_fd = -1; }
    memset(&pcm, 0, sizeof pcm);
}

void pcm_pause(int dopause) { (void)dopause; }

int load_rom_and_rc(char *rom_path) {
    return loader_init(rom_path);
}

static const char *find_rom(const char *dir) {
    static char full[256];
    static const char *const names[] = {
        "rom.gbc.xz", "rom.gbc.gz", "rom.gbc",
        "rom.gb.xz",  "rom.gb.gz",  "rom.gb",
        NULL
    };
    for (int i = 0; names[i]; i++) {
        snprintf(full, sizeof full, "%s/%s", dir, names[i]);
        if (access(full, R_OK) == 0) return full;
    }
    return NULL;
}

int main(int argc, char **argv) {
    const char *rom_arg = NULL;
    const char *save_name = NULL;
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--vol=", 6) == 0) vol_level = atoi(argv[i] + 6);
        else if (strncmp(argv[i], "--frames=", 9) == 0) max_frames = atoi(argv[i] + 9);
        else if (strncmp(argv[i], "--save=", 7) == 0) save_name = argv[i] + 7;
        else if (strcmp(argv[i], "--nofps") == 0) show_fps = 0;
        else if (argv[i][0] != '-') rom_arg = argv[i];
    }
    if (vol_level < 0) vol_level = 0;
    if (vol_level > 4) vol_level = 4;

    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    signal(SIGHUP, on_sig);

    const char *env_dir = getenv("GBC_SAVEDIR");
    const char *save_dir = (env_dir && *env_dir) ? env_dir : "/mnt/flash2/gb";
    if (!rom_arg) rom_arg = find_rom(save_dir);
    if (!rom_arg) {
        fprintf(stderr, "No ROM found in %s\n", save_dir);
        return 10;
    }

    static char derived[64];
    if (!save_name || !*save_name) {
        static const char *const exts[] = { ".gbc.xz", ".gbc.gz", ".gbc", ".gb.xz", ".gb.gz", ".gb" };
        const char *bn = strrchr(rom_arg, '/');
        bn = bn ? bn + 1 : rom_arg;
        size_t len = strlen(bn);
        for (size_t e = 0; e < sizeof(exts)/sizeof(exts[0]); e++) {
            size_t el = strlen(exts[e]);
            if (len > el && strcasecmp(bn + len - el, exts[e]) == 0) {
                len -= el;
                break;
            }
        }
        if (len >= sizeof(derived)) len = sizeof(derived) - 1;
        memcpy(derived, bn, len);
        derived[len] = '\0';
        save_name = len ? derived : "rom";
    }

    snprintf(state_path, sizeof state_path, "%s/%s.st", save_dir, save_name);

    init_exports();
    char *sdir = (char *)save_dir;
    char *sname = (char *)save_name;
    char *zero = "0";
    rc_setvar("savedir", 1, &sdir);
    rc_setvar("savename", 1, &sname);
    rc_setvar("syncrtc", 1, &zero);

    vid_init();
    kb_init();
    pcm_init();

    if (loader_init((char *)rom_arg) != 0) {
        vid_close();
        pcm_close();
        return 11;
    }
    last_sram_hash = hash_sram();
    emu_reset();
    emu_run();

    // Save once cleanly; atexit(cleanup) inside loader.c also guards abnormal exits.
    if (!getenv("GBC_FB")) {
        const char *rdir = "/tmp/cp9971-arcade";
        struct stat st;
        if ((mkdir(rdir, 0700) == 0 || errno == EEXIST) &&
            lstat(rdir, &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == geteuid()) {
            char vpath[128];
            snprintf(vpath, sizeof vpath, "%s/arcade.vol", rdir);
            unlink(vpath);
            int vfd = open(vpath, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
            if (vfd >= 0) {
                dprintf(vfd, "%d\n", vol_level);
                close(vfd);
            }
        }
    }
    vid_close();
    pcm_close();
    return 0;
}
