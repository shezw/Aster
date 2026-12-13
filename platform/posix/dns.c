/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "net_internal.h"
#include "posix.h"
#include <string.h>
enum {DNS_UDP_SEND,DNS_UDP_READ,DNS_TCP_CONNECT,DNS_TCP_SEND,DNS_TCP_LENGTH,DNS_TCP_READ};
struct DnsRequest {
    unsigned char query[274],packet[4096];char question[254];
    size_t query_length,sent,received,expected;
    size_t resolver_index,resolvers_tried;
    uint64_t deadline,issued,expires;uint16_t id,type;unsigned phase,attempts,hops;bool tcp;
};
static uint16_t read16(const unsigned char *p){return (uint16_t)((p[0]<<8)|p[1]);}
static void write16(unsigned char *p,uint16_t value){p[0]=(unsigned char)(value>>8);p[1]=(unsigned char)value;}
static AsterStatus question(PosixConnection *c)
{
    DnsRequest *d=c->dns;AsterPlatform platform=aster_posix_platform();
    AsterStatus st=platform.random_bytes(platform.context,&d->id,sizeof(d->id));if(st!=ASTER_OK)return st;
    memset(d->query,0,14);unsigned char *q=d->query+2;write16(q,d->id);q[2]=1;q[5]=1;size_t cursor=12;
    const char *name=d->question;
    while(*name){const char *dot=strchr(name,'.');size_t length=dot?(size_t)(dot-name):strlen(name);
        if(!length || length>63 || cursor+length+6>sizeof(d->query)-2)return ASTER_INVALID;
        q[cursor++]=(unsigned char)length;memcpy(q+cursor,name,length);cursor+=length;
        if(!dot)break;name=dot+1;
    }
    q[cursor++]=0;write16(q+cursor,d->type);cursor+=2;write16(q+cursor,1);cursor+=2;
    d->query_length=cursor;write16(d->query,(uint16_t)cursor);return ASTER_OK;
}
static uint64_t retry_deadline(uint64_t now,uint64_t interval)
{return interval>UINT64_MAX-now?UINT64_MAX:now+interval;}
static AsterStatus launch(PosixConnection *c,bool tcp)
{
    DnsRequest *d=c->dns;PosixNetwork *n=c->network;d->tcp=tcp;d->sent=d->received=d->expected=0;
    if(!n->resolver_count || d->resolver_index>=n->resolver_count)return ASTER_NOT_FOUND;
    d->issued=aster_now_ns(c->owner);d->deadline=retry_deadline(d->issued,n->timeout);
    AsterStatus st=posix_socket_connect(c,&n->resolvers[d->resolver_index],n->resolver_port,tcp?SOCK_STREAM:SOCK_DGRAM);
    if(st!=ASTER_OK && st!=ASTER_BUSY)return st;
    d->phase=tcp?(st==ASTER_OK?DNS_TCP_SEND:DNS_TCP_CONNECT):DNS_UDP_SEND;c->phase=POSIX_DNS;return ASTER_OK;
}
static AsterStatus failover_resolver(PosixConnection *c)
{
    DnsRequest *d=c->dns;PosixNetwork *n=c->network;
    while(d->resolvers_tried+1u<n->resolver_count){
        ++d->resolvers_tried;
        d->resolver_index=(d->resolver_index+1u)%n->resolver_count;
        d->attempts=1;
        AsterStatus st=question(c);
        if(st!=ASTER_OK)return st;
        st=launch(c,false);
        if(st==ASTER_OK)return ASTER_OK;
    }
    return ASTER_NOT_FOUND;
}
static AsterStatus restart(PosixConnection *c)
{
    c->dns->attempts=1;
    c->dns->resolver_index=c->network->preferred_resolver<c->network->resolver_count?c->network->preferred_resolver:0u;
    c->dns->resolvers_tried=0u;
    AsterStatus st=question(c);
    if(st!=ASTER_OK)return st;
    st=launch(c,false);
    if(st==ASTER_OK)return ASTER_OK;
    AsterStatus fb=failover_resolver(c);
    return fb==ASTER_OK?ASTER_OK:st;
}
static AsterStatus resolve_family(PosixConnection *c,unsigned type)
{
    c->query_type=type;
    c->count=c->next_address=0;
    if(posix_dns_cached(c)){
        AsterStatus status=posix_connect_next(c);
        return status==ASTER_OK?status:posix_dns_fallback(c);
    }
    if(!c->dns)c->dns=aster_allocate(c->owner,sizeof(*c->dns));
    if(!c->dns)return ASTER_NOMEM;
    *c->dns=(DnsRequest){.type=(uint16_t)type,.expires=UINT64_MAX};
    strcpy(c->dns->question,c->dns_name);
    return restart(c);
}
AsterStatus posix_dns_start(PosixConnection *c,const char *host)
{
    if(!c->network->resolver_count)return ASTER_NOT_FOUND;
    size_t length=strlen(host);
    if(length && host[length-1]=='.')--length;
    if(!length || length>=sizeof(((DnsRequest *)0)->question))return ASTER_INVALID;
    c->dns_name=aster_allocate(c->owner,length+1);
    if(!c->dns_name)return ASTER_NOMEM;
    for(size_t i=0;i<length;++i){
        char ch=host[i];
        c->dns_name[i]=ch>='A' && ch<='Z'?(char)(ch+'a'-'A'):ch;
    }
    c->dns_name[length]=0;
    return resolve_family(c,1);
}
void posix_dns_close(PosixConnection *c)
{
#ifdef __APPLE__
    posix_darwin_close(c);
#endif
    aster_free(c->owner,c->dns);c->dns=NULL;
    aster_free(c->owner,c->dns_name);c->dns_name=NULL;
}
AsterStatus posix_dns_fallback(PosixConnection *c)
{
    if(!c->dns_name || c->query_type!=1)return ASTER_NOT_FOUND;
    return resolve_family(c,28);
}
static bool name_at(const unsigned char *p,size_t size,size_t *offset,char out[254])
{
    size_t cursor=*offset,used=0;bool jumped=false;
    for(unsigned steps=0;steps<128;++steps){
        if(cursor>=size)return false;unsigned label=p[cursor++];
        if((label&0xc0)==0xc0){
            if(cursor>=size)return false;size_t target=((label&63)<<8)|p[cursor++];
            if(target>=cursor-2)return false; /* Compression only refers backwards. */
            if(!jumped)*offset=cursor;jumped=true;cursor=target;continue;
        }
        if(label&0xc0)return false;
        if(!label){if(!jumped)*offset=cursor;out[used]=0;return true;}
        if(cursor+label>size || used+label+(used?1:0)>=254)return false;
        if(used)out[used++]='.';
        for(unsigned i=0;i<label;++i){unsigned char ch=p[cursor++];if(ch>='A'&&ch<='Z')ch+=32;if(!ch || ch=='.')return false;out[used++]=(char)ch;}
    }
    return false;
}
static bool record(const unsigned char *p,size_t size,size_t *cursor,char owner[254],unsigned *type,unsigned *cls,size_t *data,size_t *length)
{
    if(!name_at(p,size,cursor,owner) || *cursor>size || size-*cursor<10)return false;
    *type=read16(p+*cursor);*cls=read16(p+*cursor+2);*length=read16(p+*cursor+8);*cursor+=10;*data=*cursor;
    if(*length>size-*cursor)return false;*cursor+=*length;return true;
}
/* TTL precedes RDLENGTH in each validated RR. Keep the earliest absolute
 * expiration, including alias links obtained in earlier DNS responses. */
