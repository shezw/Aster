/* Aster | Native DOM event state and dispatch | 2026-11-23
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include <string.h>

typedef struct {
    size_t target;
    JSValue related;
    bool closed_root,closed_slot,in_shadow_tree;
} EventBoundary;
typedef struct {
    JSValue *items;
    EventBoundary *boundaries;
    size_t length;
    bool clear_targets;
} EventPath;

typedef struct {
    JSAtom type;
    JSValue target;
    ScriptUIData *ui;
    /* The synchronous dispatcher owns the path and its target references. */
    const EventPath *path;
    JSValue current;
    double timestamp;
    int phase, mask;
    bool bubbles, cancelable, composed, trusted, stopped, immediate, passive, cancelled, listener_threw;
} EventState;

static JSClassID event_class;

static void event_mark(JSRuntime *rt, JSValueConst object, JS_MarkFunc *mark)
{
    EventState *e=JS_GetOpaque(object,event_class);
    if (e) {
        JS_MarkValue(rt,e->target,mark);
        script_ui_data_mark(rt,e->ui,mark);
    }
}
static void event_free(JSRuntime *rt, JSValue object)
{
    EventState *e=JS_GetOpaque(object,event_class);
    if (!e) return;
    JS_FreeAtomRT(rt,e->type);
    JS_FreeValueRT(rt,e->target);
    script_ui_data_free(rt,e->ui);
    js_free_rt(rt,e);
}
JSValue script_create_event(JSContext *ctx,JSValueConst proto,JSAtom type,double timestamp,
                         bool bubbles,bool cancelable,bool composed,ScriptUIData *ui,int mask)
{
    JSValue obj=JS_NewObjectProtoClass(ctx,proto,event_class);
    if (JS_IsException(obj)) { script_ui_data_free(JS_GetRuntime(ctx),ui); return obj; }
    EventState *e=js_mallocz(ctx,sizeof(*e));
    if (!e) { script_ui_data_free(JS_GetRuntime(ctx),ui); JS_FreeValue(ctx,obj); return JS_EXCEPTION; }
    e->type=JS_DupAtom(ctx,type);
    e->target=e->current=JS_NULL;
    e->ui=ui; e->mask=mask;
    e->timestamp=timestamp;
    e->bubbles=bubbles; e->cancelable=cancelable; e->composed=composed;
    JS_SetOpaque(obj,e);
    return obj;
}
static double script_event_time(AsterScript *s,uint64_t ns)
{
    if (!ns) ns=s->owner->config.platform.now_ns(s->owner->config.platform.context);
    return ns>=s->time_origin?(double)(ns-s->time_origin)/1000000.0:0;
}
JSValue script_event_new(AsterScript *s,const char *type,const DomUIEvent *source,
                         ScriptUIData *data,int mask)
{
    JSContext *ctx=s->context;
    JSValue prototypes=JS_GetProperty(ctx,s->helpers,s->atom_event_prototypes);
    JSValue proto=JS_IsException(prototypes)?JS_EXCEPTION:JS_GetPropertyUint32(ctx,prototypes,source->kind);
    JS_FreeValue(ctx,prototypes);
    JSAtom atom=JS_IsException(proto)?JS_ATOM_NULL:JS_NewAtom(ctx,type);
    uint64_t time=source->timestamp_ns;
    if (!time && source->input) time=source->input->timestamp_ns;
    JSValue object=JS_EXCEPTION;
    if (atom) object=script_create_event(ctx,proto,atom,script_event_time(s,time),source->bubbles,
                                        source->cancelable,source->composed,data,mask);
    else script_ui_data_free(s->runtime,data);
    JS_FreeAtom(ctx,atom);
    JS_FreeValue(ctx,proto);
    return object;
}
ScriptUIData *script_event_ui(JSContext *ctx,JSValueConst object,int mask)
{
    EventState *e=JS_GetOpaque2(ctx,object,event_class);
    if (!e) return NULL;
    if (!(e->mask & mask)) { JS_ThrowTypeError(ctx,"Illegal UI event receiver"); return NULL; }
    return e->ui;
}

