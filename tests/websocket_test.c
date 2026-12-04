/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/websocket.h"
#include "ws_internal.h"
#include "test_memory.h"
typedef struct {unsigned char reply[8192],sent[8192];size_t reply_length,sent_length,chunk,opened,closed,random_calls;bool blocked,eof,hold_http;Aster *owner;} Server;
typedef struct {Server *server;size_t received;bool http;} Connection;
static uint64_t now;
static Server *random_server;
static uint64_t clock_ns(void *p){(void)p;return now;}
static AsterStatus random_bytes(void *p,void *data,size_t n)
{
    (void)p;CHECK(n==4 || n==16);++random_server->random_calls;
    if(n==16)memcpy(data,"the sample nonce",16);else memset(data,(int)(random_server->random_calls&255),n);return ASTER_OK;
}
static AsterStatus start_connection(void *context,Aster *a,const char *host,uint16_t port,void **out)
{
    Server *s=context;CHECK(!strcmp(host,"example.test") && (port==8080 || port==8081));CHECK(aster_pump(a,1,NULL)==ASTER_BUSY);
    Connection *c=aster_allocate(a,sizeof(*c));*out=c;if(!c)return ASTER_NOMEM;*c=(Connection){s,0,port==8081};++s->opened;return ASTER_OK;
}
static AsterStatus poll_connection(void *p,void *c){(void)p;(void)c;return ASTER_OK;}
static AsterStatus read_connection(void *p,void *opaque,void *data,size_t size,size_t *count)
{
    Server *s=p;Connection *c=opaque;*count=0;
    if(c->http){const char *reply="HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nhi";size_t n=strlen(reply)-c->received;
        if(s->hold_http)return ASTER_BUSY;if(!n)return ASTER_EOF;if(n>size)n=size;if(n>s->chunk)n=s->chunk;
        memcpy(data,reply+c->received,n);c->received+=n;*count=n;return ASTER_OK;}
    if(c->received==s->reply_length)return s->eof?ASTER_EOF:ASTER_BUSY;
    size_t n=s->reply_length-c->received;if(n>s->chunk)n=s->chunk;if(n>size)n=size;
    memcpy(data,s->reply+c->received,n);c->received+=n;*count=n;return ASTER_OK;
}
static AsterStatus write_connection(void *p,void *opaque,const void *data,size_t n,size_t *count)
{
    (void)opaque;Server *s=p;*count=0;if(s->blocked)return ASTER_BUSY;
    if(n>7)n=7;CHECK(n<=sizeof(s->sent)-s->sent_length);memcpy(s->sent+s->sent_length,data,n);s->sent_length+=n;*count=n;return ASTER_OK;
}
static void close_connection(void *p,void *c){Server *s=p;++s->closed;aster_free(s->owner,c);}
static void response(Server *s,const void *frames,size_t n,const char *header)
{
    const char *valid="HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: keep-alive, Upgrade\r\nSec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n\r\n";
    if(!header)header=valid;size_t size=strlen(header);CHECK(size+n<=sizeof(s->reply));memcpy(s->reply,header,size);if(n)memcpy(s->reply+size,frames,n);s->reply_length=size+n;
}
static Aster *instance(TestMemory *m,Server *s)
{
    Aster *a=test_instance(m);s->owner=a;random_server=s;a->config.platform.random_bytes=random_bytes;a->config.platform.now_ns=clock_ns;
    AsterNetTransport t={s,start_connection,poll_connection,read_connection,write_connection,close_connection,NULL};
    AsterNetLimits l;aster_net_limits_init(&l);l.poll_interval_ns=1;l.timeout_ns=10000;OK(aster_network_configure(a,&t,&l));return a;
}
typedef struct {unsigned opens,messages,errors,closes;AsterStatus status;uint16_t code;bool clean,binary,abort_open,close_app,forget_message;char body[256];size_t bytes;} Result;
static void event(Aster *a,const AsterWebSocketEvent *e,void *context)
{
    Result *r=context;
    if(e->type==ASTER_WS_EVENT_OPEN){++r->opens;if(r->abort_open)CHECK(aster_websocket_abort(a,e->id));}
    if(e->type==ASTER_WS_EVENT_MESSAGE){++r->messages;CHECK(r->bytes+e->length<sizeof(r->body));if(e->length)memcpy(r->body+r->bytes,e->data,e->length);r->bytes+=e->length;r->binary=e->binary;
        if(r->forget_message){net_websocket_forget(a,e->id);CHECK(!memcmp(e->data,"hello",5));}}
    if(e->type==ASTER_WS_EVENT_ERROR){++r->errors;r->status=e->status;}
    if(e->type==ASTER_WS_EVENT_CLOSE){++r->closes;r->status=e->status;r->code=e->close_code;r->clean=e->was_clean;if(r->close_app)aster_close(a);}
}
static uint64_t connect_ws(Aster *a,Result *r)
{AsterWebSocketConfig c={.url="ws://example.test:8080/test",.close_timeout_ns=100};uint64_t id;OK(aster_websocket_connect(a,&c,event,r,&id));return id;}
static void drive(Aster *a,Result *r)
{for(unsigned i=0;i<20000 && !r->closes && !a->closed;++i){++now;OK(aster_pump(a,1,NULL));}CHECK(r->closes==1);}
static void sample(const void *frames,size_t n,size_t chunk,AsterStatus expected,const char *body)
{
    TestMemory m={0};Server s={.chunk=chunk};response(&s,frames,n,NULL);Aster *a=instance(&m,&s);size_t base=aster_memory_stats(a).live_bytes;Result r={0};uint64_t id=connect_ws(a,&r);drive(a,&r);
    CHECK(r.opens==1 && r.status==expected && r.errors==(expected!=ASTER_OK));
    CHECK(r.bytes==strlen(body) && !memcmp(r.body,body,r.bytes));CHECK(aster_websocket_state(a,id)==ASTER_WS_CLOSED);
    CHECK(s.opened==s.closed && aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
}
static void malformed(void)
{
    const unsigned char *bad[]={
        (const unsigned char *)"\xc1\x00", /* RSV */
        (const unsigned char *)"\x81\x80", /* server mask */
        (const unsigned char *)"\x83\x00", /* opcode */
        (const unsigned char *)"\x80\x00", /* unexpected continuation */
        (const unsigned char *)"\x09\x00", /* fragmented ping */
        (const unsigned char *)"\x81\x7e\x00\x01x", /* nonminimal length */
        (const unsigned char *)"\x81\x02\xc0\x80", /* overlong UTF8 */
        (const unsigned char *)"\x88\x01x", /* bad close size */
        (const unsigned char *)"\x88\x02\x03\xed" /* forbidden close 1005 */};
    const size_t sizes[]={2,2,2,2,2,5,4,3,4};
    for(size_t i=0;i<sizeof(sizes)/sizeof(*sizes);++i)sample(bad[i],sizes[i],1,ASTER_CORRUPT,"");
    const unsigned char large[]={0x82,127,0,0,0,0,0,16,0,0};sample(large,sizeof(large),3,ASTER_LIMIT,"");
}
static void pressure_and_callbacks(void)
{
    TestMemory m={0};Server s={.chunk=4096};response(&s,NULL,0,NULL);Aster *a=instance(&m,&s);size_t base=aster_memory_stats(a).live_bytes;Result r={0};
    AsterWebSocketConfig c={.url="ws://example.test:8080/",.send_limit=4,.queued_messages=2,.close_timeout_ns=100};uint64_t id;OK(aster_websocket_connect(a,&c,event,&r,&id));
    while(!r.opens){++now;OK(aster_pump(a,1,NULL));}s.blocked=true;
    OK(aster_websocket_send(a,id,false,"abcd",4));CHECK(aster_websocket_buffered_amount(a,id)==4);
    CHECK(aster_websocket_send(a,id,false,"x",1)==ASTER_LIMIT);CHECK(aster_websocket_send(a,id,false,"\xff",1)==ASTER_LIMIT);
    CHECK(aster_websocket_close(a,id,1005,NULL,0)==ASTER_INVALID);OK(aster_websocket_close(a,id,1000,"bye",3));
    drive(a,&r);CHECK(r.status==ASTER_TIMEOUT && !r.clean);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.blocks);
    s=(Server){.chunk=4096};response(&s,NULL,0,NULL);a=instance(&m,&s);r=(Result){.abort_open=true};connect_ws(a,&r);drive(a,&r);CHECK(r.status==ASTER_CANCELLED);OK(aster_destroy(a));CHECK(!m.blocks);
    static const unsigned char message[]={0x81,5,'h','e','l','l','o'};s=(Server){.chunk=4096};response(&s,message,sizeof(message),NULL);a=instance(&m,&s);base=aster_memory_stats(a).live_bytes;r=(Result){.forget_message=true};connect_ws(a,&r);
    for(unsigned i=0;i<1000 && !r.messages;++i){++now;OK(aster_pump(a,1,NULL));}CHECK(r.messages==1 && !r.closes && aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.blocks);
}
static void failures(void)
{
    static const unsigned char frames[]={0x81,5,'h','e','l','l','o',0x88,2,3,232};
    for(size_t offset=1;offset<=64;++offset){TestMemory m={0};Server s={.chunk=3};response(&s,frames,sizeof(frames),NULL);Aster *a=instance(&m,&s);size_t base=aster_memory_stats(a).live_bytes;
        Result r={0};AsterWebSocketConfig c={.url="ws://example.test:8080/",.close_timeout_ns=100};uint64_t id;m.fail_at=m.calls+offset;
        AsterStatus st=aster_websocket_connect(a,&c,event,&r,&id);CHECK(st==ASTER_OK || st==ASTER_NOMEM);
        if(st==ASTER_OK){drive(a,&r);CHECK(r.status==ASTER_OK || r.status==ASTER_NOMEM);}
        m.fail_at=0;CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);}
    TestMemory m={0};Server s={.chunk=4};response(&s,NULL,0,"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: wrong\r\n\r\n");Aster *a=instance(&m,&s);Result r={0};connect_ws(a,&r);drive(a,&r);CHECK(!r.opens && r.status==ASTER_CORRUPT);OK(aster_destroy(a));CHECK(!m.blocks);
}

