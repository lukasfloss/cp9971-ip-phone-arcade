#include "arcade.h"

// Local coordinates throughout. Balls use eighths of a pixel per tick.
enum { Q = 8, DUST = 32 };
static int bound(int x, int lo, int hi) {
    return x < lo ? lo : x > hi ? hi : x;
}

static int axis(unsigned keys, unsigned negative, unsigned positive) {
    return !!(keys & positive) - !!(keys & negative);
}

static int triangle(int phase, int amplitude) {
    return amplitude - abs((phase % (amplitude * 4)) - 2 * amplitude);
}

static struct Spark { int x,y,dx,dy,color,ttl; } dust[DUST];
static int dust_head;

static void burst(int x, int y, int color) {
    static const int dx[] = {2,1,-1,-2,-2,-1,1,2};
    static const int dy[] = {-1,-2,-2,-1,1,2,2,1};
    for (int i=0; i<8; i++) {
        dust[dust_head] = (struct Spark){x,y,dx[i],dy[i],i%3 ? color : WHITE,6+i%3};
        dust_head = (dust_head+1) % DUST;
    }
}

static void move_dust(void) {
    for (int i=0; i<DUST; i++) {
        struct Spark *s = &dust[i];
        if (s->ttl) {
            s->x += s->dx;
            s->y += s->dy;
            s->ttl--;
        }
    }
}

static void draw_dust(void) {
    for (int i=0; i<DUST; i++) {
        struct Spark *s = &dust[i];
        if (s->ttl && s->x>=0 && s->x<W-1 && s->y>=0 && s->y<H-1) {
            int side = 1 + (s->ttl>4);
            rect(X+s->x,Y+s->y,side,side,s->color);
        }
    }
}

static void orb(int x, int y, int color) {
    disk(X+x,Y+y,3,color);
    rect(X+x-1,Y+y-1,3,3,WHITE);
}

static void hearts(int lives) {
    for (int i=0; i<3; i++) {
        int x = X+W-37+11*i, c = i<lives ? RED : GRID;
        rect(x+1,Y+4,2,1,c);
        rect(x+4,Y+4,2,1,c);
        for (int j=0; j<4; j++)
            rect(x+j,Y+5+j,7-2*j,1,c);
    }
}

static void stars(int scroll) {
    rect(X,Y,W,H,NIGHT);
    for (int i=0; i<63; i++) {
        int x = X+2+(i*137+i*i*3)%(W-4);
        int y = Y+2+(i*43+scroll/(1+i%3))%(H-4);
        int flash = (ticks/6+i*7)%29==0;
        pixel(x,y,flash ? WHITE : i%4 ? GRID : DIM);
        if (flash) {
            pixel(x-1,y,GRID);
            pixel(x+1,y,GRID);
            pixel(x,y-1,GRID);
            pixel(x,y+1,GRID);
        }
    }
}

// PULS DUELL. A moving aperture boosts either player's next shot.
enum { MID = W/2, R_TOP = 18, R_BOTTOM = H-6, PAD = 16, HIT = 17 };
static struct {
    int human,cpu,left,right,x,y,vx,vy,rally,boost,flash;
} r;

static int gate_y(void) {
    return 98 + triangle(ticks/2+57,55);
}

static void rally_serve(void) {
    r.x = HIT*Q;
    r.y = r.human*Q;
    r.vx = r.vy = r.rally = r.boost = 0;
    statline("RALLY",0);
}

static void rally_start(void) {
    memset(dust,0,sizeof dust);
    memset(&r,0,sizeof r);
    r.human = r.cpu = 98;
    rally_serve();
}

static void rally_return(int direction, int paddle) {
    int speed = bound(20+r.rally,20,32);
    r.x = (direction>0 ? HIT : W-HIT)*Q;
    r.vx = direction*speed;
    r.vy = bound((r.y/Q-paddle)*3/2,-22,22);
    r.boost = 0;
    r.rally++;
    if (direction>0) score++;
    statline("RALLY",r.rally);
    burst(r.x/Q,r.y/Q,direction>0 ? CYAN : PINK);
    sound(direction>0 ? 520 : 390,32);
}