AsterNode *script_event_dispatch_target(JSContext *ctx,JSValueConst event)
{
    EventState *e=JS_GetOpaque(event,event_class);
    if(!e || !e->path)return NULL;
    ScriptNode *binding=script_binding(script_context(ctx),e->target);
    return binding?binding->node:NULL;
}
bool script_event_stopped(JSValueConst event)
{
    EventState *e=JS_GetOpaque(event,event_class);
    return e && (e->stopped || e->immediate || e->cancelled);
}

enum { TYPE,BUBBLES,CANCELABLE,COMPOSED,TARGET,CURRENT,PHASE,CANCELLED,TRUSTED,TIME,STOPPED,RETURN_VALUE };
static JSValue event_get(JSContext *ctx,JSValueConst self,int key)
{
    EventState *e=JS_GetOpaque2(ctx,self,event_class);
    if (!e) return JS_EXCEPTION;
    switch(key) {
    case TYPE: return JS_AtomToString(ctx,e->type);
    case BUBBLES: return JS_NewBool(ctx,e->bubbles);
    case CANCELABLE: return JS_NewBool(ctx,e->cancelable);
    case COMPOSED: return JS_NewBool(ctx,e->composed);
    case TARGET: return JS_DupValue(ctx,e->target);
    case CURRENT: return JS_DupValue(ctx,e->current);
    case PHASE: return JS_NewInt32(ctx,e->phase);
    case CANCELLED: return JS_NewBool(ctx,e->cancelled);
    case TRUSTED: return JS_NewBool(ctx,e->trusted);
    case TIME: return JS_NewFloat64(ctx,e->timestamp);
    case STOPPED: return JS_NewBool(ctx,e->stopped);
    default: return JS_NewBool(ctx,!e->cancelled);
    }
}
static JSValue event_set(JSContext *ctx,JSValueConst self,JSValueConst value,int key)
{
    EventState *e=JS_GetOpaque2(ctx,self,event_class);
    if (!e) return JS_EXCEPTION;
    if (key==STOPPED) e->stopped |= JS_ToBool(ctx,value)!=0;
    else if (!JS_ToBool(ctx,value) && e->cancelable && !e->passive) e->cancelled=true;
    return JS_UNDEFINED;
}
static JSValue path_array(JSContext *ctx,const EventPath *path)
{
    JSValue array=JS_NewArray(ctx);
    if (JS_IsException(array)) return array;
    for (size_t i=0;path && i<path->length;++i) {
        if (JS_DefinePropertyValueUint32(ctx,array,(uint32_t)i,JS_DupValue(ctx,path->items[i]),JS_PROP_C_W_E)<0) {
            JS_FreeValue(ctx,array); return JS_EXCEPTION;
        }
    }
    return array;
}
/* Closed-root/slot crossings are recorded before invoking any listeners.
 * A listener can move or detach the current subtree during dispatch. */
