#include "arcade.h"
#ifdef TEST
#include <assert.h>
#endif

/* Clockwise, so (d+2)%4 is the opposite direction. */
static const int dx[] = {1, 0, -1, 0}, dy[] = {0, 1, 0, -1};

static int direction(unsigned keys)
{
    if (keys & RIGHT) return 0;
    if (keys & DOWN) return 1;
    if (keys & LEFT) return 2;
    if (keys & UP) return 3;
    return -1;
}

static void number(int cx, int y, int n, int scale, int color)
{
    char value[16];
    snprintf(value, sizeof value, "%d", n);
    center(cx, y, value, scale, color);
}

/* Kabelwurm. A two-turn queue lets the keypad register quick corners. */
enum { SX=17, SY=15, PACKETS=32 };
static struct {
    int body[4+PACKETS], length, facing, queue[2], pending;
    int delay, running, food, golden, flash, burst, boost;
} s;

static int occupied(int cell, int length)
{
    for (int i=0; i<length; ++i)
        if (s.body[i]==cell) return 1;
    return 0;
}

static void packet(void)
{
    int skip=rnd(SX*SY-s.length);
    for (int i=0; i<SX*SY; ++i)
        if (!occupied(i,s.length) && !skip--) {
            s.food=i;
            break;
        }
    s.golden=(s.length-3)%5==0 ? 6*HZ : 0;
}

static void snake_start(void)
{
    memset(&s,0,sizeof s);
    s.length=4;
    for (int i=0; i<4; ++i) s.body[i]=7*SX+7-i;
    s.food=7*SX+12;
    statline("PACKETS",0);
}

static void snake_step(unsigned pressed, unsigned held)
{
    int key=direction(pressed);
    int last=s.pending ? s.queue[s.pending-1] : s.facing;
    if (key>=0 && key!=(last+2)%4) {
        s.running=1;
        if (key!=last && s.pending<2) s.queue[s.pending++]=key;
    }
    if (pressed&ACT) s.running=1;
    if (!s.running) return;
    if (s.flash) --s.flash;
    if (s.golden) --s.golden;
    s.boost=!!(held&ACT);
    if ((s.delay-=s.boost ? 2 : 1)>0) return;
    if (s.pending) {
        s.facing=s.queue[0];
        s.queue[0]=s.queue[1];
        --s.pending;
    }
    int x=s.body[0]%SX+dx[s.facing], y=s.body[0]/SX+dy[s.facing];
    int cell=y*SX+x, eat=cell==s.food;
    /* The tail leaves its square on this tick unless we grow. */
    if (x<0 || x>=SX || y<0 || y>=SY || occupied(cell,s.length-!eat)) {
        finish(0);
        return;
    }
    if (eat) ++s.length;
    memmove(s.body+1,s.body,(s.length-1)*sizeof *s.body);
    s.body[0]=cell;
    int count=s.length-4;
    s.delay=11-count/5;
    if (eat) {
        s.flash=13;
        s.burst=cell;
        score+=s.golden ? 30 : 10;
        sound(s.golden ? 1500 : 680+count*13,75);
        statline("PACKETS",count);
        if (count==PACKETS) {
            finish(1);
            return;
        }
        packet();
    }
}

