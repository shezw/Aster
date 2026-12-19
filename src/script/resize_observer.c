/* Aster | Post-layout resize observations | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "resize_observer_bytecode.inc"

typedef struct ResizeObserver ResizeObserver;
typedef struct ResizeWatch {
    struct ResizeWatch *next,*on_target;
    ResizeObserver *observer;
    ScriptNode *target;
    uint64_t serial;
    double last[2];
    unsigned box;
} ResizeWatch;
struct ResizeObserver {
    AsterScript *script;
    ResizeObserver *next;
    JSValue self,callback;
    uint64_t serial;
    ResizeWatch *targets,*tail;
};
/* Only an active delivery holds the targets strongly. User callbacks may
 * unobserve, disconnect, release JS wrappers, or register more targets. */
typedef struct ResizeSample {
    struct ResizeSample *next;
    JSValue target;
    uint64_t serial;
    size_t depth;
    double values[8];
} ResizeSample;
typedef struct ResizeBatch {
    struct ResizeBatch *next;
    JSValue observer;
    ResizeSample *first,*last;
} ResizeBatch;
typedef struct ResizeState {
    ResizeObserver *observers;
    ResizeBatch *batch,*tail;
    uint64_t serial,generation,retry;
    size_t depth,shallowest;
    bool dirty,round;
} ResizeState;
static JSClassID resize_id;

