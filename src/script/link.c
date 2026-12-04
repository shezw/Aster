/* Aster | Reflected HTML link attributes | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../resource/web_url.h"

enum LinkField {
    LINK_HREF, LINK_CROSS_ORIGIN, LINK_REL, LINK_AS, LINK_MEDIA, LINK_INTEGRITY,
    LINK_HREFLANG, LINK_TYPE, LINK_IMAGE_SRCSET, LINK_IMAGE_SIZES,
    LINK_REFERRER_POLICY, LINK_DISABLED, LINK_FETCH_PRIORITY, LINK_TARGET,
    LINK_DOWNLOAD, LINK_PING, LINK_ALT, LINK_COORDS, LINK_SHAPE,
    SCRIPT_SRC,SCRIPT_ASYNC,SCRIPT_DEFER,SCRIPT_NOMODULE,SCRIPT_TEXT,SCRIPT_CHARSET,SCRIPT_EVENT,SCRIPT_FOR,
    META_NAME, META_HTTP_EQUIV, META_CONTENT, META_SCHEME,
    LINK_URL_PART = 32
};

static const char *const attributes[] = {
    "href", "crossorigin", "rel", "as", "media", "integrity", "hreflang", "type",
    "imagesrcset", "imagesizes", "referrerpolicy", "disabled", "fetchpriority",
    "target", "download", "ping", "alt", "coords", "shape",
    "src","async","defer","nomodule",NULL,"charset","event","for",
    "name","http-equiv","content","scheme"
};

/* The high bits distinguish the declaring interface for Web IDL receiver checks. */
enum { LINK_FIELDS = 64, ANCHOR = LINK_FIELDS, AREA = 2 * LINK_FIELDS, BASE = 3 * LINK_FIELDS, SCRIPT_FIELDS=4 * LINK_FIELDS, META_FIELDS=5 * LINK_FIELDS, STYLE_FIELDS=6 * LINK_FIELDS };
static AsterNode *link_node(JSContext *ctx, JSValueConst self, int *field)
{
    AsterNode *n = script_node(ctx, self);
    static const char *const tags[]={"link","a","area","base","script","meta","style"};
    const char *tag=tags[*field/LINK_FIELDS];
    *field %= LINK_FIELDS;
    if (!n || dom_is(n, tag)) return n;
    JS_ThrowTypeError(ctx, "Illegal %s element receiver", tag);
    return NULL;
}

static JSValue keyword(JSContext *ctx, AsterStringView raw, const char *words, const char *fallback)
{
    while (*words) {
        size_t length = strcspn(words, " ");
        if (length == raw.length) {
            size_t i = 0;
            while (i < length && html_lower((unsigned char)raw.data[i]) == (unsigned char)words[i]) ++i;
            if (i == length) return JS_NewStringLen(ctx, words, length);
        }
        words += length;
        if (*words) ++words;
    }
    return JS_NewString(ctx, fallback);
}

/* QuickJS and DOM attributes preserve isolated UTF-16 surrogates as WTF-8.
 * Conversion to USVString replaces each such code unit with U+FFFD. All
 * three-byte substitutions fit the same-sized buffer. */
AsterStatus script_scalar_string(Aster *a, AsterStringView *value, HtmlBuffer *copy)
{
    for (size_t i = 0; i + 2 < value->length; ++i) {
        const unsigned char *p = (const unsigned char *)value->data + i;
        if (p[0] != 0xed || (p[1] & 0xe0) != 0xa0) continue;
        if (!copy->data) {
            if (!html_buffer_append(a, copy, value->data, value->length)) return ASTER_NOMEM;
            value->data = copy->data;
        }
        memcpy(copy->data+i, "\xef\xbf\xbd", 3);
        i += 2;
    }
    return ASTER_OK;
}

static AsterStatus parse_url(AsterNode *n, AsterStringView raw, WebUrl *url)
{
    Aster *a = n->document->owner;
    HtmlBuffer base_text = {0};
    WebUrl base = {0};
    AsterStatus st = dom_is(n,"base") ? dom_address_fallback(n->document,&base_text) : dom_address_base(n->document,&base_text);
    if (st == ASTER_OK) st = web_url_parse(a, html_string(&base_text), base_text.length, NULL, &base);
    if (st == ASTER_OK) st = web_url_parse(a, raw.data ? raw.data : "", raw.length, &base, url);
    web_url_free(a,&base);
    html_buffer_free(a,&base_text);
    return st;
}

