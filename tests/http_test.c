/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/net.h"
#include "internal.h"
#include "test_memory.h"
#include "../src/net/cookies.h"
typedef struct {const char *reply;size_t length,chunk,opened,closed;unsigned read_ticks;uint64_t last_read_tick;char sent[2048];size_t sent_size;bool wait,fail_start,close_on_start;} Server;
typedef struct {Aster *owner;Server *server;size_t offset;} Connection;
static uint64_t now;
static Aster *wake_owner;
static uint64_t now_ns(void *unused){(void)unused;return now;}
static void wake(void *unused)
{(void)unused;if(wake_owner){CHECK(aster_pump(wake_owner,1,NULL)==ASTER_BUSY);CHECK(aster_destroy(wake_owner)==ASTER_BUSY);}}
static AsterStatus start(void *context,Aster *a,const char *host,uint16_t port,void **out)
{
    Server *server=context;CHECK(!strcmp(host,"example.test") && port==8080);*out=NULL;
    CHECK(aster_pump(a,1,NULL)==ASTER_BUSY);
    if(server->fail_start)return ASTER_IO;
    Connection *c=aster_allocate(a,sizeof(*c));if(!c)return ASTER_NOMEM;
    *c=(Connection){.owner=a,.server=server};*out=c;++server->opened;
    if(server->close_on_start)aster_close(a);
    return ASTER_OK;
}
static AsterStatus poll_connection(void *context,void *opaque)
{(void)opaque;return ((Server *)context)->wait?ASTER_BUSY:ASTER_OK;}
static AsterStatus read_connection(void *context,void *opaque,void *data,size_t capacity,size_t *received)
{
    Server *server=context;Connection *c=opaque;*received=0;
    if(server->last_read_tick!=now){++server->read_ticks;server->last_read_tick=now;}
    if(c->offset==server->length)return ASTER_EOF;
    size_t count=server->length-c->offset;if(count>capacity)count=capacity;if(count>server->chunk)count=server->chunk;
    memcpy(data,server->reply+c->offset,count);c->offset+=count;*received=count;return ASTER_OK;
}
static AsterStatus write_connection(void *context,void *opaque,const void *data,size_t length,size_t *sent)
{
    (void)opaque;Server *server=context;*sent=length>7?7:length;
    CHECK(server->sent_size+*sent<sizeof(server->sent));memcpy(server->sent+server->sent_size,data,*sent);server->sent_size+=*sent;
    server->sent[server->sent_size]=0;return ASTER_OK;
}
static void close_connection(void *context,void *opaque)
{Server *server=context;Connection *c=opaque;++server->closed;aster_free(c->owner,c);}
static Aster *instance(TestMemory *m,Server *server,size_t body_limit)
{
    Aster *a=test_instance(m);a->config.platform.now_ns=now_ns;a->config.platform.wake=wake;
    AsterNetTransport transport={server,start,poll_connection,read_connection,write_connection,close_connection,NULL};
    AsterNetLimits limits;aster_net_limits_init(&limits);limits.response_bytes=body_limit;limits.poll_interval_ns=1;limits.timeout_ns=100000;
    OK(aster_network_configure(a,&transport,&limits));wake_owner=a;return a;
}
typedef struct {size_t calls,length;AsterStatus status;unsigned code;char body[256],reason[64],url[128];size_t headers;bool close;} Result;
static void completed(Aster *a,const AsterHttpResult *r,void *context)
{
    Result *out=context;++out->calls;out->status=r->status;out->code=r->http_status;out->length=r->body_length;out->headers=r->header_count;
    CHECK(out->length<sizeof(out->body));if(r->body_length)memcpy(out->body,r->body,r->body_length);out->body[r->body_length]=0;
    CHECK(strlen(r->status_text)<sizeof(out->reason));strcpy(out->reason,r->status_text);CHECK(strlen(r->url)<sizeof(out->url));strcpy(out->url,r->url);
    for(size_t i=0;i<r->header_count;++i)CHECK(*r->headers[i].name && r->headers[i].value);
    if(out->close)aster_close(a);
}
static uint64_t request(Aster *a,Result *result,AsterHttpMethod method)
{
    AsterHttpRequest request={.url="http://example.test:8080/hello?q=1#ignored",.method=method};uint64_t id;
    if(method==ASTER_HTTP_POST){request.body="abc";request.body_length=3;}
    OK(aster_http_start(a,&request,completed,result,&id));return id;
}
static void run(Aster *a,Result *result)
{
    for(unsigned i=0;i<2000 && !result->calls;++i){++now;AsterStatus status=aster_pump(a,1,NULL);CHECK(status==ASTER_OK || (result->close && status==ASTER_CLOSED));}
    CHECK(result->calls==1);wake_owner=NULL;
}
static void check_response(const char *reply,size_t chunk,AsterHttpMethod method,AsterStatus status,const char *body,unsigned code)
{
    TestMemory memory={0};Server server={.reply=reply,.length=strlen(reply),.chunk=chunk};Aster *a=instance(&memory,&server,128);
    size_t base=aster_memory_stats(a).live_bytes;Result result={0};request(a,&result,method);run(a,&result);
    CHECK(result.status==status && !strcmp(result.body,body));if(status==ASTER_OK)CHECK(result.code==code);
    CHECK(!strcmp(result.url,"http://example.test:8080/hello?q=1#ignored"));
    CHECK(strstr(server.sent,"/hello?q=1 HTTP/1.1\r\nHost: example.test:8080\r\n") && !strstr(server.sent,"#ignored"));
    CHECK(!strstr(server.sent,"\r\nUser-Agent: "));
    CHECK(!strstr(server.sent,"\r\nUser-Agent:")); /* Raw HTTP has no implicit Web identity. */
    if(method==ASTER_HTTP_POST)CHECK(strstr(server.sent,"Content-Length: 3\r\n") && strstr(server.sent,"\r\n\r\nabc"));
    CHECK(server.opened==1 && server.closed==1 && !aster_network_stats(a).requests && !aster_network_stats(a).connections);
    CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
}
static void errors(void)
{
    TestMemory m={0};Server server={.reply="HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n",.chunk=4096,.wait=true};server.length=strlen(server.reply);
    Aster *a=instance(&m,&server,128);size_t base=aster_memory_stats(a).live_bytes;Result result={0};uint64_t id=request(a,&result,ASTER_HTTP_GET);
    CHECK(aster_http_cancel(a,id));run(a,&result);CHECK(result.status==ASTER_CANCELLED && !aster_http_cancel(a,id));CHECK(aster_memory_stats(a).live_bytes==base);
    result=(Result){0};wake_owner=a;request(a,&result,ASTER_HTTP_GET);now+=100001;run(a,&result);CHECK(result.status==ASTER_TIMEOUT);
    server.wait=false;server.fail_start=true;AsterHttpRequest q={.url="http://example.test:8080/"};
    CHECK(aster_http_start(a,&q,completed,&result,&id)==ASTER_IO);CHECK(aster_memory_stats(a).live_bytes==base);server.fail_start=false;
    const char *bad[]={"http://example.test:8080/\r\nX:x","http://user@example.test:8080/","http://example.test:0/","http://example.test:/"};
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);++i){q.url=bad[i];CHECK(aster_http_start(a,&q,completed,&result,&id)==ASTER_INVALID);}
    q.url="https://example.test:8080/";CHECK(aster_http_start(a,&q,completed,&result,&id)==(TLS_ENABLE?ASTER_DENIED:ASTER_UNSUPPORTED));
    q.url="http://example.test:8080/";AsterHttpHeader injection={"X-Header","good\r\nInjected: bad"};q.headers=&injection;q.header_count=1;
    CHECK(aster_http_start(a,&q,completed,&result,&id)==ASTER_INVALID);injection=(AsterHttpHeader){"Content-Length","1"};CHECK(aster_http_start(a,&q,completed,&result,&id)==ASTER_INVALID);
    OK(aster_destroy(a));wake_owner=NULL;CHECK(!m.blocks);
}
static void user_agent_override(void)
{
    const char reply[]="HTTP/1.1 204 No Content\r\n\r\n";
    TestMemory memory={0};
    Server server={.reply=reply,.length=sizeof(reply)-1,.chunk=4096};
    Aster *a=instance(&memory,&server,128);
    const AsterHttpHeader header={"uSeR-aGeNt","DeviceTest/1"};
    AsterHttpRequest req={.url="http://example.test:8080/"};
    WebCookieRequest web={.credentials=COOKIE_OMIT};
    Result result={0};
    uint64_t id;
    OK(net_web_http_start(a,&req,&web,completed,&result,&id));
    run(a,&result);
    char expected[150];
    snprintf(expected,sizeof(expected),"\r\nUser-Agent: %s\r\n",aster_user_agent(a));
    CHECK(result.status==ASTER_OK && strstr(server.sent,expected));
    server.sent_size=0;
    req.headers=&header;
    req.header_count=1;
    result=(Result){0};
    OK(net_web_http_start(a,&req,&web,completed,&result,&id));
    run(a,&result);
    CHECK(result.status==ASTER_OK && strstr(server.sent,"\r\nuSeR-aGeNt: DeviceTest/1\r\n"));
    CHECK(!strstr(server.sent,"\r\nUser-Agent: ") && !strstr(server.sent,aster_user_agent(a)));
    OK(aster_destroy(a));
    CHECK(!memory.blocks);
}
static void cancel_ready(void)
{
    TestMemory m={0};const char *reply="HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nabc";
    Server server={.reply=reply,.length=strlen(reply),.chunk=4096};Aster *a=instance(&m,&server,128);Result result={0};uint64_t id=request(a,&result,ASTER_HTTP_GET);
    for(unsigned i=0;i<200 && !a->deferred_head;++i){++now;OK(aster_pump(a,1,NULL));}
    CHECK(a->deferred_head && !result.calls);CHECK(aster_http_cancel(a,id));run(a,&result);CHECK(result.status==ASTER_CANCELLED && !result.length);
    result=(Result){.close=true};wake_owner=a;request(a,&result,ASTER_HTTP_GET);run(a,&result);OK(aster_destroy(a));CHECK(!m.blocks);
}
static void limits_and_shutdown(void)
{
    TestMemory m={0};Server server={.reply="HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n",.chunk=4096,.wait=true};server.length=strlen(server.reply);
    Aster *a=test_instance(&m);a->config.platform.now_ns=now_ns;
    AsterNetTransport t={&server,start,poll_connection,read_connection,write_connection,close_connection,NULL};AsterNetLimits limits;aster_net_limits_init(&limits);limits.requests=1;
    a->config.policy.network=false;CHECK(aster_network_configure(a,&t,&limits)==ASTER_DENIED);a->config.policy.network=true;
    OK(aster_network_configure(a,&t,&limits));CHECK(aster_network_configure(a,&t,&limits)==ASTER_BUSY);
    Result first={0},second={0};request(a,&first,ASTER_HTTP_GET);AsterHttpRequest q={.url="http://example.test:8080/"};uint64_t id;
    CHECK(aster_http_start(a,&q,completed,&second,&id)==ASTER_BUSY);
    aster_close(a);CHECK(!first.calls && !second.calls && server.opened==server.closed);OK(aster_destroy(a));CHECK(!m.blocks);
    server=(Server){.reply="",.close_on_start=true};a=instance(&m,&server,128);
    CHECK(aster_http_start(a,&q,completed,&first,&id)==ASTER_CLOSED);wake_owner=NULL;OK(aster_destroy(a));CHECK(!m.blocks && server.opened==server.closed);
}
static void allocation_failures(void)
{
    for(size_t offset=1;offset<=20;++offset){
        TestMemory m={0};Server server={.reply="HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nabc",.chunk=4096};server.length=strlen(server.reply);
        Aster *a=instance(&m,&server,128);Result result={0};m.fail_at=m.calls+offset;AsterHttpRequest q={.url="http://example.test:8080/"};uint64_t id;
        AsterStatus status=aster_http_start(a,&q,completed,&result,&id);
        CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        if(status==ASTER_OK){run(a,&result);CHECK(result.status==ASTER_OK || result.status==ASTER_NOMEM);}
        m.fail_at=0;wake_owner=NULL;OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes && server.opened==server.closed);
    }
}
static void large_received(Aster *a,const AsterHttpResult *result,void *opaque)
{
    (void)a;
    CHECK(result->status==ASTER_OK && result->body_length==192*1024);
    const unsigned char *bytes=result->body;
    for(size_t i=0;i<result->body_length;i++)CHECK(bytes[i]==(unsigned char)i);
    *(bool *)opaque=true;
}