static void remove_watch(ResizeWatch *watch)
{
    ResizeObserver *o=watch->observer;
    ResizeWatch **node_link=&watch->target->resize_watches;
    while(*node_link!=watch)node_link=&(*node_link)->on_target;
    *node_link=watch->on_target;
    ResizeWatch *prev=NULL,**link=&o->targets;
    while(*link!=watch){prev=*link;link=&(*link)->next;}
    *link=watch->next;
    if(o->tail==watch)o->tail=prev;
    if(!o->targets){
        ResizeObserver **slot=&o->script->resize->observers;
        while(*slot!=o)slot=&(*slot)->next;
        *slot=o->next;o->next=NULL;
    }
    aster_free(o->script->owner,watch);
    JS_FreeValueRT(o->script->runtime,o->self);
}
void script_resize_node_free(ScriptNode *node)
{
    while(node->resize_watches)remove_watch(node->resize_watches);
}
void script_resize_node_mark(JSRuntime *rt,ScriptNode *node,JS_MarkFunc *mark)
{
    for(ResizeWatch *w=node->resize_watches;w;w=w->on_target)JS_MarkValue(rt,w->observer->self,mark);
}
static void finalize(JSRuntime *rt,JSValue value)
{
    ResizeObserver *o=JS_GetOpaque(value,resize_id);
    if(!o)return;
    while(o->targets)remove_watch(o->targets);
    JS_FreeValueRT(rt,o->callback);
    aster_free(o->script->owner,o);
}
static void mark_callback(JSRuntime *rt,JSValueConst value,JS_MarkFunc *mark)
{
    ResizeObserver *o=JS_GetOpaque(value,resize_id);
    if(o)JS_MarkValue(rt,o->callback,mark);
}
static JSValue create(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(argc<2 || !JS_IsFunction(ctx,argv[1]))return JS_ThrowTypeError(ctx,"Resize callback required");
    AsterScript *s=script_context(ctx);
    if(!s->resize){
        s->resize=aster_allocate(s->owner,sizeof(*s->resize));
        if(!s->resize)return JS_ThrowOutOfMemory(ctx);
        *s->resize=(ResizeState){0};
    }
    JSValue obj=JS_NewObjectProtoClass(ctx,argv[0],resize_id);
    if(JS_IsException(obj))return obj;
    ResizeObserver *o=aster_allocate(s->owner,sizeof(*o));
    if(!o){JS_FreeValue(ctx,obj);return JS_ThrowOutOfMemory(ctx);}
    *o=(ResizeObserver){.script=s,.self=obj,.callback=JS_DupValue(ctx,argv[1]),.serial=++s->resize->serial};
    JS_SetOpaque(obj,o);return obj;
}
static ResizeWatch *registration(ResizeObserver *o,ScriptNode *target)
{
    for(ResizeWatch *w=target->resize_watches;w;w=w->on_target)if(w->observer==o)return w;
    return NULL;
}
enum { CHECK,OBSERVE,UNOBSERVE,DISCONNECT };
static JSValue operation(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    (void)self;
    ResizeObserver *o=JS_GetOpaque2(ctx,argc?argv[0]:JS_UNDEFINED,resize_id);
    if(!o)return JS_EXCEPTION;
    if(op==DISCONNECT){while(o->targets)remove_watch(o->targets);return JS_UNDEFINED;}
    AsterScript *s=o->script;
    ScriptNode *b=script_binding2(ctx,argc>1?argv[1]:JS_UNDEFINED);
    if(!b)return JS_EXCEPTION;
    if(b->node->type!=ASTER_NODE_ELEMENT)return JS_ThrowTypeError(ctx,"Element required");
    if(op==CHECK)return JS_UNDEFINED;
    ResizeWatch *old=registration(o,b);
    if(op==UNOBSERVE){if(old)remove_watch(old);return JS_UNDEFINED;}
    unsigned box=JS_VALUE_GET_INT(argv[2]);
    if(old && old->box==box)return JS_UNDEFINED;
    ResizeWatch *w=aster_allocate(s->owner,sizeof(*w));
    if(!w)return JS_ThrowOutOfMemory(ctx);
    if(old)remove_watch(old);
    if(!o->targets){
        ResizeObserver **slot=&s->resize->observers;
        while(*slot && (*slot)->serial<o->serial)slot=&(*slot)->next;
        o->next=*slot;*slot=o;
    }
    *w=(ResizeWatch){.observer=o,.target=b,.serial=++s->resize->serial,.box=box,.last={-1,-1},.on_target=b->resize_watches};
    JS_DupValue(ctx,o->self);b->resize_watches=w;
    if(o->tail)o->tail->next=w;else o->targets=w;
    o->tail=w;s->resize->dirty=true;s->owner->render_requested=true;
    aster_wake(s->owner);return JS_UNDEFINED;
}
static void release_batch(AsterScript *s,ResizeBatch *batch)
{
    while(batch->first){
        ResizeSample *sample=batch->first;batch->first=sample->next;
        JS_FreeValue(s->context,sample->target);aster_free(s->owner,sample);
    }
    JS_FreeValue(s->context,batch->observer);aster_free(s->owner,batch);
}
static void clear_batches(AsterScript *s)
{
    ResizeState *r=s->resize;
    while(r->batch){ResizeBatch *b=r->batch;r->batch=b->next;release_batch(s,b);}
    r->tail=NULL;
}
static AsterStatus gather(AsterScript *s,bool *skipped)
{
    ResizeState *r=s->resize;
    for(ResizeObserver *o=r->observers;o;o=o->next){
        ResizeBatch *batch=NULL;
        for(ResizeWatch *w=o->targets;w;w=w->next){
            double values[8]={0};AsterNode *target=w->target->node;
            AsterDocument *doc=target->document;
            if(doc->view_resize_box){
                AsterStatus st=doc->view_resize_box(doc->view,target,values);
                if(st!=ASTER_OK)return st;
            }
            const double *size=values+2+w->box*2;
            if(size[0]==w->last[0] && size[1]==w->last[1])continue;
            size_t depth=0;
            AsterNode *root=target;
            for(AsterNode *p=target;p;p=p->parent?p->parent:dom_shadow_host(p)){++depth;root=p;}
            bool connected=(root && root->type==ASTER_NODE_DOCUMENT);
            if(!connected)depth=SIZE_MAX;
            if(connected && depth<=r->depth){*skipped=true;continue;}
            if(!batch){
                batch=aster_allocate(s->owner,sizeof(*batch));if(!batch)return ASTER_NOMEM;
                *batch=(ResizeBatch){.observer=JS_DupValue(s->context,o->self)};
                if(r->tail)r->tail->next=batch;else r->batch=batch;
                r->tail=batch;
            }
            ResizeSample *sample=aster_allocate(s->owner,sizeof(*sample));
            if(!sample)return ASTER_NOMEM;
            *sample=(ResizeSample){.target=JS_DupValue(s->context,w->target->weak),.serial=w->serial,.depth=depth};
            memcpy(sample->values,values,sizeof(values));
            if(batch->last)batch->last->next=sample;else batch->first=sample;
            batch->last=sample;
        }
    }
    return ASTER_OK;
}
static AsterStatus broadcast(AsterScript *s,ResizeBatch *batch,size_t *shallowest)
{
    JSContext *ctx=s->context;
    ResizeObserver *o=JS_GetOpaque(batch->observer,resize_id);
    JSValue entries=JS_NewArray(ctx);
    uint32_t count=0;
    if(JS_IsException(entries))return ASTER_NOMEM;
    for(ResizeSample *p=batch->first;p;p=p->next){
        ScriptNode *target=script_binding(s,p->target);
        ResizeWatch *w=registration(o,target);
        if(!w || w->serial!=p->serial)continue;
        JSValue args[9]={p->target};
        for(unsigned i=0;i<8;++i)args[i+1]=JS_NewFloat64(ctx,p->values[i]);
        JSValue entry=JS_Call(ctx,s->resize_entry,JS_UNDEFINED,9,args);
        for(unsigned i=1;i<9;++i)JS_FreeValue(ctx,args[i]);
        if(JS_IsException(entry) || JS_DefinePropertyValueUint32(ctx,entries,count++,entry,JS_PROP_C_W_E)<0){
            JS_FreeValue(ctx,entries);return ASTER_NOMEM;
        }
    }
    AsterStatus status=ASTER_OK;
    if(count){
        for(ResizeSample *p=batch->first;p;p=p->next){
            ResizeWatch *w=registration(o,script_binding(s,p->target));
            if(!w || w->serial!=p->serial)continue;
            memcpy(w->last,p->values+2+w->box*2,sizeof(w->last));
            if(p->depth<*shallowest)*shallowest=p->depth;
        }
        JSValue args[]={entries,batch->observer};
        uint64_t failures=s->owner->memory.allocation_failures;
        JSValue result=JS_Call(ctx,o->callback,batch->observer,2,args);
        if(JS_IsException(result)){
            if(s->owner->memory.allocation_failures!=failures)status=ASTER_NOMEM;
            else if(s->interrupted)status=ASTER_LIMIT;
            script_report_uncaught(s,NULL,false);
        }
        JS_FreeValue(ctx,result);
    }
    JS_FreeValue(ctx,entries);return status;
}
static AsterStatus loop_error(AsterScript *s)
{
    JSContext *ctx=s->context;
    JSValue event=JS_Call(ctx,s->resize_error,JS_UNDEFINED,0,NULL);
    JSValue global=JS_GetGlobalObject(ctx);
    JSValue result=JS_IsException(event)?JS_EXCEPTION:script_dispatch(s,global,event,true,true);
    bool ok=!JS_IsException(result);
    if(ok && JS_ToBool(ctx,result)){
        static const char message[]="ResizeObserver loop completed with undelivered notifications.";
        script_log(s,true,message,sizeof(message)-1);
    }
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,global);JS_FreeValue(ctx,event);
    if(!ok)script_report_exception(s);
    return ASTER_OK;
}
AsterStatus script_resize_deliver(AsterScript *s,size_t *remaining,bool *complete)
{
    ResizeState *r=s->resize;AsterDocument *d=s->document;
    if(!r || !d->view || (!r->observers && !r->round))return ASTER_OK;
    uint64_t now=aster_render_now_ns(s->owner);
    if(r->retry && now<r->retry && !s->ran_frame_callbacks)return ASTER_OK;
    if(!r->round && !r->dirty && r->generation==d->resize_generation)return ASTER_OK;
    AsterStatus status=ASTER_OK;
    for(;;){
        if(r->round && !r->batch){
            r->round=false;r->depth=r->shallowest;
            status=d->view_flush(d->view,true);
            if(status!=ASTER_OK)break;
        }
        if(!r->round){
            if(!*remaining){*complete=false;return ASTER_OK;}
            bool skipped=false;r->dirty=false;r->retry=0;r->generation=d->resize_generation;
            status=gather(s,&skipped);if(status!=ASTER_OK)break;
            if(!r->batch){
                r->depth=0;
                if(skipped){
                    uint64_t interval=aster_get_js_frame_interval_ns(s->owner);
                    r->retry=(interval==UINT64_MAX || UINT64_MAX-now<interval)?UINT64_MAX:now+interval;r->dirty=true;
                    script_enter(s);status=loop_error(s);script_leave(s);
                }
                return status;
            }
            r->shallowest=SIZE_MAX;r->round=true;
        }
        if(!*remaining){*complete=false;return ASTER_OK;}
        ResizeBatch *b=r->batch;r->batch=b->next;if(!r->batch)r->tail=NULL;
        --*remaining;
        if(s->owner->turn_ctx)++s->owner->turn_ctx->tasks_run;
        script_enter(s);status=broadcast(s,b,&r->shallowest);script_leave(s);
        release_batch(s,b);
        if(status==ASTER_OK && !s->owner->closed)status=script_checkpoint_turn(s);
        if(status==ASTER_INVALID)status=ASTER_OK;
        if(status!=ASTER_OK || s->owner->closed)break;
        if(!r->batch){
            r->round=false;r->depth=r->shallowest;
            status=d->view_flush(d->view,true);
            if(status!=ASTER_OK)break;
            bool skipped=false;r->dirty=false;r->retry=0;r->generation=d->resize_generation;
            status=gather(s,&skipped);if(status!=ASTER_OK)break;
            if(!r->batch){
                r->depth=0;
                if(skipped){
                    uint64_t interval=aster_get_js_frame_interval_ns(s->owner);
                    r->retry=(interval==UINT64_MAX || UINT64_MAX-now<interval)?UINT64_MAX:now+interval;r->dirty=true;
                    script_enter(s);status=loop_error(s);script_leave(s);
                }
                return status;
            }
            r->shallowest=SIZE_MAX;r->round=true;
        }
        if(aster_turn_budget_exhausted(s->owner)){*complete=false;return ASTER_OK;}
    }
    clear_batches(s);r->round=false;r->depth=0;r->dirty=true;
    return s->owner->closed?ASTER_CLOSED:status;
}
uint64_t script_resize_delay(AsterScript *s)
{
    ResizeState *r=s->resize;
    if(!s->document->view || !r || !r->observers)return UINT64_MAX;
    if(r->retry){
        if(r->retry==UINT64_MAX)return UINT64_MAX;
        uint64_t now=aster_now_ns(s->owner);return r->retry>now?r->retry-now:0;
    }
    if(!r->dirty && r->generation==s->document->resize_generation)return UINT64_MAX;
    uint64_t frames=s->frames?aster_js_frame_delay_ns(s->owner):0;
    return frames==UINT64_MAX?0:frames;
}
void script_resize_close(AsterScript *s)
{
    ResizeState *r=s->resize;
    if(r){
        clear_batches(s);
        while(r->observers)remove_watch(r->observers->targets);
        aster_free(s->owner,r);s->resize=NULL;
    }
    JS_FreeValue(s->context,s->resize_entry);JS_FreeValue(s->context,s->resize_error);
    s->resize_entry=s->resize_error=JS_UNDEFINED;
}
int script_resize_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    JS_NewClassID(&resize_id);
    JSClassDef cls={.class_name="ResizeObserver",.gc_mark=mark_callback,.finalizer=finalize};
    if(script_ensure_class(s->runtime,resize_id,&cls)<0)return -1;
    static const JSCFunctionListEntry ops[]={
        JS_CFUNC_DEF("create",2,create),JS_CFUNC_MAGIC_DEF("check",2,operation,CHECK),
        JS_CFUNC_MAGIC_DEF("observe",3,operation,OBSERVE),JS_CFUNC_MAGIC_DEF("unobserve",2,operation,UNOBSERVE),
        JS_CFUNC_MAGIC_DEF("disconnect",1,operation,DISCONNECT)};
    JSValue api=JS_NewObject(ctx);
    if(JS_IsException(api))return -1;
    bool ok=JS_SetPropertyFunctionList(ctx,api,ops,sizeof(ops)/sizeof(*ops))>=0;
    JSValue init=ok?script_eval_builtin(ctx,resize_observer_bytecode,sizeof(resize_observer_bytecode)):JS_EXCEPTION;
    JSValue helpers=JS_IsException(init)?JS_EXCEPTION:JS_Call(ctx,init,JS_UNDEFINED,1,&api);
    if(!JS_IsException(helpers)){
        s->resize_entry=JS_GetPropertyUint32(ctx,helpers,0);s->resize_error=JS_GetPropertyUint32(ctx,helpers,1);
    }
    ok=!JS_IsException(helpers) && JS_IsFunction(ctx,s->resize_entry) && JS_IsFunction(ctx,s->resize_error);
    JS_FreeValue(ctx,api);JS_FreeValue(ctx,init);JS_FreeValue(ctx,helpers);return ok?0:-1;
}
