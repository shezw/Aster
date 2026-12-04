/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/script.h"
#include "aster/net.h"
#include "internal.h"
#include "test_memory.h"
typedef struct {Aster *owner;size_t opened,closed;bool hold,block_write;} Server;
typedef struct {Server *server;size_t received;bool socket;} Connection;
static uint64_t now;
static size_t errors;
static bool injecting;
static uint64_t clock_ns(void *p){(void)p;return now;}
static AsterStatus random_bytes(void *p,void *out,size_t n){(void)p;memset(out,1,n);if(n==16)memcpy(out,"the sample nonce",16);return ASTER_OK;}
static AsterStatus start(void *opaque,Aster *a,const char *host,uint16_t port,void **out)
{
    (void)host;Server *server=opaque;Connection *c=aster_allocate(a,sizeof(*c));*out=c;if(!c)return ASTER_NOMEM;
    *c=(Connection){server,0,port==8080};++server->opened;return ASTER_OK;
}
static AsterStatus poll_connection(void *p,void *c){(void)p;(void)c;return ASTER_OK;}
static AsterStatus read_connection(void *p,void *opaque,void *out,size_t capacity,size_t *n)
{
    Server *s=p;Connection *c=opaque;*n=0;if(s->hold)return ASTER_BUSY;
    const char *reply=c->socket?"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n\r\n":
        "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nX-Test: yes\r\n\r\nhi";
    size_t remain=strlen(reply)-c->received;if(!remain)return c->socket?ASTER_BUSY:ASTER_EOF;
    *n=remain<capacity?remain:capacity;memcpy(out,reply+c->received,*n);c->received+=*n;return ASTER_OK;
}
static AsterStatus write_connection(void *p,void *c,const void *data,size_t length,size_t *n)
{(void)c;(void)data;Server *s=p;*n=s->block_write?0:length;return s->block_write?ASTER_BUSY:ASTER_OK;}
static void close_connection(void *p,void *c){Server *s=p;++s->closed;aster_free(s->owner,c);}
static void log_message(void *p,bool error,const char *message,size_t length)
{(void)p;if(error){++errors;if(!injecting)fprintf(stderr,"%.*s\n",(int)length,message);}}
static Aster *instance(TestMemory *m,Server *server,AsterScript **script)
{
    Aster *a=test_instance(m);server->owner=a;a->config.platform.now_ns=clock_ns;a->config.platform.random_bytes=random_bytes;
    AsterNetTransport t={server,start,poll_connection,read_connection,write_connection,close_connection,NULL};
    AsterNetLimits l;aster_net_limits_init(&l);l.poll_interval_ns=1;l.timeout_ns=1000000;OK(aster_network_configure(a,&t,&l));
    AsterDocument *d;OK(aster_document_create(a,&d));AsterScriptConfig config={.log=log_message,.stack_limit=2097152};OK(aster_script_create(d,&config,script));return a;
}
static void eval(AsterScript *s,const char *code){OK(aster_script_evaluate(s,code,strlen(code),"network-test.js",false));}
static void pump(Aster *a){for(unsigned i=0;i<30;++i){++now;AsterStatus st=aster_pump(a,10,NULL);CHECK(st==ASTER_OK || (injecting && (st==ASTER_INVALID || st==ASTER_NOMEM)));}if(!injecting)CHECK(!errors);}
static void collect(Aster *a,AsterScript *s){for(unsigned i=0;i<3;++i){aster_script_collect(s);pump(a);}}
static void finish(Aster *a,Server *server,TestMemory *m)
{OK(aster_destroy(a));CHECK(server->opened==server->closed && !m->blocks && !m->bytes);}
int main(void)
{
    for(unsigned cycle=0;cycle<100;++cycle){
        TestMemory m={0};Server server={0};AsterScript *s;Aster *a=instance(&m,&server,&s);
        eval(s,"globalThis.done=false;fetch('http://example.test:8081/').then(r=>r.text()).then(x=>{if(x!=='hi')throw Error(x);done=true;});");
        pump(a);eval(s,"if(!done)throw Error('fetch unfinished');");CHECK(!aster_network_stats(a).requests);
        /* Cancel before native completion, exact reason; no uncaught rejection. */
        server.hold=true;eval(s,"globalThis.c=new AbortController();globalThis.cancelled=false;fetch('http://example.test:8081/',{signal:c.signal}).catch(e=>{cancelled=e===c.signal.reason;});c.abort({cancel:true});");
        pump(a);eval(s,"if(!cancelled)throw Error('wrong abort reason');");CHECK(!aster_network_stats(a).requests);server.hold=false;
#if WEBSOCKET_ENABLE
        /* Bare cycles are collectable, active listeners retain a reachable event source. */
        eval(s,"(()=>{const s=new WebSocket('ws://example.test:8080/');})();");collect(a,s);CHECK(!aster_network_stats(a).requests);
        eval(s,"globalThis.opened=false;(()=>{const s=new WebSocket('ws://example.test:8080/');s.onopen=()=>{opened=true;s.onopen=null;};})();");
        aster_script_collect(s);CHECK(aster_network_stats(a).requests==1);pump(a);eval(s,"if(!opened)throw Error('lost active socket');");collect(a,s);CHECK(!aster_network_stats(a).requests);
        /* Pending bytes retain a socket only until the native send queue drains. */
        eval(s,"globalThis.socket=new WebSocket('ws://example.test:8080/');");pump(a);server.block_write=true;
        eval(s,"socket.send('queued');socket=null;");collect(a,s);CHECK(aster_network_stats(a).requests==1);
        server.block_write=false;pump(a);collect(a,s);CHECK(!aster_network_stats(a).requests);
#endif
        /* Dependent signal must survive GC with a listener; unobserved timeout
         * must be collectible instead of keeping an idle runtime active. */
        eval(s,"globalThis.source=new AbortController();globalThis.aborted=false;(()=>{const child=AbortSignal.any([source.signal]);child.onabort=()=>{aborted=true;};})();");
        collect(a,s);eval(s,"source.abort();if(!aborted)throw Error('collected dependent');");
        eval(s,"AbortSignal.timeout(1000000);");collect(a,s);CHECK(a->timers==NULL);
        server.hold=true;eval(s,"fetch('http://example.test:8081/').catch(()=>{});");
#if WEBSOCKET_ENABLE
        eval(s,"globalThis.pending=new WebSocket('ws://example.test:8080/');pending.onmessage=()=>{};");
#endif
        OK(aster_script_destroy(s));CHECK(!aster_network_stats(a).requests && !aster_network_stats(a).connections);pump(a);finish(a,&server,&m);
    }
    {
        TestMemory m={0};Server server={0};AsterScript *s;Aster *a=instance(&m,&server,&s);size_t warmed=0,last=0,peak=0;
        eval(s,"function update(){fetch('http://example.test:8081/').then(async r=>{const other=r.clone();await r.body.cancel();if(await other.text()!=='hi')throw Error('clone body');}).catch(e=>{throw e;});}");
        /* Fill the default 250-entry resource timeline. After saturation,
         * 1000 more transfers must not retain native or JS request state. */
        for(unsigned i=0;i<250;++i){eval(s,"update()");pump(a);}
        collect(a,s);size_t unobserved=aster_memory_stats(a).live_bytes;
        eval(s,"if(performance.getEntriesByType('resource').length!==250)throw Error('timeline did not fill')");
        collect(a,s);warmed=aster_memory_stats(a).live_bytes;
        for(unsigned i=0;i<1000;++i){eval(s,"update()");pump(a);
            if(i%20==19){collect(a,s);last=aster_memory_stats(a).live_bytes;if(last>peak)peak=last;}}
        eval(s,"if(performance.getEntriesByType('resource').length!==250)throw Error('unbounded timeline');"
               "performance.clearResourceTimings();if(performance.getEntriesByType('resource').length)throw Error('timeline retained')");
        collect(a,s);size_t cleared=aster_memory_stats(a).live_bytes;CHECK(cleared<warmed);
        /* Filling and then enumerating 250 short, repeated URLs must not pin
         * a separate QuickJS allocation page per entry. Allow 512 bytes per
         * record plus four allocator pages across the desktop test ABIs. */
        CHECK(warmed-cleared<=250*512+16384);
        CHECK(last<=warmed+8192 && peak<=warmed+8192 && !aster_network_stats(a).requests);
        printf("1000 updates: unobserved=%zu warm=%zu final=%zu sampled_peak=%zu cleared=%zu released=%zu bytes\n",unobserved,warmed,last,peak,cleared,warmed-cleared);finish(a,&server,&m);
    }
    /* Fail individual allocations in JS argument conversion/native start and
     * in deferred headers/body delivery. Always destroy and verify ownership. */
    for(unsigned phase=0;phase<2;++phase)for(size_t offset=1;offset<=192;++offset){
        TestMemory m={0};Server server={.hold=true};AsterScript *s;Aster *a=instance(&m,&server,&s);
        eval(s,"function attempt(){fetch('http://example.test:8081/',{method:'POST',headers:{'x-test':'v'},body:new Uint8Array([1,2])}).then(r=>r.text()).catch(()=>{});}");
        if(phase){eval(s,"attempt()");pump(a);server.hold=false;}
        injecting=true;m.fail_at=m.calls+offset;
        if(!phase){const char *code="attempt()";AsterStatus st=aster_script_evaluate(s,code,strlen(code),"network-oom.js",false);CHECK(st==ASTER_OK||st==ASTER_INVALID||st==ASTER_NOMEM);}
        else pump(a);
        m.fail_at=0;OK(aster_script_destroy(s));CHECK(!aster_network_stats(a).requests);finish(a,&server,&m);injecting=false;errors=0;
    }
    puts("PASS: 100 network JS lifecycle/GC cycles; 384 allocation-failure positions; zero owner allocations after destruction");return 0;
}