static void snake_draw(void)
{
    rect(X,Y,W,H,NIGHT);
    frame(X,Y,W,H,s.boost ? CYAN : GRID);
    for (int i=0; i<SX*SY; ++i) {
        int x=X+8+i%SX*12, y=Y+8+i/SX*12;
        pixel(x,y,GRID);
        if ((i%SX==0 || i%SX==SX-1) && i/SX%3==1)
            rect(x-2,y-1,4,2,PANEL);
    }
    if (!s.running) center(X+W/2,Y+H-29,"PRESS DIR OR OK",1,DIM);
    if (s.golden) rect(X+1,Y,(W-2)*s.golden/(6*HZ),1,GOLD);
    int fx=X+8+s.food%SX*12, fy=Y+8+s.food/SX*12;
    int food=s.golden ? GOLD : PINK;
    disk(fx,fy,5,(ticks/9)%2 ? PANEL : GRID);
    disk(fx,fy,3,food);
    rect(fx-1,fy-2,2,2,WHITE);
    if (s.golden) frame(fx-5,fy-5,11,11,GOLD);
    for (int i=s.length-1; i>=0; --i) {
        int x=X+8+s.body[i]%SX*12, y=Y+8+s.body[i]/SX*12;
        int c=i==0 ? WHITE : (i+ticks/4)%6 ? MINT : CYAN;
        if (i) {
            int nx=X+8+s.body[i-1]%SX*12, ny=Y+8+s.body[i-1]/SX*12;
            rect((x+nx)/2-3,(y+ny)/2-3,6,6,0x208976);
        }
        int r=i ? 4 : 5;
        rect(x-r,y-r+1,r*2,r*2,0x186063);
        rect(x-r,y-r,r*2,r*2-1,c);
        if (i) {
            rect(x-2,y-2,4,3,0x26b998);
            pixel(x-3,y-3,WHITE);
        } else {
            for (int k=-1; k<=1; k+=2) {
                int a=dx[s.facing], b=dy[s.facing];
                rect(x-1+2*(a+k*b),y-1+2*(b-k*a),2,2,NIGHT);
            }
        }
    }
    if (s.flash) {
        int radius=18-s.flash;
        for (int i=0; i<4; ++i) {
            int x=X+8+s.burst%SX*12+dx[i]*radius;
            int y=Y+8+s.burst/SX*12+dy[i]*radius;
            if (x>=X && x<X+W-1 && y>=Y && y<Y+H-1) rect(x,y,2,2,GOLD);
        }
    }
}

const Game snake={"CABLE WORM",MINT,{"DPAD STEER","OK/5 TURBO","32 PACKETS"},
                  snake_start,snake_step,snake_draw,NULL};

/* Farbfunk. The links of a falling piece break on landing. */
enum { BW=8, BH=13, BN=BW*BH, TARGET=128, CONTROL=0, FALL, FLASH };
typedef struct { int n, x[3], y[3], color[3]; } Piece;
static struct {
    Piece current, next;
    int x,y,board[BN],marked[BN];
    int phase,timer,repeat,chain,cleared;
} b;

static Piece make_piece(void)
{
    Piece p={0};
    int shape=rnd(8);
    p.n=shape==0 ? 1 : shape<4 ? 2 : 3;
    p.x[1]=1;
    if (shape<6) p.y[2]=1;
    else p.x[2]=-1;
    for (int i=0; i<p.n; ++i) p.color[i]=1+rnd(b.cleared>=32 ? 4 : 3);
    return p;
}

static int fits(Piece p, int x, int y)
{
    for (int i=0; i<p.n; ++i) {
        int a=x+p.x[i], v=y+p.y[i];
        if (a<0 || a>=BW || v<0 || v>=BH || b.board[v*BW+a]) return 0;
    }
    return 1;
}

static int interval(void)
{
    return 36-b.cleared/5;
}

static void spawn(void)
{
    b.current=b.next;
    b.next=make_piece();
    b.x=3;
    b.y=0;
    b.phase=CONTROL;
    b.repeat=b.chain=0;
    b.timer=interval();
}

static void blocks_start(void)
{
    memset(&b,0,sizeof b);
    b.next=make_piece();
    spawn();
    statline("CLEARED",0);
}

