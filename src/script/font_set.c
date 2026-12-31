/* Aster | Document font loading lifecycle | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "document_style.h"
#include "font_set_bytecode.inc"

static bool environment_ready(const AsterDocument *document)
{
    return document->ready_state==2 && !document->pending_fonts &&
        !css_document_resources_pending(document,false) &&
        (!document->view_layout_pending || !document->view_layout_pending(document->view));
}

/* Publish the settled state before resolving. Promise resolution may read a
 * user-defined then property on the FontFaceSet and re-enter the binding. */
static AsterStatus fulfill(AsterScript *s)
{
    if(JS_IsUndefined(s->font_resolve))return ASTER_OK;
    JSContext *ctx=s->context;
    JSValue resolve=s->font_resolve;
    s->font_resolve=JS_UNDEFINED;
    s->font_promise_epoch=s->document->font_load_epoch;
    script_enter(s);
    JSValue result=JS_Call(ctx,resolve,JS_UNDEFINED,1,&s->font_set);
    bool failed=JS_IsException(result);
    if(failed)script_report_exception(s);
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,resolve);
    script_leave(s);
    return failed?ASTER_NOMEM:ASTER_OK;
}
AsterStatus script_fonts_after_layout(AsterScript *s)
{
    AsterDocument *document=s->document;
    if(s->font_layout_seen && s->font_layout_epoch==document->font_load_epoch && JS_IsUndefined(s->font_resolve))
        return ASTER_OK;
    if(!environment_ready(document))return ASTER_OK;
    s->font_layout_seen=true;
    s->font_layout_epoch=document->font_load_epoch;
    return fulfill(s);
}
enum { FONT_DOCUMENT, FONT_STATUS, FONT_READY };
static JSValue access_fonts(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    (void)self;
    AsterScript *s=script_context(ctx);
    AsterNode *node=argc?script_node(ctx,argv[0]):NULL;
    if(!node || node->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document required");
    AsterDocument *document=node->document;
    if(op==FONT_DOCUMENT)return JS_NewBool(ctx,document==s->document);
    if(op==FONT_STATUS){
        bool loading=document->pending_fonts || (document==s->document && document->font_load_epoch!=s->font_layout_epoch);
        return JS_NewString(ctx,loading?"loading":"loaded");
    }
    if(document!=s->document || argc<2)return JS_ThrowTypeError(ctx,"Active document required");
    /* Discover font demand caused by a just-mutated style before returning
     * an older fulfilled promise. Font data itself may still arrive later. */
    if(document->view_flush && s->font_layout_seen && JS_IsUndefined(s->font_resolve) &&
       document->view_layout_pending(document->view)){
        AsterStatus status=document->view_flush(document->view,true);
        if(status!=ASTER_OK)return script_status(ctx,status);
    }
    if(JS_IsUndefined(s->font_ready) ||
       (JS_IsUndefined(s->font_resolve) && s->font_promise_epoch!=document->font_load_epoch)){
        JSValue functions[2];
        JSValue next=JS_NewPromiseCapability(ctx,functions);
        if(JS_IsException(next))return next;
        JS_FreeValue(ctx,s->font_ready);s->font_ready=next;
        JS_FreeValue(ctx,functions[1]);s->font_resolve=functions[0];
        if(JS_IsUndefined(s->font_set))s->font_set=JS_DupValue(ctx,argv[1]);
        s->font_promise_epoch=document->font_load_epoch;
        if(s->font_layout_seen && s->font_layout_epoch==document->font_load_epoch && environment_ready(document)){
            JSValue selected=JS_DupValue(ctx,next);
            AsterStatus status=fulfill(s);
            if(status==ASTER_OK)return selected;
            JS_FreeValue(ctx,selected);return script_status(ctx,status);
        }else aster_wake(s->owner);
    }
    return JS_DupValue(ctx,s->font_ready);
}
bool script_font_set_due(const AsterScript *s)
{
    return !JS_IsUndefined(s->font_resolve) && environment_ready(s->document);
}
void script_font_set_close(AsterScript *s)
{
    script_faces_close(s);
    JS_FreeValue(s->context,s->font_set);
    JS_FreeValue(s->context,s->font_ready);
    JS_FreeValue(s->context,s->font_resolve);
    s->font_set=s->font_ready=s->font_resolve=JS_UNDEFINED;
}
int script_font_set_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    JSValue init=script_eval_builtin(ctx,font_set_bytecode,sizeof(font_set_bytecode));
    if(JS_IsException(init))return -1;
    static const JSCFunctionListEntry methods[]={
        JS_CFUNC_MAGIC_DEF("document",1,access_fonts,FONT_DOCUMENT),
        JS_CFUNC_MAGIC_DEF("status",1,access_fonts,FONT_STATUS),
        JS_CFUNC_MAGIC_DEF("ready",2,access_fonts,FONT_READY)
    };
    JSValue api=JS_NewObject(ctx);
    bool ok=!JS_IsException(api) && script_face_api(s,api)>=0 && JS_SetPropertyFunctionList(ctx,api,methods,sizeof(methods)/sizeof(*methods))>=0;
    JSValue result=ok?JS_Call(ctx,init,JS_UNDEFINED,1,&api):JS_EXCEPTION;
    ok=JS_IsObject(result);
    if(ok)s->font_prototype=JS_DupValue(ctx,result);
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,api);JS_FreeValue(ctx,init);
    return ok?0:-1;
}
int script_font_set_materialize(AsterScript *s)
{
    return script_font_set_init(s);
}
