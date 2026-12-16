/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "net_internal.h"
#include "../../src/net/transport_context.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>
bool posix_address(const char *name,PosixAddress *out)
{
    if(inet_pton(AF_INET,name,out->bytes)==1){out->family=AF_INET;return true;}
    if(inet_pton(AF_INET6,name,out->bytes)==1){out->family=AF_INET6;return true;}
    return false;
}
void posix_socket_close(PosixConnection *c){if(c->fd>=0){close(c->fd);c->fd=-1;}}
AsterStatus posix_socket_connect(PosixConnection *c,const PosixAddress *address,uint16_t port,int type)
{
    posix_socket_close(c);c->fd=socket(address->family,type,0);if(c->fd<0)return ASTER_IO;
    int flags=fcntl(c->fd,F_GETFL,0);
    if(flags<0 || fcntl(c->fd,F_SETFL,flags|O_NONBLOCK)<0 || fcntl(c->fd,F_SETFD,FD_CLOEXEC)<0){posix_socket_close(c);return ASTER_IO;}
#ifdef SO_NOSIGPIPE
    int yes=1;if(setsockopt(c->fd,SOL_SOCKET,SO_NOSIGPIPE,&yes,sizeof(yes))<0){posix_socket_close(c);return ASTER_IO;}
#endif
    struct sockaddr_storage storage;memset(&storage,0,sizeof(storage));socklen_t length;
    if(address->family==AF_INET){struct sockaddr_in *a=(struct sockaddr_in *)&storage;a->sin_family=AF_INET;a->sin_port=htons(port);memcpy(&a->sin_addr,address->bytes,4);length=sizeof(*a);}
    else{struct sockaddr_in6 *a=(struct sockaddr_in6 *)&storage;a->sin6_family=AF_INET6;a->sin6_port=htons(port);
#ifdef __APPLE__
        a->sin6_scope_id=address->scope;
#endif
        memcpy(&a->sin6_addr,address->bytes,16);length=sizeof(*a);}
    if(connect(c->fd,(struct sockaddr *)&storage,length)==0)return ASTER_OK;
    if(errno==EINPROGRESS || errno==EALREADY || errno==EINTR)return ASTER_BUSY;
    posix_socket_close(c);return ASTER_IO;
}
static AsterStatus connected_fd(int fd)
{
    struct pollfd p={.fd=fd,.events=POLLOUT};int n=poll(&p,1,0);
    if(n<0)return errno==EINTR?ASTER_BUSY:ASTER_IO;
    if(!n)return ASTER_BUSY;
    int error=0;socklen_t length=sizeof(error);
    if(p.revents&POLLNVAL || getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&length)<0 || error)return ASTER_IO;
    return ASTER_OK;
}
AsterStatus posix_socket_connected(PosixConnection *c){return connected_fd(c->fd);}
AsterStatus posix_socket_read(PosixConnection *c,void *buffer,size_t capacity,size_t *received)
{
    *received=0;ssize_t n=recv(c->fd,buffer,capacity,0);
    if(n>0){*received=(size_t)n;return ASTER_OK;}
    if(!n)return ASTER_EOF;
    return errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR?ASTER_BUSY:ASTER_IO;
}
AsterStatus posix_socket_write(PosixConnection *c,const void *buffer,size_t length,size_t *sent)
{
    *sent=0;
#ifdef MSG_NOSIGNAL
    const int flags=MSG_NOSIGNAL;
#else
    const int flags=0;
#endif
    ssize_t n=send(c->fd,buffer,length,flags);
    if(n>0){*sent=(size_t)n;return ASTER_OK;}
    return n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR)?ASTER_BUSY:ASTER_IO;
}
void posix_connect_cancel(PosixConnection *c)
{
    while(c->connecting_count)close(c->connecting[--c->connecting_count]);
}
AsterStatus posix_connect_next(PosixConnection *c)
{
    while(c->next_address<c->count){
        AsterStatus st=posix_socket_connect(c,&c->addresses[c->next_address++],c->port,SOCK_STREAM);
        if(st==ASTER_OK){posix_connect_cancel(c);c->phase=POSIX_READY;return ASTER_OK;}
        if(st==ASTER_BUSY){
            c->connecting[c->connecting_count++]=c->fd;c->fd=-1;
            c->last_attempt_ns=aster_now_ns(c->owner);c->phase=POSIX_CONNECT;
            return ASTER_OK;
        }
    }
    return c->connecting_count?ASTER_OK:ASTER_IO;
}
AsterStatus posix_connect_poll(PosixConnection *c)
{
    for(size_t i=0;i<c->connecting_count;){
        int fd=c->connecting[i];AsterStatus st=connected_fd(fd);
        if(st==ASTER_BUSY){++i;continue;}
        memmove(c->connecting+i,c->connecting+i+1,(--c->connecting_count-i)*sizeof(fd));
        if(st==ASTER_OK){
            c->fd=fd;c->phase=POSIX_READY;posix_connect_cancel(c);
            return ASTER_OK;
        }
        close(fd);
    }
    /* Let a slow connection finish, but give the next advertised address a turn. */
    if(c->connecting_count && (c->next_address==c->count ||
       aster_now_ns(c->owner)-c->last_attempt_ns<UINT64_C(250000000)))return ASTER_BUSY;
    AsterStatus st=posix_connect_next(c);
    return st==ASTER_OK && c->phase!=POSIX_READY?ASTER_BUSY:st;
}
static bool is_loopback_host(const char *host)
{
    return host && (!strcmp(host,"localhost") || !strcmp(host,"127.0.0.1") || !strcmp(host,"::1"));
}
static AsterStatus started(void *context,Aster *a,const char *host,uint16_t port,void **out)
{
    *out=NULL;PosixConnection *c=aster_allocate(a,sizeof(*c));if(!c)return ASTER_NOMEM;
    *c=(PosixConnection){.owner=a,.network=context,.fd=-1,.port=port};AsterStatus st;
    if(c->network->proxy_host && !(c->network->proxy_bypass_loopback && is_loopback_host(host))){
        st=posix_tunnel_start(c,host,port);
        if(st!=ASTER_OK){aster_free(a,c);return st;}
        host=c->network->proxy_host;c->port=c->network->proxy_port;
    }
    if(posix_address(host,&c->addresses[0])){c->count=1;st=posix_connect_next(c);}
    else if(!strcmp(host,"localhost")){
        (void)posix_address("::1",&c->addresses[0]);(void)posix_address("127.0.0.1",&c->addresses[1]);c->count=2;st=posix_connect_next(c);
    }
#ifdef __APPLE__
    else if(c->network->system_dns)st=posix_darwin_start(c,host);
#endif
    else st=posix_dns_start(c,host);
    if(st!=ASTER_OK){posix_socket_close(c);posix_dns_close(c);aster_free(a,c->tunnel);aster_free(a,c);return st;}
    *out=c;return ASTER_OK;
}
static AsterStatus poll_direct(PosixConnection *c)
{
#ifdef __APPLE__
    if(c->darwin)return posix_darwin_poll(c);
#endif
    if(c->phase==POSIX_DNS){AsterStatus st=posix_dns_poll(c);if(st!=ASTER_OK)return st;}
    if(c->phase==POSIX_READY){posix_dns_close(c);return ASTER_OK;}
    AsterStatus st=posix_connect_poll(c);
    if(st==ASTER_OK){posix_dns_close(c);return ASTER_OK;}
    if(st==ASTER_BUSY)return st;
#ifdef __APPLE__
    if(c->network->system_dns && c->dns_name && c->query_type==0){
        posix_dns_remember(c,0);
        char *host=c->dns_name;c->dns_name=NULL;
        c->count=c->next_address=0;
        st=posix_darwin_start(c,host);
        aster_free(c->owner,host);
        return st==ASTER_OK?ASTER_BUSY:st;
    }
#endif
    if(c->dns_name)st=posix_dns_fallback(c);return st==ASTER_OK?ASTER_BUSY:st;
}
static AsterStatus polled(void *context,void *opaque)
{
    (void)context;PosixConnection *c=opaque;
    AsterStatus status=poll_direct(c);
    return status==ASTER_OK && c->tunnel?posix_tunnel_poll(c):status;
}
static AsterStatus received(void *context,void *c,void *buffer,size_t capacity,size_t *count)
{(void)context;return posix_tunnel_read(c,buffer,capacity,count);}
static AsterStatus sent(void *context,void *c,const void *buffer,size_t length,size_t *count)
{(void)context;return posix_socket_write(c,buffer,length,count);}
static void closed(void *context,void *opaque)
{(void)context;PosixConnection *c=opaque;posix_connect_cancel(c);posix_socket_close(c);posix_dns_close(c);aster_free(c->owner,c->tunnel);aster_free(c->owner,c);}
static void destroyed(void *context)
{
    PosixNetwork *n=context;
#ifdef ASTER_POSIX_HTTP_CACHE
    posix_http_cache_close(n);
#endif
    posix_dns_cache_clear(n);aster_free(n->owner,n->proxy_host);aster_free(n->owner,n);
}
static void add_resolver_list(PosixNetwork *n, const char *const *addrs, size_t count)
{
    for (size_t i = 0; i < count && n->resolver_count < 8u; ++i) {
        PosixAddress a;
        if (posix_address(addrs[i], &a)) n->resolvers[n->resolver_count++] = a;
    }
}
static void load_builtin_dns_profile(PosixNetwork *n, AsterPosixDnsProfile profile)
{
    static const char *const global_dns[] = {
        "1.1.1.1", "8.8.8.8", "9.9.9.9", "1.0.0.1", "8.8.4.4"
    };
    static const char *const apac_dns[] = {
        "1.1.1.1", "114.114.114.114", "223.5.5.5", "119.29.29.29", "8.8.8.8", "223.6.6.6"
    };
    if (profile == ASTER_POSIX_DNS_APAC) {
        add_resolver_list(n, apac_dns, sizeof(apac_dns) / sizeof(apac_dns[0]));
    } else {
        add_resolver_list(n, global_dns, sizeof(global_dns) / sizeof(global_dns[0]));
    }
}
#ifndef __APPLE__
static void system_resolvers(PosixNetwork *n)
{
    int fd=open("/etc/resolv.conf",O_RDONLY|O_CLOEXEC);if(fd<0)return;
    char line[512];size_t length=0,total=0;bool discard=false;
    for(;;){
        char bytes[512];ssize_t count=read(fd,bytes,sizeof(bytes));
        if(count<0 && errno==EINTR)continue;
        if(count<=0)break;
        total+=(size_t)count;if(total>65536)break;
        for(ssize_t i=0;i<count;++i){
            if(bytes[i]!='\n'){if(length+1<sizeof(line))line[length++]=bytes[i];else discard=true;continue;}
            line[length]=0;char *p=line;while(*p==' ' || *p=='\t')++p;
            if(!discard && !strncmp(p,"nameserver",10) && (p[10]==' ' || p[10]=='\t')){
                p+=10;while(*p==' ' || *p=='\t')++p;char *end=p;while(*end && *end!=' ' && *end!='\t' && *end!='\r' && *end!='#')++end;*end=0;
                PosixAddress addr;
                if(n->resolver_count<4u && posix_address(p,&addr))n->resolvers[n->resolver_count++]=addr;
            }
            length=0;discard=false;
        }
    }
    close(fd);
}
#endif
AsterStatus aster_posix_network_install(Aster *a,const AsterNetLimits *limits,const AsterPosixNetOptions *options)
{
    if(!a)return ASTER_INVALID;
    PosixNetwork *n=aster_allocate(a,sizeof(*n));if(!n)return ASTER_NOMEM;
    *n=(PosixNetwork){.owner=a,.resolver_port=options && options->dns_port?options->dns_port:53,
        .timeout=options && options->dns_timeout_ns?options->dns_timeout_ns:UINT64_C(1000000000),
        .attempts=options && options->dns_attempts?options->dns_attempts:2};
    if(n->attempts>10){destroyed(n);return ASTER_INVALID;}
    if(options && options->dns_server){
        if(!posix_address(options->dns_server,&n->resolvers[0])){destroyed(n);return ASTER_INVALID;}
        n->resolver_count=1u;
    }else{
        AsterPosixDnsProfile prof=options?options->dns_profile:ASTER_POSIX_DNS_DEFAULT;
        if(prof==ASTER_POSIX_DNS_DEFAULT){
#if defined(ASTER_DNS_PROFILE_DEFAULT) && ASTER_DNS_PROFILE_DEFAULT == 1
            prof=ASTER_POSIX_DNS_GLOBAL;
#elif defined(ASTER_DNS_PROFILE_DEFAULT) && ASTER_DNS_PROFILE_DEFAULT == 2
            prof=ASTER_POSIX_DNS_APAC;
#else
            prof=ASTER_POSIX_DNS_SYSTEM;
#endif
        }
        if(prof==ASTER_POSIX_DNS_GLOBAL || prof==ASTER_POSIX_DNS_APAC){
            load_builtin_dns_profile(n,prof);
        }else{
#ifdef __APPLE__
            n->system_dns=true;
            if(options && (options->dns_timeout_ns || options->dns_attempts))
                n->system_dns_budget=n->timeout>UINT64_MAX/n->attempts?UINT64_MAX:n->timeout*n->attempts;
#else
            system_resolvers(n);
            if(!n->resolver_count)load_builtin_dns_profile(n,ASTER_POSIX_DNS_GLOBAL);
#endif
        }
    }
    n->proxy_bypass_loopback=options && options->proxy_bypass_loopback;
    AsterStatus configured=posix_proxy_configure(n,options?options->connect_proxy:NULL);
    if(configured!=ASTER_OK){destroyed(n);return configured;}
    AsterNetTransport transport={n,started,polled,received,sent,closed,destroyed};AsterStatus st=aster_network_configure(a,&transport,limits);
    if(st!=ASTER_OK)destroyed(n);
#ifdef ASTER_POSIX_HTTP_CACHE
    else posix_http_cache_install(n);
#endif
    return st;
}

size_t aster_posix_dns_cache_bytes(const Aster *a)
{
    const PosixNetwork *network=net_transport_context(a,destroyed);
    return network?posix_dns_retained(network):0;
}