static JSValue read_url(JSContext *ctx, AsterNode *n, AsterStringView raw, bool present, WebUrlPart part, bool reflect)
{
    const char *empty = part == WEB_PROTOCOL ? ":" : "";
    if (!present && !dom_is(n,"base")) return JS_NewString(ctx,empty);
    Aster *a = n->document->owner;
    HtmlBuffer text = {0}, scalar = {0};
    WebUrl url = {0};
    AsterStatus st = script_scalar_string(a,&raw,&scalar);
    if (st == ASTER_OK) st = parse_url(n,raw,&url);
    if (st == ASTER_OK) st = web_url_read(a,&url,part,&text);
    JSValue result;
    if (st == ASTER_OK) result = JS_NewStringLen(ctx,html_string(&text),text.length);
    else if (st != ASTER_INVALID) result = script_status(ctx,st);
    else result = reflect && part == WEB_HREF ? JS_NewStringLen(ctx,raw.data,raw.length) : JS_NewString(ctx,empty);
    web_url_free(a,&url);
    html_buffer_free(a,&text); html_buffer_free(a,&scalar);
    return result;
}

JSValue script_media_url(JSContext *ctx,AsterNode *n,AsterStringView raw,bool present,bool reflect)
{
    return read_url(ctx,n,raw,present,WEB_HREF,reflect);
}

/* Component setters resolve the live content attribute, then reflect the
 * resulting absolute URL. The href setter itself stores the supplied text. */
static AsterStatus set_part(AsterNode *n, WebUrlPart part, AsterStringView value)
{
    Aster *a = n->document->owner;
    bool present;
    AsterStringView raw = dom_control_attr(n,"href",&present);
    if (!present) return ASTER_OK;
    HtmlBuffer scalar = {0}, text = {0};
    WebUrl url = {0};
    AsterStatus st = script_scalar_string(a,&raw,&scalar);
    if (st == ASTER_OK) st = parse_url(n,raw,&url);
    if (st == ASTER_OK) {
        bool authority_field = part == WEB_PORT || part == WEB_USER || part == WEB_PASSWORD;
        bool skip = (authority_field && (!url.hostname.length || !strcmp(html_string(&url.scheme),"file"))) ||
            (url.opaque && (part == WEB_HOST || part == WEB_HOSTNAME || part == WEB_PATH));
        if (!skip) {
            st = web_url_set(a,&url,part,value.data,value.length);
            if (st == ASTER_OK) st = web_url_read(a,&url,WEB_HREF,&text);
            if (st == ASTER_OK) st = aster_node_set_attribute(n,"href",html_string(&text),text.length);
        }
    } else if (st == ASTER_INVALID) st = ASTER_OK;
    web_url_free(a,&url); html_buffer_free(a,&text); html_buffer_free(a,&scalar);
    return st;
}
static JSValue get(JSContext *ctx, JSValueConst self, int field)
{
    AsterNode *n = link_node(ctx,self,&field);
    if (!n) return JS_EXCEPTION;
    if(field==SCRIPT_TEXT){
        HtmlBuffer text={0};AsterStatus st=ASTER_OK;
        for(AsterNode *c=n->first;c;c=c->next)
            if((c->type==ASTER_NODE_TEXT || c->type==ASTER_NODE_CDATA) &&
               !html_buffer_append(n->document->owner,&text,html_string(&c->data),c->data.length)){st=ASTER_NOMEM;break;}
        JSValue result=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&text),text.length):script_status(ctx,st);
        html_buffer_free(n->document->owner,&text);return result;
    }
    bool present;
    AsterStringView raw = dom_control_attr(n,field >= LINK_URL_PART ? "href" : attributes[field],&present);
    if (field >= LINK_URL_PART) return read_url(ctx,n,raw,present,(WebUrlPart)(field-LINK_URL_PART),true);
    switch (field) {
    case SCRIPT_ASYNC:return JS_NewBool(ctx,present || (n->script_flags & DOM_SCRIPT_FORCE_ASYNC));
    case SCRIPT_DEFER:case SCRIPT_NOMODULE:return JS_NewBool(ctx,present);
    case SCRIPT_SRC:case LINK_HREF:
        return read_url(ctx,n,raw,present,WEB_HREF,true);
    case LINK_CROSS_ORIGIN:
        return present ? keyword(ctx,raw,"use-credentials","anonymous") : JS_NULL;
    case LINK_DISABLED: return JS_NewBool(ctx,present);
    case LINK_REFERRER_POLICY:
        return keyword(ctx,raw,"no-referrer no-referrer-when-downgrade same-origin origin strict-origin origin-when-cross-origin strict-origin-when-cross-origin unsafe-url","");
    case LINK_FETCH_PRIORITY: return keyword(ctx,raw,"high low","auto");
    case LINK_AS:
        return keyword(ctx,raw,"audioworklet fetch font image json paintworklet script serviceworker sharedworker style text track worker","");
    case LINK_PING: case LINK_IMAGE_SRCSET: {
        HtmlBuffer copy = {0};
        AsterStatus st = script_scalar_string(n->document->owner,&raw,&copy);
        JSValue result = st == ASTER_OK ? JS_NewStringLen(ctx,raw.data,raw.length) : script_status(ctx,st);
        html_buffer_free(n->document->owner,&copy);
        return result;
    }
    default: return JS_NewStringLen(ctx,raw.data,raw.length);
    }
}