static int mark_groups(void)
{
    int queue[BN], seen[BN]={0}, total=0;
    memset(b.marked,0,sizeof b.marked);
    for (int i=0; i<BN; ++i) {
        if (!b.board[i] || seen[i]) continue;
        int n=1;
        queue[0]=i;
        seen[i]=1;
        for (int k=0; k<n; ++k)
            for (int d=0; d<4; ++d) {
                int x=queue[k]%BW+dx[d], y=queue[k]/BW+dy[d], j=y*BW+x;
                if (x>=0 && x<BW && y>=0 && y<BH && !seen[j] && b.board[j]==b.board[i]) {
                    queue[n++]=j;
                    seen[j]=1;
                }
            }
        if (n<4) continue;
        for (int k=0; k<n; ++k) b.marked[queue[k]]=1;
        total+=n;
    }
    return total;
}

static void resolve(void)
{
    if (--b.timer>0) return;
    if (b.phase==FLASH) {
        for (int i=0; i<BN; ++i)
            if (b.marked[i]) {
                b.board[i]=b.marked[i]=0;
                score+=10*b.chain;
                ++b.cleared;
            }
        statline("CLEARED",b.cleared);
        b.phase=FALL;
        b.timer=2;
        if (b.cleared>=TARGET) {
            finish(1);
            return;
        }
        return;
    }
    int moved=0;
    for (int i=BN-BW-1; i>=0; --i)
        if (b.board[i] && !b.board[i+BW]) {
            b.board[i+BW]=b.board[i];
            b.board[i]=0;
            moved=1;
        }
    if (moved) b.timer=3;
    else if (mark_groups()) {
        b.phase=FLASH;
        b.timer=13;
        sound(480+160*++b.chain,130);
    } else {
        spawn();
        if (!fits(b.current,b.x,b.y)) {
            finish(0);
            return;
        }
    }
}

static void rotate(void)
{
    static const int kicks[][2]={{0,0},{1,0},{-1,0},{0,1},{0,-1}};
    Piece p=b.current;
    for (int i=0; i<p.n; ++i) {
        p.x[i]=-b.current.y[i];
        p.y[i]=b.current.x[i];
    }
    for (int k=0; k<5; ++k) {
        int x=b.x+kicks[k][0], y=b.y+kicks[k][1];
        if (fits(p,x,y)) {
            b.x=x;
            b.y=y;
            b.current=p;
            return;
        }
    }
}

static int landing(void)
{
    int y=b.y;
    while (fits(b.current,b.x,y+1)) ++y;
    return y;
}

static void blocks_step(unsigned pressed, unsigned held)
{
    if (b.phase!=CONTROL) {
        resolve();
        return;
    }
    if (pressed&(UP|ACT)) rotate();
    int step=0;
    if (pressed&(LEFT|RIGHT)) {
        step=(pressed&LEFT) ? -1 : 1;
        b.repeat=10;
    } else if ((held&(LEFT|RIGHT)) && --b.repeat<=0) {
        step=(held&LEFT) ? -1 : 1;
        b.repeat=4;
    }
    if (step && fits(b.current,b.x+step,b.y)) b.x+=step;
    if (pressed&AUX) b.y=landing();
    else {
        if (pressed&DOWN) b.timer=0;
        if ((held&DOWN) && b.timer>3) b.timer=3;
        if (--b.timer>0) return;
        if (fits(b.current,b.x,b.y+1)) {
            ++b.y;
            b.timer=interval();
            return;
        }
    }
    for (int i=0; i<b.current.n; ++i)
        b.board[(b.y+b.current.y[i])*BW+b.x+b.current.x[i]]=b.current.color[i];
    sound(165,45);
    b.phase=FALL;
    b.timer=2;
}

static void chip(int x, int y, int type, int flash)
{
    static const int colors[]={0,CYAN,PINK,GOLD,LIME};
    int color=flash ? WHITE : colors[type];
    rect(x,y,13,13,color);
    rect(x+1,y+1,11,11,NIGHT);
    rect(x+2,y+2,9,9,color);
    rect(x+2,y,5,1,WHITE);
    if (type==1) frame(x+4,y+4,5,5,NIGHT);
    if (type==2) disk(x+6,y+6,2,NIGHT);
    if (type==3) {
        rect(x+3,y+5,7,3,NIGHT);
        rect(x+5,y+3,3,7,NIGHT);
    }
    if (type==4) {
        rect(x+4,y+4,2,5,NIGHT);
        rect(x+7,y+4,2,5,NIGHT);
    }
}

