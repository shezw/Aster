/* Aster | HTTP persistent connection protocol and ownership | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/net.h"
#include "internal.h"
#include "test_memory.h"
#include "../src/net/cookies.h"

typedef struct {
    Aster *owner;
    const char *reply;
    unsigned opens,closes,writes;
    bool stale_at_checkout,drop_after_write,idle_data,close_header;
    uint64_t next_ready_at;
} Server;
typedef struct { const char *remaining; uint64_t ready_at; } Connection;
typedef struct {bool done;AsterStatus status;} Result;
static uint64_t now;
static uint64_t tick(void *p){(void)p;return now;}
static AsterStatus open_connection(void *p,Aster *a,const char *host,uint16_t port,void **out)
{
    (void)host;(void)port;
    Server *s=p;
    Connection *c=aster_allocate(a,sizeof(*c));
    if(!c)return ASTER_NOMEM;
    *c=(Connection){.ready_at=s->next_ready_at};s->next_ready_at=0;*out=c;++s->opens;
    return ASTER_OK;
}
static AsterStatus poll_connection(void *p,void *c)
{(void)p;return now<((Connection *)c)->ready_at?ASTER_BUSY:ASTER_OK;}
static AsterStatus read_connection(void *p,void *v,void *buffer,size_t capacity,size_t *n)
{
    Server *s=p;Connection *c=v;*n=0;
    if(!c->remaining){
        if(s->stale_at_checkout){s->stale_at_checkout=false;return ASTER_EOF;}
        if(s->idle_data){s->idle_data=false;*(char *)buffer='x';*n=1;return ASTER_OK;}
        return ASTER_BUSY;
    }
    if(s->drop_after_write){s->drop_after_write=false;return ASTER_EOF;}
    size_t size=strlen(c->remaining);
    if(size>capacity)size=capacity;
    memcpy(buffer,c->remaining,size);c->remaining+=size;*n=size;
    if(!*c->remaining)c->remaining=NULL;
    return ASTER_OK;
}
static AsterStatus write_connection(void *p,void *v,const void *data,size_t length,size_t *n)
{
    Server *s=p;Connection *c=v;
    char header[2048];CHECK(length<sizeof(header));memcpy(header,data,length);header[length]=0;
    s->close_header=strstr(header,"\r\nConnection: close\r\n")!=NULL;
    ++s->writes;c->remaining=s->reply;*n=length;return ASTER_OK;
}
static void close_connection(void *p,void *v)
{Server *s=p;++s->closes;aster_free(s->owner,v);}
static void complete(Aster *a,const AsterHttpResult *r,void *context)
{(void)a;Result *result=context;result->done=true;result->status=r->status;}
static AsterStatus send_request(Aster *a,const char *url,AsterHttpMethod method,const WebCookieRequest *web)
{
    Result result={0};uint64_t id=0;
    AsterHttpRequest req={.url=url,.method=method};
    OK(net_web_http_start(a,&req,web,complete,&result,&id));
    for(unsigned i=0;i<100 && !result.done;++i){++now;OK(aster_pump(a,8,NULL));}
    CHECK(result.done && !aster_network_stats(a).requests);return result.status;
}
/* Both requests already own sockets when the first one finishes. The second
 * socket either stalls or connects shortly. Only stalled, compatible setups
 * should give up their original socket. */
typedef enum {STALL,CONNECT_PROMPTLY,CANCEL} PendingBehavior;
static void pending_request(const char *target,AsterHttpMethod method,const WebCookieRequest *web,
                            PendingBehavior behavior,AsterStatus expected)
{
    const char *origin="http://one.test:8080/a";
    WebCookieRequest first_partition={.document_url="https://catalog.example/",.credentials=COOKIE_INCLUDE};
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    a->config.platform.now_ns=tick;
    Server server={.owner=a,.reply="HTTP/1.1 204 No Content\r\n\r\n"};
    AsterNetTransport transport={&server,open_connection,poll_connection,read_connection,write_connection,close_connection,NULL};
    AsterNetLimits limits;
    aster_net_limits_init(&limits);
    limits.requests=2;limits.poll_interval_ns=1;
    OK(aster_network_configure(a,&transport,&limits));
    OK(aster_http_set_idle_timeout(a,200));
    Result first={0},pending={0};
    uint64_t id;
    AsterHttpRequest request={.url=origin};
    OK(net_web_http_start(a,&request,&first_partition,complete,&first,&id));
    server.next_ready_at=behavior==CONNECT_PROMPTLY?now+15:UINT64_MAX;
    request=(AsterHttpRequest){.url=target,.method=method,.timeout_ns=60};
    OK(net_web_http_start(a,&request,web,complete,&pending,&id));
    if(behavior==CANCEL)CHECK(aster_http_cancel(a,id));
    for(unsigned i=0;i<100 && (!pending.done || !first.done);++i){++now;OK(aster_pump(a,8,NULL));}
    CHECK(first.done && first.status==ASTER_OK && pending.done && pending.status==expected);
    CHECK(server.opens==2 && server.writes==(expected==ASTER_OK?2u:1u));
    if (expected==ASTER_OK) CHECK(server.closes==(behavior==CONNECT_PROMPTLY?0u:1u));
    OK(aster_destroy(a));CHECK(server.opens==server.closes && !memory.blocks);
}

