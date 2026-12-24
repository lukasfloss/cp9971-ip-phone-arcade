#include "runtime.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#ifdef LAB
#define GUARD "guard"
#else
#define GUARD "/mnt/flash2/freedoom/guard"
#endif

// The installed local menu takes LOCK_EX on guard before its HTTP response.
// Its child inherits the lock through unpacking, gameplay and final cleanup.
// Socket EOF itself only means that the launch request has been processed.
static enum FdResult request(int fd,int audio) {
    static const char *const routes[]={"music","sound","silent"};
    struct timeval limit={.tv_sec=4};
    struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(8095),
                              .sin_addr={.s_addr=htonl(INADDR_LOOPBACK)}};
    if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit) ||
       setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&limit,sizeof limit) ||
       connect(fd,(struct sockaddr *)&local,sizeof local)) return FD_MISSING;
    char msg[128];
    int n=snprintf(msg,sizeof msg,"GET /%s HTTP/1.0\r\nHost: 127.0.0.1:8095\r\n\r\n",routes[audio]);
    if(send(fd,msg,n,MSG_NOSIGNAL)!=n)return FD_FAILED;
    char reply[2049]={0};
    size_t pos=0;
    while(pos<sizeof reply-1) {
        ssize_t got=recv(fd,reply+pos,sizeof reply-1-pos,0);
        if(!got)break;
        if(got<0)return FD_FAILED;
        pos+=got;
    }
    char *body=strstr(reply,"\r\n\r\n");
    if(!body || strncmp(reply,"HTTP/1.0 200 ",13))return FD_FAILED;
    char *length=strstr(reply,"\r\nContent-Length: ");
    if(!length || length>=body)return FD_FAILED;
    length+=sizeof("\r\nContent-Length: ")-1;
    char *end;
    unsigned long bytes=strtoul(length,&end,10);
    body+=4;
    if(strncmp(end,"\r\n",2) || bytes!=pos-(size_t)(body-reply) ||
       bytes!=strlen(body))return FD_FAILED;
    if(strstr(body,"laeuft bereits"))return FD_BUSY;
    if(audio==FD_SILENT)
        return strstr(body,"Freedoom wird geladen.") ? FD_DONE : FD_FAILED;
    // The Arcade XML entry point already activated RTPRx on this phone.
    return strstr(body,"<CiscoIPPhoneExecute>") &&
           strstr(body,"http://127.0.0.1:8095/playing") ? FD_DONE : FD_FAILED;
}

// Reserve the display while the Arcade runs. The separate Freedoom launcher
// locks this file even before its game process opens the keypad.
int reserve_freedoom(void) {
    int guard=open(GUARD,O_RDONLY|O_NOFOLLOW);
    if(guard<0)return NO_FREEDOOM;
    if(flock(guard,LOCK_SH|LOCK_NB)) {
        close(guard);
        return FREEDOOM_BUSY;
    }
    return guard;
}

enum FdResult launch_freedoom(int guard,int audio) {
    if(guard<0)return FD_MISSING;
    if(flock(guard,LOCK_UN))return FD_FAILED;
    int fd=socket(AF_INET,SOCK_STREAM,0);
    enum FdResult result=fd<0?FD_MISSING:request(fd,audio);
    if(fd>=0)close(fd);
    // Even a truncated response may have launched the game. Do not steal
    // the display or keypad while its owner is active.
    if(!flock(guard,LOCK_SH|LOCK_NB)) {
        if(result==FD_DONE)result=FD_FAILED;
    } else if(errno==EWOULDBLOCK) {
        int wait;
        do wait=flock(guard,LOCK_SH); while(wait && errno==EINTR);
        if(wait) result=FD_FAILED;
    } else result=FD_FAILED;
    return result;
}