static void rally_step(unsigned pressed, unsigned held) {
    move_dust();
    if (r.flash) r.flash--;
    int d = axis(pressed|held,UP,DOWN);
    r.human = bound(r.human+4*d,R_TOP+PAD,R_BOTTOM-PAD);
    int target = r.vx>0 ? r.y/Q + triangle(ticks/4,7) : 98;
    int speed = 1 + (ticks%3!=0) + (r.left>=3 && ticks%4==0);
    r.cpu = bound(r.cpu+bound(target-r.cpu,-speed,speed),R_TOP+PAD,R_BOTTOM-PAD);
    if (!r.vx) {
        r.y = r.human*Q;
        if (!(pressed & ACT)) return;
        r.vx = 20;
        r.vy = r.human<98 ? 11 : -11;
        sound(660,50);
    }
    int old = r.x;
    r.x += r.vx;
    r.y += r.vy;
    if (r.y<=R_TOP*Q || r.y>=R_BOTTOM*Q) {
        r.y = bound(r.y,R_TOP*Q,R_BOTTOM*Q);
        r.vy = -r.vy;
        sound(265,24);
    }
    if ((old<MID*Q) != (r.x<MID*Q) && abs(r.y/Q-gate_y())<=16) {
        r.vx += r.vx>0 ? 12 : -12;
        r.boost = 1;
        r.flash = 10;
        burst(MID,r.y/Q,GOLD);
        sound(990,55);
    }
    if (old>HIT*Q && r.x<=HIT*Q && abs(r.y/Q-r.human)<=PAD+2)
        rally_return(1,r.human);
    if (old<(W-HIT)*Q && r.x>=(W-HIT)*Q && abs(r.y/Q-r.cpu)<=PAD+2)
        rally_return(-1,r.cpu);
    if (r.x<4*Q || r.x>(W-4)*Q) {
        int goal = r.vx>0;
        burst(goal ? W-6 : 6,r.y/Q,goal ? CYAN : PINK);
        if (goal) {
            score += 25+r.rally;
            r.left++;
        } else r.right++;
        sound(goal ? 880 : 145,160);
        rally_serve();
        if (r.left==5 || r.right==5) {
            finish(r.left==5);
            return;
        }
    }
}

static void racket(int x, int y, int c) {
    rect(X+x-4,Y+y-PAD-1,9,2*PAD+3,PANEL);
    rect(X+x-2,Y+y-PAD,5,2*PAD+1,c);
    rect(X+x-1,Y+y-10,2,21,WHITE);
    rect(X+x-2,Y+y-13,5,1,NIGHT);
    rect(X+x-2,Y+y+13,5,1,NIGHT);
}

static void rally_draw(void) {
    rect(X,Y,W,H,NIGHT);
    for (int i=8; i<W; i+=16)
        for (int j=22; j<H-4; j+=12) pixel(X+i,Y+j,GRID);
    for (int i=0; i<2; i++) {
        int y = Y+(i ? H-2 : R_TOP-4);
        rect(X,y,MID,1,BLUE);
        rect(X+MID,y,MID,1,PINK);
    }
    label(X+6,Y+3,"YOU",1,CYAN);
    label(X+W-24,Y+3,"CPU",1,PINK);
    center(X+MID,Y+3,"TO 5",1,DIM);
    for (int i=0; i<5; i++) {
        rect(X+24+10*i,Y+4,8,5,i<r.left ? CYAN : GRID);
        rect(X+W-38-10*i,Y+4,8,5,i<r.right ? PINK : GRID);
    }
    for (int i=R_TOP; i<R_BOTTOM; i+=6) rect(X+MID,Y+i,1,3,GRID);
    int g = Y+gate_y();
    rect(X+MID-3,g-16,7,33,r.flash ? ORANGE : PANEL);
    for (int i=-1; i<=1; i+=2) {
        rect(X+MID-6,g+i*18-1,13,3,GOLD);
        rect(X+MID-3,g+i*18,7,1,WHITE);
    }
    racket(11,r.human,CYAN);
    racket(W-11,r.cpu,PINK);
    if (!r.vx) {
        rect(X+MID-41,Y+88,82,19,INK);
        center(X+MID,Y+94,"OK / 5 SERVE",1,GOLD);
    }
    if (r.boost) {
        int tx = r.x/Q-r.vx/Q;
        disk(X+tx,Y+r.y/Q-r.vy/Q,2,ORANGE);
    }
    orb(r.x/Q,r.y/Q,r.boost ? GOLD : r.vx<0 ? PINK : CYAN);
    draw_dust();
}

