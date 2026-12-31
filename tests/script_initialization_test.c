/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/script.h"
#include "test_memory.h"
#include "../src/core/internal.h"
typedef struct { TestMemory memory; uint64_t now,step; size_t errors; } State;
static uint64_t clock_now(void *context)
{ State *s=context;uint64_t result=s->now;s->now+=s->step;return result; }
static void log_message(void *context,bool error,const char *text,size_t length)
{ (void)text;(void)length;if(error)++((State *)context)->errors; }
static const char binding_probe[] =
    "performance.mark('cycle',{detail:{}}).detail.entry=performance.getEntriesByName('cycle')[0];"
    "if(!matchMedia('(scripting)').matches)throw Error('scripting without a view');"
    "const proto=CSSStyleProperties.prototype;"
    "for (const key of ['margin-left','marginLeft']) {"
    "  const d=Object.getOwnPropertyDescriptor(proto,key);"
    "  if (!d.enumerable || !d.configurable || d.get.length!==0 || d.set.length!==1)"
    "    throw Error('CSS accessor '+key);"
    "}"
    /* CSS accessors are native. Exercise the configured bytecode debug
     * profile with a JS builtin whose missing-argument check throws. */
    "const timeout=AbortSignal.timeout;"
#if ASTER_TEST_BUILTIN_SOURCE
    "if (!timeout.toString().includes('Timeout required')) throw Error('missing builtin source');"
#else
    "if (timeout.toString().includes('Timeout required')) throw Error('unexpected builtin source');"
#endif
#if ASTER_TEST_BUILTIN_LINES
    "let stack=''; try {timeout()} catch(e) {stack=e.stack}"
    "if (!/<aster-abort>:[0-9]+/.test(stack)) throw Error('missing builtin line: '+stack);"
#endif
    "function author(){return 987654;}"
    "if (!author.toString().includes('return 987654')) throw Error('missing application source');";

