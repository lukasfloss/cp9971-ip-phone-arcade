#ifndef RUNTIME_H
#define RUNTIME_H
#include "shell.h"
typedef struct { uint32_t sec,usec; uint16_t type,code; int32_t value; } Key;
_Static_assert(sizeof(Key)==16,"Raven keypad event size");
typedef struct { int32_t x, y, pressure; uint32_t sec, usec; } TsSample;
_Static_assert(sizeof(TsSample)==20,"Cisco touchscreen.ko sample size");
typedef struct {
    unsigned queue[32], held[32], read, write;
    unsigned char down[44];
} Input;
typedef struct {
    int fd, grabbed, use_cal, cal[7];
    int min_x, max_x, min_y, max_y;
    int down, raw_x, raw_y, has_x, has_y;
    uint32_t last_tap_ms;
} Touch;
void touch_init(Touch *);
void touch_open(Touch *);
void touch_close(Touch *);
void touch_map(const Touch *,int rx,int ry,int *lx,int *ly);
int touch_parse(Touch *,const Key *,int,uint32_t now_ms,int *tx,int *ty);
int touch_parse_ts(Touch *,const TsSample *,int,uint32_t now_ms,int *tx,int *ty);
int touch_poll(Touch *,uint32_t now_ms,int *tx,int *ty);
int touch_probe(void);
void take_input(Input *,const Key *,int,unsigned *,unsigned *);
// The phone's existing XML launcher may pass a request through a local socket.
int phone_request(void);
enum { NO_FREEDOOM=-1, FREEDOOM_BUSY=-2 };
int reserve_freedoom(void);
enum FdResult launch_freedoom(int guard,int audio);
void speaker_start(void);
void speaker_tick(void);
void speaker_close(void);
void packet(unsigned char *out,const int16_t *pcm,uint16_t seq,uint32_t stamp,uint32_t source);
// Hardware gimmicks (LEDs, hookswitch boss-key, sysinfo)
enum { HW_EVT_NONE=0, HW_EVT_WIN=1, HW_EVT_LOSE=2, HW_EVT_RECORD=3 };
void hw_init(void);
void hw_close(void);
void hw_led_mute(int muted);
void hw_led_event(int kind);
int hw_hook_poll(void); // +1 off-hook (picked up), -1 on-hook (hung up), 0 unchanged
void hw_sysinfo_refresh(void);
#endif
