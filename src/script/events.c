/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "web_bytecode.inc"
#include "abort_bytecode.inc"
#include "token_list.inc"
#include "collections.inc"
static JSValue node_storage(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int state)
{
    (void)self; AsterScript *s=script_context(ctx);
    ScriptNode *b=argc ? script_binding(s,argv[0]) : NULL;
    if (!b) {
        if (!state && argc > 1 && JS_ToBool(ctx,argv[1])) return JS_UNDEFINED;
        return JS_ThrowTypeError(ctx,"Illegal EventTarget receiver");
    }
    JSValue *slot=state ? &b->state : &b->listeners;
    if (JS_IsUndefined(*slot)) {
        JSValue created=state?JS_NewArray(ctx):JS_NewObjectProto(ctx,JS_NULL);
        if (JS_IsException(created)) return JS_EXCEPTION;
        *slot=aster_qjs_own_traced(ctx,created);
    }
    return JS_DupValue(ctx,*slot);
}
JSValue script_node_state_fn(JSContext *ctx)
{
    return JS_NewCFunctionMagic(ctx,node_storage,"nodeState",1,JS_CFUNC_generic_magic,1);
}
int script_abort_materialize(AsterScript *s)
{
    JSContext *ctx=s->context;JSValue init=script_eval_builtin(ctx,abort_bytecode,sizeof(abort_bytecode));
    JSValue result=JS_IsException(init)?JS_EXCEPTION:JS_Call(ctx,init,JS_UNDEFINED,1,&s->helpers);
    JS_FreeValue(ctx,init);if(JS_IsException(result))return -1;
    return JS_SetPropertyStr(ctx,s->helpers,"abort",result);
}
/* Capture listener order when content changes. Compilation is deferred until
 * the handler is read or invoked. Arbitrary attribute text is never run here. */