static void blocks_draw(void)
{
    const int left=X+6, top=Y+1, cx=X+164;
    rect(X,Y,W,H,NIGHT);
    frame(left-1,top-1,114,184,GRID);
    for (int i=0; i<BN; ++i) {
        int x=left+i%BW*14,y=top+i/BW*14;
        rect(x,y,13,13,i/BW<2 ? 0x251d33 : INK);
        if (b.board[i]) chip(x,y,b.board[i],b.marked[i] && b.timer%4<2);
        else pixel(x+6,y+6,GRID);
    }
    if (b.phase==CONTROL) {
        int end=landing();
        for (int i=0; i<b.current.n; ++i)
            frame(left+14*(b.x+b.current.x[i]),top+14*(end+b.current.y[i]),13,13,DIM);
        for (int i=0; i<b.current.n; ++i)
            chip(left+14*(b.x+b.current.x[i]),top+14*(b.y+b.current.y[i]),b.current.color[i],0);
    }
    rect(cx-34,Y+5,68,59,INK);
    center(cx,Y+11,"NEXT",1,DIM);
    for (int i=0; i<b.next.n; ++i)
        chip(cx-6+14*b.next.x[i],Y+26+14*b.next.y[i],b.next.color[i],0);
    center(cx,Y+76,b.chain ? "CHAIN" : "STAGE",1,b.chain ? GOLD : DIM);
    number(cx,Y+89,b.chain ? b.chain : 1+b.cleared/16,2,b.chain ? GOLD : PINK);
    center(cx,Y+118,"MATCH 4+",1,WHITE);
    center(cx,Y+141,"GOAL 128",1,DIM);
    frame(cx-32,Y+155,66,8,GRID);
    rect(cx-31,Y+156,b.cleared>=TARGET ? 64 : b.cleared/2,6,PINK);
}

const Game blocks={"COLOR DROP",PINK,{"DPAD MOVE","OK/5 ROTATE","9 DROP"},
                   blocks_start,blocks_step,blocks_draw,NULL};

/* Fusion. Each cell stores the exponent. Source-to-target mapping also
   drives the slide, so a failed move never changes the preview or history. */
static struct {
    int tile[16], before[16], destination[16], fused[16];
    int next, previous, points, available, used, added, animation, queued;
} m;

static int peak(void)
{
    int best=0;
    for (int i=0; i<16; ++i)
        if (m.tile[i]>best) best=m.tile[i];
    return best;
}

static int insert_tile(int value)
{
    int free_cell[16], n=0;
    for (int i=0; i<16; ++i)
        if (!m.tile[i]) free_cell[n++]=i;
    int pos=free_cell[rnd(n)];
    m.tile[pos]=value;
    return pos;
}

static void merge_start(void)
{
    memset(&m,0,sizeof m);
    insert_tile(1);
    insert_tile(1);
    m.next=1;
    m.queued=-1;
    statline("MAX TILE",2);
}

static int has_move(void)
{
    for (int i=0; i<16; ++i)
        if (!m.tile[i] || (i%4 && m.tile[i]==m.tile[i-1])
            || (i>=4 && m.tile[i]==m.tile[i-4])) return 1;
    return 0;
}

/* Index each row or column starting at the edge facing the movement. */
static int index_of(int d, int lane, int offset)
{
    int v=d<2 ? 3-offset : offset;
    return d%2 ? 4*v+lane : 4*lane+v;
}

