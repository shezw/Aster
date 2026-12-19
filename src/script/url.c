/* Aster | Web IDL bindings for standalone URL objects | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "url_internal.h"
#include <stdio.h>

struct ScriptBlobUrl {
    struct ScriptBlobUrl *next;
    char *url;
    char *type;
    unsigned char *data;
    size_t length;
};

static size_t blob_url_limit(const Aster *a)
{
    return (!MCU_OPTIMIZE && a->config.memory_limit == SIZE_MAX) ? 8192u : 256u;
}

static void free_blob_entry(Aster *a, struct ScriptBlobUrl *e)
{
    if (!e) return;
    aster_free(a, e->url);
    aster_free(a, e->type);
    aster_free(a, e->data);
    aster_free(a, e);
}

void script_blob_urls_destroy(AsterScript *s)
{
    if (!s) return;
    while (s->blob_urls) {
        struct ScriptBlobUrl *e = s->blob_urls;
        s->blob_urls = e->next;
        free_blob_entry(s->owner, e);
    }
    s->blob_url_count = 0;
}

static size_t blob_base_len(const char *url)
{
    const char *hash = strchr(url, '#');
    return hash ? (size_t)(hash - url) : strlen(url);
}

AsterStatus script_blob_url_lookup(AsterScript *s, const char *url, const unsigned char **data,
                                   size_t *length, AsterStringView *type)
{
    if (!s || !url || strncmp(url, "blob:", 5))
        return ASTER_NOT_FOUND;
    size_t n = blob_base_len(url);
    for (struct ScriptBlobUrl *e = s->blob_urls; e; e = e->next) {
        if (strlen(e->url) == n && !memcmp(e->url, url, n)) {
            if (data) *data = e->data;
            if (length) *length = e->length;
            if (type) *type = (AsterStringView){e->type ? e->type : "", e->type ? strlen(e->type) : 0};
            return ASTER_OK;
        }
    }
    return ASTER_NOT_FOUND;
}

static void format_blob_uuid(AsterScript *s, char out[37])
{
    uint8_t b[16];
    Aster *a = s->owner;
    if (a->config.platform.random_bytes &&
        a->config.platform.random_bytes(a->config.platform.context, b, sizeof(b)) == ASTER_OK) {
        b[6] = (uint8_t)((b[6] & 0x0fu) | 0x40u);
        b[8] = (uint8_t)((b[8] & 0x3fu) | 0x80u);
    } else {
        uint64_t hi = ++s->blob_serial ^ (s->time_origin * UINT64_C(6364136223846793005));
        uint64_t lo = (s->blob_serial * UINT64_C(1442695040888963407)) ^ UINT64_C(0x9e3779b97f4a7c15);
        for (int i = 0; i < 8; ++i) {
            b[i] = (uint8_t)(hi >> (i * 8));
            b[8 + i] = (uint8_t)(lo >> (i * 8));
        }
        b[6] = (uint8_t)((b[6] & 0x0fu) | 0x40u);
        b[8] = (uint8_t)((b[8] & 0x3fu) | 0x80u);
    }
    snprintf(out, 37,
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
             b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
}

JSValue script_blob_url_register(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    Aster *a = s->owner;
    if (argc < 4)
        return JS_ThrowTypeError(ctx, "Invalid blob registration");
    if (s->blob_url_count >= blob_url_limit(a))
        return script_status(ctx, ASTER_LIMIT);
    size_t buf_len = 0;
    const unsigned char *buf = JS_GetArrayBuffer(ctx, &buf_len, argv[0]);
    if (!buf && JS_HasException(ctx))
        return JS_EXCEPTION;
    uint32_t offset = 0, byte_len = 0;
    if (JS_ToUint32(ctx, &offset, argv[1]) < 0 || JS_ToUint32(ctx, &byte_len, argv[2]) < 0)
        return JS_EXCEPTION;
    if ((size_t)offset > buf_len || (size_t)byte_len > buf_len - (size_t)offset)
        return JS_ThrowRangeError(ctx, "Blob slice out of range");
    size_t type_len = 0;
    const char *type_str = JS_ToCStringLen(ctx, &type_len, argv[3]);
    if (!type_str)
        return JS_EXCEPTION;
    HtmlBuffer origin = {0};
    AsterStatus st = dom_location_read(s->document, LOC_ORIGIN, &origin);
    const char *orig = (st == ASTER_OK && origin.length) ? html_string(&origin) : "null";
    size_t orig_len = (st == ASTER_OK && origin.length) ? origin.length : 4;
    char uuid[37];
    format_blob_uuid(s, uuid);
    size_t url_len = 5 + orig_len + 1 + 36;
    struct ScriptBlobUrl *e = NULL;
    if (st == ASTER_OK) {
        e = aster_allocate(a, sizeof(*e));
        if (!e) st = ASTER_NOMEM;
    }
    if (st == ASTER_OK) {
        *e = (struct ScriptBlobUrl){0};
        e->url = aster_allocate(a, url_len + 1);
        e->type = aster_allocate(a, type_len + 1);
        if (byte_len)
            e->data = aster_allocate(a, byte_len);
        if (!e->url || !e->type || (byte_len && !e->data))
            st = ASTER_NOMEM;
    }
    if (st == ASTER_OK) {
        memcpy(e->url, "blob:", 5);
        memcpy(e->url + 5, orig, orig_len);
        e->url[5 + orig_len] = '/';
        memcpy(e->url + 5 + orig_len + 1, uuid, 37);
        if (type_len) memcpy(e->type, type_str, type_len);
        e->type[type_len] = 0;
        if (byte_len) memcpy(e->data, buf + offset, byte_len);
        e->length = byte_len;
        e->next = s->blob_urls;
        s->blob_urls = e;
        ++s->blob_url_count;
    } else {
        free_blob_entry(a, e);
        e = NULL;
    }
    html_buffer_free(a, &origin);
    JS_FreeCString(ctx, type_str);
    if (st != ASTER_OK)
        return script_status(ctx, st);
    return JS_NewStringLen(ctx, e->url, url_len);
}

JSValue script_blob_url_revoke(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (!argc)
        return JS_UNDEFINED;
    AsterScript *s = script_context(ctx);
    const char *url = JS_ToCString(ctx, argv[0]);
    if (!url)
        return JS_EXCEPTION;
    if (!strncmp(url, "blob:", 5)) {
        size_t n = blob_base_len(url);
        struct ScriptBlobUrl **slot = &s->blob_urls;
        while (*slot) {
            struct ScriptBlobUrl *e = *slot;
            if (strlen(e->url) == n && !memcmp(e->url, url, n)) {
                *slot = e->next;
                --s->blob_url_count;
                free_blob_entry(s->owner, e);
                break;
            }
            slot = &e->next;
        }
    }
    JS_FreeCString(ctx, url);
    return JS_UNDEFINED;
}

JSValue script_blob_url_read(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    if (!argc)
        return JS_NULL;
    AsterScript *s = script_context(ctx);
    const char *url = JS_ToCString(ctx, argv[0]);
    if (!url)
        return JS_EXCEPTION;
    const unsigned char *data = NULL;
    size_t length = 0;
    AsterStringView type = {0};
    AsterStatus st = script_blob_url_lookup(s, url, &data, &length, &type);
    JS_FreeCString(ctx, url);
    if (st != ASTER_OK)
        return JS_NULL;
    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr))
        return arr;
    static const unsigned char empty_byte = 0;
    JSValue ab = JS_NewArrayBufferCopy(ctx, length ? data : &empty_byte, length);
    JSValue mt = JS_IsException(ab) ? JS_EXCEPTION : JS_NewStringLen(ctx, type.data, type.length);
    if (JS_IsException(mt) ||
        JS_SetPropertyUint32(ctx, arr, 0, ab) < 0 ||
        JS_SetPropertyUint32(ctx, arr, 1, mt) < 0) {
        JS_FreeValue(ctx, arr);
        return JS_EXCEPTION;
    }
    return arr;
}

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
    if(script_ensure_class(s->runtime,url_class,&cls)<0)return -1;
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
