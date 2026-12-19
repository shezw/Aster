/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include <string.h>

/* Registered targets hold the observer. Its back-links to targets are weak.
 * Each observation/update has distinct options, shared only by its transients. */
enum { SUBTREE=8, ATTRIBUTE_OLD=16, CHARACTER_OLD=32, FILTER=64 };
typedef struct {
    size_t refs;
    unsigned flags;
    uint32_t count;
    HtmlBuffer names[];
} ObserverOptions;
typedef struct Observer Observer;
struct ScriptRegistration {
    ScriptNode *target;
    Observer *observer;
    ObserverOptions *options;
    bool transient;
    ScriptRegistration *next_node,*next_observer;
};
typedef struct ObserverRecord {
    JSValue row;
    struct ObserverRecord *next;
} ObserverRecord;
struct Observer {
    AsterScript *script;
    JSValue self,callback;
    uint64_t creation_index;
    ScriptRegistration *registrations;
    ObserverRecord *first,*last;
    Observer *match_next;
    bool queued,matching,want_old;
};
struct ScriptPendingObserver { JSValue object; uint64_t creation_index; ScriptPendingObserver *next; };
typedef struct ScriptPendingSlot {
    DomSlot *slot;
    JSValue wrapper;
    struct ScriptPendingSlot *next;
} ScriptPendingSlot;
static JSClassID observer_id;
static void mutation(void *,const DomMutation *);