const Game rally = {"PULSE DUEL",CYAN,{"DPAD UP/DOWN","OK/5 SERVE","GOLD TURBO"},
                   rally_start,rally_step,rally_draw,NULL};

// PRISMA. Jewel facets hold either a wide bat or a one-use floor.
enum { STONES = 40, BAT = H-16, FLOOR_Y = H-7 };
static struct {
    int bat,x,y,vx,vy,lives,level,remaining,wide,floor;
    int prize,px,py;
    unsigned char stones[STONES];
} b;

static int half_bat(void) { return b.wide ? 31 : 19; }
static int gem_x(int i) { return 9+(i%8)*24; }
static int gem_y(int i) { return 24+(i/8)*13; }
static int gem_color(int i) {
    static const int colors[] = {PINK,ORANGE,GOLD,MINT,CYAN};
    return colors[i/8];
}

static void bricks_reset(void) {
    b.bat = MID;
    b.x = MID*Q;
    b.y = (BAT-4)*Q;
    b.vx = b.vy = b.prize = b.wide = b.floor = 0;
}

static void bricks_board(void) {
    bricks_reset();
    b.remaining = 0;
    for (int i=0; i<STONES; i++) {
        int row = i/8, col = i%8;
        int edge = col<4 ? col : 7-col;
        if ((b.level==1 && edge+row<2) ||
            (b.level==2 && (row+edge)%4==2) ||
            (b.level==3 && row==2 && edge!=3)) b.stones[i] = 0;
        else {
            b.stones[i] = (i+b.level)%5==0 ? 2+(i%2) : 1;
            b.remaining++;
        }
    }
    statline("STAGE",b.level);
}

static void bricks_start(void) {
    memset(dust,0,sizeof dust);
    memset(&b,0,sizeof b);
    b.lives = 3;
    b.level = 1;
    bricks_board();
}

static void prize_step(void) {
    if (!b.prize) return;
    b.py++;
    if (b.py>=BAT-3) {
        if (abs(b.px-b.bat)<=half_bat()+3) {
            if (b.prize==2) b.wide = 450;
            else b.floor = 1;
            score += 15;
            burst(b.px,b.py,GOLD);
            sound(1180,70);
        }
        b.prize = 0;
    }
}

