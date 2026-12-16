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
struct ScriptPortTask {
    struct ScriptPortTask *next;
    JSValue callback;
};
struct ScriptIdleTask {
    struct ScriptIdleTask *next, *prev;
    JSValue callback;
    uint64_t timeout_due_ns;
    uint32_t id;
    bool has_timeout;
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
static void fire_port_task(Aster *owner,void *opaque)
{
    AsterScript *s=opaque;
    struct ScriptPortTask *task=s->port_tasks;
    if (!task) return;
    s->port_tasks=task->next;
    if (!s->port_tasks) s->port_tasks_tail=NULL;
    else if (!owner->closed) (void)aster_defer(owner,&s->port_deferred,fire_port_task,s);
    JSValue cb=task->callback;
    aster_free(owner,task);
    uint64_t failures=owner->memory.allocation_failures;
    script_enter(s);
    JSValue result=JS_Call(s->context,cb,JS_UNDEFINED,0,NULL);
    if (JS_IsException(result)) {
        if (!owner->closed && owner->task_error==ASTER_OK) {
            if (owner->memory.allocation_failures!=failures) owner->task_error=ASTER_NOMEM;
            else if (s->interrupted) owner->task_error=ASTER_LIMIT;
        }
        script_report_uncaught(s,NULL,false);
    }
    JS_FreeValue(s->context,result);
    JS_FreeValue(s->context,cb);
    script_leave(s);
}
static void idle_unlink_free(AsterScript *s,struct ScriptIdleTask *t)
{
    if (t->prev) t->prev->next=t->next; else s->idle_tasks=t->next;
    if (t->next) t->next->prev=t->prev; else s->idle_tasks_tail=t->prev;
    JS_FreeValue(s->context,t->callback);
    aster_free(s->owner,t);
}
uint64_t script_idle_delay(void *opaque,bool *has_timed_out)
{
    AsterScript *s=opaque;
    if (has_timed_out) *has_timed_out=false;
    if (!s || !s->idle_tasks || s->owner->closed) return UINT64_MAX;
    uint64_t now=aster_now_ns(s->owner);
    for (struct ScriptIdleTask *t=s->idle_tasks;t;t=t->next) {
        if (t->has_timeout && t->timeout_due_ns<=now) {
            if (has_timed_out) *has_timed_out=true;
            return 0;
        }
    }
    return 0;
}
AsterStatus script_idle_pump(void *opaque,size_t *remaining,uint64_t idle_deadline_ns,bool timed_out_only)
{
    AsterScript *s=opaque;
    Aster *a=s->owner;
    if (!s->idle_tasks || !*remaining || a->closed) return a->closed ? ASTER_CLOSED : ASTER_OK;
    struct ScriptIdleTask *stop=s->idle_tasks_tail;
    AsterStatus status=ASTER_OK;
    struct ScriptIdleTask *cur=s->idle_tasks;
    while (cur && *remaining && !a->closed && status==ASTER_OK) {
        bool is_last=(cur==stop);
        struct ScriptIdleTask *next=cur->next;
        uint64_t now=aster_now_ns(a);
        bool did_timeout=cur->has_timeout && cur->timeout_due_ns<=now;
        if (timed_out_only && !did_timeout) {
            if (is_last) break;
            cur=next;
            continue;
        }
        if (cur->prev) cur->prev->next=cur->next; else s->idle_tasks=cur->next;
        if (cur->next) cur->next->prev=cur->prev; else s->idle_tasks_tail=cur->prev;
        JSValue cb=cur->callback;
        aster_free(a,cur);
        --*remaining;
        if (a->turn_ctx) ++a->turn_ctx->tasks_run;
        uint32_t token=++s->active_idle_token;
        if (!token) token=++s->active_idle_token;
        uint64_t prev_deadline=s->active_idle_deadline_ns;
        bool prev_in_idle=s->in_idle_callback;
        s->active_idle_deadline_ns=did_timeout && timed_out_only ? now : idle_deadline_ns;
        s->in_idle_callback=true;
        uint64_t failures=a->memory.allocation_failures;
        script_enter(s);
        JSValue args[2]={JS_NewUint32(s->context,token),JS_NewBool(s->context,did_timeout)};
        JSValue res=JS_Call(s->context,cb,JS_UNDEFINED,2,args);
        if (JS_IsException(res)) {
            if (a->memory.allocation_failures!=failures) status=ASTER_NOMEM;
            else if (s->interrupted) status=ASTER_LIMIT;
            script_report_uncaught(s,NULL,false);
        }
        JS_FreeValue(s->context,res);
        JS_FreeValue(s->context,args[0]);
        JS_FreeValue(s->context,args[1]);
        JS_FreeValue(s->context,cb);
        script_leave(s);
        s->in_idle_callback=prev_in_idle;
        s->active_idle_deadline_ns=prev_deadline;
        if (status==ASTER_OK && !a->closed) {
            status=script_checkpoint_turn(s);
            if (status==ASTER_INVALID) status=ASTER_OK;
        }
        if (is_last || status!=ASTER_OK || a->closed) break;
        if (aster_turn_budget_exhausted(a) || aster_turn_input_pending(a)) break;
        if (!timed_out_only && aster_now_ns(a)>=idle_deadline_ns) break;
        cur=next;
    }
    return a->closed ? ASTER_CLOSED : status;
}
JSValue script_task_bridge(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    AsterScript *s=script_context(ctx);
    int32_t op=0;
    if (argc<1 || JS_ToInt32(ctx,&op,argv[0])<0) return JS_EXCEPTION;
    if (s->owner->closed) return script_status(ctx,ASTER_CLOSED);
    if (op==0) {
        if (argc<2 || !JS_IsFunction(ctx,argv[1])) return JS_ThrowTypeError(ctx,"Task callback required");
        struct ScriptPortTask *task=aster_allocate(s->owner,sizeof(*task));
        if (!task) return JS_ThrowOutOfMemory(ctx);
        task->next=NULL;
        task->callback=JS_DupValue(ctx,argv[1]);
        if (s->port_tasks_tail) s->port_tasks_tail->next=task;
        else s->port_tasks=task;
        s->port_tasks_tail=task;
        if (!s->port_deferred.queued_in) {
            AsterStatus st=aster_defer(s->owner,&s->port_deferred,fire_port_task,s);
            if (st!=ASTER_OK) return script_status(ctx,st);
        }
        return JS_UNDEFINED;
    }
    if (op==1) {
        if (argc<2 || !JS_IsFunction(ctx,argv[1])) return JS_ThrowTypeError(ctx,"IdleRequestCallback required");
        int32_t timeout_ms=0;
        bool has_timeout=argc>3 && JS_ToBool(ctx,argv[3])>0;
        if (has_timeout && JS_ToInt32(ctx,&timeout_ms,argv[2])<0) return JS_EXCEPTION;
        if (timeout_ms<0) timeout_ms=0;
        struct ScriptIdleTask *t=aster_allocate(s->owner,sizeof(*t));
        if (!t) return JS_ThrowOutOfMemory(ctx);
        uint32_t id=++s->next_idle_id;
        if (!id) id=++s->next_idle_id;
        uint64_t now=aster_now_ns(s->owner);
        uint64_t delta=(uint64_t)timeout_ms*UINT64_C(1000000);
        uint64_t due=has_timeout ? (UINT64_MAX-now<delta ? UINT64_MAX : now+delta) : UINT64_MAX;
        *t=(struct ScriptIdleTask){.prev=s->idle_tasks_tail,.callback=JS_DupValue(ctx,argv[1]),
            .timeout_due_ns=due,.id=id,.has_timeout=has_timeout};
        if (s->idle_tasks_tail) s->idle_tasks_tail->next=t;
        else s->idle_tasks=t;
        s->idle_tasks_tail=t;
        aster_wake(s->owner);
        return JS_NewUint32(ctx,id);
    }
    if (op==2) {
        uint32_t id=0;
        if (argc>1 && JS_ToUint32(ctx,&id,argv[1])<0) return JS_EXCEPTION;
        for (struct ScriptIdleTask *t=s->idle_tasks;t;t=t->next) {
            if (t->id==id) { idle_unlink_free(s,t); break; }
        }
        return JS_UNDEFINED;
    }
    if (op==3) {
        uint32_t token=0;
        if (argc>1 && JS_ToUint32(ctx,&token,argv[1])<0) return JS_EXCEPTION;
        if (!s->in_idle_callback || !token || token!=s->active_idle_token ||
            s->owner->closed || aster_turn_input_pending(s->owner))
            return JS_NewFloat64(ctx,0.0);
        uint64_t now=aster_now_ns(s->owner);
        uint64_t end=s->active_idle_deadline_ns;
        uint64_t turn_rem=aster_turn_remaining_ns(s->owner);
        if (turn_rem!=UINT64_MAX) {
            uint64_t turn_end=UINT64_MAX-now<turn_rem ? UINT64_MAX : now+turn_rem;
            if (turn_end<end) end=turn_end;
        }
        if (end<=now) return JS_NewFloat64(ctx,0.0);
        double ms=(double)(end-now)/1000000.0;
        if (ms>50.0) ms=50.0;
        return JS_NewFloat64(ctx,ms);
    }
    return JS_ThrowTypeError(ctx,"Invalid task bridge op");
}
void script_tasks_destroy(AsterScript *s)
{
    script_timing_clear(s);
    script_frames_destroy(s);
    aster_deferred_cancel(s->owner,&s->port_deferred);
    while (s->port_tasks) {
        struct ScriptPortTask *task=s->port_tasks;
        s->port_tasks=task->next;
        JS_FreeValue(s->context,task->callback);
        aster_free(s->owner,task);
    }
    s->port_tasks_tail=NULL;
    while (s->idle_tasks) idle_unlink_free(s,s->idle_tasks);
    s->in_idle_callback=false;
    while (s->timers) { aster_timer_cancel(s->owner,s->timers->host_id); timer_free(s->timers); }
}