static int slide(int d)
{
    int result[16]={0}, gain=0, combos=0;
    memset(m.fused,0,sizeof m.fused);
    for (int lane=0; lane<4; ++lane) {
        int count=0, last=-1;
        for (int i=0; i<4; ++i) {
            int from=index_of(d,lane,i), value=m.tile[from];
            if (!value) continue;
            if (last>=0 && result[last]==value && !m.fused[last]) {
                ++result[last];
                gain+=1<<result[last];
                m.fused[last]=1;
                ++combos;
            } else {
                last=index_of(d,lane,count++);
                result[last]=value;
            }
            m.destination[from]=last;
        }
    }
    if (!memcmp(m.tile,result,sizeof result)) return 0;
    memcpy(m.before,m.tile,sizeof m.tile);
    memcpy(m.tile,result,sizeof m.tile);
    m.previous=m.next;
    m.points=score;
    m.available=!m.used;
    m.added=insert_tile(m.next);
    /* Two simultaneous fusions charge the next tile, three produce an 8. */
    m.next=combos>=3 ? 3 : combos==2 ? 2 : 1+(rnd(10)==0);
    score+=gain;
    m.animation=8;
    statline("MAX TILE",1<<peak());
    sound(combos ? 500+combos*120 : 240,combos ? 90 : 30);
    return 1;
}

static void merge_step(unsigned pressed, unsigned held)
{
    (void)held;
    int key=direction(pressed);
    if ((pressed&ALT) && m.available) {
        memcpy(m.tile,m.before,sizeof m.tile);
        score=m.points;
        m.next=m.previous;
        m.used=1;
        m.available=m.animation=0;
        m.queued=-1;
        statline("MAX TILE",1<<peak());
        sound(330,80);
        return;
    }
    if (m.animation) {
        if (key>=0) m.queued=key;
        if (--m.animation) return;
        if (peak()>=11) {
            finish(1);
            return;
        }
        if (!has_move() && !m.available) {
            finish(0);
            return;
        }
        key=m.queued;
        m.queued=-1;
    }
    if (key>=0) slide(key);
}

static void tile_draw(int x, int y, int value, int inset, int shine)
{
    static const int colors[]={0,0x356297,0x197e86,0x7453b9,BLUE,MINT,
                               LILAC,PINK,ORANGE,RED,LIME,GOLD};
    int c=shine ? WHITE : colors[value];
    int width=41-2*inset;
    int text=shine || value>=4 ? NIGHT : WHITE;
    x+=inset;
    y+=inset;
    rect(x+2,y,width-4,width,c);
    rect(x,y+2,width,width-4,c);
    rect(x+4,y+2,width-8,1,WHITE);
    rect(x+4,y+width-4,width-8,2,PANEL);
    int scale=value>=10 || (value>=7 && inset>2) ? 1 : 2;
    number(x+width/2,y+(width-7*scale)/2,1<<value,scale,text);
    if (!inset)
        for (int i=0; i<value; ++i) rect(x+5+i*3,y+width-8,2,2,text);
}

static void merge_draw(void)
{
    const int left=X+19,top=Y+12;
    rect(X,Y,W,H,NIGHT);
    label(left,Y+2,"NEXT",1,DIM);
    number(left+44,Y+2,1<<m.next,1,m.next>=2 ? GOLD : WHITE);
    label(left+105,Y+2,"7 UNDO",1,m.available ? CYAN : GRID);
    for (int i=0; i<16; ++i) {
        int x=left+i%4*43, y=top+i/4*43;
        rect(x,y,41,41,INK);
        frame(x,y,41,41,PANEL);
        if (!m.animation && !m.tile[i]) pixel(x+20,y+20,DIM);
    }
    for (int i=0; i<11; ++i) {
        int y=top+157-15*i, c=i<peak() ? GOLD : GRID;
        rect(X+5,y,6,9,c);
        rect(X+W-11,y,6,9,c);
    }
    for (int i=0; i<16; ++i) {
        int x=left+i%4*43,y=top+i/4*43;
        if (m.animation>3) {
            if (!m.before[i]) continue;
            int dest=m.destination[i], t=8-m.animation;
            x+=(dest%4-i%4)*43*t/5;
            y+=(dest/4-i/4)*43*t/5;
            tile_draw(x,y,m.before[i],0,0);
        } else if (m.tile[i]) {
            int inset=m.animation*(i==m.added ? 2 : m.fused[i]);
            tile_draw(x,y,m.tile[i],inset,m.fused[i] && m.animation==3);
        }
    }
    if (!m.animation && m.available && !has_move()) {
        rect(X+40,Y+78,128,28,NIGHT);
        frame(X+40,Y+78,128,28,CYAN);
        center(X+W/2,Y+85,"7 UNDO",2,CYAN);
    }
}