static void bricks_step(unsigned pressed, unsigned held) {
    move_dust();
    if (b.wide) b.wide--;
    prize_step();
    int d = axis(pressed|held,LEFT,RIGHT);
    int h = half_bat();
    b.bat = bound(b.bat+4*d,h+1,W-h-2);
    if (!b.vy) {
        b.x = b.bat*Q;
        if (!(pressed & ACT)) return;
        b.vx = d ? d*13 : 11;
        b.vy = -(16+2*b.level);
        sound(750,50);
    }
    int oldx = b.x, oldy = b.y;
    b.x += b.vx;
    b.y += b.vy;
    if (b.x<4*Q || b.x>(W-5)*Q) {
        b.x = bound(b.x,4*Q,(W-5)*Q);
        b.vx = -b.vx;
        sound(300,24);
    }
    if (b.y<17*Q) {
        b.y = 17*Q;
        b.vy = -b.vy;
    }
    // Test the swept edge before reflecting so a side hit cannot trap the ball.
    for (int i=0; i<STONES; i++) {
        if (!b.stones[i]) continue;
        int l = (gem_x(i)-3)*Q, t = (gem_y(i)-3)*Q;
        if (b.x<l || b.x>=l+28*Q || b.y<t || b.y>=t+16*Q) continue;
        if (oldx<l || oldx>=l+28*Q) {
            b.x = oldx;
            b.vx = -b.vx;
        } else {
            b.y = oldy;
            b.vy = -b.vy;
        }
        if (b.stones[i]>1 && !b.prize) {
            b.prize = b.stones[i];
            b.px = gem_x(i)+10;
            b.py = gem_y(i)+5;
        }
        b.stones[i] = 0;
        score += 10*b.level;
        burst(gem_x(i)+10,gem_y(i)+5,gem_color(i));
        sound(890-80*(i/8),45);
        if (!--b.remaining) {
            if (b.level==3) {
                finish(1);
                return;
            }
            b.level++;
            bricks_board();
            return;
        }
        break;
    }
    if (b.vy>0 && oldy<(BAT-3)*Q && b.y>=(BAT-3)*Q && abs(b.x/Q-b.bat)<=h+2) {
        b.vy = -b.vy;
        b.y = (BAT-3)*Q;
        b.vx = bound((b.x/Q-b.bat)*20/h+3*d,-23,23);
        if (abs(b.vx)<4) b.vx = b.vx<0 ? -4 : 4;
        burst(b.x/Q,BAT,ORANGE);
        sound(430,30);
    }
    if (b.floor && b.y>=FLOOR_Y*Q) {
        b.vy = -b.vy;
        b.floor = 0;
        burst(b.x/Q,FLOOR_Y,MINT);
        sound(550,55);
    }
    if (b.y>=(H-4)*Q) {
        sound(140,160);
        bricks_reset();
        if (!--b.lives) {
            finish(0);
            return;
        }
    }
}

static void bonus_mark(int x, int y, int type, int color) {
    if (type==2) {
        rect(X+x-3,Y+y,7,1,color);
        rect(X+x-3,Y+y-1,1,3,color);
        rect(X+x+3,Y+y-1,1,3,color);
    } else {
        rect(X+x-2,Y+y-2,5,3,color);
        rect(X+x-1,Y+y+1,3,1,color);
        pixel(X+x,Y+y+2,color);
    }
}

static void bricks_draw(void) {
    stars(0);
    hearts(b.lives);
    label(X+6,Y+3,"PRISM",1,ORANGE);
    for (int i=0; i<3; i++)
        rect(X+49+9*i,Y+4,7,5,i<b.level ? GOLD : GRID);
    rect(X,Y+13,W,1,GRID);
    for (int i=0; i<STONES; i++) {
        if (!b.stones[i]) continue;
        int x = X+gem_x(i), y = Y+gem_y(i), c = gem_color(i);
        rect(x+1,y+2,20,9,PANEL);
        rect(x+1,y,20,9,c);
        rect(x,y+1,22,7,c);
        rect(x+2,y,17,1,WHITE);
        rect(x+1,y+1,2,2,WHITE);
        rect(x+17,y+7,4,1,INK);
        if (b.stones[i]>1) bonus_mark(x-X+10,y-Y+4,b.stones[i],NIGHT);
    }
    if (b.prize) {
        int c = b.prize==2 ? GOLD : MINT;
        disk(X+b.px,Y+b.py,6,INK);
        disk(X+b.px,Y+b.py,5,c);
        bonus_mark(b.px,b.py,b.prize,NIGHT);
    }
    if (b.floor) {
        rect(X,Y+FLOOR_Y+2,W,2,MINT);
        for (int i=0; i<W; i+=8) rect(X+i,Y+FLOOR_Y+1,4,1,CYAN);
    }
    if (!b.vy) center(X+MID,Y+119,"OK / 5 LAUNCH",1,WHITE);
    int h = half_bat(), x = X+b.bat-h;
    rect(x,Y+BAT,2*h+1,5,ORANGE);
    rect(x+3,Y+BAT,2*h-5,2,WHITE);
    rect(x+6,Y+BAT+3,2*h-11,3,PANEL);
    if (b.wide) rect(X+b.bat-b.wide/15,Y+BAT+4,2*(b.wide/15)+1,1,GOLD);
    orb(b.x/Q,b.y/Q,ORANGE);
    draw_dust();
}