static JSValue visible_path(JSContext *ctx,EventState *e)
{
    const EventPath *p=e->path;
    if(!p || !p->boundaries)return path_array(ctx,p);
    size_t current=0;
    while(current<p->length && !JS_StrictEq(ctx,p->items[current],e->current))++current;
    if(current==p->length)return JS_NewArray(ctx);
    JSValue array=JS_NewArray(ctx);
    if(JS_IsException(array))return array;
    size_t start=current,end=current;
    int level=0,limit=0;
    /* Fill the visible prefix backwards, then compact it to index zero. */
    for(size_t i=current;i--;){
        EventBoundary b=p->boundaries[i];
        if(b.closed_root)++level;
        if(level<=limit){
            if(JS_DefinePropertyValueUint32(ctx,array,(uint32_t)--start,JS_DupValue(ctx,p->items[i]),JS_PROP_C_W_E)<0)goto fail;
        }
        if(b.closed_slot && --level<limit)limit=level;
    }
    for(size_t i=start;i<current && start;++i){
        JSValue v=JS_GetPropertyUint32(ctx,array,(uint32_t)i);
        if(JS_IsException(v) || JS_DefinePropertyValueUint32(ctx,array,(uint32_t)(i-start),v,JS_PROP_C_W_E)<0)goto fail;
    }
    end=current-start;
    if(JS_DefinePropertyValueUint32(ctx,array,(uint32_t)end++,JS_DupValue(ctx,p->items[current]),JS_PROP_C_W_E)<0)goto fail;
    level=limit=0;
    for(size_t i=current+1;i<p->length;++i){
        EventBoundary b=p->boundaries[i];
        if(b.closed_slot)++level;
        if(level<=limit && JS_DefinePropertyValueUint32(ctx,array,(uint32_t)end++,JS_DupValue(ctx,p->items[i]),JS_PROP_C_W_E)<0)goto fail;
        if(b.closed_root && --level<limit)limit=level;
    }
    if(JS_SetPropertyStr(ctx,array,"length",JS_NewUint32(ctx,(uint32_t)end))<0)goto fail;
    return array;
fail:
    JS_FreeValue(ctx,array);return JS_EXCEPTION;
}
enum { STOP, IMMEDIATE, PREVENT, PATH, INIT };
static JSValue event_method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    EventState *e=JS_GetOpaque2(ctx,self,event_class);
    if (!e) return JS_EXCEPTION;
    switch(op) {
    case STOP: e->stopped=true; break;
    case IMMEDIATE: e->stopped=e->immediate=true; break;
    case PREVENT: if (e->cancelable && !e->passive) e->cancelled=true; break;
    case PATH: return visible_path(ctx,e);
    case INIT:
        if (!e->path) {
            JSValue name=JS_ToString(ctx,argc?argv[0]:JS_UNDEFINED);
            if (JS_IsException(name)) return name;
            JSAtom type=JS_ValueToAtom(ctx,name);
            JS_FreeValue(ctx,name);
            if (!type) return JS_EXCEPTION;
            JS_FreeAtom(ctx,e->type); e->type=type;
            JS_FreeValue(ctx,e->target); e->target=JS_NULL;
            e->bubbles=argc>1 && JS_ToBool(ctx,argv[1]);
            e->cancelable=argc>2 && JS_ToBool(ctx,argv[2]);
            e->trusted=e->cancelled=e->stopped=e->immediate=false;
        }
        break;
    }
    return JS_UNDEFINED;
}
static const JSCFunctionListEntry event_api[]={
    JS_CGETSET_MAGIC_DEF("type",event_get,NULL,TYPE),
    JS_CGETSET_MAGIC_DEF("bubbles",event_get,NULL,BUBBLES),
    JS_CGETSET_MAGIC_DEF("cancelable",event_get,NULL,CANCELABLE),
    JS_CGETSET_MAGIC_DEF("composed",event_get,NULL,COMPOSED),
    JS_CGETSET_MAGIC_DEF("target",event_get,NULL,TARGET),
    JS_CGETSET_MAGIC_DEF("srcElement",event_get,NULL,TARGET),
    JS_CGETSET_MAGIC_DEF("currentTarget",event_get,NULL,CURRENT),
    JS_CGETSET_MAGIC_DEF("eventPhase",event_get,NULL,PHASE),
    JS_CGETSET_MAGIC_DEF("defaultPrevented",event_get,NULL,CANCELLED),
    JS_CGETSET_MAGIC_DEF("isTrusted",event_get,NULL,TRUSTED),
    JS_CGETSET_MAGIC_DEF("timeStamp",event_get,NULL,TIME),
    JS_CGETSET_MAGIC_DEF("cancelBubble",event_get,event_set,STOPPED),
    JS_CGETSET_MAGIC_DEF("returnValue",event_get,event_set,RETURN_VALUE),
    JS_CFUNC_MAGIC_DEF("stopPropagation",0,event_method,STOP),
    JS_CFUNC_MAGIC_DEF("stopImmediatePropagation",0,event_method,IMMEDIATE),
    JS_CFUNC_MAGIC_DEF("preventDefault",0,event_method,PREVENT),
    JS_CFUNC_MAGIC_DEF("composedPath",0,event_method,PATH),
    JS_CFUNC_MAGIC_DEF("initEvent",1,event_method,INIT)
};
static JSValue install_event(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argc;
    return JS_SetPropertyFunctionList(ctx,argv[0],event_api,sizeof(event_api)/sizeof(*event_api))<0?JS_EXCEPTION:JS_UNDEFINED;
}