const Game merge={"2048 FUSION",GOLD,{"DPAD SLIDE","BACK/7 UNDO","GOAL 2048"},
                  merge_start,merge_step,merge_draw,NULL};

#ifdef TEST
void test_grid(void)
{
    score=ticks=0;
    snake_start();
    int head=s.body[0];
    ++ticks;
    snake_step(LEFT,LEFT);
    assert(!s.running && s.body[0]==head);
    s.food=head+1;
    s.golden=10;
    ++ticks;
    snake_step(RIGHT,RIGHT);
    assert(score==30 && s.length==5 && s.body[0]==head+1);
    assert(!occupied(s.food,s.length));
    ++ticks;
    snake_step(UP,UP);
    ++ticks;
    snake_step(LEFT,LEFT);
    assert(s.pending==2);
    s.delay=1;
    ++ticks;
    snake_step(0,0);
    assert(s.body[0]==head+1-SX && s.facing==3);
    s.delay=1;
    ++ticks;
    snake_step(0,0);
    assert(s.body[0]==head-SX && s.facing==2);

    score=ticks=0;
    blocks_start();
    assert(fits(b.current,b.x,b.y));
    b.current=(Piece){.n=1,.color={2}};
    ++ticks;
    blocks_step(AUX,AUX);
    assert(b.board[BN-BW+3]==2 && b.phase==FALL);
    memset(b.board,0,sizeof b.board);
    /* Two columns of blue chips disappear, joining four separated pink ones. */
    int base=BN-BW;
    b.board[base+1]=b.board[base+2]=1;
    b.board[base-BW+1]=b.board[base-BW+2]=1;
    b.board[base]=b.board[base+3]=2;
    b.board[base-2*BW+1]=b.board[base-2*BW+2]=2;
    assert(mark_groups()==4);
    for (ticks=2; ticks<80 && b.phase!=CONTROL; ++ticks) blocks_step(0,0);
    assert(b.cleared==8 && score==120 && b.phase==CONTROL);
    for (int i=0; i<BN; ++i) assert(!b.board[i]);
    b.board[7]=b.board[8]=b.board[9]=b.board[10]=1;
    assert(mark_groups()==0);

    score=ticks=0;
    merge_start();
    memset(m.tile,0,sizeof m.tile);
    for (int i=0; i<4; ++i) m.tile[i]=1;
    ++ticks;
    merge_step(LEFT,LEFT);
    assert(m.tile[0]==2 && m.tile[1]==2 && score==8 && m.next==2);
    ++ticks;
    merge_step(ALT,ALT);
    assert(m.tile[0]==1 && m.tile[3]==1 && !score && m.used && m.next==1);
    memset(m.tile,0,sizeof m.tile);
    m.tile[0]=1;
    ++ticks;
    merge_step(LEFT,LEFT);
    assert(!m.animation && !m.available);
    m.tile[4]=1;
    m.tile[8]=2;
    ++ticks;
    merge_step(UP,UP);
    assert(m.tile[0]==2 && m.tile[4]==2 && score==4);
    ++ticks;
    merge_step(ALT,ALT);
    assert(score==4 && !m.available);
    for (int i=0; i<16; ++i) m.tile[i]=1+(i+i/4)%2;
    assert(!has_move());
    m.tile[4]=m.tile[0];
    assert(has_move());
    score=ticks=0;
}
#endif