const Game bricks = {"PRISM BREAK",ORANGE,{"DPAD L/R","OK/5 LAUNCH","CATCH BONUS"},
                    bricks_start,bricks_step,bricks_draw,NULL};

// NOVA WACHE. Six drifting squadrons, a rechargeable nova clears enemy fire.
enum { DRONES = 15, SHOTS = 24 };
typedef struct { int x,y,dy; } Shot;
static struct {
    int x,y,wave,lives,guard,heat,charge,flash,remaining,age;
    int hp[DRONES];
    Shot shots[SHOTS];
} o;

static int drone_x(int i) {
    return 40+32*(i%5)+triangle(o.age*(3+o.wave)/11+12*(i/5),23);
}

static int drone_y(int i) {
    return 32+22*(i/5)+triangle(o.age/3+5*i,7);
}

static void squadron(void) {
    o.age = 0;
    o.remaining = DRONES;
    memset(o.shots,0,sizeof o.shots);
    for (int i=0; i<DRONES; i++) o.hp[i] = 1+(i<2*(o.wave-1));
    statline("WAVE",o.wave);
}

static void orbit_start(void) {
    memset(dust,0,sizeof dust);
    memset(&o,0,sizeof o);
    o.lives = 3;
    o.wave = 1;
    o.x = MID;
    o.y = H-22;
    squadron();
}

static void fire(int x, int y, int dy) {
    for (int i=0; i<SHOTS; i++) {
        if (o.shots[i].dy) continue;
        o.shots[i] = (Shot){x,y,dy};
        return;
    }
}

static void orbit_step(unsigned pressed, unsigned held) {
    move_dust();
    o.age++;
    if (o.guard) o.guard--;
    if (o.heat) o.heat--;
    if (o.flash) o.flash--;
    unsigned keys = pressed|held;
    o.x = bound(o.x+3*axis(keys,LEFT,RIGHT),11,W-12);
    o.y = bound(o.y+3*axis(keys,UP,DOWN),103,H-16);
    if ((keys & ACT) && !o.heat) {
        fire(o.x,o.y-8,-5);
        o.heat = 9;
        sound(750,22);
    }
    if (o.age%(34-o.wave*3)==0) {
        int i = rnd(DRONES);
        while (!o.hp[i]) i = (i+1)%DRONES;
        fire(drone_x(i),drone_y(i)+6,2+o.wave/3);
    }
    if ((pressed & ALT) && o.charge==6) {
        o.charge = 0;
        o.flash = 13;
        o.guard = 48;
        for (int i=0; i<SHOTS; i++) {
            Shot *s = &o.shots[i];
            if (s->dy>0) {
                burst(s->x,s->y,LILAC);
                s->dy = 0;
                score += 5;
            }
        }
        sound(1120,105);
    }
    for (int i=0; i<SHOTS; i++) {
        Shot *s = &o.shots[i];
        if (!s->dy) continue;
        s->y += s->dy;
        if (s->y<17 || s->y>H-4) {
            s->dy = 0;
            continue;
        }
        if (s->dy>0) {
            if (abs(s->x-o.x)<=6 && abs(s->y-o.y)<=6) {
                s->dy = 0;
                if (o.guard) continue;
                o.guard = 80;
                burst(o.x,o.y,RED);
                sound(140,120);
                if (!--o.lives) {
                    finish(0);
                    return;
                }
            }
            continue;
        }
        for (int j=0; j<DRONES; j++) {
            if (!o.hp[j] || abs(s->x-drone_x(j))>8 || abs(s->y-drone_y(j))>6) continue;
            burst(s->x,s->y,PINK);
            sound(330,40);
            s->dy = 0;
            if (o.charge<6) o.charge++;
            score += 10;
            if (!--o.hp[j] && !--o.remaining) {
                if (o.wave==6) {
                    finish(1);
                    return;
                }
                o.wave++;
                squadron();
                return;
            }
            break;
        }
    }
}

