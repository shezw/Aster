/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "test_memory.h"
typedef enum {KEEP, CANCEL, FORGET, CLOSE_INSTANCE} Action;
typedef struct Fixture Fixture;
typedef struct {Fixture *fixture;size_t offset;} Connection;
struct Fixture {
    TestMemory memory;Aster *owner;const char *wire;
    size_t length,chunk,gate,opened,closed,base,heads,completions,body_length;
    size_t expected_fields;unsigned code;uint64_t now,id;AsterStatus status;Action action;
    char order[4],body[1024];size_t order_length;
    bool hook_checked;
};
static uint64_t clock_ns(void *context)
{TestMemory *m=context;Fixture *f=(Fixture *)m;return f->now;}
static void complete(Aster *,const AsterHttpResult *,void *);
static void headers(Aster *,const AsterHttpResult *,void *);
static AsterStatus start(void *context,Aster *a,const char *host,uint16_t port,void **out)
{
    Fixture *f=context;CHECK(!strcmp(host,"example.test") && port==8080);
    Connection *c=aster_allocate(a,sizeof(*c));*out=c;if(!c)return ASTER_NOMEM;
    *c=(Connection){f,0};++f->opened;return ASTER_OK;
}
static AsterStatus poll_connection(void *context,void *opaque)
{
    (void)opaque;Fixture *f=context;
    CHECK(net_http_watch_headers(f->owner,f->id,headers,f)==ASTER_BUSY);f->hook_checked=true;
    return ASTER_OK;
}
static AsterStatus read_connection(void *context,void *opaque,void *data,size_t capacity,size_t *count)
{
    Fixture *f=context;Connection *c=opaque;*count=0;
    if(c->offset>=f->gate)return ASTER_BUSY;
    if(c->offset==f->length)return ASTER_EOF;
    size_t n=f->length-c->offset;if(n>capacity)n=capacity;if(n>f->chunk)n=f->chunk;
    if(n>f->gate-c->offset)n=f->gate-c->offset;
    memcpy(data,f->wire+c->offset,n);c->offset+=n;*count=n;return ASTER_OK;
}
static AsterStatus write_connection(void *context,void *opaque,const void *data,size_t length,size_t *count)
{(void)context;(void)opaque;(void)data;*count=length>7?7:length;return ASTER_OK;}
static void close_connection(void *context,void *opaque)
{Fixture *f=context;++f->closed;aster_free(f->owner,opaque);}
static void record(Fixture *f,char c)
{CHECK(f->order_length+1<sizeof(f->order));f->order[f->order_length++]=c;}
static void headers(Aster *a,const AsterHttpResult *r,void *context)
{
    Fixture *f=context;record(f,'H');++f->heads;
    CHECK(r->request_id==f->id && r->status==ASTER_OK && !r->body && !r->body_length);
    CHECK(r->http_status==200 && !strcmp(r->status_text,"Fine"));
    CHECK(r->header_count==f->expected_fields && !strcmp(r->headers[0].name,"x-value") && !strcmp(r->headers[0].value,"alpha"));
    CHECK(!strcmp(r->url,"http://example.test:8080/"));
    CHECK(net_http_watch_headers(a,f->id,headers,f)==ASTER_BUSY);
    CHECK(aster_pump(a,1,NULL)==ASTER_BUSY && aster_destroy(a)==ASTER_BUSY);
    if(f->action==CANCEL)CHECK(aster_http_cancel(a,f->id));
    else if(f->action==FORGET){
        net_http_forget(a,f->id);net_http_forget(a,f->id);
        CHECK(!aster_http_cancel(a,f->id));
        CHECK(net_http_watch_headers(a,f->id,headers,f)==ASTER_NOT_FOUND);
    }else if(f->action==CLOSE_INSTANCE)aster_close(a);
    /* Cancellation/forget/close must not invalidate callback-borrowed data. */
    CHECK(!strcmp(r->headers[0].value,"alpha") && !strcmp(r->status_text,"Fine"));
}
static void complete(Aster *a,const AsterHttpResult *r,void *context)
{
    Fixture *f=context;(void)a;record(f,'C');++f->completions;f->status=r->status;f->code=r->http_status;
    f->body_length=r->body_length;CHECK(f->body_length<sizeof(f->body));
    if(r->body_length)memcpy(f->body,r->body,r->body_length);
    if(r->status==ASTER_OK){CHECK(r->header_count==f->expected_fields);CHECK(!strcmp(r->headers[0].name,"x-value") && !strcmp(r->headers[0].value,"alpha"));}
}
static void setup(Fixture *f,const char *wire,size_t chunk,size_t gate)
{
    *f=(Fixture){.expected_fields=2,.wire=wire,.length=strlen(wire),.chunk=chunk,.gate=gate};
    f->owner=test_instance(&f->memory);f->owner->config.platform.now_ns=clock_ns;
    AsterNetTransport t={f,start,poll_connection,read_connection,write_connection,close_connection,NULL};
    AsterNetLimits l;aster_net_limits_init(&l);l.poll_interval_ns=1;l.timeout_ns=10000;l.response_bytes=1024;
    OK(aster_network_configure(f->owner,&t,&l));f->base=aster_memory_stats(f->owner).live_bytes;
}
static AsterStatus launch(Fixture *f)
{
    AsterHttpRequest request={.url="http://example.test:8080/"};
    AsterStatus st=aster_http_start(f->owner,&request,complete,f,&f->id);
    if(st==ASTER_OK){size_t calls=f->memory.calls;OK(net_http_watch_headers(f->owner,f->id,headers,f));CHECK(calls==f->memory.calls);}
    return st;
}
static void step(Fixture *f)
{++f->now;AsterStatus st=aster_pump(f->owner,1,NULL);CHECK(st==ASTER_OK || (f->owner->closed && st==ASTER_CLOSED));}
static void until_heads(Fixture *f)
{for(unsigned i=0;i<2000 && !f->heads;++i)step(f);CHECK(f->heads==1 && !f->completions);}
static void until_complete(Fixture *f)
{for(unsigned i=0;i<4000 && !f->completions;++i)step(f);CHECK(f->completions==1);}
static void queued_heads(Fixture *f)
{
    NetSystem *s=f->owner->network;
    for(unsigned i=0;i<2000 && !s->requests->headers_delivery.queued_in;++i)step(f);
    CHECK(s->requests->headers_delivery.queued_in && !f->heads && !f->completions);
}
static void teardown(Fixture *f)
{
    CHECK(!aster_network_stats(f->owner).requests && !aster_network_stats(f->owner).connections);
    if(!f->owner->closed)CHECK(aster_memory_stats(f->owner).live_bytes==f->base);
    CHECK(f->opened==f->closed);OK(aster_destroy(f->owner));CHECK(!f->memory.bytes && !f->memory.blocks);
}
static const char normal[]="HTTP/1.1 200 Fine\r\nX-Value: alpha\r\nContent-Length: 5\r\n\r\nhello";
static size_t header_end(const char *wire)
{return (size_t)(strstr(wire,"\r\n\r\n")-wire)+4;}
static void ordered(void)
{
    for(size_t chunk=1;chunk<=17;++chunk){
        Fixture f;setup(&f,normal,chunk,header_end(normal));OK(launch(&f));
        CHECK(net_http_watch_headers(f.owner,f.id,headers,&f)==ASTER_BUSY);
        until_heads(&f);CHECK(f.hook_checked && aster_network_stats(f.owner).connections==1);
        size_t calls=f.memory.calls;
        for(unsigned i=0;i<20;++i)step(&f);
        CHECK(f.heads==1 && !f.completions && f.memory.calls==calls);
        f.gate=SIZE_MAX;until_complete(&f);CHECK(f.status==ASTER_OK && !strcmp(f.body,"hello") && !strcmp(f.order,"HC"));teardown(&f);
    }
    Fixture f;setup(&f,normal,4096,SIZE_MAX);OK(launch(&f));until_complete(&f);
    CHECK(f.status==ASTER_OK && !strcmp(f.order,"HC"));teardown(&f);
    const char interim[]="HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 103 Early Hints\r\nLink: x\r\n\r\nHTTP/1.1 200 Fine\r\nX-Value: alpha\r\nContent-Length: 5\r\n\r\nhello";
    setup(&f,interim,1,SIZE_MAX);OK(launch(&f));until_complete(&f);
    CHECK(f.heads==1 && !strcmp(f.order,"HC") && !strcmp(f.body,"hello"));teardown(&f);
    const char chunked[]="HTTP/1.1 200 Fine\r\nX-Value: alpha\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\nX-Trailer: metadata-after-headers\r\n\r\n";
    setup(&f,chunked,2,header_end(chunked));OK(launch(&f));until_heads(&f);f.gate=SIZE_MAX;until_complete(&f);
    CHECK(f.status==ASTER_OK && !strcmp(f.body,"hello"));teardown(&f);
}
static void cancel_and_release(void)
{
    for(unsigned coalesced=0;coalesced<2;++coalesced){
        for(Action action=CANCEL;action<=CLOSE_INSTANCE;++action){
            Fixture f;setup(&f,normal,4096,coalesced?SIZE_MAX:header_end(normal));f.action=action;OK(launch(&f));until_heads(&f);
            if(action==CANCEL){until_complete(&f);CHECK(f.status==ASTER_CANCELLED && !f.body_length && !strcmp(f.order,"HC"));}
            else {for(unsigned i=0;i<5;++i)step(&f);CHECK(!f.completions);}
            teardown(&f);
        }
        for(Action action=CANCEL;action<=CLOSE_INSTANCE;++action){
            Fixture f;setup(&f,normal,4096,coalesced?SIZE_MAX:header_end(normal));OK(launch(&f));queued_heads(&f);
            if(action==CANCEL){CHECK(aster_http_cancel(f.owner,f.id));until_complete(&f);CHECK(f.status==ASTER_CANCELLED && !strcmp(f.order,"C"));}
            else if(action==FORGET)net_http_forget(f.owner,f.id);
            else aster_close(f.owner);
            for(unsigned i=0;i<5;++i)step(&f);CHECK(!f.heads);teardown(&f);
        }
    }
}
static void response_field_limit(void)
{
    for(size_t limit=32;limit<=128;limit*=4){
        for(size_t count=limit-1;count<=limit+1;++count){
            char wire[4096]="HTTP/1.1 200 Fine\r\nX-Value: alpha\r\n";
            size_t used=strlen(wire);
            for(size_t i=2;i<count;++i)
                used+=(size_t)snprintf(wire+used,sizeof(wire)-used,"X-%zu: sample\r\n",i);
            strcpy(wire+used,"Content-Length: 5\r\n\r\nhello");
            Fixture f;setup(&f,wire,13,SIZE_MAX);f.expected_fields=count;
            ((NetSystem *)f.owner->network)->limits.header_count=limit;
            OK(launch(&f));until_complete(&f);
            CHECK(f.status==(count>limit?ASTER_LIMIT:ASTER_OK));
            CHECK(f.heads==(count<=limit));teardown(&f);
        }
    }
}
static void failures(void)
{
    Fixture f;setup(&f,normal,4096,header_end(normal));OK(launch(&f));until_heads(&f);f.now+=10001;until_complete(&f);
    CHECK(f.status==ASTER_TIMEOUT && !strcmp(f.order,"HC"));teardown(&f);
    setup(&f,normal,4096,0);OK(launch(&f));f.now+=10001;until_complete(&f);
    CHECK(f.status==ASTER_TIMEOUT && !f.heads);teardown(&f);
    const char truncated[]="HTTP/1.1 200 Fine\r\nX-Value: alpha\r\nContent-Length: 5\r\n\r\nhi";
    setup(&f,truncated,4096,SIZE_MAX);OK(launch(&f));until_complete(&f);
    CHECK(f.status==ASTER_CORRUPT && !f.body_length && !strcmp(f.order,"HC"));teardown(&f);
    const char bad_body[]="HTTP/1.1 200 Fine\r\nX-Value: alpha\r\nTransfer-Encoding: chunked\r\n\r\nZ\r\n";
    setup(&f,bad_body,4096,SIZE_MAX);OK(launch(&f));until_complete(&f);
    CHECK(f.status==ASTER_CORRUPT && !strcmp(f.order,"HC"));teardown(&f);
    const char bad_head[]="HTTP/1.1 200 Fine\r\nX-Value: alpha\r\nContent-Length: 5\r\nContent-Length: 6\r\n\r\nhello!";
    setup(&f,bad_head,4096,SIZE_MAX);OK(launch(&f));until_complete(&f);
    CHECK(f.status==ASTER_CORRUPT && !f.heads);teardown(&f);
    for(size_t offset=1;offset<=32;++offset){
        setup(&f,normal,3,SIZE_MAX);f.memory.fail_at=f.memory.calls+offset;AsterStatus st=launch(&f);
        CHECK(st==ASTER_OK || st==ASTER_NOMEM);
        if(st==ASTER_OK){until_complete(&f);CHECK(f.status==ASTER_OK || f.status==ASTER_NOMEM);}
        f.memory.fail_at=0;teardown(&f);
    }
    setup(&f,normal,4096,header_end(normal));OK(launch(&f));until_heads(&f);
    f.memory.fail_at=f.memory.calls+1;f.gate=SIZE_MAX;until_complete(&f);f.memory.fail_at=0;
    CHECK(f.status==ASTER_NOMEM && !strcmp(f.order,"HC"));teardown(&f);
}
int main(void)
{
    ordered();cancel_and_release();response_field_limit();failures();
    puts("PASS: final headers before held body, coalesced/interim/trailer ordering, callback cancel/forget/close, timeout/body failure and 32 allocation failure positions");
    return 0;
}
