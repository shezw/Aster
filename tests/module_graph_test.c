/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "script_internal.h"
#include "net.h"
#include "test_memory.h"
#include <time.h>
static void quiet(void *context,bool error,const char *text,size_t size)
{(void)context;(void)error;(void)text;(void)size;}
static Aster *create(TestMemory *memory,const char *path,AsterScript **script)
{
    Aster *a=test_instance(memory);OK(aster_mount(a,path));OK(aster_posix_network_install(a,NULL,NULL));
    AsterDocument *d;OK(aster_document_create(a,&d));AsterScriptConfig config={.stack_limit=4194304,.log=quiet};
    OK(aster_script_create(d,&config,script));return a;
}
static void clean(Aster *a,TestMemory *memory)
{aster_close(a);CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));OK(aster_destroy(a));CHECK(!memory->bytes && !memory->blocks);}
static void wait_module(Aster *a,ScriptModule *module)
{
    uint64_t deadline=aster_now_ns(a)+UINT64_C(5000000000);bool ready=false;
    while(script_module_status(module,&ready)==ASTER_OK && !ready){
        AsterStatus status=aster_pump(a,100,NULL);CHECK(status==ASTER_OK || status==ASTER_NOMEM || status==ASTER_INVALID);
        CHECK(aster_now_ns(a)<deadline);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
    }
}
static void held(Aster *a,const AsterResourceLoadResult *result,void *opaque)
{(void)a;CHECK(result->status==ASTER_OK);++*(unsigned *)opaque;}
static uint64_t after_queue_wait(void *context)
{
    AsterPlatform host=aster_posix_platform();
    (void)context;
    return host.now_ns(host.context)+UINT64_C(20000000000);
}
static void saturation(const char *path,const char *base)
{
    TestMemory memory={0};AsterScript *s;Aster *a=create(&memory,path,&s);char url[512];
    snprintf(url,sizeof(url),"%spkg/hold.mjs",base);AsterResourceLoad *loads[4]={0};unsigned done=0;
    AsterResourceLoadOptions options={.url=url,.timeout_ns=UINT64_C(60000000000)};
    for(unsigned i=0;i<4;++i)OK(aster_resource_load(a,&options,held,&done,&loads[i]));
    OK(aster_pump(a,100,NULL));
    CHECK(aster_network_stats(a).requests==4 && !done);
    snprintf(url,sizeof(url),"%spkg/dynamic.mjs",base);ScriptModule *m;
    OK(script_module_prepare(s,url,NULL,0,true,&m));
    OK(aster_pump(a,100,NULL));
    CHECK(aster_network_stats(a).requests==4 && !done);
    /* Occupied transports stay within their explicit minute. The queued
     * module has spent twenty logical seconds before its first HTTP slot. */
    a->config.platform.now_ns=after_queue_wait;
    wait_module(a,m);bool ready;
    OK(script_module_status(m,&ready));CHECK(ready && done>=1);
    /* The queued module can use the first free slot. Independently wait for
     * completion of the remaining requests before releasing their handles. */
    uint64_t deadline=aster_now_ns(a)+UINT64_C(5000000000);
    while(done<4){
        OK(aster_pump(a,100,NULL));
        CHECK(aster_now_ns(a)<deadline);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
    }
    CHECK(done==4);
    for(unsigned i=0;i<4;++i)aster_resource_load_release(loads[i]);
    clean(a,&memory);
}
static void graph_limit(const char *path)
{
    TestMemory memory={0};AsterScript *s;Aster *a=create(&memory,path,&s);ScriptModule *m;
    const char *code="export const value=42";
    for(unsigned i=0;i<256;++i)OK(script_module_prepare(s,"test.mjs",code,strlen(code),false,&m));
    CHECK(script_module_prepare(s,"test.mjs",code,strlen(code),false,&m)==ASTER_LIMIT && !m);
    clean(a,&memory);
}
#if !(defined(MCU_OPTIMIZE) && MCU_OPTIMIZE)
static void graph_limit_desktop(const char *path)
{
    TestMemory memory={0};AsterConfig cfg;aster_config_init(&cfg);cfg.memory_limit=SIZE_MAX;
    cfg.platform=aster_posix_platform();cfg.platform.context=&memory;cfg.platform.allocate=test_allocate;cfg.platform.deallocate=test_free;
    Aster *a=NULL;OK(aster_create(&cfg,&a));OK(aster_mount(a,path));OK(aster_posix_network_install(a,NULL,NULL));
    AsterDocument *d;OK(aster_document_create(a,&d));AsterScript *s;AsterScriptConfig config={.stack_limit=4194304,.log=quiet};
    OK(aster_script_create(d,&config,&s));
    ScriptModule *m;const char *code="export const value=42";
    for(unsigned i=0;i<320;++i)OK(script_module_prepare(s,"test.mjs",code,strlen(code),false,&m));
    clean(a,&memory);
}
#endif
static void failed_preload_retries(const char *path)
{
    TestMemory memory={0};AsterScript *s;Aster *a=create(&memory,path,&s);
    AsterNode *link;
    OK(aster_node_create(s->document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"link",NULL,0,&link));
    for(size_t i=0;i<300;++i){
        ScriptModule *m;
        OK(script_module_prepare_element(s,"data:text/plain,ignored",NULL,0,true,
                                        (ScriptModuleFetch){.preload=true},&m));
        bool ready=false;CHECK(script_module_status(m,&ready)==ASTER_UNSUPPORTED);
        OK(script_module_link_event(s,link,m));script_module_release(m);
        OK(aster_pump(a,10,NULL));
    }
    ScriptModule *valid;OK(script_module_prepare(s,"data:text/javascript,export%20default%2042",NULL,0,true,&valid));
    bool ready=false;OK(script_module_status(valid,&ready));CHECK(ready);
    OK(script_module_link_event(s,link,valid));script_module_release(valid);
    /* Close before the final queued notification is delivered. */
    aster_node_release(link);clean(a,&memory);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);saturation(argv[1],argv[2]);graph_limit(argv[1]);