static void orbit_draw(void) {
    stars(ticks);
    if (o.flash) frame(X+13-o.flash,Y+13-o.flash,W-26+2*o.flash,H-26+2*o.flash,LILAC);
    label(X+6,Y+4,"7 NOVA",1,o.charge==6 ? WHITE : DIM);
    for (int i=0; i<6; i++)
        rect(X+47+10*i,Y+5,8,5,i<o.charge ? LILAC : GRID);
    hearts(o.lives);
    for (int i=0; i<DRONES; i++) {
        if (!o.hp[i]) continue;
        int x = X+drone_x(i), y = Y+drone_y(i);
        int c = o.hp[i]>1 ? GOLD : i<5 ? PINK : i<10 ? LILAC : BLUE;
        int flap = ((ticks/10+i)%2)*3;
        for (int d=-1; d<=1; d+=2) {
            rect(x+6*d-1,y-4+flap,3,7,c);
            rect(x+4*d-1,y-2,3,5,c);
            pixel(x+6*d,y+4+flap,ORANGE);
        }
        rect(x-3,y-4,7,9,c);
        rect(x-4,y-2,9,5,INK);
        rect(x-2,y,5,2,RED);
        pixel(x,y,WHITE);
    }
    for (int i=0; i<SHOTS; i++) {
        Shot s = o.shots[i];
        if (s.dy<0) rect(X+s.x-1,Y+s.y-3,3,7,MINT);
        if (s.dy>0) disk(X+s.x,Y+s.y,3,RED);
        if (s.dy) pixel(X+s.x,Y+s.y,WHITE);
    }
    int x = X+o.x, y = Y+o.y;
    if (o.guard && ticks%6<4) frame(x-10,y-10,21,21,LILAC);
    rect(x-1,y+5,3,6+ticks%4,ORANGE);
    for (int d=-1; d<=1; d+=2) {
        rect(x+7*d-1,y-1,3,9,LILAC);
        rect(x+4*d-2,y+1,5,5,BLUE);
    }
    rect(x-3,y-4,7,12,WHITE);
    rect(x-1,y-8,3,9,WHITE);
    rect(x-1,y-3,3,6,CYAN);
    if (o.age<48) center(X+MID,Y+91,"NEW WAVE",1,GOLD);
    draw_dust();
}

const Game orbit = {"NOVA GUARD",LILAC,{"DPAD FLY","OK/5 FIRE","BACK/7 NOVA"},
                   orbit_start,orbit_step,orbit_draw,NULL};

#ifdef TEST
#include <assert.h>
void test_action(void) {
    score = ticks = 0;
    rally_start();
    rally_step(ACT,0);
    assert(r.vx>0);
    r.x = (MID-1)*Q;
    r.y = gate_y()*Q;
    rally_step(0,0);
    assert(r.boost && r.vx==32);
    r.x = (HIT+1)*Q;
    r.y = r.human*Q;
    r.vx = -20;
    rally_step(0,0);
    assert(score==1 && r.vx>0 && !r.boost);
    r.x = (W-5)*Q;
    rally_step(0,0);
    assert(r.left==1 && !r.vx);

    score = ticks = 0;
    bricks_start();
    bricks_step(ACT,0);
    assert(b.vy<0);
    int count = b.remaining;
    b.x = (gem_x(39)+10)*Q;
    b.y = (gem_y(39)+14)*Q;
    bricks_step(0,0);
    assert(b.remaining==count-1 && b.vy>0 && score==10);
    b.px = b.bat;
    b.py = BAT-4;
    b.prize = 2;
    bricks_step(0,0);
    assert(half_bat()==31 && !b.prize);
    b.y = (H-5)*Q;
    bricks_step(0,0);
    assert(b.lives==2 && !b.vy);

    score = ticks = 0;
    orbit_start();
    fire(drone_x(10),drone_y(10)+5,-5);
    orbit_step(0,0);
    assert(o.remaining==DRONES-1 && score==10 && o.charge==1);
    fire(o.x,o.y-2,2);
    orbit_step(0,0);
    assert(o.lives==2 && o.guard);
    o.charge = 6;
    fire(o.x,100,2);
    orbit_step(ALT,0);
    assert(!o.charge && !o.shots[0].dy && score==15 && o.flash);
}
#endif
