#include "shell.h"
// Oscillators at 8 kHz. A quarter-sine lookup avoids floating point on ARM11.
static const int16_t quarter[33]={
    0,402,803,1202,1598,1990,2378,2760,3135,3503,3862,4212,4551,4880,
    5197,5501,5793,6070,6333,6580,6811,7027,7225,7405,7568,7713,7839,
    7946,8035,8103,8153,8182,8192
};
static unsigned phase[2], inc[2];
static int left, length;
void silence(void){ left=0; }
static int sample(int n) {
    unsigned p=phase[n]>>25;
    phase[n]+=inc[n];
    int v=quarter[p&32 ? 32-(p&31) : p&31];
    return p&64 ? -v : v;
}
void dual(int f,int g,int ms) {
    phase[0]=phase[1]=0;
    inc[0]=((uint64_t)f<<32)/8000;
    inc[1]=((uint64_t)g<<32)/8000;
    length=left=ms*8;
}
void sound(int f,int ms){dual(f,0,ms);}
void synth(int16_t *samples,int n) {
    for(int i=0;i<n;i++) {
        if(!left || mode==PAUSED){samples[i]=0;continue;}
        int amp=length-left;
        if(amp>left)amp=left;
        if(amp>32)amp=32;
        int value=sample(0);
        if(inc[1]) value=(value+sample(1))/2;
        samples[i]=value*amp*volume/128;
        left--;
    }
}