typedef struct {
    State state;
    Aster *owner;
    size_t position,fail;
    bool armed;
} MediaFault;
static void *media_allocate(void *context,size_t bytes)
{
    MediaFault *f=context;
    if(f->armed && f->owner && f->owner->script && ++f->position==f->fail)
        f->state.memory.fail_at=f->state.memory.calls+1;
    return test_allocate(context,bytes);
}
static void media_attach_failures(bool with_track)
{
    size_t positions=0,failures=0;
    for(size_t inject=0;inject<=positions;++inject){
        MediaFault f={0};AsterConfig cfg;aster_config_init(&cfg);
        cfg.platform=aster_posix_platform();cfg.platform.context=&f;
        cfg.platform.allocate=media_allocate;cfg.platform.deallocate=test_free;
        OK(aster_create(&cfg,&f.owner));
        AsterDocument *d;AsterNode *video;OK(aster_document_create(f.owner,&d));
        OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"video",NULL,0,&video));
        OK(aster_node_set_attribute(video,"src","data:,test",10));
        if(with_track){
            AsterNode *track;
            OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"track",NULL,0,&track));
            OK(aster_node_insert(video,track,NULL));aster_node_release(track);
        }
        /* An embedder can retain an unwrapped media subtree before attaching JS. */
        AsterScript *s=NULL;AsterScriptConfig js={.stack_limit=1048576,.log=log_message,.context=&f.state};
        f.fail=inject;f.armed=true;
        AsterStatus st=aster_script_create(d,&js,&s);f.armed=false;
        if(!inject){positions=f.position;CHECK(positions && positions<256);}
        if(st!=ASTER_OK){
            CHECK(st==ASTER_NOMEM && !s && !f.owner->script);++failures;
            f.state.memory.fail_at=0;OK(aster_script_create(d,&js,&s));
        }
        OK(aster_script_destroy(s));aster_node_release(video);OK(aster_document_destroy(d));OK(aster_destroy(f.owner));
        CHECK(!f.state.memory.blocks && !f.state.memory.bytes);
    }
    CHECK(failures);printf("media attach checked %zu allocation positions\n",positions);
}
static void track_attach_order(void)
{
    AsterConfig cfg;aster_config_init(&cfg);cfg.platform=aster_posix_platform();
    Aster *owner;AsterDocument *doc;AsterNode *video;
    OK(aster_create(&cfg,&owner));OK(aster_document_create(owner,&doc));
    OK(aster_node_create(doc,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"video",NULL,0,&video));
    OK(aster_node_insert(aster_document_node(doc),video,NULL));
    for(unsigned i=0;i<2;i++){
        AsterNode *track;OK(aster_node_create(doc,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"track",NULL,0,&track));
        OK(aster_node_set_attribute(track,"id",i?"b":"a",1));
        OK(aster_node_insert(video,track,NULL));aster_node_release(track);
    }
    State state={0};AsterScript *s;AsterScriptConfig config={.stack_limit=1048576,.log=log_message,.context=&state};
    OK(aster_script_create(doc,&config,&s));
    const char listen[]="let order='';document.querySelector('video').textTracks.onaddtrack=e=>order+=e.track.id";
    OK(aster_script_evaluate(s,listen,sizeof(listen)-1,"late-attach.js",false));
    uint64_t delay;OK(aster_pump(owner,32,&delay));
    const char check[]="if(order!=='ab')throw Error('late track order '+order)";
    OK(aster_script_evaluate(s,check,sizeof(check)-1,"late-order.js",false));CHECK(!state.errors);
    OK(aster_script_destroy(s));aster_node_release(video);OK(aster_document_destroy(doc));OK(aster_destroy(owner));
}
int main(void)
{
    (void)test_instance;track_attach_order();media_attach_failures(false);media_attach_failures(true);
    State state={0};AsterConfig config;aster_config_init(&config);
    config.platform=aster_posix_platform();config.platform.context=&state;
    config.platform.allocate=test_allocate;config.platform.deallocate=test_free;config.platform.now_ns=clock_now;
    Aster *a=NULL;OK(aster_create(&config,&a));AsterDocument *d;OK(aster_document_create(a,&d));
    AsterMemoryStats baseline=aster_memory_stats(a);AsterScript *script=NULL;
    AsterScriptConfig js={.stack_limit=1048576,.execution_limit_ns=1,.log=log_message,.context=&state};
    /* A deterministic clock expires initialization without allocation failure. */
    state.step=10;
    CHECK(aster_script_create(d,&js,&script)==ASTER_LIMIT);CHECK(!script);
    CHECK(aster_memory_stats(a).allocation_failures==baseline.allocation_failures);
    CHECK(aster_memory_stats(a).live_bytes==baseline.live_bytes);
    /* The same document remains usable after interruption. */
    state.step=0;
    OK(aster_script_create(d,&js,&script));OK(aster_script_evaluate(script,"globalThis.answer=42",20,"ready.js",false));
    OK(aster_script_evaluate(script,binding_probe,sizeof(binding_probe)-1,"bindings.js",false));
    OK(aster_script_destroy(script));script=NULL;
    CHECK(aster_memory_stats(a).live_bytes==baseline.live_bytes);
    size_t recovered=0;
    for(size_t offset=1;offset<=64;++offset){
        uint64_t failures=aster_memory_stats(a).allocation_failures;
        state.memory.fail_at=state.memory.calls+offset;
        AsterStatus status=aster_script_create(d,&js,&script);
        state.memory.fail_at=0;
        CHECK(aster_memory_stats(a).allocation_failures==failures+1);
        /* QuickJS may recover an optional allocation internally. Mandatory
         * runtime allocations must fail; every recovered context must work. */
        if(offset<=2)CHECK(status==ASTER_NOMEM);
        if(status==ASTER_OK){++recovered;OK(aster_script_evaluate(script,"1+1",3,"recovered.js",false));OK(aster_script_destroy(script));script=NULL;}
        else {CHECK(status==ASTER_NOMEM);CHECK(!script);}
        CHECK(aster_memory_stats(a).live_bytes==baseline.live_bytes);
    }
    OK(aster_document_destroy(d));OK(aster_destroy(a));CHECK(!state.memory.bytes && !state.memory.blocks);
    printf("PASS initialization timeout versus OOM, cleanup and same-document recovery; %zu/64 injected failures recovered internally\n",recovered);return 0;
}
