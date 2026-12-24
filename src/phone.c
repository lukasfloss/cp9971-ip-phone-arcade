#include "runtime.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define BASE "http://127.0.0.1:8096/"
#define MENU "<CiscoIPPhoneMenu><Title>CP-9971 Arcade</Title>" \
    "<MenuItem><Name>With Sound</Name><URL>" BASE "sound</URL></MenuItem>" \
    "<MenuItem><Name>Silent</Name><URL>" BASE "silent</URL></MenuItem>" \
    "<MenuItem><Name>Stop Audio</Name><URL>" BASE "stop</URL></MenuItem>" \
    "</CiscoIPPhoneMenu>"
#define PLAY "<CiscoIPPhoneText appId=\"CP9971Arcade\" onAppClosed=\"RTPRx:Stop\"><Title>CP-9971 Arcade</Title><Text>Starting Arcade</Text>" \
    "<Prompt>Red handset to exit</Prompt></CiscoIPPhoneText>"
#define EXEC(x) "<CiscoIPPhoneExecute><ExecuteItem URL=\"" x "\"/></CiscoIPPhoneExecute>"
static const char xml[]="<?xml version=\"1.0\" encoding=\"UTF-8\"?>";
static const char sound_xml[]="<CiscoIPPhoneExecute>"
    "<ExecuteItem Priority=\"0\" URL=\"RTPRx:127.0.0.1:20480:35:0\"/>"
    "<ExecuteItem Priority=\"0\" URL=\"" BASE "play\"/></CiscoIPPhoneExecute>";

// Optional inetd-style entry point. Never bind a port or accept a remote client.
int phone_request(void) {
    struct sockaddr_in peer;
    socklen_t len=sizeof peer;
    if(getpeername(0,(struct sockaddr *)&peer,&len) || len!=sizeof peer ||
       peer.sin_family!=AF_INET || peer.sin_addr.s_addr!=htonl(INADDR_LOOPBACK))return -1;
    struct timeval limit={.tv_sec=3};
    if(setsockopt(0,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit))return -1;
    char req[2049]={0}; size_t pos=0;
    while(!strstr(req,"\r\n\r\n") && !strstr(req,"\n\n")){
        ssize_t n=read(0,req+pos,sizeof(req)-1-pos);
        if(n<=0)return -1;
        pos+=n;
    }
    char path[32];
    if(sscanf(req,"GET /%31s",path)!=1)return -1;
    const char *body=MENU;
    int launch=0;
    // /hub jumps directly into the full-screen picker. Keep /launch as the
    // existing alternative that first asks for sound or silent playback.
    if(!strcmp(path,"sound") || !strcmp(path,"hub"))body=sound_xml;
    else if(!strcmp(path,"stop"))body=EXEC("RTPRx:Stop");
    else if(!strcmp(path,"play") || !strcmp(path,"silent")){
        body=PLAY; launch=!strcmp(path,"play")?2:1;
    } else if(strcmp(path,"launch"))return -1;
    if(dprintf(1,"HTTP/1.0 200 OK\r\nContent-Type: text/xml\r\n"
                 "Cache-Control: no-store\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s%s",
                 strlen(xml)+strlen(body),xml,body)<0)return -1;
    shutdown(0,SHUT_RDWR);
    return launch;
}
