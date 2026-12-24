#include "arcade.h"

uint32_t canvas[240][320];
static int x0=0, x1=320, y0=0, y1=240;

void clip_game(int yes) {
    x0=yes?X:0; y0=yes?Y:0; x1=yes?X+W:320; y1=yes?Y+H:240;
}
void pixel(int x,int y,int c) {
    if (x>=x0 && x<x1 && y>=y0 && y<y1) canvas[y][x]=0xff000000u|c;
}
void rect(int x,int y,int w,int h,int c) {
    int r=x+w<x1?x+w:x1, b=y+h<y1?y+h:y1;
    if(x<x0) x=x0;
    if(y<y0) y=y0;
    for(;y<b;y++)
        for(int i=x;i<r;i++) canvas[y][i]=0xff000000u|c;
}
void frame(int x,int y,int w,int h,int c) {
    rect(x,y,w,1,c); rect(x,y+h-1,w,1,c);
    rect(x,y,1,h,c); rect(x+w-1,y,1,h,c);
}
void line(int x,int y,int x2,int y2,int c) {
    int dx=abs(x2-x), sx=x<x2?1:-1, dy=-abs(y2-y), sy=y<y2?1:-1;
    int err=dx+dy;
    for(;;) {
        pixel(x,y,c);
        if(x==x2 && y==y2) return;
        int e=err*2;
        if(e>=dy){err+=dy; x+=sx;}
        if(e<=dx){err+=dx; y+=sy;}
    }
}
void disk(int x,int y,int radius,int c) {
    int w=radius;
    for(int j=0;j<=radius;j++) {
        while(w*w+j*j>radius*radius) --w;
        rect(x-w,y+j,2*w+1,1,c);
        if(j) rect(x-w,y-j,2*w+1,1,c);
    }
}

// Five columns, seven rows. A narrow pixel face for the telephone display.
static const unsigned char glyph[128][5]={
 ['A']={126,9,9,9,126},['B']={127,73,73,73,54},['C']={62,65,65,65,34},
 ['D']={127,65,65,34,28},['E']={127,73,73,73,65},['F']={127,9,9,9,1},
 ['G']={62,65,73,73,122},['H']={127,8,8,8,127},['I']={65,65,127,65,65},
 ['J']={32,64,65,63,1},['K']={127,8,20,34,65},['L']={127,64,64,64,64},
 ['M']={127,2,12,2,127},['N']={127,4,8,16,127},['O']={62,65,65,65,62},
 ['P']={127,9,9,9,6},['Q']={62,65,81,33,94},['R']={127,9,25,41,70},
 ['S']={70,73,73,73,49},['T']={1,1,127,1,1},['U']={63,64,64,64,63},
 ['V']={31,32,64,32,31},['W']={127,32,24,32,127},['X']={99,20,8,20,99},
 ['Y']={3,4,120,4,3},['Z']={97,81,73,69,67},
 ['0']={62,81,73,69,62},['1']={0,66,127,64,0},['2']={98,81,73,73,70},
 ['3']={34,65,73,73,54},['4']={24,20,18,127,16},['5']={39,69,69,69,57},
 ['6']={62,73,73,73,50},['7']={1,113,9,5,3},['8']={54,73,73,73,54},
 ['9']={38,73,73,73,62},['!']={0,0,95,0,0},[':']={0,0,54,0,0},
 ['-']={8,8,8,8,8},['+']={8,8,62,8,8},['/']={96,16,8,4,3},
 ['#']={20,127,20,127,20},['*']={20,8,62,8,20},['.']={0,96,96,0,0},
 ['<']={8,20,34,65,0},['>']={0,65,34,20,8},['=']={20,20,20,20,20},
 ['?']={2,1,89,9,6},['[']={0,127,65,65,0},[']']={0,65,65,127,0},
 ['%']={99,19,8,100,99},['|']={0,0,127,0,0},[',']={0,64,48,0,0},
 ['(']={0,28,34,65,0},[')']={0,65,34,28,0},['_']={64,64,64,64,64}
};
void label(int x,int y,const char *s,int scale,int c) {
    for(;*s;s++,x+=6*scale){
        unsigned ch=(unsigned char)*s;
        if(ch>='a' && ch<='z') ch-=32;
        if(ch>=128)ch='?';
        for(int i=0;i<5;i++) {
            int bits=glyph[ch][i];
            for(int j=0;bits;j++,bits>>=1)
                if(bits&1) rect(x+i*scale,y+j*scale,scale,scale,c);
        }
    }
}
void center(int cx,int y,const char *s,int scale,int c){
    label(cx-((int)strlen(s)*6-1)*scale/2,y,s,scale,c);
}