void script_content_attribute(void *opaque,AsterNode *node,const char *type,const char *text,size_t length)
{
    AsterScript *s=opaque;
    if(!s || (node->document!=s->document && node->document->binding_owner!=s))return;
    JSContext *ctx=s->context;
    script_enter(s);
    uint64_t failures=s->owner->memory.allocation_failures;
    bool body=dom_is(node,"body") || dom_is(node,"frameset");
    JSValue install=JS_GetPropertyStr(ctx,s->helpers,body?"bodyContentHandlers":"contentHandlers");
    JSValue fn=JS_IsException(install)?JS_EXCEPTION:JS_GetPropertyStr(ctx,install,type);
    if(JS_IsFunction(ctx,fn)){
        JSValue args[]={script_wrap_pending(s,node),text?JS_NewStringLen(ctx,text,length):JS_NULL,JS_NewString(ctx,type)};
        JSValue result=JS_IsException(args[0]) || JS_IsException(args[1]) || JS_IsException(args[2]) ? JS_EXCEPTION :
            JS_Call(ctx,fn,JS_UNDEFINED,3,args);
        JS_FreeValue(ctx,result);for(unsigned i=0;i<3;++i)JS_FreeValue(ctx,args[i]);
    }
    if(JS_HasException(ctx)){
        s->control_error=s->owner->memory.allocation_failures!=failures ? ASTER_NOMEM : ASTER_INVALID;
        script_report_exception(s);
    }
    JS_FreeValue(ctx,fn);JS_FreeValue(ctx,install);script_leave(s);
}
int script_web_init(AsterScript *s)
{
    script_enter(s);
    JSValue coll_factory=JS_UNDEFINED,coll_snapshot=JS_UNDEFINED,coll_root=JS_UNDEFINED;
    if(init_collections_and_tokens(s,&coll_factory,&coll_snapshot,&coll_root)<0){
        JS_FreeValue(s->context,coll_factory);JS_FreeValue(s->context,coll_snapshot);JS_FreeValue(s->context,coll_root);
        script_leave(s);return -1;
    }
    JSValue initializer=script_eval_builtin(s->context,web_bytecode,sizeof(web_bytecode));
    JSValue natives[]={JS_NewCFunctionMagic(s->context,node_storage,"nodeListeners",1,JS_CFUNC_generic_magic,0),
        JS_NewCFunctionMagic(s->context,node_storage,"nodeState",1,JS_CFUNC_generic_magic,1),
        JS_NewCFunction(s->context,script_collection,"collectionRead",4),
        script_event_bindings(s),script_observer_bindings(s),
        JS_NewCFunction(s->context,script_custom_api,"customElementRegistry",1),
        JS_NewCFunction(s->context,script_track_records,"trackRecords",1),
        coll_factory,coll_snapshot,coll_root};
    size_t count=sizeof(natives)/sizeof(*natives);
    bool ready=!JS_IsException(initializer);
    for(size_t i=0;i<count;++i)if(JS_IsException(natives[i]))ready=false;
    if(ready)s->helpers=JS_Call(s->context,initializer,JS_UNDEFINED,(int)count,natives);
    else s->helpers=JS_EXCEPTION;
    if (!JS_IsException(s->helpers) && (script_cssom_init(s,natives[1])<0 || script_geometry_init(s)<0 || script_matrix_init(s)<0 || script_intersection_init(s)<0 || script_documents_init(s,natives[1])<0 || script_input_init(s)<0 || script_resize_init(s)<0 || script_controls_init(s,natives[1])<0 || script_select_init(s,natives[1])<0 || script_attributes_init(s,natives[1])<0
#if XML_ENABLE
        || script_xml_init(s)<0
#endif
#if SVG_ENABLE
        || script_svg_init(s)<0
#endif
        || script_window_init(s)<0 || script_url_init(s)<0 || script_image_init(s)<0 || script_playback_init(s)<0 || script_tracks_init(s)<0 || script_canvas_init(s,natives[1])<0 || script_lazy_builtins_init(s)<0
)) {
        JS_FreeValue(s->context,s->helpers); s->helpers=JS_EXCEPTION;
    }
    for (size_t i=0;i<count;++i) JS_FreeValue(s->context,natives[i]);
    JS_FreeValue(s->context,initializer);
    script_leave(s); return JS_IsException(s->helpers) ? -1 : 0;
}
typedef enum { EVENT_TARGET, VISUAL_VIEWPORT_TARGET, DOCUMENT_LOAD_TARGET } DispatchTarget;
static bool has_any_node_or_window_listener(AsterScript *s,const char *type)
{
    JSContext *ctx=s->context;
    if (JS_IsObject(s->helpers)) {
        JSValue win_rec=JS_GetProperty(ctx,s->helpers,s->atom_window_records);
        if (JS_IsObject(win_rec)) {
            JSValue list=JS_GetPropertyStr(ctx,win_rec,type);
            bool found=!JS_IsUndefined(list);
            JS_FreeValue(ctx,list);
            JS_FreeValue(ctx,win_rec);
            if (found) return true;
        } else {
            JS_FreeValue(ctx,win_rec);
        }
    }
    for (ScriptNode *b=s->nodes;b;b=b->next) {
        if (JS_IsObject(b->listeners)) {
            JSValue list=JS_GetPropertyStr(ctx,b->listeners,type);
            bool found=!JS_IsUndefined(list);
            JS_FreeValue(ctx,list);
            if (found) return true;
        }
    }
    return false;
}
static AsterStatus dispatch_event(AsterScript *s,AsterNode *target,const char *type,bool bubbles,bool cancelable,
                                  bool *cancelled,DispatchTarget mode)
{
    if (!s || !type || (target && target->document->owner!=s->owner)) return ASTER_INVALID;
    if (cancelled) *cancelled=false;
    if (s->owner->closed) return ASTER_CLOSED;
    if (s->waiting_dialog) return ASTER_BUSY;
    if (mode==EVENT_TARGET && !has_any_node_or_window_listener(s,type)) return ASTER_OK;
    JSContext *ctx=s->context; uint64_t failures=s->owner->memory.allocation_failures;
    AsterStatus previous=s->native_event_status; s->native_event_status=ASTER_OK;
    script_enter(s);
    DomUIEvent source={.kind=DOM_UI_EVENT,.bubbles=bubbles,.cancelable=cancelable};
    JSValue object=script_new_ui_event(s,type,&source);
    JSValue destination=mode==VISUAL_VIEWPORT_TARGET?JS_DupValue(ctx,s->visual_viewport):
        target?script_wrap(s,target):JS_GetGlobalObject(ctx);
    JSValue result=JS_IsException(object)||JS_IsException(destination)?JS_EXCEPTION:
        mode==DOCUMENT_LOAD_TARGET?script_dispatch_window_load(s,destination,object):script_dispatch(s,destination,object,true,true);
    AsterStatus status=JS_IsException(result) ? (s->owner->memory.allocation_failures!=failures ? ASTER_NOMEM : ASTER_INVALID) : ASTER_OK;
    if (s->native_event_status!=ASTER_OK) status=s->native_event_status;
    s->native_event_status=previous;
    if (JS_IsException(result)) {
        if (s->owner->closed) JS_FreeValue(ctx,JS_GetException(ctx));
        else script_report_exception(s);
    }
    else if (status==ASTER_OK && cancelled) *cancelled=!JS_ToBool(ctx,result);
    JS_FreeValue(ctx,result); JS_FreeValue(ctx,object); JS_FreeValue(ctx,destination);
    script_leave(s); return s->owner->closed ? ASTER_CLOSED : status;
}

AsterStatus aster_script_dispatch_event(AsterScript *s,AsterNode *target,const char *type,bool bubbles,bool cancelable,bool *cancelled)
{ return dispatch_event(s,target,type,bubbles,cancelable,cancelled,EVENT_TARGET); }
AsterStatus script_visual_event(void *opaque,const char *type)
{ return dispatch_event(opaque,NULL,type,false,false,NULL,VISUAL_VIEWPORT_TARGET); }
AsterStatus script_window_load(AsterScript *s)
{ return dispatch_event(s,NULL,"load",false,false,NULL,DOCUMENT_LOAD_TARGET); }
AsterStatus script_native_event(void *opaque,AsterNode *target,const char *type,bool bubbles)
{ return aster_script_dispatch_event(opaque,target,type,bubbles,false,NULL); }
