/* Aster | A S T E R | Navigator PDF capability | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"

/* HTML exposes both collections even on a host without an inline PDF viewer.
 * Such a host has no Plugin or MimeType instances and no supported indices. */
enum Interface { PLUGINS, MIME_TYPES, PLUGIN, MIME_TYPE, INTERFACES };
static const char *const names[INTERFACES]={"PluginArray","MimeTypeArray","Plugin","MimeType"};
static JSClassID classes[INTERFACES];

static JSValue illegal(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;
    return JS_ThrowTypeError(ctx,"Illegal constructor");
}

static JSValue length(JSContext *ctx,JSValueConst self,int kind)
{
    if(JS_GetClassID(self)!=classes[kind])return JS_ThrowTypeError(ctx,"Illegal %s receiver",names[kind]);
    return JS_NewUint32(ctx,0);
}

static JSValue lookup(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int operation)
{
    int kind=operation/2;
    if(JS_GetClassID(self)!=classes[kind])return JS_ThrowTypeError(ctx,"Illegal %s receiver",names[kind]);
    if(!argc)return JS_ThrowTypeError(ctx,"Missing lookup argument");
    /* Argument conversions are observable even for an empty collection. */
    if(operation%2){
        JSValue key=JS_ToString(ctx,argv[0]);
        if(JS_IsException(key))return key;
        JS_FreeValue(ctx,key);
    }else{
        uint32_t index;
        if(JS_ToUint32(ctx,&index,argv[0])<0)return JS_EXCEPTION;
    }
    return JS_NULL;
}

static JSValue refresh(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    if(JS_GetClassID(self)!=classes[PLUGINS])return JS_ThrowTypeError(ctx,"Illegal PluginArray receiver");
    return JS_UNDEFINED;
}

static JSValue unavailable(JSContext *ctx,JSValueConst self)
{
    (void)self;
    return JS_ThrowTypeError(ctx,"Illegal receiver");
}

static int define_member(JSContext *ctx,JSValueConst self,JSAtom atom,JSValueConst value,
                         JSValueConst getter,JSValueConst setter,int flags)
{
    uint32_t index;
    int indexed=script_index_atom(ctx,atom,&index);
    if(indexed<0)return -1;
    if(indexed)return aster_qjs_readonly_property(ctx,flags,atom);
    return JS_DefineProperty(ctx,self,atom,value,getter,setter,flags|JS_PROP_NO_EXOTIC);
}

static int prevent_extensions(JSContext *ctx,JSValueConst self)
{
    (void)ctx;(void)self;
    return 0;
}
static JSClassExoticMethods collection_exotic={.define_own_property=define_member,.prevent_extensions=prevent_extensions};

/* QuickJS retains pointers to lazy methods and string descriptors. */
#define COLLECTION_MEMBERS(kind) { \
    {"length",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,kind,.u.getset={.get.getter_magic=length}}, \
    {"item",JS_PROP_C_W_E,JS_DEF_CFUNC,kind*2,.u.func={1,JS_CFUNC_generic_magic,{.generic_magic=lookup}}}, \
    {"namedItem",JS_PROP_C_W_E,JS_DEF_CFUNC,kind*2+1,.u.func={1,JS_CFUNC_generic_magic,{.generic_magic=lookup}}}, \
    JS_ALIAS_BASE_DEF("[Symbol.iterator]","values",1) \
}
static const JSCFunctionListEntry indexed[][4]={
    COLLECTION_MEMBERS(PLUGINS),COLLECTION_MEMBERS(MIME_TYPES),COLLECTION_MEMBERS(PLUGIN)
};
#undef COLLECTION_MEMBERS

static int define_members(JSContext *ctx,JSValueConst proto,int kind)
{
    if(kind!=MIME_TYPE && JS_SetPropertyFunctionList(ctx,proto,indexed[kind],4)<0)return -1;
    if(kind==PLUGINS){
        static const JSCFunctionListEntry entry={"refresh",JS_PROP_C_W_E,JS_DEF_CFUNC,0,
            .u.func={0,JS_CFUNC_generic,{.generic=refresh}}};
        if(JS_SetPropertyFunctionList(ctx,proto,&entry,1)<0)return -1;
    }
    /* Both element interfaces remain exposed and non-constructible. Their
     * getters reject every receiver available in the no-viewer profile. */
    static const char *const fields[][4]={{"name","description","filename",NULL},
                                           {"type","description","suffixes","enabledPlugin"}};
    if(kind==PLUGIN || kind==MIME_TYPE){
        for(unsigned i=0;i<4 && fields[kind-PLUGIN][i];++i){
            JSCFunctionListEntry entry=JS_CGETSET_DEF(fields[kind-PLUGIN][i],unavailable,NULL);
            entry.prop_flags|=JS_PROP_ENUMERABLE;
            if(JS_SetPropertyFunctionList(ctx,proto,&entry,1)<0)return -1;
        }
    }
    static const JSCFunctionListEntry tags[]={
        JS_PROP_STRING_DEF("[Symbol.toStringTag]","PluginArray",JS_PROP_CONFIGURABLE),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]","MimeTypeArray",JS_PROP_CONFIGURABLE),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]","Plugin",JS_PROP_CONFIGURABLE),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]","MimeType",JS_PROP_CONFIGURABLE)
    };
    return JS_SetPropertyFunctionList(ctx,proto,&tags[kind],1);
}

int script_navigator_plugins_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    JSValue global=JS_GetGlobalObject(ctx);
    bool ok=!JS_IsException(global);
    for(int kind=0;ok && kind<INTERFACES;++kind){
        JS_NewClassID(&classes[kind]);
        JSClassDef cls={.class_name=names[kind],.exotic=kind==MIME_TYPE?NULL:&collection_exotic};
        if(script_ensure_class(s->runtime,classes[kind],&cls)<0){ok=false;break;}
        JSValue proto=JS_NewObject(ctx);
        JSValue ctor=JS_NewCFunction2(ctx,illegal,names[kind],0,JS_CFUNC_constructor,0);
        ok=!JS_IsException(proto) && !JS_IsException(ctor) && define_members(ctx,proto,kind)>=0 &&
           JS_SetConstructor(ctx,ctor,proto)>=0 &&
           JS_DefinePropertyValueStr(ctx,global,names[kind],JS_DupValue(ctx,ctor),JS_PROP_WRITABLE|JS_PROP_CONFIGURABLE)>=0;
        if(ok)JS_SetClassProto(ctx,classes[kind],JS_DupValue(ctx,proto));
        JS_FreeValue(ctx,ctor);JS_FreeValue(ctx,proto);
    }
    JS_FreeValue(ctx,global);
    return ok?0:-1;
}

JSValue script_navigator_collection(AsterScript *s,bool plugins)
{
    JSValue *slot=plugins?&s->navigator_plugins:&s->navigator_mime_types;
    if(JS_IsUndefined(*slot)){
        JSValue object=JS_NewObjectClass(s->context,classes[plugins?PLUGINS:MIME_TYPES]);
        if(JS_IsException(object))return object;
        *slot=object;
    }
    return JS_DupValue(s->context,*slot);
}
