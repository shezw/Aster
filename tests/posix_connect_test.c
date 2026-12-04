/* Aster | Deterministic multi-address connection and descriptor ownership test | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "posix.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define CHECK(x) do { if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static uint64_t clock_ns;
static uint64_t now(void *context){(void)context;return clock_ns;}
static void blocked_stream(int descriptors[2])
{
    CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,descriptors)==0);
    int fd=descriptors[0];CHECK(fcntl(fd,F_SETFL,O_NONBLOCK)==0);
    char bytes[4096]={0};while(write(fd,bytes,sizeof(bytes))>0){}
    CHECK(errno==EAGAIN || errno==EWOULDBLOCK);
    struct pollfd p={fd,POLLOUT,0};CHECK(poll(&p,1,0)==0);
}
int main(void)
{
    AsterConfig config;aster_config_init(&config);
    config.platform=aster_posix_platform();config.platform.now_ns=now;
    Aster *a=NULL;CHECK(aster_create(&config,&a)==ASTER_OK);
    int listener=socket(AF_INET,SOCK_STREAM,0);CHECK(listener>=0);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_addr={htonl(INADDR_LOOPBACK)}};
    CHECK(bind(listener,(struct sockaddr *)&addr,sizeof(addr))==0 && listen(listener,4)==0);
    socklen_t n=sizeof(addr);CHECK(getsockname(listener,(struct sockaddr *)&addr,&n)==0);
    PosixConnection c={.owner=a,.fd=-1,.port=ntohs(addr.sin_port),.phase=POSIX_CONNECT,.count=2,.next_address=1};
    CHECK(posix_address("127.0.0.1",&c.addresses[1]));
    int stalled[2];blocked_stream(stalled);
    c.connecting[c.connecting_count++]=stalled[0];
    clock_ns=249999999;CHECK(posix_connect_poll(&c)==ASTER_BUSY && c.next_address==1);
    clock_ns=250000000;AsterStatus st=posix_connect_poll(&c);
    for(unsigned attempt=0;st==ASTER_BUSY && attempt<10;++attempt){
        struct pollfd wait={listener,POLLIN,0};CHECK(poll(&wait,1,1000)>0);
        st=posix_connect_poll(&c);
    }
    CHECK(st==ASTER_OK && c.phase==POSIX_READY && !c.connecting_count && c.fd>=0 && c.fd!=stalled[0]);
    CHECK(fcntl(stalled[0],F_GETFD)<0 && errno==EBADF);
    int accepted=accept(listener,NULL,NULL);CHECK(accepted>=0);
    CHECK(write(c.fd,"x",1)==1);
    char byte=0;CHECK(read(accepted,&byte,1)==1 && byte=='x');
    close(accepted);close(stalled[1]);posix_socket_close(&c);close(listener);
    int p[2],q[2];blocked_stream(p);blocked_stream(q);
    c.connecting[0]=p[0];c.connecting[1]=q[0];c.connecting_count=2;
    posix_connect_cancel(&c);CHECK(c.connecting_count==0);
    CHECK(fcntl(p[0],F_GETFD)<0 && errno==EBADF);CHECK(fcntl(q[0],F_GETFD)<0 && errno==EBADF);
    close(p[1]);close(q[1]);aster_close(a);CHECK(aster_destroy(a)==ASTER_OK);
    puts("PASS stalled first candidate, alternate at 250 ms, winner I/O, losing and cancelled descriptors closed");
    return 0;
}
