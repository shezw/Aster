/* Aster | macOS asynchronous system name resolution | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include <dns_sd.h>
#include <errno.h>
#include <poll.h>
#include <string.h>

typedef struct {
    DNSServiceRef service;
    PosixConnection *connection;
    AsterStatus status;
    bool done;
} FamilyQuery;

struct DarwinResolver {
    FamilyQuery families[2];
    uint64_t deadline;
    uint32_t min_ttl;
    bool has_ttl;
};

static AsterStatus dns_status(DNSServiceErrorType error)
{
    switch(error){
    case kDNSServiceErr_NoError:return ASTER_OK;
    case kDNSServiceErr_NoSuchRecord:case kDNSServiceErr_NoSuchName:return ASTER_NOT_FOUND;
    case kDNSServiceErr_NoMemory:return ASTER_NOMEM;
    case kDNSServiceErr_Timeout:return ASTER_TIMEOUT;
    default:return ASTER_IO;
    }
}

static void close_family(FamilyQuery *q)
{
    if(q->service)DNSServiceRefDeallocate(q->service);
    q->service=NULL;
}

void posix_darwin_close(PosixConnection *c)
{
    if(!c->darwin)return;
    for(unsigned i=0;i<2;++i)close_family(&c->darwin->families[i]);
    aster_free(c->owner,c->darwin);
    c->darwin=NULL;
}

static void update_candidate(PosixConnection *c,const PosixAddress *address,bool add)
{
    size_t max=sizeof(c->addresses)/sizeof(c->addresses[0]);
    size_t bytes=address->family==AF_INET?4:16;
    bool other=false;
    for(size_t i=0;i<c->count;++i){
        const PosixAddress *a=&c->addresses[i];
        if(a->family!=address->family){other=true;continue;}
        if(a->scope!=address->scope || memcmp(a->bytes,address->bytes,bytes))continue;
        if(!add && i>=c->next_address){
            --c->count;
            memmove(c->addresses+i,c->addresses+i+1,(c->count-i)*sizeof(*a));
        }
        return;
    }
    if(!add)return;
    unsigned alternate=address->family==AF_INET?1:0;
    if(!other && c->darwin->families[alternate].service)--max;
    if(c->count<max)c->addresses[c->count++]=*address;
}

static void DNSSD_API address_reply(DNSServiceRef service,DNSServiceFlags flags,uint32_t interface,
    DNSServiceErrorType error,const char *name,const struct sockaddr *sa,uint32_t ttl,void *context)
{
    (void)service;(void)name;
    FamilyQuery *q=context;
    q->status=dns_status(error);
    q->done=error!=kDNSServiceErr_NoError || !(flags & kDNSServiceFlagsMoreComing);
    if(error!=kDNSServiceErr_NoError || !sa)return;
    PosixAddress address={.family=sa->sa_family};
    if(sa->sa_family==AF_INET){
        const struct sockaddr_in *ipv4=(const struct sockaddr_in *)sa;
        memcpy(address.bytes,&ipv4->sin_addr,4);
    }else if(sa->sa_family==AF_INET6){
        const struct sockaddr_in6 *ipv6=(const struct sockaddr_in6 *)sa;
        memcpy(address.bytes,&ipv6->sin6_addr,16);
        address.scope=ipv6->sin6_scope_id;
        if(!address.scope && IN6_IS_ADDR_LINKLOCAL(&ipv6->sin6_addr))address.scope=interface;
    }else return;
    if((flags & kDNSServiceFlagsAdd) && ttl && q->connection->darwin){
        DarwinResolver *d=q->connection->darwin;
        if(!d->has_ttl || ttl<d->min_ttl){d->min_ttl=ttl;d->has_ttl=true;}
    }
    update_candidate(q->connection,&address,(flags & kDNSServiceFlagsAdd)!=0);
}

static AsterStatus lookup_status(const DarwinResolver *d)
{
    for(unsigned i=0;i<2;++i)if(d->families[i].service)return ASTER_BUSY;
    for(unsigned i=0;i<2;++i){
        AsterStatus st=d->families[i].status;
        if(st!=ASTER_OK && st!=ASTER_NOT_FOUND)return st;
    }
    return ASTER_NOT_FOUND;
}

static bool set_darwin_name(PosixConnection *c,const char *host)
{
    if(!c->network->system_dns || !host)return true;
    size_t length=strlen(host);
    if(length && host[length-1]=='.')--length;
    if(!length || length>=254)return true;
    char *copy=aster_allocate(c->owner,length+1);
    if(!copy)return false;
    for(size_t i=0;i<length;++i){
        char ch=host[i];
        copy[i]=ch>='A' && ch<='Z'?(char)(ch+'a'-'A'):ch;
    }
    copy[length]=0;
    aster_free(c->owner,c->dns_name);
    c->dns_name=copy;
    c->query_type=0;
    return true;
}

static AsterStatus posix_darwin_start_live(PosixConnection *c,const char *host)
{
    if(!set_darwin_name(c,host))return ASTER_NOMEM;
    DarwinResolver *d=aster_allocate(c->owner,sizeof(*d));
    if(!d)return ASTER_NOMEM;
    *d=(DarwinResolver){.deadline=UINT64_MAX};
    c->darwin=d;c->phase=POSIX_DNS;
    uint64_t budget=c->network->system_dns_budget,now=aster_now_ns(c->owner);
    if(budget && budget<UINT64_MAX-now)d->deadline=now+budget;
    for(unsigned i=0;i<2;++i){
        FamilyQuery *q=&d->families[i];
        q->connection=c;
        DNSServiceRef service=NULL;
        DNSServiceProtocol protocol=i?kDNSServiceProtocol_IPv6:kDNSServiceProtocol_IPv4;
        DNSServiceErrorType err=DNSServiceGetAddrInfo(&service,kDNSServiceFlagsTimeout,0,protocol,host,address_reply,q);
        q->status=dns_status(err);
        if(err==kDNSServiceErr_NoError)q->service=service;
    }
    AsterStatus st=lookup_status(d);
    return st==ASTER_BUSY?ASTER_OK:st;
}

AsterStatus posix_darwin_start(PosixConnection *c,const char *host)
{
    if(c->network->system_dns){
        if(!set_darwin_name(c,host))return ASTER_NOMEM;
        if(c->dns_name && posix_dns_cached(c)){
            c->next_address=0;
            AsterStatus st=posix_connect_next(c);
            if(st==ASTER_OK)return ASTER_OK;
            posix_dns_remember(c,0);
            c->count=c->next_address=0;
        }
    }
    return posix_darwin_start_live(c,host);
}

static void poll_family(FamilyQuery *q,bool expired)
{
    if(!q->service)return;
    int fd=DNSServiceRefSockFD(q->service);
    struct pollfd p={.fd=fd,.events=POLLIN};
    int ready=fd<0?-1:poll(&p,1,0);
    if(ready>0 && (p.revents&POLLIN)){
        AsterStatus st=dns_status(DNSServiceProcessResult(q->service));
        if(st!=ASTER_OK){q->status=st;q->done=true;}
    }else if((ready<0 && (fd<0 || errno!=EINTR)) || (ready>0 && (p.revents&(POLLERR|POLLHUP|POLLNVAL)))){
        q->status=ASTER_IO;q->done=true;
    }
    if(!q->done && expired){q->status=ASTER_TIMEOUT;q->done=true;}
    if(q->done)close_family(q);
}

/* Try the other family next when both supplied addresses. In-flight sockets
 * remain alive until one connects, as in the ordinary POSIX transport. */
