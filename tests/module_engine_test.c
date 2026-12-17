/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "test_memory.h"
typedef struct {unsigned count;JSValue resolve,reject;} Import;
static JSValue compile(AsterScript *s,const char *source,const char *name)
{
    script_enter(s);JSValue value=JS_Eval(s->context,source,strlen(source),name,
        JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY|ASTER_QJS_MODULE_UNRESOLVED);script_leave(s);return value;
}
static Aster *create(TestMemory *memory,AsterScript **script)
{
    Aster *a=test_instance(memory);AsterDocument *d;OK(aster_document_create(a,&d));
    AsterScriptConfig config={.stack_limit=4194304};OK(aster_script_create(d,&config,script));return a;
}
static void check(AsterScript *s,const char *source)
{OK(aster_script_evaluate(s,source,strlen(source),"entry.js",false));}
static void clean(Aster *a,TestMemory *m)
{aster_close(a);CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));OK(aster_destroy(a));CHECK(!m->bytes && !m->blocks);}
static void dynamic(JSContext *ctx,const char *base,const char *name,JSValueConst attrs,JSValueConst functions[2],void *context)
{
    Import *request=context;CHECK(!strcmp(base,"entry.js") && !strcmp(name,"./remote.mjs"));CHECK(JS_IsUndefined(attrs));
    ++request->count;request->resolve=JS_DupValue(ctx,functions[0]);request->reject=JS_DupValue(ctx,functions[1]);
}
static void graph(void)
{
    TestMemory memory={0};AsterScript *s;Aster *a=create(&memory,&s);JSContext *ctx=s->context;
    JSValue first=compile(s,"import {b} from './b.mjs';export function a(){return 1}export const value=b();globalThis.moduleValue=value;","a.mjs");
    JSValue second=compile(s,"import {a} from './a.mjs';export function b(){return a()+1}","b.mjs");
    JSValue reexport=compile(s,"const ignored=`import './fake'`;export {value as answer} from './a.mjs';export * from './b.mjs';","reexport.mjs");
    CHECK(!JS_IsException(first) && !JS_IsException(second) && !JS_IsException(reexport));
    CHECK(aster_qjs_module_request_count(first)==1 && aster_qjs_module_request_count(reexport)==2);
    JSValue specifier=aster_qjs_module_request(ctx,reexport,0);const char *text=JS_ToCString(ctx,specifier);
    CHECK(text && !strcmp(text,"./a.mjs"));JS_FreeCString(ctx,text);JS_FreeValue(ctx,specifier);
    CHECK(aster_qjs_module_ready(first)==-1);
    CHECK(aster_qjs_module_bind(first,0,second)==0 && aster_qjs_module_bind(second,0,first)==0);
    CHECK(aster_qjs_module_bind(reexport,0,first)==0 && aster_qjs_module_bind(reexport,1,second)==0);
    CHECK(aster_qjs_module_ready(first)==0 && aster_qjs_module_ready(second)==0 && aster_qjs_module_ready(reexport)==0);
    CHECK(aster_qjs_module_bind(first,0,reexport)==-1);
    script_enter(s);JSValue result=JS_EvalFunction(ctx,JS_DupValue(ctx,reexport));script_leave(s);CHECK(!JS_IsException(result));
    OK(aster_script_checkpoint(s));CHECK(JS_PromiseState(ctx,result)==JS_PROMISE_FULFILLED);JS_FreeValue(ctx,result);
    JSValue ns=JS_GetModuleNamespace(ctx,JS_VALUE_GET_PTR(reexport));JSValue answer=JS_GetPropertyStr(ctx,ns,"answer");int32_t number=0;
    CHECK(JS_ToInt32(ctx,&number,answer)==0 && number==2);JS_FreeValue(ctx,answer);JS_FreeValue(ctx,ns);
    check(s,"if(moduleValue!==2)throw Error('cycle execution')");
    Import request={.resolve=JS_UNDEFINED,.reject=JS_UNDEFINED};aster_qjs_set_dynamic_import(s->runtime,dynamic,&request);
    check(s,"globalThis.done=false;import('./remote.mjs').then(m=>{if(m.answer!==42)throw Error('namespace');done=true})");
    OK(aster_script_checkpoint(s));CHECK(request.count==1);check(s,"if(done)throw Error('import did not wait')");
    ns=JS_NewObject(ctx);CHECK(JS_SetPropertyStr(ctx,ns,"answer",JS_NewInt32(ctx,42))>=0);
    result=JS_Call(ctx,request.resolve,JS_UNDEFINED,1,(JSValueConst *)&ns);CHECK(!JS_IsException(result));JS_FreeValue(ctx,result);JS_FreeValue(ctx,ns);
    OK(aster_script_checkpoint(s));check(s,"if(!done)throw Error('import completion lost')");
    aster_qjs_set_dynamic_import(s->runtime,NULL,NULL);JS_FreeValue(ctx,request.resolve);JS_FreeValue(ctx,request.reject);
    JS_FreeValue(ctx,first);JS_FreeValue(ctx,second);JS_FreeValue(ctx,reexport);clean(a,&memory);
}
static void failures(void)
{
    size_t required=0;
    for(size_t offset=0;!offset || offset<=required;++offset){
        TestMemory memory={0};AsterScript *s;Aster *a=create(&memory,&s);
        size_t start=memory.calls;if(offset)memory.fail_at=start+offset;
        JSValue value=compile(s,"import {x} from './remote.mjs';export class Box{#value=x;get value(){return this.#value}}export const text=`${1+2}`;","source.mjs");
        if(!offset){CHECK(!JS_IsException(value));required=memory.calls-start;}
        memory.fail_at=0;if(JS_IsException(value)){JSValue error=JS_GetException(s->context);JS_FreeValue(s->context,error);}
        JS_FreeValue(s->context,value);clean(a,&memory);
    }
    printf("PASS unresolved module compilation OOM positions: %zu\n",required);
}
static void json_and_module_limits(void)
{
    /* The MCU profile caps each graph even when the host has unlimited RAM. */
    AsterConfig cfg={.platform=aster_posix_platform(),.memory_limit=SIZE_MAX};
    Aster *a=NULL;OK(aster_create(&cfg,&a));
    AsterDocument *d;OK(aster_document_create(a,&d));
    AsterScriptConfig scfg={.stack_limit=4194304};
    AsterScript *s=NULL;OK(aster_script_create(d,&scfg,&s));
    const char *src="export const v=1;";
    bool constrained=(aster_build_info().features & ASTER_FEATURE_MCU_OPTIMIZE)!=0;
    for(unsigned i=0;i<320;++i){
        ScriptModule *m=NULL;
        AsterStatus status=script_module_prepare(s,"scale.mjs",src,strlen(src),false,&m);
        if(constrained && i>=256){
            CHECK(status==ASTER_LIMIT && !m);
            continue;
        }
        CHECK(status==ASTER_OK && m);
        script_module_release(m);
    }
    if(constrained){
        /* The MCU graph is full. Keep the desktop JSON checks on the populated graph. */
        aster_close(a);CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));OK(aster_destroy(a));
        OK(aster_create(&cfg,&a));
        OK(aster_document_create(a,&d));
        OK(aster_script_create(d,&scfg,&s));
    }
    const char *json_mod=
        "import cfg from 'data:application/json,%7B%22k%22%3A42%7D' with { type: 'json' };"
        "globalThis.jsonStatic = cfg.k;"
        "globalThis.jsonDyn = (await import('data:application/vnd.test+json,%7B%22ok%22%3Atrue%7D', { with: { type: 'json' } })).default.ok;";
    OK(aster_script_evaluate(s,json_mod,strlen(json_mod),"json_entry.mjs",true));
    OK(aster_script_checkpoint(s));
    check(s,"if(jsonStatic!==42 || jsonDyn!==true)throw Error('json module mismatch')");
    aster_close(a);CHECK(aster_memory_stats(a).live_bytes==sizeof(Aster));OK(aster_destroy(a));
}
int main(void)
{graph();failures();json_and_module_limits();puts("PASS parser dependency records, cyclic binding/reexports, JSON modules, profile limits and asynchronous import hook");return 0;}