static JSValue set(JSContext *ctx, JSValueConst self, JSValueConst value, int field)
{
    AsterNode *n = link_node(ctx,self,&field);
    if (!n) return JS_EXCEPTION;
    const char *attr = field >= LINK_URL_PART ? "href" : attributes[field];
    AsterStatus st;
    bool boolean=field==LINK_DISABLED || field==SCRIPT_DEFER || field==SCRIPT_ASYNC || field==SCRIPT_NOMODULE;
    if(field==SCRIPT_ASYNC)n->script_flags &= ~DOM_SCRIPT_FORCE_ASYNC;
    if ((field == LINK_CROSS_ORIGIN && (JS_IsNull(value) || JS_IsUndefined(value))) ||
        (boolean && !JS_ToBool(ctx,value))) {
        st = aster_node_remove_attribute(n,attr);
    } else if (boolean) {
        st = aster_node_set_attribute(n,attr,"",0);
    } else {
        size_t length;
        const char *text = JS_ToCStringLen(ctx,&length,value);
        if (!text) return JS_EXCEPTION;
        AsterStringView raw = {text,length};
        HtmlBuffer copy = {0};
        st = field >= LINK_URL_PART || field == SCRIPT_SRC || field == LINK_HREF || field == LINK_IMAGE_SRCSET || field == LINK_PING ? script_scalar_string(n->document->owner,&raw,&copy) : ASTER_OK;
        if (st == ASTER_OK && field >= LINK_URL_PART) st = set_part(n,(WebUrlPart)(field-LINK_URL_PART),raw);
        else if(st==ASTER_OK && field==SCRIPT_TEXT){
            AsterNode *child=length?dom_new(n->document,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text,length):NULL;
            st=child || !length?dom_replace_all(n,child):ASTER_NOMEM;
        }
        else if (st == ASTER_OK) st = aster_node_set_attribute(n,attr,raw.data,raw.length);
        html_buffer_free(n->document->owner,&copy);
        JS_FreeCString(ctx,text);
    }
    AsterScript *s = script_context(ctx);
    if (st == ASTER_OK) { script_custom_flush(s); st = script_sync(s); }
    return script_status(ctx,st);
}

static JSValue stringify(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int field)
{
    (void)argc; (void)argv;
    return get(ctx,self,field);
}

#define REFLECT(name, field) {name, JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, field, \
    .u.getset={.get.getter_magic=get,.set.setter_magic=set}}
#define HYPERLINK(base) \
    REFLECT("href",base+LINK_HREF), REFLECT("target",base+LINK_TARGET), REFLECT("download",base+LINK_DOWNLOAD), \
    REFLECT("ping",base+LINK_PING), REFLECT("rel",base+LINK_REL), REFLECT("referrerPolicy",base+LINK_REFERRER_POLICY), \
    REFLECT("protocol",base+LINK_URL_PART+WEB_PROTOCOL), REFLECT("username",base+LINK_URL_PART+WEB_USER), \
    REFLECT("password",base+LINK_URL_PART+WEB_PASSWORD), REFLECT("host",base+LINK_URL_PART+WEB_HOST), \
    REFLECT("hostname",base+LINK_URL_PART+WEB_HOSTNAME), REFLECT("port",base+LINK_URL_PART+WEB_PORT), \
    REFLECT("pathname",base+LINK_URL_PART+WEB_PATH), REFLECT("search",base+LINK_URL_PART+WEB_SEARCH), \
    REFLECT("hash",base+LINK_URL_PART+WEB_HASH), \
    {"origin",JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET_MAGIC,base+LINK_URL_PART+WEB_ORIGIN, \
        .u.getset={.get.getter_magic=get}}, \
    {"toString",JS_PROP_C_W_E,JS_DEF_CFUNC,base+LINK_HREF,.u.func={0,JS_CFUNC_generic_magic,{.generic_magic=stringify}}}
