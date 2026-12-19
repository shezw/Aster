/* Aster | CSSOM View caret positions | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "live_range.h"
#include <math.h>

typedef struct {
    JSValue wrapper;
    uint32_t offset;
} ScriptCaret;
static JSClassID caret_class;

static void release(JSRuntime *rt,JSValue obj)
{
    ScriptCaret *p=JS_GetOpaque(obj,caret_class);
    if(p){JS_FreeValueRT(rt,p->wrapper);js_free_rt(rt,p);}
}
static void trace(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark)
{
    ScriptCaret *p=JS_GetOpaque(obj,caret_class);
    if(p)JS_MarkValue(rt,p->wrapper,mark);
}
static JSValue illegal(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;return JS_ThrowTypeError(ctx,"Illegal constructor");
}
static JSValue property(JSContext *ctx,JSValueConst obj,int offset)
{
    ScriptCaret *p=JS_GetOpaque2(ctx,obj,caret_class);
    if(!p)return JS_EXCEPTION;
    return offset?JS_NewUint32(ctx,p->offset):JS_DupValue(ctx,p->wrapper);
}
static JSValue client_rect(JSContext *ctx,JSValueConst obj,int argc,JSValueConst *argv,int magic,JSValue *data)
{
    (void)argc;(void)argv;(void)magic;
    ScriptCaret *p=JS_GetOpaque2(ctx,obj,caret_class);
    if(!p)return JS_EXCEPTION;
    AsterNode *n=script_node(ctx,p->wrapper);
    if(!n)return JS_EXCEPTION;
    AsterDocument *d=n->document;
    double rect[4]={0};
    if(d->view_caret_geometry){
        AsterStatus st=d->view_caret_geometry(d->view,(DomPoint){n,p->offset},rect);
        if(st!=ASTER_OK && st!=ASTER_NOT_FOUND)return script_status(ctx,st);
    }
    JSValue args[4];
    for(unsigned i=0;i<4;++i)args[i]=JS_NewFloat64(ctx,rect[i]);
    return JS_CallConstructor(ctx,data[0],4,args);
}
static JSValue validate_root(JSContext *ctx,JSValueConst obj,int argc,JSValueConst *argv)
{
    (void)obj;
    AsterNode *root=argc?script_node(ctx,argv[0]):NULL;
    if(!root)return JS_EXCEPTION;
    return dom_shadow_host(root)?JS_UNDEFINED:JS_ThrowTypeError(ctx,"Expected a ShadowRoot");
}
static JSValue root_sequence(JSContext *ctx,JSValueConst options,JSValue *data)
{
    if(JS_IsNull(options) || JS_IsUndefined(options))return JS_UNDEFINED;
    if(!JS_IsObject(options))return JS_ThrowTypeError(ctx,"Expected a dictionary");
    JSValue value=JS_GetPropertyStr(ctx,options,"shadowRoots");
    if(JS_IsUndefined(value) || JS_IsException(value))return value;
    JSValue args[]={value,data[1]};
    JSValue roots=JS_Call(ctx,data[0],JS_UNDEFINED,2,args);
    JS_FreeValue(ctx,value);
    return roots;
}
static int exposed(JSContext *ctx,AsterNode *root,JSValueConst roots)
{
    if(JS_IsUndefined(roots))return 0;
    JSValue length=JS_GetPropertyStr(ctx,roots,"length");
    uint32_t count;
    int status=JS_ToUint32(ctx,&count,length);
    JS_FreeValue(ctx,length);
    if(status<0)return -1;
    for(uint32_t i=0;i<count;++i){
        JSValue member=JS_GetPropertyUint32(ctx,roots,i);
        AsterNode *node=script_node(ctx,member);
        JS_FreeValue(ctx,member);
        if(!node)return -1;
        for(;node;node=node->parent?node->parent:dom_shadow_host(node))
            if(node==root)return 1;
    }
    return 0;
}
static JSValue position_object(JSContext *ctx,DomPoint point,JSValueConst roots)
{
    for(;;){
        AsterNode *root=dom_tree_root(point.node,false),*host=dom_shadow_host(root);
        if(!host)break;
        int visible=exposed(ctx,root,roots);
        if(visible<0)return JS_EXCEPTION;
        if(visible)break;
        if(!host->parent)return JS_NULL;
        point=(DomPoint){host->parent,dom_node_index(host)};
    }
    JSValue obj=JS_NewObjectClass(ctx,caret_class);
    if(JS_IsException(obj))return obj;
    ScriptCaret *p=js_malloc(ctx,sizeof *p);
    if(!p){JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    p->offset=point.offset;p->wrapper=script_wrap(script_context(ctx),point.node);
    if(JS_IsException(p->wrapper)){js_free(ctx,p);JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,p);return obj;
}
static JSValue from_point(JSContext *ctx,JSValueConst obj,int argc,JSValueConst *argv,int magic,JSValue *data)
{
    (void)magic;
    AsterNode *n=script_node(ctx,obj);
    if(!n)return JS_EXCEPTION;
    if(n->type!=ASTER_NODE_DOCUMENT || argc<2)return JS_ThrowTypeError(ctx,"Expected Document and two coordinates");
    double x,y;
    if(JS_ToFloat64(ctx,&x,argv[0])<0)return JS_EXCEPTION;
    if(!isfinite(x))return JS_ThrowTypeError(ctx,"Expected a finite x coordinate");
    if(JS_ToFloat64(ctx,&y,argv[1])<0)return JS_EXCEPTION;
    if(!isfinite(y))return JS_ThrowTypeError(ctx,"Expected a finite y coordinate");
    JSValue roots=root_sequence(ctx,argc>2?argv[2]:JS_UNDEFINED,data);
    if(JS_IsException(roots))return roots;
    AsterDocument *d=n->document;
    DomPoint point={0};
    AsterStatus st=d->view_caret_point?d->view_caret_point(d->view,x,y,&point):ASTER_OK;
    JSValue result=st!=ASTER_OK?script_status(ctx,st):point.node?position_object(ctx,point,roots):JS_NULL;
    JS_FreeValue(ctx,roots);return result;
}

static int install_method(JSContext *ctx,JSValueConst proto,const char *name,JSCFunctionData *fn,
                          int arity,int count,JSValue *data)
{
    JSValue method=JS_NewCFunctionData(ctx,fn,arity,0,count,data);
    if(JS_IsException(method))return -1;
    if(JS_DefinePropertyValueStr(ctx,method,"name",JS_NewString(ctx,name),JS_PROP_CONFIGURABLE)<0){
        JS_FreeValue(ctx,method);return -1;
    }
    return JS_DefinePropertyValueStr(ctx,proto,name,method,JS_PROP_C_W_E);
}
int script_caret_init(AsterScript *s,JSValueConst convert_sequence)
{
    JSContext *ctx=s->context;
    JS_NewClassID(&caret_class);
    JSClassDef cls={.class_name="CaretPosition",.finalizer=release,.gc_mark=trace};
    if(script_ensure_class(s->runtime,caret_class,&cls)<0)return -1;
    JSValue global=JS_GetGlobalObject(ctx),proto=JS_NewObject(ctx);
    JSValue rect=JS_GetPropertyStr(ctx,global,"DOMRect");
    JSValue ctor=JS_NewCFunction2(ctx,illegal,"CaretPosition",0,JS_CFUNC_constructor,0);
    JSValue validate=JS_NewCFunction(ctx,validate_root,"",1),args[]={convert_sequence,validate};
    static const JSCFunctionListEntry properties[]={
        {"offsetNode",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,0,.u.getset={.get.getter_magic=property}},
        {"offset",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,1,.u.getset={.get.getter_magic=property}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]","CaretPosition",JS_PROP_CONFIGURABLE)
    };
    bool ok=!JS_IsException(proto) && !JS_IsException(rect) && !JS_IsException(ctor) && !JS_IsException(validate) &&
        JS_SetPropertyFunctionList(ctx,proto,properties,sizeof properties/sizeof *properties)>=0 &&
        JS_SetConstructor(ctx,ctor,proto)>=0 && install_method(ctx,proto,"getClientRect",client_rect,0,1,&rect)>=0 &&
        install_method(ctx,s->prototypes[1],"caretPositionFromPoint",from_point,2,2,args)>=0 &&
        JS_DefinePropertyValueStr(ctx,global,"CaretPosition",JS_DupValue(ctx,ctor),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE)>=0;
    if(ok)JS_SetClassProto(ctx,caret_class,JS_DupValue(ctx,proto));
    JS_FreeValue(ctx,validate);JS_FreeValue(ctx,ctor);JS_FreeValue(ctx,rect);JS_FreeValue(ctx,proto);JS_FreeValue(ctx,global);
    return ok?0:-1;
}
