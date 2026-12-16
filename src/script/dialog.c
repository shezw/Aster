/* Aster | HTMLDialogElement IDL bindings | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"

enum { OPEN,RESULT,CLOSED_BY,SHOW,SHOW_MODAL,CLOSE,REQUEST_CLOSE };
static AsterNode *receiver(JSContext *ctx,JSValueConst value)
{
    AsterNode *n=script_node(ctx,value);
    if(n && !dom_is(n,"dialog")){JS_ThrowTypeError(ctx,"HTMLDialogElement receiver required");return NULL;}
    return n;
}
static JSValue get(JSContext *ctx,JSValueConst self,int field)
{
    AsterNode *n=receiver(ctx,self);if(!n)return JS_EXCEPTION;
    if(field==OPEN)return JS_NewBool(ctx,dom_dialog_open(n));
    if(field==CLOSED_BY)return JS_NewString(ctx,dom_dialog_closed_by(n));
    HtmlBuffer *result=&((DomDialog *)n)->result;
    return JS_NewStringLen(ctx,html_string(result),result->length);
}
static JSValue set(JSContext *ctx,JSValueConst self,JSValueConst value,int field)
{
    AsterNode *n=receiver(ctx,self);if(!n)return JS_EXCEPTION;
    if(field==OPEN)return script_status(ctx,JS_ToBool(ctx,value)?aster_node_set_attribute(n,"open","",0):aster_node_remove_attribute(n,"open"));
    size_t length;const char *s=JS_ToCStringLen(ctx,&length,value);if(!s)return JS_EXCEPTION;
    AsterStatus status=field==RESULT?dom_dialog_result(n,(AsterStringView){s,length}):aster_node_set_attribute(n,"closedby",s,length);
    JS_FreeCString(ctx,s);return script_status(ctx,status);
}
static JSValue method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    AsterNode *n=receiver(ctx,self);if(!n)return JS_EXCEPTION;
    if(op==SHOW || op==SHOW_MODAL){
        AsterStatus status=dom_dialog_show(n,op==SHOW_MODAL);
        if(status==ASTER_BUSY)return script_dom_error(ctx,"InvalidStateError","Dialog cannot be shown in this state");
        return script_status(ctx,status);
    }
    AsterStringView value={0};
    if(argc && !JS_IsUndefined(argv[0])){
        value.data=JS_ToCStringLen(ctx,&value.length,argv[0]);
        if(!value.data)return JS_EXCEPTION;
    }
    AsterStatus status=dom_dialog_close(n,value.data?&value:NULL,op==REQUEST_CLOSE);
    JS_FreeCString(ctx,value.data);return script_status(ctx,status);
}
static AsterNode *html_receiver(JSContext *ctx,JSValueConst value)
{
    AsterNode *n=script_node(ctx,value);
    if(n && (n->type!=ASTER_NODE_ELEMENT || n->ns!=ASTER_NS_HTML)){JS_ThrowTypeError(ctx,"HTMLElement receiver required");return NULL;}
    return n;
}
static JSValue popover_get(JSContext *ctx,JSValueConst self)
{
    AsterNode *n=html_receiver(ctx,self);if(!n)return JS_EXCEPTION;
    DomPopoverState st=dom_popover_state(n);
    if(st==DOM_POPOVER_NONE)return JS_NULL;
    return JS_NewString(ctx,st==DOM_POPOVER_AUTO?"auto":st==DOM_POPOVER_HINT?"hint":"manual");
}
static JSValue popover_set(JSContext *ctx,JSValueConst self,JSValueConst value)
{
    AsterNode *n=html_receiver(ctx,self);if(!n)return JS_EXCEPTION;
    if(JS_IsNull(value))return script_status(ctx,aster_node_remove_attribute(n,"popover"));
    size_t len;const char *s=JS_ToCStringLen(ctx,&len,value);if(!s)return JS_EXCEPTION;
    AsterStatus status=aster_node_set_attribute(n,"popover",s,len);
    JS_FreeCString(ctx,s);return script_status(ctx,status);
}
static int read_popover_source(JSContext *ctx,JSValueConst opts,AsterNode **out)
{
    *out=NULL;
    if(!JS_IsObject(opts))return 0;
    JSValue s=JS_GetPropertyStr(ctx,opts,"source");
    if(JS_IsException(s))return -1;
    if(!JS_IsUndefined(s) && !JS_IsNull(s)){
        AsterNode *src=script_node(ctx,s);
        JS_FreeValue(ctx,s);
        if(!src)return -1;
        if(src->type!=ASTER_NODE_ELEMENT || src->ns!=ASTER_NS_HTML){
            JS_ThrowTypeError(ctx,"source must be an HTMLElement");
            return -1;
        }
        *out=src;
        return 0;
    }
    JS_FreeValue(ctx,s);
    return 0;
}
static JSValue popover_method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int op)
{
    AsterNode *n=html_receiver(ctx,self);if(!n)return JS_EXCEPTION;
    if(op==0){
        AsterNode *source=NULL;
        if(argc && !JS_IsUndefined(argv[0]) && read_popover_source(ctx,argv[0],&source)<0)return JS_EXCEPTION;
        AsterStatus status=dom_popover_show_source(n,source);
        if(status==ASTER_INVALID)return script_dom_error(ctx,"NotSupportedError","Element does not have a valid popover attribute");
        if(status==ASTER_BUSY)return script_dom_error(ctx,"InvalidStateError","Popover cannot be shown in this state");
        return script_status(ctx,status);
    }
    if(op==1){
        AsterStatus status=dom_popover_hide(n,true);
        if(status==ASTER_INVALID)return script_dom_error(ctx,"NotSupportedError","Element does not have a valid popover attribute");
        return script_status(ctx,status);
    }
    int force=-1;
    AsterNode *source=NULL;
    if(argc && !JS_IsUndefined(argv[0])){
        if(JS_IsObject(argv[0])){
            JSValue f=JS_GetPropertyStr(ctx,argv[0],"force");
            if(JS_IsException(f))return f;
            if(!JS_IsUndefined(f))force=JS_ToBool(ctx,f)?1:0;
            JS_FreeValue(ctx,f);
            if(read_popover_source(ctx,argv[0],&source)<0)return JS_EXCEPTION;
        }else force=JS_ToBool(ctx,argv[0])?1:0;
    }
    bool open=false;
    AsterStatus status=dom_popover_toggle_source(n,force,source,&open);
    if(status==ASTER_INVALID)return script_dom_error(ctx,"NotSupportedError","Element does not have a valid popover attribute");
    if(status==ASTER_BUSY)return script_dom_error(ctx,"InvalidStateError","Popover cannot be toggled in this state");
    return status==ASTER_OK?JS_NewBool(ctx,open):script_status(ctx,status);
}
static JSValue inert_get(JSContext *ctx,JSValueConst self)
{
    AsterNode *n=html_receiver(ctx,self);if(!n)return JS_EXCEPTION;
    bool present=false;aster_node_attribute(n,"inert",&present);
    return JS_NewBool(ctx,present);
}
static JSValue inert_set(JSContext *ctx,JSValueConst self,JSValueConst value)
{
    AsterNode *n=html_receiver(ctx,self);if(!n)return JS_EXCEPTION;
    AsterStatus st=JS_ToBool(ctx,value)?aster_node_set_attribute(n,"inert","",0):aster_node_remove_attribute(n,"inert");
    if(st==ASTER_OK){AsterScript *s=script_context(ctx);script_custom_flush(s);st=script_sync(s);}
    return script_status(ctx,st);
}
int script_dialog_init(AsterScript *s)
{
    static const JSCFunctionListEntry props[]={
        JS_CGETSET_MAGIC_DEF("open",get,set,OPEN),JS_CGETSET_MAGIC_DEF("returnValue",get,set,RESULT),
        JS_CGETSET_MAGIC_DEF("closedBy",get,set,CLOSED_BY),JS_CFUNC_MAGIC_DEF("show",0,method,SHOW),
        JS_CFUNC_MAGIC_DEF("showModal",0,method,SHOW_MODAL),JS_CFUNC_MAGIC_DEF("close",0,method,CLOSE),
        JS_CFUNC_MAGIC_DEF("requestClose",0,method,REQUEST_CLOSE)};
    static const JSCFunctionListEntry popover_props[]={
        JS_CGETSET_DEF("inert",inert_get,inert_set),
        JS_CGETSET_DEF("popover",popover_get,popover_set),
        JS_CFUNC_MAGIC_DEF("showPopover",0,popover_method,0),
        JS_CFUNC_MAGIC_DEF("hidePopover",0,popover_method,1),
        JS_CFUNC_MAGIC_DEF("togglePopover",0,popover_method,2)};
    if(JS_SetPropertyFunctionList(s->context,s->prototypes[SCRIPT_DIALOG],props,sizeof(props)/sizeof(*props))<0)return -1;
    return JS_SetPropertyFunctionList(s->context,s->prototypes[4],popover_props,sizeof(popover_props)/sizeof(*popover_props));
}
