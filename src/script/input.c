/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include <inttypes.h>
#include "script_internal.h"
#include "../dom/editor_commands.h"
#include <stdio.h>
#include "input_bytecode.inc"
static AsterNode *fallback(AsterDocument *d)
{
    AsterNode *root=d->root->first;while(root&&root->type!=ASTER_NODE_ELEMENT)root=root->next;
    if(root&&dom_is(root,"html"))for(AsterNode *n=root->first;n;n=n->next)if(dom_name_in(n,"body frameset"))return n;
    return root;
}
static JSValue focus_control(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;if(argc<2)return JS_ThrowTypeError(ctx,"Focus target required");AsterNode *n=script_node(ctx,argv[0]);if(!n)return JS_EXCEPTION;
    int32_t mode;if(JS_ToInt32(ctx,&mode,argv[1])<0)return JS_EXCEPTION;
    bool document=mode==-2||mode==2||mode==3;
    bool focus_namespace=n->ns==ASTER_NS_HTML;
#if SVG_ENABLE
    focus_namespace|=n->ns==ASTER_NS_SVG;
#endif
    if(document?(n->type!=ASTER_NODE_DOCUMENT && !((mode==2 || mode==-2) && dom_shadow_host(n))):n->type!=ASTER_NODE_ELEMENT||!focus_namespace)return JS_ThrowTypeError(ctx,"Illegal focus receiver");
    AsterDocument *d=n->document;AsterStatus status=ASTER_OK;
    if(mode<0)return JS_UNDEFINED;
    if(mode==2){
        AsterNode *node=d->view_active?d->view_active(d->view):NULL;
        if(node && d->shadow_count)node=dom_retarget(node,n);
        if(dom_shadow_host(n) && (!node || dom_tree_root(node,false)!=n))return JS_NULL;
        return script_wrap(script_context(ctx),node?node:fallback(d));
    }
    if(mode==3)return JS_NewBool(ctx,d->view_has_focus&&d->view_has_focus(d->view));
    if(mode==4)return JS_NewInt32(ctx,dom_tab_index(n));
    if(mode==5){int32_t value;if(argc<3||JS_ToInt32(ctx,&value,argv[2])<0)return JS_EXCEPTION;char text[16];int length=snprintf(text,sizeof(text),"%" PRId32,value);return script_status(ctx,aster_node_set_attribute(n,"tabindex",text,(size_t)length));}
    if(mode==0&&d->view_focus){int32_t visible=-1;if(argc>3&&JS_ToInt32(ctx,&visible,argv[3])<0)return JS_EXCEPTION;status=d->view_focus(d->view,n,argc>2&&JS_ToBool(ctx,argv[2]),visible);}
    if(mode==1&&d->view_focus&&d->view_active&&d->view_active(d->view)==n)status=d->view_focus(d->view,NULL,true,-1);
    return script_status(ctx,status);
}
typedef struct { AsterScript *script;JSValue value;uint32_t count;bool all,error;AsterNode *scope,*previous; } HitSink;
static bool hit_result(void *opaque,AsterNode *n)
{
    HitSink *sink=opaque;JSContext *ctx=sink->script->context;
    if(n->document->shadow_count)n=dom_retarget(n,sink->scope);
    if(n==sink->previous)return true;
    sink->previous=n;JSValue value=script_wrap(sink->script,n);
    if(JS_IsException(value)){sink->error=true;return false;}
    if(!sink->all){sink->value=value;return false;}
    if(JS_SetPropertyUint32(ctx,sink->value,sink->count++,value)<0){sink->error=true;return false;}
    return true;
}
static JSValue hit_nodes(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;if(argc<4)return JS_ThrowTypeError(ctx,"Hit coordinates required");AsterNode *n=script_node(ctx,argv[0]);if(!n)return JS_EXCEPTION;
    if(n->type!=ASTER_NODE_DOCUMENT && !dom_shadow_host(n))return JS_ThrowTypeError(ctx,"Document or ShadowRoot required");double x,y;
    if(JS_ToFloat64(ctx,&x,argv[1])<0||JS_ToFloat64(ctx,&y,argv[2])<0)return JS_EXCEPTION;
    HitSink sink={.scope=n,.script=script_context(ctx),.all=JS_ToBool(ctx,argv[3])};sink.value=sink.all?JS_NewArray(ctx):JS_NULL;if(JS_IsException(sink.value))return sink.value;
    AsterDocument *d=n->document;AsterStatus status=d->view_hit?d->view_hit(d->view,x,y,hit_result,&sink):ASTER_OK;
    if(sink.error||status!=ASTER_OK){JS_FreeValue(ctx,sink.value);return sink.error?JS_EXCEPTION:script_status(ctx,status);}
    return sink.value;
}
static JSValue capture_control(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;if(argc<3)return JS_ThrowTypeError(ctx,"Capture target required");AsterNode *n=script_node(ctx,argv[0]);if(!n)return JS_EXCEPTION;
    if(n->type!=ASTER_NODE_ELEMENT)return JS_ThrowTypeError(ctx,"Element required");int32_t id;uint32_t mode;
    if(JS_ToInt32(ctx,&id,argv[1])<0||JS_ToUint32(ctx,&mode,argv[2])<0)return JS_EXCEPTION;
    if(mode==3)return JS_UNDEFINED;AsterDocument *d=n->document;bool has=false;
    AsterStatus status=d->view_capture?d->view_capture(d->view,n,id,mode,&has):mode==0?ASTER_OK:ASTER_NOT_FOUND;
    if(status==ASTER_NOT_FOUND)return script_dom_error(ctx,"NotFoundError","Pointer is not active");
    if(status==ASTER_INVALID)return script_dom_error(ctx,"InvalidStateError","Capture target is disconnected");
    if(status!=ASTER_OK)return script_status(ctx,status);return mode==0?JS_NewBool(ctx,has):JS_UNDEFINED;
}
int script_input_init(AsterScript *s)
{
    JSContext *ctx=s->context;JSValue initializer=script_eval_builtin(ctx,input_bytecode,sizeof(input_bytecode));
    JSValue arguments[]={JS_NewCFunction(ctx,focus_control,"focusControl",2),JS_NewCFunction(ctx,hit_nodes,"hitNodes",4),JS_NewCFunction(ctx,capture_control,"captureControl",3),JS_GetPropertyStr(ctx,s->helpers,"native")};
    JSValue result=JS_EXCEPTION;if(!JS_IsException(initializer)&&!JS_IsException(arguments[0])&&!JS_IsException(arguments[1])&&!JS_IsException(arguments[2])&&!JS_IsException(arguments[3]))result=JS_Call(ctx,initializer,JS_UNDEFINED,4,arguments);
    int error=JS_IsException(result)?-1:JS_SetPropertyStr(ctx,s->helpers,"eventPrototypes",result);if(JS_IsException(result))JS_FreeValue(ctx,result);
    JS_FreeValue(ctx,initializer);for(size_t i=0;i<4;++i)JS_FreeValue(ctx,arguments[i]);return error;
}
AsterStatus script_ui_event(void *opaque,AsterNode *node,const char *type,const DomUIEvent *event,bool *cancelled)
{
    AsterScript *s=opaque;JSContext *ctx=s->context;if(cancelled)*cancelled=false;if(s->owner->closed)return ASTER_CLOSED;
    bool dom_observed=true;
    {
        JSValue table=JS_GetPropertyStr(ctx,s->helpers,"nativeUIObserved");
        JSValue observed=JS_IsException(table)?JS_EXCEPTION:JS_GetPropertyStr(ctx,table,type);
        JS_FreeValue(ctx,table);
        bool failed=JS_IsException(observed);
        if(!failed && JS_IsBool(observed))dom_observed=JS_ToBool(ctx,observed)!=0;
        JS_FreeValue(ctx,observed);
        if(failed) {script_report_exception(s);return ASTER_NOMEM;}
    }
    if (s->slot && node && !dom_observed) {
        bool slot_handled=false;
        if (script_slot_dispatch_ui_event(s,node,type,event,&slot_handled) && slot_handled)
            return s->owner->closed?ASTER_CLOSED:ASTER_OK;
    }
    /* Click also runs HTML activation. Other native UI events have no JS
       side effects before the first listener of that type is registered. */
    if (!dom_observed && strcmp(type,"click")) return ASTER_OK;
    uint64_t failures=s->owner->memory.allocation_failures;AsterStatus previous=s->native_event_status;s->native_event_status=ASTER_OK;script_enter(s);
    uint64_t hp_m0=s->hotpath_enabled?aster_now_ns(s->owner):0;
    JSValue object=script_new_ui_event(s,type,event);
    JSValue target=node?script_wrap(s,node):JS_GetGlobalObject(ctx);
    uint64_t hp_d0=hp_m0?aster_now_ns(s->owner):0;
    if(hp_m0){++s->hotpath.event_disp_cnt;s->hotpath.event_marshal_ns+=hp_d0-hp_m0;}
    JSValue result=JS_IsException(object)||JS_IsException(target)?JS_EXCEPTION:
        script_dispatch(s,target,object,true,!event->script_initiated);
    if(hp_d0)s->hotpath.event_disp_ns+=aster_now_ns(s->owner)-hp_d0;
    AsterStatus status=JS_IsException(result)?(s->owner->memory.allocation_failures!=failures?ASTER_NOMEM:ASTER_INVALID):ASTER_OK;
    if(s->native_event_status!=ASTER_OK)status=s->native_event_status;s->native_event_status=previous;
    if(JS_IsException(result)){if(s->owner->closed)JS_FreeValue(ctx,JS_GetException(ctx));else script_report_exception(s);}
    else if(cancelled&&status==ASTER_OK)*cancelled=!JS_ToBool(ctx,result);
    if(event->kind==DOM_UI_CLIPBOARD && !JS_IsException(object)){
        bool capture=status==ASTER_OK && !s->owner->closed && cancelled && *cancelled &&
            !(event->clipboard && event->clipboard->read_only);
        AsterStatus finish=script_clipboard_event_finish(s,object,event->clipboard,capture);
        if(status==ASTER_OK)status=finish;
    }
    bool stopped=!JS_IsException(object) && script_event_stopped(object);
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,target);JS_FreeValue(ctx,object);
    script_leave(s);
    if(s->slot && node && dom_observed && status==ASTER_OK && !s->owner->closed && !stopped){
        bool slot_handled=false;
        (void)script_slot_dispatch_ui_event(s,node,type,event,&slot_handled);
    }
    return s->owner->closed?ASTER_CLOSED:status;
}