#if !(defined(MCU_OPTIMIZE) && MCU_OPTIMIZE)
    graph_limit_desktop(argv[1]);
#endif
    failed_preload_retries(argv[1]);char url[512];snprintf(url,sizeof(url),"%spkg/dynamic.mjs",argv[2]);
    for(unsigned i=0;i<100;++i){
        TestMemory memory={0};AsterScript *s;Aster *a=create(&memory,argv[1],&s);ScriptModule *m;
        OK(script_module_prepare(s,url,NULL,0,true,&m));CHECK(a->resource_loads);
        if(i%4==0){wait_module(a,m);bool ready;OK(script_module_status(m,&ready));CHECK(ready);
            JSValue result=script_module_evaluate(m);CHECK(!JS_IsException(result));JS_FreeValue(s->context,result);OK(aster_script_checkpoint(s));
            const char *code="if(dynamicRuns!==1 || sharedRuns!==1)throw Error('module execution')";
            OK(aster_script_evaluate(s,code,strlen(code),"test.js",false));}
        else if(i%4==1){OK(aster_script_destroy(s));CHECK(!a->resource_loads);}
        else if(i%4==2){script_module_graph_cancel(s);CHECK(!a->resource_loads);bool ready;CHECK(script_module_status(m,&ready)==ASTER_CANCELLED);}
        clean(a,&memory);
    }
    for(size_t offset=1;offset<=128;++offset){
        TestMemory memory={0};AsterScript *s;Aster *a=create(&memory,argv[1],&s);ScriptModule *m;
        OK(script_module_prepare(s,url,NULL,0,true,&m));memory.fail_at=memory.calls+offset;
        wait_module(a,m);memory.fail_at=0;
        /* Cancellation and destruction must also clean partially compiled graphs. */
        clean(a,&memory);
    }
    char code[1024];int length=snprintf(code,sizeof(code),"import('%spkg/dynamic.mjs').then(()=>{},()=>{})",argv[2]);CHECK(length>0 && (size_t)length<sizeof(code));
    for(size_t offset=1;offset<=128;++offset){
        TestMemory memory={0};AsterScript *s;Aster *a=create(&memory,argv[1],&s);
        OK(aster_script_evaluate(s,code,(size_t)length,"test.js",false));memory.fail_at=memory.calls+offset;
        AsterStatus status=aster_script_checkpoint(s);CHECK(status==ASTER_OK || status==ASTER_NOMEM || status==ASTER_INVALID);
        uint64_t deadline=aster_now_ns(a)+UINT64_C(5000000000);
        do {status=aster_pump(a,100,NULL);CHECK(status==ASTER_OK || status==ASTER_NOMEM || status==ASTER_INVALID);
            CHECK(aster_now_ns(a)<deadline);nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
        }while(a->resource_loads);
        memory.fail_at=0;clean(a,&memory);
    }
    puts("PASS100 module lifecycles,128 graph OOM positions,128 dynamic-import OOM positions, HTTP saturation and graph limit");return 0;
}
