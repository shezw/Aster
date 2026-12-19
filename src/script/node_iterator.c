/* Aster | DOM NodeIterator bindings | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "node_iterator.h"

typedef struct {
    DomNodeIterator cursor;
    JSValue root,filter;
    uint32_t show;
    bool active;
} Iterator;
static JSClassID iterator_class;
enum { ROOT,REFERENCE,BEFORE,SHOW,FILTER };

static void release(JSRuntime *rt,JSValue obj)
{
    Iterator *it=JS_GetOpaque(obj,iterator_class);
    if(!it)return;
    dom_iterator_close(&it->cursor);
    JS_FreeValueRT(rt,it->root);
    JS_FreeValueRT(rt,it->filter);
    js_free_rt(rt,it);
}

static void mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *visit)
{
    Iterator *it=JS_GetOpaque(obj,iterator_class);
    if(it){JS_MarkValue(rt,it->root,visit);JS_MarkValue(rt,it->filter,visit);}
}

static JSValue illegal(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;
    return JS_ThrowTypeError(ctx,"Illegal constructor");
}

static JSValue create(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    AsterNode *doc=script_node(ctx,self);
    if(!doc)return JS_EXCEPTION;
    if(doc->type!=ASTER_NODE_DOCUMENT || !argc)return JS_ThrowTypeError(ctx,"Expected Document and root");
    AsterNode *root=script_node(ctx,argv[0]);
    if(!root)return JS_EXCEPTION;
    uint32_t show=UINT32_MAX;
    if(argc>1 && !JS_IsUndefined(argv[1]) && JS_ToUint32(ctx,&show,argv[1])<0)return JS_EXCEPTION;
    JSValue callback=argc>2 && !JS_IsUndefined(argv[2])?argv[2]:JS_NULL;
    if(!JS_IsNull(callback) && !JS_IsObject(callback))return JS_ThrowTypeError(ctx,"Expected NodeFilter object");
    JSValue obj=JS_NewObjectClass(ctx,iterator_class);
    if(JS_IsException(obj))return obj;
    Iterator *it=js_mallocz(ctx,sizeof *it);
    if(!it){JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    it->root=JS_DupValue(ctx,argv[0]);it->filter=JS_DupValue(ctx,callback);it->show=show;
    dom_iterator_open(&it->cursor,root);JS_SetOpaque(obj,it);
    return obj;
}

static JSValue get(JSContext *ctx,JSValueConst self,int field)
{
    Iterator *it=JS_GetOpaque2(ctx,self,iterator_class);
    if(!it)return JS_EXCEPTION;
    if(field==BEFORE)return JS_NewBool(ctx,it->cursor.reference.before);
    if(field==REFERENCE)return script_wrap(script_context(ctx),it->cursor.reference.node);
    if(field==SHOW)return JS_NewUint32(ctx,it->show);
    return JS_DupValue(ctx,field==ROOT?it->root:it->filter);
}

static JSValue traverse(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int forward)
{
    (void)argc;(void)argv;
    Iterator *it=JS_GetOpaque2(ctx,self,iterator_class);
    if(!it)return JS_EXCEPTION;
    DomIteratorPosition position=it->cursor.reference;
    DomIteratorPosition *outer=it->cursor.pending;
    it->cursor.pending=&position;
    JSValue candidate=JS_UNDEFINED,result=JS_NULL;
    AsterNode *node;
    while((node=dom_iterator_step(it->cursor.root,&position,forward!=0))){
        int decision=script_node_filter(ctx,node,it->show,it->filter,&it->active,&candidate);
        if(decision<0){result=JS_EXCEPTION;break;}
        if(decision!=1)continue;
        /* Removal while the filter runs retargets position. The return value
         * is still the node that the author passed judgement on. */
        result=JS_IsNull(it->filter)?script_wrap(script_context(ctx),node):JS_DupValue(ctx,candidate);
        if(!JS_IsException(result))it->cursor.reference=position;
        break;
    }
    it->cursor.pending=outer;JS_FreeValue(ctx,candidate);return result;
}

static JSValue detach(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    return JS_GetOpaque2(ctx,self,iterator_class)?JS_UNDEFINED:JS_EXCEPTION;
}

#define CURSOR_ATTR(name,index) {name,JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE,JS_DEF_CGETSET_MAGIC,index, \
    .u.getset={.get.getter_magic=get}}
#define CURSOR_METHOD(name,direction) {name,JS_PROP_C_W_E,JS_DEF_CFUNC,direction, \
    .u.func={0,JS_CFUNC_generic_magic,{.generic_magic=traverse}}}

int script_node_iterator_init(AsterScript *s,JSValueConst global)
{
    JSContext *ctx=s->context;
    JS_NewClassID(&iterator_class);
    JSClassDef cls={.class_name="NodeIterator",.finalizer=release,.gc_mark=mark};
    if(script_ensure_class(s->runtime,iterator_class,&cls)<0)return -1;
    static const JSCFunctionListEntry members[]={
        CURSOR_ATTR("root",ROOT),CURSOR_ATTR("referenceNode",REFERENCE),
        CURSOR_ATTR("pointerBeforeReferenceNode",BEFORE),CURSOR_ATTR("whatToShow",SHOW),
        CURSOR_ATTR("filter",FILTER),CURSOR_METHOD("nextNode",1),CURSOR_METHOD("previousNode",0),
        {"detach",JS_PROP_C_W_E,JS_DEF_CFUNC,0,.u.func={0,JS_CFUNC_generic,{.generic=detach}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]","NodeIterator",JS_PROP_CONFIGURABLE)
    };
    JSValue proto=JS_NewObject(ctx),ctor=JS_NewCFunction2(ctx,illegal,"NodeIterator",0,JS_CFUNC_constructor,0);
    bool ok=!JS_IsException(proto) && !JS_IsException(ctor) && JS_SetConstructor(ctx,ctor,proto)>=0 &&
        JS_SetPropertyFunctionList(ctx,proto,members,sizeof members/sizeof *members)>=0;
    if(ok){
        JS_SetClassProto(ctx,iterator_class,JS_DupValue(ctx,proto));
        ok=JS_DefinePropertyValueStr(ctx,global,"NodeIterator",JS_DupValue(ctx,ctor),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE)>=0 &&
           JS_DefinePropertyValueStr(ctx,s->prototypes[1],"createNodeIterator",JS_NewCFunction(ctx,create,"createNodeIterator",1),JS_PROP_C_W_E)>=0;
    }
    JS_FreeValue(ctx,ctor);JS_FreeValue(ctx,proto);
    return ok?0:-1;
}
