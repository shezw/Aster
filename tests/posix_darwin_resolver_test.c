/* Aster | macOS resolver readiness, fallback and ownership | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "../src/core/internal.h"
#include "test_memory.h"
#include <arpa/inet.h>
#include <dns_sd.h>
#include <poll.h>
#include <unistd.h>

/* Each pipe models the daemon's readability contract. TCP uses real sockets. */
struct _DNSServiceRef_t {
    int pipefd[2];
    unsigned index;
    bool active;
    DNSServiceGetAddrInfoReply reply;
    void *context;
};

static struct _DNSServiceRef_t families[2];
static unsigned synchronous_failures;
static uint64_t now_ns;
static uint64_t fake_now(void *context){(void)context;return now_ns;}

DNSServiceErrorType DNSSD_API fixture_lookup(DNSServiceRef *out,DNSServiceFlags flags,
        uint32_t interface,DNSServiceProtocol protocol,const char *host,
        DNSServiceGetAddrInfoReply reply,void *context)
{
    unsigned index=protocol==kDNSServiceProtocol_IPv6?1:0;
    CHECK(protocol==kDNSServiceProtocol_IPv4 || protocol==kDNSServiceProtocol_IPv6);
    CHECK(flags==kDNSServiceFlagsTimeout && !interface && strcmp(host,"fixture.local")==0);
    if(synchronous_failures & (1u<<index))return kDNSServiceErr_ServiceNotRunning;
    DNSServiceRef f=&families[index];
    CHECK(!f->active && pipe(f->pipefd)==0);
    f->active=true;f->index=index;f->reply=reply;f->context=context;*out=f;
    return kDNSServiceErr_NoError;
}
int DNSSD_API fixture_fd(DNSServiceRef f){CHECK(f->active);return f->pipefd[0];}
void DNSSD_API fixture_release(DNSServiceRef f)
{
    CHECK(f->active);f->active=false;close(f->pipefd[0]);close(f->pipefd[1]);
}
static void queue_reply(unsigned index,char command)
{
    CHECK(families[index].active && write(families[index].pipefd[1],&command,1)==1);
}
DNSServiceErrorType DNSSD_API fixture_process(DNSServiceRef f)
{
    char command;CHECK(f->active && read(f->pipefd[0],&command,1)==1);
    if(command=='E')return kDNSServiceErr_ServiceNotRunning;
    if(command=='N'){
        f->reply(f,0,0,kDNSServiceErr_NoSuchRecord,NULL,NULL,0,f->context);
    }else if(f->index){
        struct sockaddr_in6 addr={.sin6_family=AF_INET6,.sin6_addr=IN6ADDR_LOOPBACK_INIT};
        if(command=='S'){
            CHECK(inet_pton(AF_INET6,"fe80::1",&addr.sin6_addr)==1);
            f->reply(f,kDNSServiceFlagsAdd|kDNSServiceFlagsMoreComing,9,kDNSServiceErr_NoError,
                     "fixture.local",(struct sockaddr *)&addr,0,f->context);
            f->reply(f,kDNSServiceFlagsAdd|kDNSServiceFlagsMoreComing,9,kDNSServiceErr_NoError,
                     "fixture.local",(struct sockaddr *)&addr,0,f->context);
            return kDNSServiceErr_NoError;
        }
        f->reply(f,kDNSServiceFlagsAdd,0,kDNSServiceErr_NoError,"fixture.local",
                 (struct sockaddr *)&addr,1,f->context);
    }else{
        struct sockaddr_in addr={.sin_family=AF_INET,.sin_addr={htonl(INADDR_LOOPBACK)}};
        if(command=='U')CHECK(inet_pton(AF_INET,"224.0.0.1",&addr.sin_addr)==1);
        f->reply(f,kDNSServiceFlagsAdd,0,kDNSServiceErr_NoError,"fixture.local",
                 (struct sockaddr *)&addr,1,f->context);
    }
    return kDNSServiceErr_NoError;
}
static PosixConnection connection(PosixNetwork *network,uint16_t port)
{
    return (PosixConnection){.owner=network->owner,.network=network,.fd=-1,.port=port};
}
static void release(PosixConnection *c)
{
    posix_connect_cancel(c);posix_socket_close(c);posix_darwin_close(c);
    CHECK(!families[0].active && !families[1].active);
}
static void expect_connection(PosixConnection *c,int listener,AsterStatus st)
{
    if(st==ASTER_BUSY){
        struct pollfd p={.fd=listener,.events=POLLIN};
        CHECK(poll(&p,1,1000)==1);
        st=posix_darwin_poll(c);
    }
    OK(st);
    CHECK(c->phase==POSIX_READY && c->fd>=0 && !c->darwin);
}
int main(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);a->config.platform.now_ns=fake_now;
    PosixNetwork network={.owner=a,.system_dns_budget=100};
    size_t initial=memory.bytes;
    PosixConnection c=connection(&network,1);
    OK(posix_darwin_start(&c,"fixture.local"));
    CHECK(posix_darwin_poll(&c)==ASTER_BUSY);release(&c);CHECK(memory.bytes==initial);

    OK(posix_darwin_start(&c,"fixture.local"));
    now_ns+=100;CHECK(posix_darwin_poll(&c)==ASTER_TIMEOUT);release(&c);
    OK(posix_darwin_start(&c,"fixture.local"));
    queue_reply(0,'N');queue_reply(1,'N');
    CHECK(posix_darwin_poll(&c)==ASTER_NOT_FOUND);release(&c);

    synchronous_failures=3;
    CHECK(posix_darwin_start(&c,"fixture.local")==ASTER_IO);release(&c);
    synchronous_failures=1;OK(posix_darwin_start(&c,"fixture.local"));
    queue_reply(1,'E');CHECK(posix_darwin_poll(&c)==ASTER_IO);release(&c);
    synchronous_failures=0;
    OK(posix_darwin_start(&c,"fixture.local"));queue_reply(1,'S');
    CHECK(posix_darwin_poll(&c)==ASTER_BUSY);
    CHECK(c.count==1 && c.addresses[0].scope==9);release(&c);

    /* A usable IPv4 answer must not wait for a silent IPv6 service. */
    int ipv4_listener=socket(AF_INET,SOCK_STREAM,0);CHECK(ipv4_listener>=0);
    struct sockaddr_in ipv4={.sin_family=AF_INET,.sin_addr={htonl(INADDR_LOOPBACK)}};
    CHECK(bind(ipv4_listener,(struct sockaddr *)&ipv4,sizeof(ipv4))==0 && listen(ipv4_listener,1)==0);
    socklen_t ipv4_size=sizeof(ipv4);
    CHECK(getsockname(ipv4_listener,(struct sockaddr *)&ipv4,&ipv4_size)==0);
    c=connection(&network,ntohs(ipv4.sin_port));OK(posix_darwin_start(&c,"fixture.local"));
    queue_reply(0,'A');expect_connection(&c,ipv4_listener,posix_darwin_poll(&c));
    CHECK(!families[1].active && memory.bytes==initial);
    release(&c);close(ipv4_listener);

    /* Darwin rejects TCP to a multicast IPv4 address. IPv6 answers later. */
    int listener=socket(AF_INET6,SOCK_STREAM,0);CHECK(listener>=0);
    int one=1;CHECK(setsockopt(listener,IPPROTO_IPV6,IPV6_V6ONLY,&one,sizeof(one))==0);
    struct sockaddr_in6 addr={.sin6_family=AF_INET6,.sin6_addr=IN6ADDR_LOOPBACK_INIT};
    CHECK(bind(listener,(struct sockaddr *)&addr,sizeof(addr))==0 && listen(listener,1)==0);
    socklen_t size=sizeof(addr);CHECK(getsockname(listener,(struct sockaddr *)&addr,&size)==0);
    c=connection(&network,ntohs(addr.sin6_port));OK(posix_darwin_start(&c,"fixture.local"));
    queue_reply(0,'U');CHECK(posix_darwin_poll(&c)==ASTER_BUSY);
    CHECK(c.next_address==1 && !c.connecting_count && families[1].active);
    queue_reply(1,'A');now_ns+=100;
    expect_connection(&c,listener,posix_darwin_poll(&c));
    CHECK(memory.bytes==initial);
    release(&c);close(listener);
    memory.fail_at=memory.calls+1;
    CHECK(posix_darwin_start(&c,"fixture.local")==ASTER_NOMEM);release(&c);
    aster_close(a);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS system resolver family fallback, readiness, scope, errors, cancellation and cleanup");
    return 0;
}