static JSValue helper(AsterScript *s,const char *name,int argc,JSValueConst *argv)
{
    JSContext *ctx=s->context;
    JSValue fn=JS_GetPropertyStr(ctx,s->helpers,name);
    JSValue result=JS_IsException(fn)?JS_EXCEPTION:JS_Call(ctx,fn,s->helpers,argc,argv);
    JS_FreeValue(ctx,fn);
    return result;
}
static int listener_checkpoint(AsterScript *s)
{
    if (s->executing!=1) return 0;
    AsterStatus status=aster_script_checkpoint(s);
    if (status==ASTER_OK || status==ASTER_INVALID) return 0;
    s->native_event_status=status;
    if (status!=ASTER_CLOSED && status!=ASTER_LIMIT) script_status(s->context,status);
    return -1;
}
enum ListenerFlags { CAPTURE=1, ONCE=2, PASSIVE=4, HANDLER=8, REMOVED=16, WINDOW_ERROR=32 };

/* The bucket is private. Additions append, removals replace the bucket and
 * mark the old entry. Each invocation snapshots the array length, allowing
 * callbacks to mutate other phases or dispatch recursively. */
static int invoke(AsterScript *s,EventState *e,JSValueConst event,JSValueConst target,
                  bool capture,int phase,bool checkpoints,bool in_shadow_tree)
{
    JSContext *ctx=s->context;
    ScriptNode *node=script_binding(s,target);
    JSValue registry;
    if (node) {
        if (JS_IsUndefined(node->listeners)) return 0;
        registry=JS_DupValue(ctx,node->listeners);
    } else {
        JSValue global=JS_GetGlobalObject(ctx);
        bool window=JS_StrictEq(ctx,global,target);
        JS_FreeValue(ctx,global);
        registry=window?JS_GetProperty(ctx,s->helpers,s->atom_window_records):helper(s,"ownRecords",1,&target);
    }
    if (JS_IsException(registry)) return -1;
    JSValue list=JS_GetProperty(ctx,registry,e->type);
    uint32_t length=0;
    int result=0;
    if (JS_IsException(list)) result=-1;
    else if (!JS_IsUndefined(list)) {
        JSValue size=JS_GetProperty(ctx,list,s->atom_length);
        result=JS_IsException(size)?-1:JS_ToUint32(ctx,&length,size);
        JS_FreeValue(ctx,size);
    }
    for (uint32_t i=0;result==0 && i<length && !e->immediate;++i) {
        JSValue record=JS_GetPropertyUint32(ctx,list,i);
        if (JS_IsException(record)) { result=-1; break; }
        JSValue flags=JS_GetProperty(ctx,record,s->atom_flags);
        if (JS_IsException(flags)) result=-1;
        else {
            int bits=JS_VALUE_GET_INT(flags);
            if (!(bits&REMOVED) && ((bits&CAPTURE)!=0)==capture) {
                e->current=target; e->phase=phase;
                JSValue callback=JS_GetProperty(ctx,record,s->atom_callback);
                if (JS_IsException(callback)) result=-1;
                if (!result && (bits&ONCE)) {
                    JSValue args[]={target,registry,record};
                    JSValue removed=helper(s,"removeRecord",3,args);
                    if (JS_IsException(removed)) result=-1;
                    JS_FreeValue(ctx,removed);
                }
                if (!result) {
                    e->passive=(bits&PASSIVE)!=0;
                    JSValue previous=s->current_window_event;
                    if(!in_shadow_tree)s->current_window_event=event;
                    uint64_t hp_cb0=s->hotpath_enabled?aster_now_ns(s->owner):0;
                    JSValue returned;
                    if(JS_IsFunction(ctx,callback)){
                        if(bits&WINDOW_ERROR)
                            returned=script_call_error_handler(ctx,e->mask,e->ui,callback,target,event);
                        else returned=JS_Call(ctx,callback,target,1,&event);
                    }else if(bits&HANDLER){
                        /* Legacy callback functions may store a non-callable object. */
                        returned=JS_UNDEFINED;
                    }else {
                        JSValue method=JS_GetProperty(ctx,callback,s->atom_handle_event);
                        returned=JS_IsException(method)?JS_EXCEPTION:JS_Call(ctx,method,callback,1,&event);
                        JS_FreeValue(ctx,method);
                    }
                    if(hp_cb0)s->hotpath.event_listener_ns+=aster_now_ns(s->owner)-hp_cb0;
                    if (JS_IsException(returned)) { e->listener_threw=true;script_report_uncaught(s,NULL,false); }
                    else if ((bits&HANDLER) && JS_IsBool(returned) && !JS_ToBool(ctx,returned) && e->cancelable && !e->passive)
                        e->cancelled=true;
                    JS_FreeValue(ctx,returned); e->passive=false;
                    if (s->owner->closed || s->interrupted) {
                        if (s->executing==1) {
                            s->native_event_status=s->owner->closed ? ASTER_CLOSED : ASTER_LIMIT;
                            result=-1;
                        } else {
                            e->immediate=true;
                        }
                    } else if (checkpoints) result=listener_checkpoint(s);
                    s->current_window_event=previous;
                }
                JS_FreeValue(ctx,callback);
            }
        }
        JS_FreeValue(ctx,flags); JS_FreeValue(ctx,record);
    }
    JS_FreeValue(ctx,list); JS_FreeValue(ctx,registry);
    return result;
}
static void set_target(JSContext *ctx,JSValue *slot,JSValueConst value)
{
    if(slot){JSValue next=JS_DupValue(ctx,value);JS_FreeValue(ctx,*slot);*slot=next;}
}