static void include_ttl(DnsRequest *d,const unsigned char *ttl,uint64_t now)
{
    uint32_t seconds=((uint32_t)read16(ttl)<<16)|read16(ttl+2);
    uint64_t duration=seconds>INT32_MAX?0:(uint64_t)seconds*UINT64_C(1000000000);
    uint64_t expires=duration>UINT64_MAX-now?UINT64_MAX:now+duration;
    if(expires<d->expires)d->expires=expires;
}
static AsterStatus answer(PosixConnection *c,size_t size)
{
    DnsRequest *d=c->dns;const unsigned char *p=d->packet;
    if(size<12)return ASTER_CORRUPT;
    if(read16(p)!=d->id || !(p[2]&0x80) || (p[2]&0x78))return ASTER_BUSY;
    if(read16(p+4)!=1)return ASTER_CORRUPT;
    size_t cursor=12;char queried[254];
    if(!name_at(p,size,&cursor,queried) || size-cursor<4)return ASTER_CORRUPT;
    if(strcmp(queried,d->question) || read16(p+cursor)!=d->type || read16(p+cursor+2)!=1)return ASTER_BUSY;
    cursor+=4;
    if(p[2]&2){if(d->tcp)return ASTER_CORRUPT;AsterStatus st=launch(c,true);return st==ASTER_OK?ASTER_BUSY:st;}
    if((p[3]&15)==3)return ASTER_NOT_FOUND;
    if(p[3]&15){
        AsterStatus fb=failover_resolver(c);
        return fb==ASTER_OK?ASTER_BUSY:ASTER_IO;
    }
    unsigned count=read16(p+6);if(count>128)return ASTER_LIMIT;
    size_t starts[128];char owner[254],canonical[254];strcpy(canonical,d->question);
    for(unsigned i=0;i<count;++i){unsigned type,cls;size_t data,length;starts[i]=cursor;
        if(!record(p,size,&cursor,owner,&type,&cls,&data,&length))return ASTER_CORRUPT;}
    bool changed=false;
    for(unsigned depth=0;depth<8;++depth){
        bool found=false;
        for(unsigned i=0;i<count;++i){unsigned type,cls;size_t data,length;cursor=starts[i];
            if(!record(p,size,&cursor,owner,&type,&cls,&data,&length))return ASTER_CORRUPT;
            if(type!=5 || cls!=1 || strcmp(owner,canonical))continue;
            size_t position=data;char next[254];if(!name_at(p,size,&position,next) || position!=data+length || !*next || !strcmp(next,canonical))return ASTER_CORRUPT;
            if(++d->hops>8)return ASTER_LIMIT;
            include_ttl(d,p+data-6,d->issued);
            strcpy(canonical,next);changed=found=true;break;
        }
        if(!found)break;
    }
    c->count=c->next_address=0;
    for(unsigned i=0;i<count;++i){unsigned type,cls;size_t data,length;cursor=starts[i];
        if(!record(p,size,&cursor,owner,&type,&cls,&data,&length))return ASTER_CORRUPT;
        if(cls!=1 || type!=d->type || strcmp(owner,canonical))continue;
        if(length!=(type==1?4u:16u))return ASTER_CORRUPT;
        include_ttl(d,p+data-6,d->issued);
        if(c->count<8){PosixAddress *address=&c->addresses[c->count++];address->family=type==1?AF_INET:AF_INET6;memcpy(address->bytes,p+data,length);}
    }
    if(c->count){
        c->network->preferred_resolver=d->resolver_index;
        posix_dns_remember(c,d->expires);AsterStatus st=posix_connect_next(c);if(st==ASTER_OK)return st;st=posix_dns_fallback(c);return st==ASTER_OK?ASTER_BUSY:st;
    }
    if(changed){strcpy(d->question,canonical);AsterStatus st=restart(c);return st==ASTER_OK?ASTER_BUSY:st;}
    AsterStatus st=posix_dns_fallback(c);return st==ASTER_OK?ASTER_BUSY:st;
}
AsterStatus posix_dns_poll(PosixConnection *c)
{
    DnsRequest *d=c->dns;AsterStatus st;size_t count=0;
    /* The host may resume after the retry timer while the matching reply
     * is already queued. Inspect one packet before retransmitting. */
    unsigned phase=d->phase;
    if(phase==DNS_UDP_READ || (phase==DNS_UDP_SEND && d->attempts>1)){
        st=posix_socket_read(c,d->packet,sizeof(d->packet),&count);
        if(st==ASTER_OK){
            st=answer(c,count);
            if(st==ASTER_BUSY && (c->phase!=POSIX_DNS || d->phase!=phase))return st;
        }
        if(st!=ASTER_BUSY)return st==ASTER_EOF?ASTER_CORRUPT:st;
    }
    uint64_t now=aster_now_ns(c->owner);
    if(now>=d->deadline){
        if(d->attempts>=c->network->attempts){
            AsterStatus fb=failover_resolver(c);
            return fb==ASTER_OK?ASTER_BUSY:ASTER_TIMEOUT;
        }
        ++d->attempts;
        if(!d->tcp){
            if(c->network->resolver_count>1u){
                AsterStatus fb=failover_resolver(c);
                if(fb==ASTER_OK)return ASTER_BUSY;
            }
            /* Retransmit the outstanding question on its original socket.
             * Either copy may be answered until this transaction expires. */
            d->deadline=retry_deadline(now,c->network->timeout);
            d->phase=DNS_UDP_SEND;
        }else{
            st=question(c);if(st!=ASTER_OK)return st;
            st=launch(c,true);return st==ASTER_OK?ASTER_BUSY:st;
        }
    }
    switch(d->phase){
    case DNS_UDP_SEND:
        st=posix_socket_write(c,d->query+2,d->query_length,&count);
        if(st==ASTER_OK){if(count!=d->query_length)return ASTER_IO;d->phase=DNS_UDP_READ;return ASTER_BUSY;}return st;
    case DNS_UDP_READ:return ASTER_BUSY;
    case DNS_TCP_CONNECT:
        st=posix_socket_connected(c);if(st==ASTER_OK){d->phase=DNS_TCP_SEND;return ASTER_BUSY;}return st;
    case DNS_TCP_SEND:
        st=posix_socket_write(c,d->query+d->sent,d->query_length+2-d->sent,&count);
        if(st==ASTER_OK){d->sent+=count;if(d->sent==d->query_length+2)d->phase=DNS_TCP_LENGTH;return ASTER_BUSY;}return st;
    case DNS_TCP_LENGTH:
        st=posix_socket_read(c,d->packet+d->received,2-d->received,&count);
        if(st==ASTER_OK){d->received+=count;if(d->received==2){d->expected=read16(d->packet);d->received=0;
            if(d->expected>sizeof(d->packet))return ASTER_LIMIT;if(d->expected<12)return ASTER_CORRUPT;d->phase=DNS_TCP_READ;}
            return ASTER_BUSY;}return st==ASTER_EOF?ASTER_CORRUPT:st;
    case DNS_TCP_READ:
        st=posix_socket_read(c,d->packet+d->received,d->expected-d->received,&count);
        if(st==ASTER_OK){d->received+=count;return d->received==d->expected?answer(c,d->received):ASTER_BUSY;}return st==ASTER_EOF?ASTER_CORRUPT:st;
    default:return ASTER_CORRUPT;
    }
}