#if HTTP_ENABLE
static void http_result(Aster *a,const AsterHttpResult *r,void *context)
{(void)a;CHECK(r->status==ASTER_OK && r->http_status==200 && r->body_length==2 && !memcmp(r->body,"hi",2));++*(unsigned *)context;}
static void coexist(void)
{
    /* Either protocol may become idle first without stopping the other timer. */
    for(unsigned order=0;order<2;++order){
        TestMemory m={0};Server s={.chunk=4096,.hold_http=order==1};response(&s,NULL,0,NULL);
        Aster *a=instance(&m,&s);size_t base=aster_memory_stats(a).live_bytes;Result r={0};uint64_t ws=connect_ws(a,&r);
        unsigned completed=0;uint64_t http=0;AsterHttpRequest request={.url="http://example.test:8081/"};
        OK(aster_http_start(a,&request,http_result,&completed,&http));CHECK(ws!=http && aster_network_stats(a).requests==2);
        if(order==0){
            for(unsigned i=0;i<1000 && (!completed || !r.opens);++i){++now;OK(aster_pump(a,1,NULL));}
            CHECK(completed==1 && r.opens==1 && aster_network_stats(a).requests==1);
        }
        const unsigned char close[]={0x88,2,3,232};response(&s,close,sizeof(close),NULL);drive(a,&r);CHECK(r.status==ASTER_OK);
        if(order==1){CHECK(!completed && aster_network_stats(a).requests==1);s.hold_http=false;
            for(unsigned i=0;i<1000 && !completed;++i){++now;OK(aster_pump(a,1,NULL));}CHECK(completed==1);}
        CHECK(aster_memory_stats(a).live_bytes==base && s.opened==s.closed);OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
    }
}
#endif
static void multiple(void)
{
    TestMemory m={0};Server s={.chunk=4096};const unsigned char close[]={0x88,2,3,232};response(&s,close,sizeof(close),NULL);
    Aster *a=instance(&m,&s);size_t base=aster_memory_stats(a).live_bytes;Result r[4]={{0}};
    for(unsigned i=0;i<4;++i)connect_ws(a,&r[i]);
    AsterWebSocketConfig config={.url="ws://example.test:8080/"};uint64_t id;
    CHECK(aster_websocket_connect(a,&config,event,&r[0],&id)==ASTER_LIMIT);
    for(unsigned i=0;i<4;++i)drive(a,&r[i]);
    CHECK(aster_memory_stats(a).live_bytes==base && s.opened==s.closed);OK(aster_destroy(a));CHECK(!m.blocks);
}

int main(void)
{
#if !HTTP_ENABLE
    CHECK(net_http_watch_headers(NULL,0,NULL,NULL)==ASTER_UNSUPPORTED);
#endif
    CHECK(aster_websocket_compiled());char accept[29];ws_accept_key("dGhlIHNhbXBsZSBub25jZQ==",accept);CHECK(!strcmp(accept,"s3pPLMBiTxaQ9kYGzzhZRbK+xOo="));
    static const unsigned char fragmented[]={0x01,2,'h','e',0x89,1,'p',0x80,3,'l','l','o',0x88,2,3,232};
    static const unsigned char unicode[]={0x01,1,0xe4,0x80,2,0xb8,0xad,0x88,2,3,232};
    for(size_t chunk=1;chunk<=17;++chunk){sample(fragmented,sizeof(fragmented),chunk,ASTER_OK,"hello");sample(unicode,sizeof(unicode),chunk,ASTER_OK,"\xe4\xb8\xad");}
    malformed();pressure_and_callbacks();failures();multiple();
#if HTTP_ENABLE
    coexist();
#endif
    puts("PASS: WebSocket short reads, fragments/control/UTF8, malformed frames, bounded sends, callback forget/abort, 64 allocation failures");return 0;
}
