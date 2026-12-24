#include "runtime.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <time.h>

static int stream=-1;
static uint16_t seq;
static uint32_t stamp,ssrc;
static unsigned char ulaw(int v){
    int sign=v<0?0x80:0;
    if(v<0)v=-v;
    if(v>32635)v=32635;
    v+=132;
    int e=7;
    while(e>0 && !(v&(1<<(e+7))))e--;
    return (unsigned char)~(sign|(e<<4)|((v>>(e+3))&15));
}
static void put32(unsigned char *p,uint32_t n) {
    p[0]=n>>24; p[1]=n>>16; p[2]=n>>8; p[3]=n;
}
void packet(unsigned char *out,const int16_t *pcm,uint16_t number,uint32_t when,uint32_t source) {
    out[0]=0x80; out[1]=0; out[2]=number>>8; out[3]=number;
    put32(out+4,when); put32(out+8,source);
    for(int i=0;i<160;i++)out[12+i]=ulaw(pcm[i]);
}
void speaker_start(void) {
    // Loopback only. No microphone, DNS, interface discovery or LAN destination.
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if(fd<0) return;
    struct sockaddr_in sink={.sin_family=AF_INET,.sin_port=htons(20480),
                             .sin_addr={.s_addr=htonl(INADDR_LOOPBACK)}};
    if(connect(fd,(struct sockaddr *)&sink,sizeof sink)!=0){close(fd);return;}
    ssrc=(uint32_t)time(NULL)^((unsigned)getpid()<<16);
    stream=fd;
}
void speaker_tick(void){
    if(stream<0)return;
    unsigned char data[172];
    int16_t pcm[160];
    synth(pcm,160);
    packet(data,pcm,seq++,stamp,ssrc);
    stamp+=160;
    (void)send(stream,data,sizeof data,MSG_DONTWAIT);
}
void speaker_close(void){
    if(stream>=0)close(stream);
    stream=-1;
}