static void pending_partitions(void)
{
    const char *target="http://one.test:8080/b";
    WebCookieRequest web={.document_url="https://catalog.example/",.credentials=COOKIE_INCLUDE};
    pending_request(target,ASTER_HTTP_GET,&web,STALL,ASTER_OK);
    pending_request(target,ASTER_HTTP_GET,&web,CONNECT_PROMPTLY,ASTER_OK);
    pending_request(target,ASTER_HTTP_HEAD,&web,STALL,ASTER_OK);
    pending_request(target,ASTER_HTTP_POST,&web,STALL,ASTER_TIMEOUT);
    pending_request(target,ASTER_HTTP_GET,&web,CANCEL,ASTER_CANCELLED);
    pending_request("http://two.test:8080/b",ASTER_HTTP_GET,&web,STALL,ASTER_TIMEOUT);
    pending_request("http://one.test:8081/b",ASTER_HTTP_GET,&web,STALL,ASTER_TIMEOUT);
    pending_request(target,ASTER_HTTP_GET,NULL,STALL,ASTER_TIMEOUT);
    web.credentials=COOKIE_OMIT;
    pending_request(target,ASTER_HTTP_GET,&web,STALL,ASTER_TIMEOUT);
    web.credentials=COOKIE_INCLUDE;web.document_url="https://another.example/";
    pending_request(target,ASTER_HTTP_GET,&web,STALL,ASTER_TIMEOUT);
}
int main(void)
{
    const char *one="http://one.test:8080/a",*two="http://two.test:8080/a";
    const char *ok="HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
    TestMemory memory={0};Aster *a=test_instance(&memory);a->config.platform.now_ns=tick;
    Server s={.owner=a,.reply=ok};
    AsterNetTransport t={&s,open_connection,poll_connection,read_connection,write_connection,close_connection,NULL};
    AsterNetLimits limits;aster_net_limits_init(&limits);limits.requests=1;limits.poll_interval_ns=1;
    OK(aster_network_configure(a,&t,&limits));
    OK(send_request(a,one,ASTER_HTTP_GET,NULL));CHECK(s.close_header && s.opens==s.closes);
    OK(aster_http_set_idle_timeout(a,100));
    OK(send_request(a,one,ASTER_HTTP_GET,NULL));CHECK(!s.close_header && s.opens==2 && s.closes==1);
    OK(send_request(a,"http://ONE.test:8080/b",ASTER_HTTP_GET,NULL));CHECK(s.opens==2);
    s.stale_at_checkout=true;OK(send_request(a,one,ASTER_HTTP_GET,NULL));CHECK(s.opens==3);
    s.idle_data=true;OK(send_request(a,one,ASTER_HTTP_GET,NULL));CHECK(s.opens==4);
    unsigned writes=s.writes;
    s.drop_after_write=true;OK(send_request(a,one,ASTER_HTTP_GET,NULL));CHECK(s.opens==5 && s.writes==writes+2);
    OK(send_request(a,two,ASTER_HTTP_GET,NULL));CHECK(s.opens==6 && s.opens-s.closes==1);
    OK(send_request(a,"http://two.test:8081/",ASTER_HTTP_GET,NULL));CHECK(s.opens==7);
    now+=100;OK(aster_pump(a,4,NULL));CHECK(s.opens==s.closes && !aster_network_stats(a).connections);
    s.reply="HTTP/1.1 204 No Content\r\n\r\n";
    OK(send_request(a,two,ASTER_HTTP_HEAD,NULL));OK(send_request(a,two,ASTER_HTTP_HEAD,NULL));CHECK(s.opens==8);
    s.reply="HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
    OK(send_request(a,two,ASTER_HTTP_GET,NULL));CHECK(s.opens==s.closes);
    s.reply="HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n ";
    OK(send_request(a,two,ASTER_HTTP_GET,NULL));CHECK(s.opens==s.closes);
    s.reply=ok;
    OK(send_request(a,two,ASTER_HTTP_GET,NULL));
    s.drop_after_write=true;writes=s.writes;
    CHECK(send_request(a,two,ASTER_HTTP_POST,NULL)!=ASTER_OK);CHECK(s.writes==writes+1 && s.close_header && s.opens==s.closes);
    WebCookieRequest web={.document_url="https://catalog.example/",.credentials=COOKIE_INCLUDE};
    OK(send_request(a,one,ASTER_HTTP_GET,&web));unsigned opens=s.opens;
    OK(send_request(a,one,ASTER_HTTP_GET,&web));CHECK(s.opens==opens);
    web.credentials=COOKIE_OMIT;OK(send_request(a,one,ASTER_HTTP_GET,&web));CHECK(s.opens==++opens);
    web.document_url="https://another.example/";OK(send_request(a,one,ASTER_HTTP_GET,&web));CHECK(s.opens==++opens);
    OK(send_request(a,one,ASTER_HTTP_GET,NULL));CHECK(s.opens==++opens);
    OK(aster_http_set_idle_timeout(a,0));CHECK(s.opens==s.closes);
    OK(aster_http_set_idle_timeout(a,100));OK(send_request(a,two,ASTER_HTTP_GET,NULL));
    OK(aster_destroy(a));CHECK(s.opens==s.closes && !memory.blocks);
    pending_partitions();
    puts("HTTP/1.1 persistence, partition, stale reconnect, capacity, expiry and shutdown passed");
    return 0;
}
