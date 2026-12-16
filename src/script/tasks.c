/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include <math.h>
struct ScriptTimer {
    ScriptTimer *next, *prev;
    AsterScript *script;
    JSValue callback;
    uint64_t host_id, delay;
    uint32_t id, nesting;
    int argc;
    bool repeat, running, cancelled;
    JSValue arguments[];
};
static void timer_free(ScriptTimer *t)
{
    AsterScript *s=t->script;
    if (t->prev) t->prev->next=t->next; else s->timers=t->next;
    if (t->next) t->next->prev=t->prev;
    JS_FreeValue(s->context,t->callback);
    for (int i=0;i<t->argc;++i) JS_FreeValue(s->context,t->arguments[i]);
    aster_free(s->owner,t);
}
static void fire(Aster *owner,void *opaque)
{
    ScriptTimer *t=opaque; AsterScript *s=t->script; t->running=true;
    uint32_t previous=s->timer_nesting; s->timer_nesting=t->nesting;
    uint64_t failures=owner->memory.allocation_failures;
    script_enter(s);
    JSValue result;
    if (JS_IsFunction(s->context,t->callback)) {
        JSValue global=JS_GetGlobalObject(s->context);
        result=JS_Call(s->context,t->callback,global,t->argc,t->arguments);
        JS_FreeValue(s->context,global);
    } else {
        size_t length; const char *code=JS_ToCStringLen(s->context,&length,t->callback);
        result=code ? JS_Eval(s->context,code,length,dom_resource_path(s->document),JS_EVAL_TYPE_GLOBAL) : JS_EXCEPTION;
        JS_FreeCString(s->context,code);
    }
    if (JS_IsException(result)) {
        if (!owner->closed && owner->task_error==ASTER_OK) {
            if (owner->memory.allocation_failures!=failures) owner->task_error=ASTER_NOMEM;
            else if (s->interrupted) owner->task_error=ASTER_LIMIT;
        }
        script_report_uncaught(s,NULL,false);
    }
    JS_FreeValue(s->context,result); script_leave(s); s->timer_nesting=previous;
    t->running=false;
    if (t->repeat && !t->cancelled && !owner->closed && owner->task_error==ASTER_OK) {
        if (t->nesting<UINT32_MAX) ++t->nesting;
        if (t->nesting>5 && t->delay<4000000) t->delay=4000000;
        if (aster_timer_start(owner,t->delay,0,fire,t,&t->host_id)==ASTER_OK) return;
        script_log(s,true,"Cannot reschedule timer",23);
    }
    timer_free(t);
}
static JSValue set_timer(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int repeat)
{
    (void)self; AsterScript *s=script_context(ctx);
    if (!argc) return JS_ThrowTypeError(ctx,"Timer requires a callback");
    int32_t milliseconds=0;
    if (argc>1 && JS_ToInt32(ctx,&milliseconds,argv[1])<0) return JS_EXCEPTION;
    if (milliseconds<0) milliseconds=0;
    uint32_t nesting=s->timer_nesting==UINT32_MAX ? UINT32_MAX : s->timer_nesting+1;
    if (nesting>5 && milliseconds<4) milliseconds=4;
    int arguments=argc>2 ? argc-2 : 0;
    if ((size_t)arguments>(SIZE_MAX-sizeof(ScriptTimer))/sizeof(JSValue)) return JS_ThrowOutOfMemory(ctx);
    ScriptTimer *t=aster_allocate(s->owner,sizeof(*t)+(size_t)arguments*sizeof(JSValue));
    if (!t) return JS_ThrowOutOfMemory(ctx);
    *t=(ScriptTimer){.script=s,.repeat=repeat!=0,.argc=arguments,.delay=(uint64_t)milliseconds*1000000,
        .nesting=nesting,.next=s->timers,.callback=JS_UNDEFINED};
    if (t->next) t->next->prev=t; s->timers=t;
    t->callback=JS_IsFunction(ctx,argv[0]) ? JS_DupValue(ctx,argv[0]) : JS_ToString(ctx,argv[0]);
    for (int i=0;i<arguments;++i) t->arguments[i]=JS_DupValue(ctx,argv[i+2]);
    if (JS_IsException(t->callback)) { timer_free(t); return JS_EXCEPTION; }
    for (;;) {
        uint32_t id=s->next_timer++; if (!id) continue;
        bool found=false; for (ScriptTimer *other=t->next;other;other=other->next) if (other->id==id) { found=true; break; }
        if (!found) { t->id=id; break; }
    }
    AsterStatus status=aster_timer_start(s->owner,t->delay,0,fire,t,&t->host_id);
    if (status!=ASTER_OK) { timer_free(t); return script_status(ctx,status); }
    return JS_NewInt64(ctx,t->id);
}
static JSValue clear_timer(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; AsterScript *s=script_context(ctx); uint32_t id=0;
    if (argc && JS_ToUint32(ctx,&id,argv[0])<0) return JS_EXCEPTION;
    for (ScriptTimer *t=s->timers;t;t=t->next) if (t->id==id) {
        t->cancelled=true; aster_timer_cancel(s->owner,t->host_id);
        if (!t->running) timer_free(t); break;
    }
    return JS_UNDEFINED;
}
static JSValue microtask(JSContext *ctx,int argc,JSValueConst *argv)
{
    (void)argc;
    JSValue result=JS_Call(ctx,argv[0],JS_UNDEFINED,0,NULL);
    if(!JS_IsException(result))return result;
    script_report_uncaught(script_context(ctx),NULL,false);
    return JS_UNDEFINED;
}
static JSValue queue_microtask(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if (!argc || !JS_IsFunction(ctx,argv[0])) return JS_ThrowTypeError(ctx,"queueMicrotask requires a function");
    if (JS_EnqueueJob(ctx,microtask,1,argv)<0) return JS_EXCEPTION;
    return JS_UNDEFINED;
}
double script_performance_now(AsterScript *s)
{
    uint64_t now=s->owner->config.platform.now_ns(s->owner->config.platform.context);
    return now>=s->time_origin?(double)(now-s->time_origin)/1000000:0;
}
static JSValue performance_now(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argc; (void)argv;
    return JS_NewFloat64(ctx,script_performance_now(script_context(ctx)));
}
int script_tasks_init(AsterScript *s)
{
    static const JSCFunctionListEntry functions[]={
        JS_CFUNC_MAGIC_DEF("setTimeout",1,set_timer,0), JS_CFUNC_MAGIC_DEF("setInterval",1,set_timer,1),
        JS_CFUNC_DEF("clearTimeout",1,clear_timer), JS_CFUNC_DEF("clearInterval",1,clear_timer),
        JS_CFUNC_DEF("queueMicrotask",1,queue_microtask),
        JS_CFUNC_DEF("reportError",1,script_window_report_error)
    };
    JSContext *ctx=s->context; JSValue global=JS_GetGlobalObject(ctx);
    int status=JS_SetPropertyFunctionList(ctx,global,functions,sizeof(functions)/sizeof(functions[0]));
    JSValue performance=JS_NewObject(ctx);
    if (JS_SetPropertyStr(ctx,performance,"now",JS_NewCFunction(ctx,performance_now,"now",0))<0) status=-1;
    if (JS_SetPropertyStr(ctx,global,"performance",performance)<0) status=-1;
    JS_FreeValue(ctx,global); if(status==0)status=script_frames_init(s);return status;
}
void script_tasks_destroy(AsterScript *s)
{
    script_timing_clear(s);
    script_frames_destroy(s);
    while (s->timers) { aster_timer_cancel(s->owner,s->timers->host_id); timer_free(s->timers); }
}
