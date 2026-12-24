#include "runtime.h"
unsigned keymask(unsigned code) {
    if(code>=0x201 && code<=0x20c)return 1u<<(code-0x201);
    switch(code){
        case 0x21e:return VOL_UP;
        case 0x21f:return VOL_DN;
        case 0x220:return UP;
        case 0x221:return ACT;
        case 0x222:return DOWN;
        case 0x223:return LEFT;
        case 0x224:return RIGHT;
        case 0x22a:return MUTE;
        case 0x20d:return BACK;
        case 0x22b:return END;
        default:return 0;
    }
}
static unsigned active(const Input *in){
    unsigned mask=0;
    for(unsigned i=0;i<sizeof in->down;i++)if(in->down[i])mask|=keymask(i+0x201);
    return mask;
}
void take_input(Input *in,const Key *keys,int count,unsigned *pressed,unsigned *held) {
    for(int i=0;i<count;i++) {
        Key e=keys[i];
        if(e.type!=1 || e.code<0x201 || e.code>0x22b || (unsigned)e.value>1)continue;
        unsigned char *key=&in->down[e.code-0x201];
        if(*key==e.value)continue;
        *key=e.value;
        unsigned bit=keymask(e.code);
        if(!bit || !e.value)continue;
        if(bit==END){*pressed=END;*held=0;return;}
        if(in->write-in->read<32){
            unsigned slot=in->write++%32;
            // Only physical digit keys perform quick launch. The D-pad and OK
            // remain available for moving the focus and confirming a tile.
            in->queue[slot]=bit | (e.code>=0x202 && e.code<=0x20a ? DIGIT : 0);
            // Do not combine a press with later events in the same read.
            in->held[slot]=active(in);
        }
    }
    if(in->read==in->write){
        *held=active(in);
        *pressed=0;
    } else {
        unsigned slot=in->read++%32;
        *pressed=in->queue[slot];
        *held=in->held[slot];
    }
}
