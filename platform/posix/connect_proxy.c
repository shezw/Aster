/* Aster | Nonblocking HTTP CONNECT transport for a configured POSIX host | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "llhttp.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

struct PosixTunnel {
    llhttp_t parser;
    size_t offset,length,header_bytes;
    bool established;
    char block[640]; /* Also holds the first tunnel bytes if coalesced with the response. */
};

static bool valid_host(const char *host,size_t length)
{
    if(!length || length>253)return false;
    for(size_t i=0;i<length;++i){
        unsigned char c=(unsigned char)host[i];
        if(!((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='.' || c=='-'))return false;
    }
    return true;
}

AsterStatus posix_proxy_configure(PosixNetwork *network,const char *uri)
{
    if(!uri)return ASTER_OK;
    if(strncasecmp(uri,"http://",7))return ASTER_INVALID;
    const char *host=uri+7,*end=host+strcspn(host,"/:");
    bool ipv6=*host=='[';
    if(ipv6){
        ++host;end=strchr(host,']');
        if(!end || end==host || (size_t)(end-host)>=INET6_ADDRSTRLEN)return ASTER_INVALID;
    }else if(!valid_host(host,(size_t)(end-host)))return ASTER_INVALID;
    const char *tail=end+ipv6;
    unsigned port=80;
    if(*tail==':'){
        ++tail;if(*tail<'0' || *tail>'9')return ASTER_INVALID;
        port=0;
        while(*tail>='0' && *tail<='9'){
            port=port*10+(unsigned)(*tail++-'0');
            if(port>65535)return ASTER_INVALID;
        }
        if(!port)return ASTER_INVALID;
    }
    if(*tail && strcmp(tail,"/"))return ASTER_INVALID;
    size_t size=(size_t)(end-host);
    char *copy=aster_allocate(network->owner,size+1);
    if(!copy)return ASTER_NOMEM;
    memcpy(copy,host,size);copy[size]=0;
    if(ipv6){
        PosixAddress addr;
        if(!posix_address(copy,&addr) || addr.family!=AF_INET6){aster_free(network->owner,copy);return ASTER_INVALID;}
    }
    network->proxy_host=copy;network->proxy_port=(uint16_t)port;
    return ASTER_OK;
}

static int response(llhttp_t *parser)
{
    unsigned code=llhttp_get_status_code(parser);
    if(code>=100 && code<200 && code!=101)return 1;
    return HPE_PAUSED;
}

static const llhttp_settings_t settings={.on_headers_complete=response};

AsterStatus posix_tunnel_start(PosixConnection *c,const char *host,uint16_t port)
{
    bool ipv6=strchr(host,':')!=NULL;
    PosixAddress addr;
    if(ipv6 ? !posix_address(host,&addr) || addr.family!=AF_INET6 : !valid_host(host,strlen(host)))return ASTER_INVALID;
    PosixTunnel *t=aster_allocate(c->owner,sizeof(*t));
    if(!t)return ASTER_NOMEM;
    *t=(PosixTunnel){0};
    llhttp_init(&t->parser,HTTP_RESPONSE,&settings);
    char authority[270];
    int n=snprintf(authority,sizeof(authority),ipv6?"[%s]:%u":"%s:%u",host,(unsigned)port);
    if(n<=0 || (size_t)n>=sizeof(authority)){aster_free(c->owner,t);return ASTER_LIMIT;}
    n=snprintf(t->block,sizeof(t->block),"CONNECT %s HTTP/1.1\r\nHost: %s\r\n\r\n",authority,authority);
    if(n<=0 || (size_t)n>=sizeof(t->block)){aster_free(c->owner,t);return ASTER_LIMIT;}
    t->length=(size_t)n;c->tunnel=t;return ASTER_OK;
}

AsterStatus posix_tunnel_poll(PosixConnection *c)
{
    PosixTunnel *t=c->tunnel;
    if(!t || t->established)return ASTER_OK;
    if(t->offset<t->length){
        size_t sent=0;
        AsterStatus status=posix_socket_write(c,t->block+t->offset,t->length-t->offset,&sent);
        if(status!=ASTER_OK)return status;
        t->offset+=sent;
        if(t->offset<t->length)return ASTER_BUSY;
    }
    size_t count=0;
    AsterStatus status=posix_socket_read(c,t->block,sizeof(t->block),&count);
    if(status!=ASTER_OK)return status==ASTER_EOF?ASTER_IO:status;
    llhttp_errno_t err=llhttp_execute(&t->parser,t->block,count);
    size_t consumed=count;
    if(err==HPE_PAUSED)consumed=(size_t)(llhttp_get_error_pos(&t->parser)-t->block);
    t->header_bytes+=consumed;
    if(t->header_bytes>16384)return ASTER_LIMIT;
    if(err==HPE_OK)return ASTER_BUSY;
    if(err!=HPE_PAUSED)return ASTER_CORRUPT;
    unsigned code=llhttp_get_status_code(&t->parser);
    if(code==403 || code==407)return ASTER_DENIED;
    if(code<200 || code>=300)return ASTER_IO;
    t->established=true;t->offset=consumed;t->length=count;
    if(consumed==count){aster_free(c->owner,t);c->tunnel=NULL;}
    return ASTER_OK;
}

AsterStatus posix_tunnel_read(PosixConnection *c,void *buffer,size_t capacity,size_t *count)
{
    PosixTunnel *t=c->tunnel;
    if(!t)return posix_socket_read(c,buffer,capacity,count);
    if(!t->established){*count=0;return ASTER_BUSY;}
    size_t pending=t->length-t->offset;
    *count=pending<capacity?pending:capacity;
    memcpy(buffer,t->block+t->offset,*count);t->offset+=*count;
    if(t->offset==t->length){aster_free(c->owner,t);c->tunnel=NULL;}
    return ASTER_OK;
}
