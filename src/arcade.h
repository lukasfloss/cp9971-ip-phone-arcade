#ifndef ARCADE_H
#define ARCADE_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

// 320 x 240 logical pixels. The shell draws the top, sidebar and bottom.
// Game draws only in [8,216) x [28,212), receives 50 ticks/s while playing.
enum { X=8, Y=28, W=208, H=184, HZ=50, GAMES=18 };
enum { UP=1<<2, DOWN=1<<8, LEFT=1<<4, RIGHT=1<<6, ACT=1<<5,
       ALT=1<<7, AUX=1<<9, K1=1<<1, K3=1<<3, K0=1, STAR=1<<10, HASH=1<<11, END=1<<12,
       VOL_UP=1<<14, VOL_DN=1<<15, MUTE=1<<16, BACK=1<<17 };
enum { NIGHT=0x080f20, INK=0x101d34, PANEL=0x192b48, GRID=0x263954,
       WHITE=0xf5f6ea, DIM=0x94afc8, BLUE=0x56aaff, MINT=0x51f9bb,
       CYAN=0x46e0fc, GOLD=0xffd66b, RED=0xff586c, PINK=0xff81c5,
       ORANGE=0xff9358, LIME=0xb2ee66, LILAC=0xb199ff };
typedef struct {
    const char *name;
    int color;
    const char *hints[3]; // each <= 13 chars, ASCII uppercase
    void (*start)(void);
    void (*step)(unsigned pressed, unsigned held);
    void (*draw)(void);
    void (*touch)(int tx, int ty); // optional in-game touch handler (NULL if unused)
} Game;
extern const Game snake, rally, blocks, mines, merge, tones, bricks, orbit;
extern const Game pacman, frogger, sokoban, racer, asteroids;
extern const Game chess, cables, pktloss, helpdesk, ray3d;
extern const Game *const games[GAMES];
extern int score, ticks, mine_flag_mode; // reset by shell, game owns nonnegative score
extern uint32_t canvas[240][320];
void pixel(int x,int y,int c);
void rect(int x,int y,int w,int h,int c);
void frame(int x,int y,int w,int h,int c);
void line(int x,int y,int x2,int y2,int c);
void disk(int x,int y,int radius,int c);
void label(int x,int y,const char *s,int scale,int c); // 5x7, advances 6*scale
void center(int cx,int y,const char *s,int scale,int c);
int rnd(int n); // [0,n)
void sound(int hz,int ms); // 1 voice, other channel reserved for DTMF
void dual(int hz,int hz2,int ms);
void statline(const char *caption,int n); // copied by shell, <= 12 chars. persists
void finish(int won); // return immediately from step afterwards
#ifdef TEST
void test_grid(void);
void test_action(void);
void test_logic(void);
void test_classics(void);
void test_homelab(void);
#endif
#endif