static void release_options(Aster *a,ObserverOptions *options)
{
    if(--options->refs)return;
    for(uint32_t i=0;i<options->count;++i)html_buffer_free(a,&options->names[i]);
    aster_free(a,options);
}
static void unregister(ScriptRegistration *r)
{
    Observer *o=r->observer;
    AsterScript *s=o->script;
    ScriptRegistration **item=&r->target->observers;
    while(*item!=r)item=&(*item)->next_node;
    *item=r->next_node;
    item=&o->registrations;
    while(*item!=r)item=&(*item)->next_observer;
    *item=r->next_observer;
    release_options(s->owner,r->options);
    aster_free(s->owner,r);
    if(!--s->registrations)s->owner->observe_mutation=NULL;
    JS_FreeValueRT(s->runtime,o->self);
}
static void clear_transients(Observer *o,ObserverOptions *source)
{
    for(ScriptRegistration *r=o->registrations,*next;r;r=next){
        next=r->next_observer;
        if(r->transient && (!source || r->options==source))unregister(r);
    }
}
static bool register_target(Observer *o,ScriptNode *b,ObserverOptions *options,bool transient)
{
    AsterScript *s=o->script;
    ScriptRegistration *r=aster_allocate(s->owner,sizeof(*r));
    if(!r)return false;
    *r=(ScriptRegistration){.target=b,.observer=o,.options=options,.transient=transient,.next_observer=o->registrations};
    ++options->refs;
    JS_DupValue(s->context,o->self);
    ScriptRegistration **end=&b->observers;
    while(*end)end=&(*end)->next_node;
    *end=r;
    o->registrations=r;
    ++s->registrations;
    s->owner->observe_mutation=mutation;
    return true;
}
void script_observer_node_mark(JSRuntime *rt,ScriptNode *node,JS_MarkFunc *mark)
{
    for(ScriptRegistration *r=node->observers;r;r=r->next_node)JS_MarkValue(rt,r->observer->self,mark);
}
void script_observer_node_free(ScriptNode *node)
{
    while(node->observers)unregister(node->observers);
}
static void clear_records(Observer *o)
{
    while(o->first){
        ObserverRecord *r=o->first;
        o->first=r->next;
        JS_FreeValueRT(o->script->runtime,r->row);
        aster_free(o->script->owner,r);
    }
    o->last=NULL;
}
static void observer_free(JSRuntime *rt,JSValue value)
{
    Observer *o=JS_GetOpaque(value,observer_id);
    if(!o)return;
    while(o->registrations)unregister(o->registrations);
    clear_records(o);
    JS_FreeValueRT(rt,o->callback);
    aster_free(o->script->owner,o);
}
static void observer_mark(JSRuntime *rt,JSValueConst value,JS_MarkFunc *mark)
{
    Observer *o=JS_GetOpaque(value,observer_id);
    if(!o)return;
    JS_MarkValue(rt,o->callback,mark);
    for(ObserverRecord *r=o->first;r;r=r->next)JS_MarkValue(rt,r->row,mark);
}
static JSValue create(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(argc<2 || !JS_IsFunction(ctx,argv[1]))return JS_ThrowTypeError(ctx,"Mutation callback required");
    AsterScript *s=script_context(ctx);
    JSValue obj=JS_NewObjectProtoClass(ctx,argv[0],s->observer_class);
    if(JS_IsException(obj))return obj;
    Observer *o=aster_allocate(s->owner,sizeof(*o));
    if(!o){JS_FreeValue(ctx,obj);return JS_ThrowOutOfMemory(ctx);}
    *o=(Observer){.script=s,.self=obj,.callback=JS_DupValue(ctx,argv[1]),.creation_index=++s->observer_serial};
    JS_SetOpaque(obj,o);
    return obj;
}
static JSValue check(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(argc<2)return JS_ThrowTypeError(ctx,"Observer and Node required");
    if(!JS_GetOpaque2(ctx,argv[0],observer_id) || !script_node(ctx,argv[1]))return JS_EXCEPTION;
    return JS_UNDEFINED;
}
static ObserverOptions *read_options(AsterScript *s,unsigned flags,JSValueConst names,uint32_t count)
{
    JSContext *ctx=s->context;
    size_t entries=count;
    if(entries>(SIZE_MAX-sizeof(ObserverOptions))/sizeof(HtmlBuffer))goto oom;
    size_t bytes=sizeof(ObserverOptions)+(size_t)count*sizeof(HtmlBuffer);
    ObserverOptions *opt=aster_allocate(s->owner,bytes);
    if(!opt)goto oom;
    memset(opt,0,bytes);opt->refs=1;opt->flags=flags;opt->count=count;
    for(uint32_t i=0;i<count;++i){
        JSValue v=JS_GetPropertyUint32(ctx,names,i);
        size_t length=0;
        const char *str=JS_IsException(v)?NULL:JS_ToCStringLen(ctx,&length,v);
        JS_FreeValue(ctx,v);
        if(!str){release_options(s->owner,opt);return NULL;}
        bool ok=html_buffer_append(s->owner,&opt->names[i],str,length);
        JS_FreeCString(ctx,str);
        if(!ok){release_options(s->owner,opt);goto oom;}
    }
    return opt;
oom:
    JS_ThrowOutOfMemory(ctx);return NULL;
}
static JSValue observe(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(argc<5)return JS_ThrowTypeError(ctx,"Missing observation arguments");
    Observer *o=JS_GetOpaque2(ctx,argv[0],observer_id);
    if(!o)return JS_EXCEPTION;
    ScriptNode *b=script_binding2(ctx,argv[1]);
    uint32_t flags,count;
    if(!b || JS_ToUint32(ctx,&flags,argv[2]) || JS_ToUint32(ctx,&count,argv[4]))return JS_EXCEPTION;
    ObserverOptions *opt=read_options(o->script,flags,argv[3],count);
    if(!opt)return JS_EXCEPTION;
    for(ScriptRegistration *r=b->observers;r;r=r->next_node){
        if(r->observer!=o || r->transient)continue;
        clear_transients(o,r->options);
        release_options(o->script->owner,r->options);
        r->options=opt;
        return JS_UNDEFINED;
    }
    bool ok=register_target(o,b,opt,false);
    release_options(o->script->owner,opt);
    return ok?JS_UNDEFINED:JS_ThrowOutOfMemory(ctx);
}
static JSValue disconnect(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    Observer *o=JS_GetOpaque2(ctx,argc?argv[0]:JS_UNDEFINED,observer_id);
    if(!o)return JS_EXCEPTION;
    while(o->registrations)unregister(o->registrations);
    clear_records(o);return JS_UNDEFINED;
}
static bool put(JSContext *ctx,JSValueConst array,uint32_t index,JSValue value)
{
    return !JS_IsException(value) && JS_DefinePropertyValueUint32(ctx,array,index,value,JS_PROP_C_W_E)>=0;
}
static JSValue nodes(AsterScript *s,AsterNode *first,AsterNode *last)
{
    JSContext *ctx=s->context;
    JSValue arr=JS_NewArray(ctx);
    if(JS_IsException(arr))return arr;
    uint32_t index=0;
    for(AsterNode *n=first;n;n=n->next){
        if(!put(ctx,arr,index++,script_wrap_pending(s,n))){JS_FreeValue(ctx,arr);return JS_EXCEPTION;}
        if(n==last)break;
    }
    return arr;
}
static JSValue string_or_null(JSContext *ctx,const HtmlBuffer *buf)
{ return buf?JS_NewStringLen(ctx,html_string(buf),buf->length):JS_NULL; }
static bool queue_record(Observer *o,const DomMutation *m)
{
    AsterScript *s=o->script;
    JSContext *ctx=s->context;
    JSValue row=JS_NewArray(ctx);
    if(JS_IsException(row))return false;
    const char *type=m->kind==DOM_ATTRIBUTES?"attributes":m->kind==DOM_CHARACTER_DATA?"characterData":"childList";
    AsterStringView uri=dom_namespace_uri(m->target->document,m->ns);
    if(!put(ctx,row,0,JS_NewString(ctx,type)) ||
       !put(ctx,row,1,script_wrap_pending(s,m->target)) ||
       !put(ctx,row,2,nodes(s,m->added_first,m->added_last)) ||
       !put(ctx,row,3,nodes(s,m->removed_first,m->removed_last)) ||
       !put(ctx,row,4,script_wrap_pending(s,m->previous)) ||
       !put(ctx,row,5,script_wrap_pending(s,m->next)) ||
       !put(ctx,row,6,string_or_null(ctx,m->name)) ||
       !put(ctx,row,7,m->ns==ASTER_NS_NONE?JS_NULL:JS_NewStringLen(ctx,uri.data,uri.length)) ||
       !put(ctx,row,8,string_or_null(ctx,o->want_old?m->old:NULL))){
        JS_FreeValue(ctx,row);return false;
    }
    ObserverRecord *r=aster_allocate(s->owner,sizeof(*r));
    if(!r){JS_FreeValue(ctx,row);JS_ThrowOutOfMemory(ctx);return false;}
    *r=(ObserverRecord){.row=row};
    if(o->last)o->last->next=r;else o->first=r;
    o->last=r;return true;
}
static JSValue take_records(Observer *o)
{
    JSContext *ctx=o->script->context;
    JSValue result=JS_NewArray(ctx);
    if(JS_IsException(result) || !o->first)return result;
    JSValue convert=JS_GetPropertyStr(ctx,o->script->helpers,"mutationRecord");
    if(JS_IsException(convert)){JS_FreeValue(ctx,result);return JS_EXCEPTION;}
    uint32_t index=0;
    for(ObserverRecord *r=o->first;r;r=r->next){
        if(!put(ctx,result,index++,JS_Call(ctx,convert,JS_UNDEFINED,1,&r->row))){
            JS_FreeValue(ctx,result);result=JS_EXCEPTION;break;
        }
    }
    JS_FreeValue(ctx,convert);
    if(!JS_IsException(result))clear_records(o);
    return result;
}
static JSValue take(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    Observer *o=JS_GetOpaque2(ctx,argc?argv[0]:JS_UNDEFINED,observer_id);
    return o?take_records(o):JS_EXCEPTION;
}
static JSValue deliver(JSContext *ctx,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    AsterScript *s=script_context(ctx);
    ScriptPendingSlot *slots=s->slot_head;
    s->slot_head=s->slot_tail=NULL;
    for(ScriptPendingSlot *p=slots;p;p=p->next)p->slot->signal_pending=false;
    ScriptPendingObserver *batch=s->observer_head;
    s->observer_job=false;s->observer_head=s->observer_tail=NULL;
    for(ScriptPendingObserver *p=batch;p;p=p->next){
        Observer *o=JS_GetOpaque(p->object,observer_id);o->queued=false;
    }
    while(batch){
        ScriptPendingObserver *p=batch;
        batch=p->next;
        Observer *o=JS_GetOpaque(p->object,observer_id);
        clear_transients(o,NULL);
        if(o->first && !s->closing && !s->owner->closed){
            JSValue args[]={take_records(o),p->object};
            JSValue result=JS_IsException(args[0])?JS_EXCEPTION:JS_Call(ctx,o->callback,p->object,2,args);
            if(JS_IsException(result))script_report_uncaught(s,NULL,false);
            JS_FreeValue(ctx,result);JS_FreeValue(ctx,args[0]);
        }
        JS_FreeValue(ctx,p->object);aster_free(s->owner,p);
    }
    while(slots){
        ScriptPendingSlot *p=slots;slots=p->next;
        if(!s->closing && !s->owner->closed){
            DomUIEvent event={.kind=DOM_UI_BASE,.bubbles=true,.script_initiated=true};
            if(script_ui_event(s,&p->slot->node,"slotchange",&event,NULL)==ASTER_NOMEM)s->observer_oom=true;
        }
        JS_FreeValue(ctx,p->wrapper);aster_free(s->owner,p);
    }
    return JS_UNDEFINED;
}
static bool queue_notification(AsterScript *s)
{
    if(s->observer_job)return true;
    if(JS_EnqueueJob(s->context,deliver,0,NULL)<0)return false;
    s->observer_job=true;return true;
}
static void signal_slot(void *opaque,AsterNode *node)
{
    AsterScript *s=opaque;DomSlot *slot=(DomSlot *)node;
    if(!s || s->closing || s->owner->closed || slot->signal_pending)return;
    ScriptPendingSlot *p=aster_allocate(s->owner,sizeof(*p));
    if(!p){s->observer_oom=true;return;}
    JSValue wrap=script_wrap(s,node);
    if(JS_IsException(wrap) || !queue_notification(s)){
        JS_FreeValue(s->context,JS_GetException(s->context));
        JS_FreeValue(s->context,wrap);aster_free(s->owner,p);s->observer_oom=true;return;
    }
    *p=(ScriptPendingSlot){.slot=slot,.wrapper=wrap};
    if(s->slot_tail)s->slot_tail->next=p;else s->slot_head=p;
    s->slot_tail=p;slot->signal_pending=true;
}
static bool enqueue(Observer *o)
{
    if(o->queued)return true;
    AsterScript *s=o->script;
    ScriptPendingObserver *p=aster_allocate(s->owner,sizeof(*p));
    if(!p)return false;
    if(!queue_notification(s)){aster_free(s->owner,p);return false;}
    *p=(ScriptPendingObserver){.object=JS_DupValue(s->context,o->self),.creation_index=o->creation_index};
    if(!s->observer_tail || s->observer_tail->creation_index<p->creation_index){
        if(s->observer_tail)s->observer_tail->next=p;else s->observer_head=p;
        s->observer_tail=p;
    }else{
        ScriptPendingObserver **place=&s->observer_head;
        while(*place && (*place)->creation_index<p->creation_index)place=&(*place)->next;
        p->next=*place;*place=p;
    }
    o->queued=true;return true;
}
static bool matches(const ObserverOptions *opt,const DomMutation *m)
{
    if(!(opt->flags&m->kind))return false;
    if(m->kind!=DOM_ATTRIBUTES || !(opt->flags&FILTER))return true;
    if(m->ns!=ASTER_NS_NONE)return false;
    for(uint32_t i=0;i<opt->count;++i){
        const HtmlBuffer *name=&opt->names[i];
        if(name->length==m->name->length && !memcmp(html_string(name),html_string(m->name),name->length))return true;
    }
    return false;
}
static bool add_transient(ScriptRegistration *r,AsterNode *node)
{
    Observer *o=r->observer;
    AsterScript *s=o->script;
    JSValue target=script_wrap_pending(s,node);
    if(JS_IsException(target))return false;
    ScriptNode *b=node->binding;
    bool exists=false;
    for(ScriptRegistration *other=b->observers;other;other=other->next_node)
        if(other->transient && other->options==r->options){exists=true;break;}
    bool ok=exists || (register_target(o,b,r->options,true) && enqueue(o));
    JS_FreeValue(s->context,target);return ok;
}
static void mutation(void *opaque,const DomMutation *m)
{
    AsterScript *s=opaque;
    if(!s || s->closing || s->observer_oom)return;
    Observer *head=NULL,**end=&head;
    for(AsterNode *n=m->target;n;n=n->parent){
        ScriptNode *b=n->binding;
        for(ScriptRegistration *r=b?b->observers:NULL;r;r=r->next_node){
            unsigned flags=r->options->flags;
            if(m->kind==DOM_DETACH){
                if((flags&SUBTREE) && !add_transient(r,m->removed_first))s->observer_oom=true;
                continue;
            }
            if((n!=m->target && !(flags&SUBTREE)) || !matches(r->options,m))continue;
            Observer *o=r->observer;
            if(!o->matching){
                JS_DupValue(s->context,o->self);o->matching=true;
                *end=o;end=&o->match_next;
            }
            if((m->kind==DOM_ATTRIBUTES && (flags&ATTRIBUTE_OLD)) ||
               (m->kind==DOM_CHARACTER_DATA && (flags&CHARACTER_OLD)))o->want_old=true;
        }
    }
    while(head){
        Observer *o=head;head=o->match_next;
        if(!queue_record(o,m) || !enqueue(o))s->observer_oom=true;
        o->matching=o->want_old=false;o->match_next=NULL;JS_FreeValue(s->context,o->self);
    }
}
void script_observers_close(AsterScript *s)
{
    s->owner->signal_slot=NULL;
    while(s->slot_head){
        ScriptPendingSlot *p=s->slot_head;s->slot_head=p->next;
        p->slot->signal_pending=false;JS_FreeValue(s->context,p->wrapper);aster_free(s->owner,p);
    }
    s->slot_tail=NULL;
    s->owner->observe_mutation=NULL;
    while(s->observer_head){
        ScriptPendingObserver *p=s->observer_head;s->observer_head=p->next;
        JS_FreeValue(s->context,p->object);aster_free(s->owner,p);
    }
    s->observer_tail=NULL;
}
JSValue script_observer_bindings(AsterScript *s)
{
    s->observer_class=JS_NewClassID(&observer_id);
    JSClassDef def={.class_name="MutationObserver",.finalizer=observer_free,.gc_mark=observer_mark};
    if(script_ensure_class(s->runtime,s->observer_class,&def)<0)return JS_ThrowOutOfMemory(s->context);
    JSValue api=JS_NewObject(s->context);
    static const JSCFunctionListEntry ops[]={
        JS_CFUNC_DEF("create",2,create),JS_CFUNC_DEF("check",2,check),JS_CFUNC_DEF("observe",5,observe),
        JS_CFUNC_DEF("disconnect",1,disconnect),JS_CFUNC_DEF("take",1,take)
    };
    if(!JS_IsException(api) && JS_SetPropertyFunctionList(s->context,api,ops,sizeof(ops)/sizeof(*ops))<0){
        JS_FreeValue(s->context,api);return JS_EXCEPTION;
    }
    if(!JS_IsException(api))s->owner->signal_slot=signal_slot;
    return api;
}