static void ready_body_read_ticks(void)
{
    const size_t body=192*1024;
    char *reply=malloc(body+64);CHECK(reply);
    int header=snprintf(reply,64,"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n\r\n",body);
    CHECK(header>0 && header<64);
    for(size_t i=0;i<body;i++)reply[header+i]=(char)(unsigned char)i;
    Server server={.reply=reply,.length=(size_t)header+body,.chunk=4096};
    TestMemory memory={0};Aster *a=instance(&memory,&server,body);
    AsterHttpRequest req={.url="http://example.test:8080/large",.timeout_ns=UINT64_C(120000000000)};
    uint64_t id=0;bool done=false;
    OK(aster_http_start(a,&req,large_received,&done,&id));
    /* The transport already has the entire response. The clock models a busy
     * embedding which services the network once per 100 ms. */
    for(unsigned i=0;i<200 && !done;++i){now+=UINT64_C(100000000);OK(aster_pump(a,1,NULL));}
    CHECK(done);
    printf("192 KiB ready response: %u receive ticks\n",server.read_ticks);
    CHECK(server.read_ticks>1 && server.read_ticks<=8);
    wake_owner=NULL;aster_close(a);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);free(reply);
}

int main(void)
{
    ready_body_read_ticks();
    CHECK(aster_network_compiled() && aster_http_compiled() && aster_tls_compiled()==(TLS_ENABLE!=0) && aster_websocket_compiled()==(WEBSOCKET_ENABLE!=0));
    for(size_t chunk=1;chunk<=17;++chunk){
        check_response("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nX-One: value\r\n\r\nhello",chunk,ASTER_HTTP_GET,ASTER_OK,"hello",200);
        check_response("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 Fine\r\nTransfer-Encoding: chunked\r\n\r\n2\r\nhi\r\n3\r\nall\r\n0\r\nX-Trailer: yes\r\n\r\n",chunk,ASTER_HTTP_POST,ASTER_OK,"hiall",200);
        check_response("HTTP/1.0 200 OK\r\n\r\nEOF body",chunk,ASTER_HTTP_GET,ASTER_OK,"EOF body",200);
    }
    check_response("HTTP/1.1 200 OK\r\nContent-Length: 99999\r\n\r\n",4096,ASTER_HTTP_HEAD,ASTER_OK,"",200);
    check_response("HTTP/1.1 204 No Content\r\n\r\n",4096,ASTER_HTTP_GET,ASTER_OK,"",204);
    check_response("HTTP/1.1 404 Missing\r\nContent-Length: 0\r\n\r\n",4096,ASTER_HTTP_GET,ASTER_OK,"",404);
    check_response("HTTP/1.1 200 OK\r\nContent-Length: 99999\r\n\r\n",4096,ASTER_HTTP_GET,ASTER_LIMIT,"",0);
    check_response("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhi",4096,ASTER_HTTP_GET,ASTER_CORRUPT,"",0);
    check_response("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nContent-Length: 6\r\n\r\nhello!",4096,ASTER_HTTP_GET,ASTER_CORRUPT,"",0);
    check_response("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nZ\r\n",4096,ASTER_HTTP_GET,ASTER_CORRUPT,"",0);
    user_agent_override();
    errors();cancel_ready();limits_and_shutdown();allocation_failures();puts("HTTP native: incremental framing, bounded I/O, cancellation, timeout, reentry and allocation failures passed");return 0;
}
