/* Aster | DNS answer lifetime, resolver scope and delayed polling | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../platform/posix/net_internal.h"
#include "../src/core/internal.h"
#include "test_memory.h"
#include <arpa/inet.h>
#include <poll.h>
#include <unistd.h>

typedef struct {
    unsigned char bytes[768];
    size_t size;
    int client_fd;
    struct sockaddr_in peer;
    socklen_t peer_size;
} Reply;
static uint64_t now;
static uint64_t clock_read(void *context){(void)context;return now;}
static int local_socket(int type,uint16_t *port)
{
    int fd=socket(AF_INET,type,0);CHECK(fd>=0);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_addr={htonl(INADDR_LOOPBACK)}};
    CHECK(bind(fd,(struct sockaddr *)&addr,sizeof(addr))==0);
    socklen_t n=sizeof(addr);CHECK(getsockname(fd,(struct sockaddr *)&addr,&n)==0);
    *port=ntohs(addr.sin_port);return fd;
}
static void u16(Reply *r,uint16_t n)
{
    CHECK(r->size+2<=sizeof(r->bytes));
    r->bytes[r->size++]=(unsigned char)(n>>8);r->bytes[r->size++]=(unsigned char)n;
}
static Reply receive_query(int dns,PosixConnection *c)
{
    CHECK(posix_dns_poll(c)==ASTER_BUSY);
    struct pollfd p={.fd=dns,.events=POLLIN};
    if(poll(&p,1,1000)<=0){
        fprintf(stderr,"No resolver question for %s type %u at %llu ns\n",c->dns_name,c->query_type,(unsigned long long)now);
        exit(1);
    }
    Reply reply={.peer_size=sizeof(reply.peer),.client_fd=c->fd};
    ssize_t n=recvfrom(dns,reply.bytes,sizeof(reply.bytes),0,(struct sockaddr *)&reply.peer,&reply.peer_size);
    CHECK(n>=17);reply.size=(size_t)n;
    unsigned qtype=(unsigned)reply.bytes[n-4]*256+reply.bytes[n-3];CHECK(qtype==c->query_type);
    reply.bytes[2]=0x81;reply.bytes[3]=0x80;
    return reply;
}
static void append_rr(Reply *r,unsigned type,uint32_t ttl)
{
    if(type){
        ++r->bytes[7];u16(r,0xc00c);u16(r,(uint16_t)type);u16(r,1);
        u16(r,(uint16_t)(ttl>>16));u16(r,(uint16_t)ttl);
        if(type==1){u16(r,4);u16(r,0x7f00);u16(r,1);}
        if(type==5){
            static const unsigned char alias[]={4,'e','d','g','e',4,'t','e','s','t',0};
            u16(r,sizeof(alias));memcpy(r->bytes+r->size,alias,sizeof(alias));r->size+=sizeof(alias);
        }
        if(type==28){u16(r,16);for(unsigned i=0;i<7;++i)u16(r,0);u16(r,1);}
    }
}
static void respond(int dns,Reply *r,unsigned type,uint32_t ttl)
{
    append_rr(r,type,ttl);
    CHECK(sendto(dns,r->bytes,r->size,0,(struct sockaddr *)&r->peer,r->peer_size)==(ssize_t)r->size);
    struct pollfd p={.fd=r->client_fd,.events=POLLIN};
    CHECK(poll(&p,1,1000)>0);
}
static PosixConnection open_name(PosixNetwork *network,const char *name,uint16_t port)
{
    PosixConnection c={.owner=network->owner,.network=network,.fd=-1,.port=port};
    OK(posix_dns_start(&c,name));return c;
}
static void close_name(PosixConnection *c)
{
    posix_socket_close(c);posix_connect_cancel(c);posix_dns_close(c);
}
static void answer_a(int dns,PosixConnection *c,uint32_t ttl)
{
    Reply r=receive_query(dns,c);respond(dns,&r,1,ttl);
    OK(posix_dns_poll(c));CHECK(c->count==1 && c->addresses[0].family==AF_INET);
}
int main(void)
{
    TestMemory memory={0};Aster *owner=test_instance(&memory);
    /* TestMemory owns allocation. Use the existing platform ABI with a clock
     * that can jump between receiving a DNS datagram and polling it. */
    uint16_t port,dns_port;
    int listener=local_socket(SOCK_STREAM,&port),dns=local_socket(SOCK_DGRAM,&dns_port);
    CHECK(listen(listener,32)==0);
    PosixNetwork network={.owner=owner,.resolver_port=dns_port,.resolver_count=1,.timeout=1000000000,.attempts=1};
    CHECK(posix_address("127.0.0.1",&network.resolvers[0]));
    owner->config.platform.now_ns=clock_read;
    size_t baseline=memory.bytes;
    PosixConnection c=open_name(&network,"Shop.Test.",port);
    Reply alias=receive_query(dns,&c);respond(dns,&alias,5,2);
    now=500000000;CHECK(posix_dns_poll(&c)==ASTER_BUSY);
    Reply address=receive_query(dns,&c);respond(dns,&address,1,60);
    now=1600000000;OK(posix_dns_poll(&c)); /* Valid reply queued beyond retry deadline. */
    close_name(&c);
    c=open_name(&network,"sHoP.Test",port);CHECK(!c.dns && c.count==1);close_name(&c);
    now=2000000000;c=open_name(&network,"shop.test",port);CHECK(c.dns && !c.count);
    answer_a(dns,&c,0);close_name(&c);
    c=open_name(&network,"shop.test",port);CHECK(c.dns);answer_a(dns,&c,UINT32_C(0x80000001));close_name(&c);
    c=open_name(&network,"shop.test",port);CHECK(c.dns);
    Reply empty=receive_query(dns,&c);respond(dns,&empty,0,0);
    CHECK(posix_dns_poll(&c)==ASTER_BUSY && c.query_type==28);
    Reply ipv6=receive_query(dns,&c);respond(dns,&ipv6,28,60);
    OK(posix_dns_poll(&c));close_name(&c);
    /* Positive AAAA cannot hide a new A. Reuse it only on family fallback. */
    c=open_name(&network,"shop.test",port);CHECK(c.dns && c.query_type==1 && !c.count);
    empty=receive_query(dns,&c);respond(dns,&empty,0,0);
    CHECK(posix_dns_poll(&c)==ASTER_BUSY && c.query_type==28 && c.count==1);
    close_name(&c);
    c=open_name(&network,"multiple.test",port);
    Reply multiple=receive_query(dns,&c);
    append_rr(&multiple,1,2);respond(dns,&multiple,1,120);
    OK(posix_dns_poll(&c));CHECK(c.count==2);close_name(&c);
    now+=1000000000;
    c=open_name(&network,"multiple.test",port);CHECK(!c.dns && c.count==2);close_name(&c);
    now+=1000000000;
    c=open_name(&network,"multiple.test",port);CHECK(c.dns);close_name(&c);
    /* Allocation for the optional cache may fail without losing the answer. */
    c=open_name(&network,"pressure.test",port);
    memory.fail_at=memory.calls+1;
    answer_a(dns,&c,60);close_name(&c);memory.fail_at=0;
    c=open_name(&network,"pressure.test",port);CHECK(c.dns);close_name(&c);
    for(unsigned i=0;i<10;++i){
        char host[32];snprintf(host,sizeof(host),"image%u.test",i);
        c=open_name(&network,host,port);answer_a(dns,&c,60);close_name(&c);
    }
    c=open_name(&network,"image2.test",port);CHECK(!c.dns);close_name(&c);
    c=open_name(&network,"new-image.test",port);answer_a(dns,&c,60);close_name(&c);
    c=open_name(&network,"image2.test",port);CHECK(!c.dns);close_name(&c);
    c=open_name(&network,"image3.test",port);CHECK(c.dns);close_name(&c);
    c=open_name(&network,"image9.test",port);CHECK(!c.dns);close_name(&c);
    c=open_name(&network,"image0.test",port);CHECK(c.dns);close_name(&c);
    PosixNetwork independent=network;independent.cache=NULL;
    c=open_name(&independent,"image9.test",port);CHECK(c.dns);close_name(&c);
    /* Only the first datagram is answered, after retransmission. Its TTL
     * starts with the original question, even if the retry was much later. */
    network.attempts=2;
    c=open_name(&network,"late-first.test",port);
    uint64_t first_query=now;
    Reply first=receive_query(dns,&c);
    now+=network.timeout;CHECK(posix_dns_poll(&c)==ASTER_BUSY);
    (void)receive_query(dns,&c);
    now+=100000000;
    respond(dns,&first,1,2);
    OK(posix_dns_poll(&c));CHECK(c.count==1);close_name(&c);
    c=open_name(&network,"late-first.test",port);CHECK(!c.dns);close_name(&c);
    now=first_query+2000000000;
    c=open_name(&network,"late-first.test",port);CHECK(c.dns);close_name(&c);
    network.attempts=1;
    c=open_name(&network,"unanswered.test",port);(void)receive_query(dns,&c);
    now+=network.timeout;CHECK(posix_dns_poll(&c)==ASTER_TIMEOUT);close_name(&c);
    /* Multi-resolver failover on SERVFAIL & sticky preferred_resolver. */
    network.resolver_count=2;
    CHECK(posix_address("127.0.0.1",&network.resolvers[1]));
    network.preferred_resolver=0;
    c=open_name(&network,"failover.test",port);
    Reply servfail=receive_query(dns,&c);
    servfail.bytes[3]=(unsigned char)((servfail.bytes[3]&0xf0)|2); /* RCODE=SERVFAIL */
    respond(dns,&servfail,0,0);
    CHECK(posix_dns_poll(&c)==ASTER_BUSY);
    answer_a(dns,&c,60);
    CHECK(network.preferred_resolver==1);
    close_name(&c);
    network.resolver_count=1;network.preferred_resolver=0;
    CHECK(posix_dns_retained(&network)==memory.bytes-baseline);
    posix_dns_cache_clear(&network);CHECK(memory.bytes==baseline && !posix_dns_retained(&network));
    OK(aster_destroy(owner));CHECK(!memory.bytes && !memory.blocks);
    close(dns);close(listener);puts("DNS address reuse, alias expiry, zero and high TTL, IPv6 fallback, LRU, scope, late ready reply and timeout passed");
    return 0;
}