static void prefer_alternate(PosixConnection *c)
{
    if(!c->next_address || c->next_address>=c->count)return;
    int last=c->addresses[c->next_address-1].family;
    for(size_t i=c->next_address;i<c->count;++i){
        if(c->addresses[i].family==last)continue;
        PosixAddress next=c->addresses[i];
        memmove(c->addresses+c->next_address+1,c->addresses+c->next_address,
                (i-c->next_address)*sizeof(next));
        c->addresses[c->next_address]=next;
        break;
    }
}

AsterStatus posix_darwin_poll(PosixConnection *c)
{
    DarwinResolver *d=c->darwin;
    bool expired=aster_now_ns(c->owner)>=d->deadline;
    for(unsigned i=0;i<2;++i)poll_family(&d->families[i],expired);
    prefer_alternate(c);
    if(!c->connecting_count && c->next_address==c->count){
        AsterStatus st=lookup_status(d);
        return st==ASTER_NOT_FOUND && c->count?ASTER_IO:st;
    }
    AsterStatus st=posix_connect_poll(c);
    if(st==ASTER_OK){
        if(c->network->system_dns && c->dns_name && c->count){
            uint32_t ttl=d->has_ttl?d->min_ttl:60u;
            if(ttl>300u)ttl=300u;
            if(ttl<5u)ttl=5u;
            uint64_t now=aster_now_ns(c->owner),dur=(uint64_t)ttl*UINT64_C(1000000000);
            posix_dns_remember(c,dur>UINT64_MAX-now?UINT64_MAX:now+dur);
        }
        posix_darwin_close(c);
        aster_free(c->owner,c->dns_name);
        c->dns_name=NULL;
    }
    else if(st!=ASTER_BUSY && lookup_status(d)==ASTER_BUSY)return ASTER_BUSY;
    return st;
}