static int invoke_at(AsterScript *s,EventState *e,JSValueConst event,const EventPath *p,
                     size_t i,bool capture,int phase,bool checkpoints)
{
    if(p->boundaries){
        size_t target=p->boundaries[i].target;
        set_target(s->context,&e->target,p->items[target]);
        set_target(s->context,script_ui_related(e->ui,e->mask),p->boundaries[i].related);
        if(target==i)phase=2;
    }
    return invoke(s,e,event,p->items[i],capture,phase,checkpoints,p->boundaries && p->boundaries[i].in_shadow_tree);
}

static JSValue dispatch_to(AsterScript *s,JSValueConst target,JSValueConst event,JSValueConst exposed_target,
                           bool trusted,bool checkpoints,JSValueConst parent,JSValueConst grandparent,bool report_listener)
{
    JSContext *ctx=s->context;
    EventState *e=JS_GetOpaque2(ctx,event,event_class);
    if (!e) return JS_EXCEPTION;
    if (e->path) return script_dom_error(ctx,"InvalidStateError","Event is already being dispatched");
    ScriptNode *binding=script_binding(s,target);
    AsterNode *node=binding?binding->node:NULL;
    JSValue local[12];
    size_t capacity=sizeof(local)/sizeof(*local);
    EventPath path={.items=local};
    path.items[path.length++]=JS_DupValue(ctx,target);
    e->listener_threw=false;
    if(!node && JS_IsObject(parent)){
        path.items[path.length++]=JS_DupValue(ctx,parent);
        if(JS_IsObject(grandparent))path.items[path.length++]=JS_DupValue(ctx,grandparent);
    }
    AsterNode *origin_root=node && node->document->shadow_count?dom_tree_root(node,false):NULL;
    JSValue *related=script_ui_related(e->ui,e->mask);
    ScriptNode *other=related?script_binding(s,*related):NULL;
    AsterNode *related_node=other?other->node:NULL;
    bool crossed=related_node && related_node->document->shadow_count && dom_shadow_host(dom_tree_root(related_node,false));
    if(crossed && node && node!=related_node && dom_retarget(related_node,node)==node){
        JS_FreeValue(ctx,path.items[0]);return JS_NewBool(ctx,!e->cancelled);
    }
    for (AsterNode *p=node;p;) {
        AsterNode *slot=dom_assigned_slot(p);
        AsterNode *next=slot?slot:p->parent;
        if(!next && dom_shadow_host(p) && (e->composed || p!=origin_root))next=dom_shadow_host(p);
        if(slot || dom_shadow_host(p))crossed=true;
        /* Document's event parent is its Window except for "load". */
        if (!next && (p->type!=ASTER_NODE_DOCUMENT || p->document!=s->document || e->type==s->load_atom)) break;
        if (path.length==capacity) {
            if (capacity>SIZE_MAX/2/sizeof(JSValue)) { JS_ThrowOutOfMemory(ctx); goto fail_path; }
            capacity*=2;
            JSValue *grown=js_malloc(ctx,capacity*sizeof(*grown));
            if (!grown) goto fail_path;
            memcpy(grown,path.items,path.length*sizeof(*grown));
            if (path.items!=local) js_free(ctx,path.items);
            path.items=grown;
        }
        JSValue parent=next?script_wrap(s,next):JS_GetGlobalObject(ctx);
        if (JS_IsException(parent)) goto fail_path;
        path.items[path.length++]=parent;p=next;
    }
    if(crossed){
        path.boundaries=js_mallocz(ctx,path.length*sizeof(*path.boundaries));
        if(!path.boundaries)goto fail_path;
        AsterNode *root=origin_root,*previous=NULL;
        size_t adjusted=0;
        for(size_t i=0;i<path.length;++i){
            ScriptNode *b=script_binding(s,path.items[i]);
            AsterNode *n=b?b->node:NULL;
            if(n && n==dom_shadow_host(root)){adjusted=i;root=dom_tree_root(n,false);}
            EventBoundary *boundary=&path.boundaries[i];
            boundary->in_shadow_tree=n && dom_shadow_host(dom_tree_root(n,false));
            AsterNode *r=related_node?dom_retarget(related_node,n):NULL;
            if(i && r && n==r){
                for(size_t j=i;j<path.length;++j)JS_FreeValue(ctx,path.items[j]);
                path.length=i;
                break;
            }
            boundary->related=r?script_wrap(s,r):related?JS_DupValue(ctx,*related):JS_NULL;
            if(JS_IsException(boundary->related))goto fail_path;
            boundary->target=adjusted;
            if(i==adjusted)path.clear_targets=dom_shadow_host(root) ||
                (r && dom_shadow_host(dom_tree_root(r,false)));
            boundary->closed_root=dom_shadow_host(n) && n->shadow->closed;
            if(previous && n && n!=previous->parent && dom_is(n,"slot")){
                AsterNode *r=dom_tree_root(n,false);
                boundary->closed_slot=dom_shadow_host(r) && r->shadow->closed;
            }
            previous=n;
        }
    }
    JS_FreeValue(ctx,e->target); e->target=JS_DupValue(ctx,exposed_target);
    e->path=&path; e->trusted=trusted;script_ui_reset_offset(e->ui);
    int status=0;
    JSValue hooks=JS_UNDEFINED, activation=JS_UNDEFINED;
    /* HTML pre-activation and its rollback surround the same dispatch. */
    if (e->type==s->click_atom) {
        hooks=JS_GetProperty(ctx,s->helpers,s->atom_activation);
        if (JS_IsException(hooks)) status=-1;
        else if (JS_IsObject(hooks)) {
            JSValue array=path_array(ctx,&path);
            JSValue args[]={array,event,JS_NewBool(ctx,e->bubbles),JS_NewBool(ctx,checkpoints)};
            JSValue fn=JS_GetProperty(ctx,hooks,s->atom_begin);
            activation=JS_IsException(array)||JS_IsException(fn)?JS_EXCEPTION:JS_Call(ctx,fn,hooks,4,args);
            JS_FreeValue(ctx,fn); JS_FreeValue(ctx,array);
            if (JS_IsException(activation)) status=-1;
        }
    }
    for (size_t i=path.length;i>1 && !status && !e->stopped;--i)
        status=invoke_at(s,e,event,&path,i-1,true,1,checkpoints);
    if (!status && !e->stopped) {
        status=invoke_at(s,e,event,&path,0,true,2,checkpoints);
        if (!status && !e->stopped) status=invoke_at(s,e,event,&path,0,false,2,checkpoints);
    }
    for (size_t i=1;i<path.length && !status && !e->stopped;++i)
        if(e->bubbles || (path.boundaries && path.boundaries[i].target==i))
            status=invoke_at(s,e,event,&path,i,false,3,checkpoints);
    if(path.boundaries){
        size_t adjusted=path.boundaries[path.length-1].target;
        set_target(ctx,&e->target,path.clear_targets?JS_NULL:path.items[adjusted]);
        set_target(ctx,related,path.clear_targets?JS_NULL:path.boundaries[path.length-1].related);
    }
    e->current=JS_NULL; e->phase=0; e->path=NULL;
    e->stopped=e->immediate=e->passive=false;
    if (JS_IsObject(activation)) {
        JSValue fn=JS_GetProperty(ctx,hooks,s->atom_finish);
        JSValue args[]={activation,JS_NewBool(ctx,e->cancelled||status!=0)};
        JSValue done=JS_IsException(fn)?JS_EXCEPTION:JS_Call(ctx,fn,hooks,2,args);
        if (JS_IsException(done)) status=-1;
        JS_FreeValue(ctx,done); JS_FreeValue(ctx,fn);
    }
    JS_FreeValue(ctx,hooks); JS_FreeValue(ctx,activation);
    for (size_t i=0;i<path.length;++i) JS_FreeValue(ctx,path.items[i]);
    if (path.items!=local) js_free(ctx,path.items);
    if(path.boundaries)for(size_t i=0;i<path.length;++i)JS_FreeValue(ctx,path.boundaries[i].related);
    js_free(ctx,path.boundaries);
    if(status<0)return JS_EXCEPTION;
    if(report_listener)return JS_NewInt32(ctx,(e->cancelled?1:0)|(e->listener_threw?2:0));
    return JS_NewBool(ctx,!e->cancelled);
fail_path:
    for (size_t i=0;i<path.length;++i) JS_FreeValue(ctx,path.items[i]);
    if (path.items!=local) js_free(ctx,path.items);
    if(path.boundaries)for(size_t i=0;i<path.length;++i)JS_FreeValue(ctx,path.boundaries[i].related);
    js_free(ctx,path.boundaries);
    return JS_EXCEPTION;
}
JSValue script_dispatch(AsterScript *s,JSValueConst target,JSValueConst event,bool trusted,bool checkpoints)
{
    return dispatch_to(s,target,event,target,trusted,checkpoints,JS_UNDEFINED,JS_UNDEFINED,false);
}
JSValue script_dispatch_window_load(AsterScript *s,JSValueConst window,JSValueConst event)
{
    /* HTML finishes loading at Window, with Document as the exposed target. */
    JSValue document=script_wrap(s,s->document->root);
    if(JS_IsException(document))return JS_EXCEPTION;
    JSValue result=dispatch_to(s,window,event,document,true,true,JS_UNDEFINED,JS_UNDEFINED,false);
    JS_FreeValue(s->context,document);
    return result;
}
static JSValue dispatch_binding(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    return dispatch_to(script_context(ctx),argv[0],argv[1],argv[0],JS_ToBool(ctx,argv[2]),JS_ToBool(ctx,argv[3]),
        argc>4?argv[4]:JS_UNDEFINED,argc>5?argv[5]:JS_UNDEFINED,argc>6 && JS_ToBool(ctx,argv[6]));
}
static JSValue handler_form(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;
    AsterScript *s=script_context(ctx);
    AsterNode *n=script_node(ctx,argv[0]);
    if(!n)return JS_EXCEPTION;
    if(n->document!=s->document)return JS_UNDEFINED;
    return script_wrap(s,n->form_owner);
}
static JSValue current_window_event(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;
    return JS_DupValue(ctx,script_context(ctx)->current_window_event);
}
static JSValue content_function(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    return aster_qjs_content_function(ctx,argc,argv,dom_resource_path(script_context(ctx)->document));
}
JSValue script_event_bindings(AsterScript *s)
{
    static const JSClassDef cls={.class_name="Event",.finalizer=event_free,.gc_mark=event_mark};
    JS_NewClassID(&event_class);
    if (script_ensure_class(s->runtime,event_class,&cls)<0) return JS_EXCEPTION;
    s->click_atom=JS_NewAtom(s->context,"click");
    if (!s->click_atom) return JS_EXCEPTION;
    s->load_atom=JS_NewAtom(s->context,"load");
    if (!s->load_atom) return JS_EXCEPTION;
    s->atom_length=JS_NewAtom(s->context,"length");
    s->atom_flags=JS_NewAtom(s->context,"flags");
    s->atom_callback=JS_NewAtom(s->context,"callback");
    s->atom_handle_event=JS_NewAtom(s->context,"handleEvent");
    s->atom_window_records=JS_NewAtom(s->context,"windowRecords");
    s->atom_activation=JS_NewAtom(s->context,"activation");
    s->atom_begin=JS_NewAtom(s->context,"begin");
    s->atom_finish=JS_NewAtom(s->context,"finish");
    s->atom_event_prototypes=JS_NewAtom(s->context,"eventPrototypes");
    if (!s->atom_length || !s->atom_flags || !s->atom_callback || !s->atom_handle_event ||
        !s->atom_window_records || !s->atom_activation || !s->atom_begin || !s->atom_finish ||
        !s->atom_event_prototypes) return JS_EXCEPTION;
    static const JSCFunctionListEntry funcs[]={
        JS_CFUNC_DEF("install",1,install_event),JS_CFUNC_DEF("currentEvent",0,current_window_event),
        JS_CFUNC_DEF("dispatch",4,dispatch_binding),
        JS_CFUNC_DEF("handlerForm",1,handler_form),
        JS_CFUNC_DEF("contentFunction",1,content_function),
        JS_CFUNC_DEF("reportHandlerError",1,script_report_handler_error)
    };
    JSValue api=JS_NewObjectProto(s->context,JS_NULL);
    if (!JS_IsException(api) && (JS_SetPropertyFunctionList(s->context,api,funcs,sizeof(funcs)/sizeof(*funcs))<0 || script_ui_bindings(s->context,api)<0)) {
        JS_FreeValue(s->context,api); return JS_EXCEPTION;
    }
    return api;
}
