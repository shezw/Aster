/* Aster | Web IDL bindings for standalone URL objects | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "url_internal.h"

static JSClassID url_class;
UrlObject *script_url_object(JSValueConst v){return JS_GetOpaque(v,url_class);}
static void mark(JSRuntime *rt,JSValueConst object,JS_MarkFunc *visit)
{
    UrlObject *u=script_url_object(object);
    if(u)JS_MarkValue(rt,u->params,visit);
}

static void finalize(JSRuntime *rt,JSValue object)
{
    UrlObject *u=JS_GetOpaque(object,url_class);
    if(u){JS_FreeValueRT(rt,u->params);web_url_free(u->owner,&u->value);js_free_rt(rt,u);}
}

enum { CONSTRUCT, PARSE, CAN_PARSE };
static JSValue make(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv,int op)
{
    if(!argc)return JS_ThrowTypeError(ctx,"URL input required");
    Aster *a=script_context(ctx)->owner;
    size_t length,base_length=0;
    const char *text=JS_ToCStringLen(ctx,&length,argv[0]),*base_text=NULL;
    if(!text)return JS_EXCEPTION;
    WebUrl base={0},value={0};
    AsterStatus st=ASTER_OK;
    if(argc>1 && !JS_IsUndefined(argv[1])){
        base_text=JS_ToCStringLen(ctx,&base_length,argv[1]);
        if(!base_text){JS_FreeCString(ctx,text);return JS_EXCEPTION;}
        st=web_url_parse(a,base_text,base_length,NULL,&base);
    }
    if(st==ASTER_OK)st=web_url_parse(a,text,length,base_text?&base:NULL,&value);
    web_url_free(a,&base);
    JS_FreeCString(ctx,base_text);JS_FreeCString(ctx,text);
    if(st==ASTER_NOMEM)return JS_ThrowOutOfMemory(ctx);
    if(op==CAN_PARSE){web_url_free(a,&value);return JS_NewBool(ctx,st==ASTER_OK);}
    if(st!=ASTER_OK)return op==PARSE?JS_NULL:JS_ThrowTypeError(ctx,"Invalid URL");
    JSValue proto=op==CONSTRUCT?JS_GetPropertyStr(ctx,target,"prototype"):JS_GetClassProto(ctx,url_class);
    if(!JS_IsObject(proto) && !JS_IsException(proto)){
        JS_FreeValue(ctx,proto);proto=JS_GetClassProto(ctx,url_class);
    }
    JSValue object=JS_IsException(proto)?JS_EXCEPTION:JS_NewObjectProtoClass(ctx,proto,url_class);
    JS_FreeValue(ctx,proto);
    if(JS_IsException(object)){web_url_free(a,&value);return JS_EXCEPTION;}
    UrlObject *u=js_malloc(ctx,sizeof(*u));
    if(!u){web_url_free(a,&value);JS_FreeValue(ctx,object);return JS_EXCEPTION;}
    *u=(UrlObject){.owner=a,.value=value,.params=JS_UNDEFINED,.query_version=1};JS_SetOpaque(object,u);
    return object;
}

static JSValue getter(JSContext *ctx,JSValueConst self,int part)
{
    UrlObject *u=JS_GetOpaque2(ctx,self,url_class);
    if(!u)return JS_EXCEPTION;
    HtmlBuffer b={0};
    AsterStatus st=web_url_read(u->owner,&u->value,(WebUrlPart)part,&b);
    JSValue value=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&b),b.length):JS_ThrowOutOfMemory(ctx);
    html_buffer_free(u->owner,&b);return value;
}

static JSValue construct(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{
    return make(ctx,target,argc,argv,CONSTRUCT);
}

static JSValue setter(JSContext *ctx,JSValueConst self,JSValueConst input,int part)
{
    UrlObject *u=JS_GetOpaque2(ctx,self,url_class);
    if(!u)return JS_EXCEPTION;
    size_t n;const char *text=JS_ToCStringLen(ctx,&n,input);
    if(!text)return JS_EXCEPTION;
    AsterStatus st=web_url_set(u->owner,&u->value,(WebUrlPart)part,text,n);
    if(st==ASTER_OK && (part==WEB_HREF || part==WEB_SEARCH))++u->query_version;
    JS_FreeCString(ctx,text);
    if(st==ASTER_NOMEM)return JS_ThrowOutOfMemory(ctx);
    return st==ASTER_OK?JS_UNDEFINED:JS_ThrowTypeError(ctx,"Invalid URL");
}

static JSValue stringify(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;return getter(ctx,self,WEB_HREF);
}

int script_url_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    JS_NewClassID(&url_class);
    JSClassDef cls={.class_name="URL",.finalizer=finalize,.gc_mark=mark};
    if(JS_NewClass(s->runtime,url_class,&cls)<0)return -1;
    JSValue proto=JS_NewObject(ctx),global=JS_GetGlobalObject(ctx);
    JSValue ctor=JS_NewCFunction2(ctx,construct,"URL",1,JS_CFUNC_constructor,0);
    bool ok=!JS_IsException(proto) && !JS_IsException(ctor);
    static const char *const names[]={"href","protocol","host","hostname","port","pathname","search",
        "hash","username","password","origin"};
    for(unsigned i=0;ok && i<sizeof(names)/sizeof(*names);++i){
        JSCFunctionListEntry field=JS_CGETSET_MAGIC_DEF(names[i],getter,i==WEB_ORIGIN?NULL:setter,(int)i);
        field.prop_flags|=JS_PROP_ENUMERABLE;
        ok=JS_SetPropertyFunctionList(ctx,proto,&field,1)>=0;
    }
    static const JSCFunctionListEntry methods[]={URL_METHOD("toString",0,stringify),URL_METHOD("toJSON",0,stringify),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]","URL",JS_PROP_CONFIGURABLE),
        URL_GETTER("searchParams",script_url_params_get)};
    static const JSCFunctionListEntry statics[]={URL_OPERATION("canParse",1,make,CAN_PARSE),
        URL_OPERATION("parse",1,make,PARSE)};
    if(ok)ok=JS_SetPropertyFunctionList(ctx,proto,methods,4)>=0 && JS_SetPropertyFunctionList(ctx,ctor,statics,2)>=0;
    if(ok)ok=JS_SetConstructor(ctx,ctor,proto)>=0;
    if(ok){
        JS_SetClassProto(ctx,url_class,JS_DupValue(ctx,proto));
        ok=JS_DefinePropertyValueStr(ctx,global,"URL",JS_DupValue(ctx,ctor),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE)>=0;
    }
    JS_FreeValue(ctx,global);JS_FreeValue(ctx,ctor);JS_FreeValue(ctx,proto);
    return ok?script_url_params_init(s):-1;
}