static JSValue supports_script(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if(!argc)return JS_ThrowTypeError(ctx,"Script type required");
    size_t length;const char *type=JS_ToCStringLen(ctx,&length,argv[0]);
    if(!type)return JS_EXCEPTION;
    bool supported=(length==7 && !memcmp(type,"classic",7)) || (length==6 && !memcmp(type,"module",6)) ||
                   (length==9 && !memcmp(type,"importmap",9));
    JS_FreeCString(ctx,type);return JS_NewBool(ctx,supported);
}
int script_link_init(AsterScript *s,JSValueConst global)
{
    static const JSCFunctionListEntry fields[] = {
        REFLECT("href",LINK_HREF), REFLECT("crossOrigin",LINK_CROSS_ORIGIN), REFLECT("rel",LINK_REL),
        REFLECT("as",LINK_AS), REFLECT("media",LINK_MEDIA), REFLECT("integrity",LINK_INTEGRITY),
        REFLECT("hreflang",LINK_HREFLANG), REFLECT("type",LINK_TYPE), REFLECT("imageSrcset",LINK_IMAGE_SRCSET),
        REFLECT("imageSizes",LINK_IMAGE_SIZES), REFLECT("referrerPolicy",LINK_REFERRER_POLICY),
        REFLECT("disabled",LINK_DISABLED), REFLECT("fetchPriority",LINK_FETCH_PRIORITY)
    };
    static const JSCFunctionListEntry anchors[] = {HYPERLINK(ANCHOR),REFLECT("hreflang",ANCHOR+LINK_HREFLANG),REFLECT("type",ANCHOR+LINK_TYPE)};
    static const JSCFunctionListEntry areas[] = {HYPERLINK(AREA),REFLECT("alt",AREA+LINK_ALT),REFLECT("coords",AREA+LINK_COORDS),REFLECT("shape",AREA+LINK_SHAPE)};
    static const JSCFunctionListEntry bases[] = {REFLECT("href",BASE+LINK_HREF),REFLECT("target",BASE+LINK_TARGET)};
    static const JSCFunctionListEntry scripts[]={
        REFLECT("src",SCRIPT_FIELDS+SCRIPT_SRC),REFLECT("type",SCRIPT_FIELDS+LINK_TYPE),
        REFLECT("async",SCRIPT_FIELDS+SCRIPT_ASYNC),REFLECT("defer",SCRIPT_FIELDS+SCRIPT_DEFER),
        REFLECT("noModule",SCRIPT_FIELDS+SCRIPT_NOMODULE),REFLECT("text",SCRIPT_FIELDS+SCRIPT_TEXT),
        REFLECT("crossOrigin",SCRIPT_FIELDS+LINK_CROSS_ORIGIN),REFLECT("integrity",SCRIPT_FIELDS+LINK_INTEGRITY),
        REFLECT("referrerPolicy",SCRIPT_FIELDS+LINK_REFERRER_POLICY),REFLECT("fetchPriority",SCRIPT_FIELDS+LINK_FETCH_PRIORITY),
        REFLECT("charset",SCRIPT_FIELDS+SCRIPT_CHARSET),REFLECT("event",SCRIPT_FIELDS+SCRIPT_EVENT),
        REFLECT("htmlFor",SCRIPT_FIELDS+SCRIPT_FOR)
    };
    JSContext *ctx=s->context;
    static const JSCFunctionListEntry metadata[]={
        REFLECT("name",META_FIELDS+META_NAME),REFLECT("httpEquiv",META_FIELDS+META_HTTP_EQUIV),
        REFLECT("content",META_FIELDS+META_CONTENT),REFLECT("media",META_FIELDS+LINK_MEDIA),
        REFLECT("scheme",META_FIELDS+META_SCHEME)
    };
    static const JSCFunctionListEntry styles[]={
        REFLECT("media",STYLE_FIELDS+LINK_MEDIA),REFLECT("type",STYLE_FIELDS+LINK_TYPE)
    };
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_STYLE],styles,sizeof(styles)/sizeof(styles[0]))<0)return -1;
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_META],metadata,sizeof(metadata)/sizeof(metadata[0]))<0)return -1;
    JSValue ctor=JS_GetPropertyStr(ctx,global,"HTMLScriptElement");
    if(JS_IsException(ctor))return -1;
    int rc=JS_DefinePropertyValueStr(ctx,ctor,"supports",JS_NewCFunction(ctx,supports_script,"supports",1),JS_PROP_C_W_E);
    JS_FreeValue(ctx,ctor);
    if(rc<0 || JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_SCRIPT],scripts,sizeof(scripts)/sizeof(scripts[0]))<0)return -1;
    if (JS_SetPropertyFunctionList(s->context,s->prototypes[SCRIPT_BASE],bases,sizeof(bases)/sizeof(bases[0]))<0 ||
        JS_SetPropertyFunctionList(s->context,s->prototypes[SCRIPT_ANCHOR],anchors,sizeof(anchors)/sizeof(anchors[0]))<0 ||
        JS_SetPropertyFunctionList(s->context,s->prototypes[SCRIPT_AREA],areas,sizeof(areas)/sizeof(areas[0]))<0) return -1;
    return JS_SetPropertyFunctionList(s->context,s->prototypes[SCRIPT_LINK],fields,sizeof(fields)/sizeof(fields[0]));
}
