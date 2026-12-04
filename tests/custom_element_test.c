/* Aster | Host DOM mutations, custom reactions and allocation recovery | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/script.h"
#include "test_memory.h"

static void log_message(void *context,bool error,const char *message,size_t size)
{
    (void)context;
    if(error)fprintf(stderr,"%.*s\n",(int)size,message);
}
static const char setup[]=
    "let calls=[];class Sensor extends HTMLElement {"
    "static get observedAttributes(){return ['value']} "
    "attributeChangedCallback(name,old,value){calls.push(value)} }"
    "customElements.define('device-value',Sensor);"
    "document.appendChild(new Sensor());"
    "Promise.resolve().then(()=>calls.push('job'));";

static size_t run(size_t offset,bool close_pending)
{
    TestMemory memory={0};
    Aster *a=test_instance(&memory);
    AsterDocument *doc=NULL;
    AsterScript *script=NULL;
    OK(aster_document_create(a,&doc));
    AsterScriptConfig config={.log=log_message,.stack_limit=1024*1024};
    OK(aster_script_create(doc,&config,&script));
    OK(aster_script_evaluate(script,setup,sizeof(setup)-1,"sensor.js",false));
    AsterNode *element=aster_node_first_child(aster_document_node(doc));
    size_t start=memory.calls;
    if(offset)memory.fail_at=start+offset;
    AsterStatus set=aster_node_set_attribute(element,"value","sample",6);
    size_t allocations=memory.calls-start;
    memory.fail_at=0;
    if(!close_pending){
        const char before[]="if(calls.length)throw Error('Host mutation ran author code synchronously')";
        if(!offset)OK(aster_script_evaluate(script,before,sizeof(before)-1,"before.js",false));
        AsterStatus flush=aster_script_checkpoint(script);
        if(!offset){
            OK(set);OK(flush);
            const char after[]="if(calls.join()!=='job,sample')throw Error('Backup microtask order: '+calls)";
            OK(aster_script_evaluate(script,after,sizeof(after)-1,"after.js",false));
        }else{
            CHECK(aster_memory_stats(a).allocation_failures>=1);
            CHECK(set==ASTER_OK || set==ASTER_NOMEM);
            CHECK(flush==ASTER_OK || flush==ASTER_NOMEM);
        }
    }
    OK(aster_script_destroy(script));OK(aster_document_destroy(doc));OK(aster_destroy(a));
    CHECK(!memory.bytes && !memory.blocks);
    return allocations;
}
int main(void)
{
    size_t calls=run(0,false);
    run(0,true);
    for(size_t offset=1;offset<=calls;++offset)run(offset,false);
    printf("PASS native custom element backup queue, shutdown and %zu allocation failures\n",calls);
    return 0;
}
