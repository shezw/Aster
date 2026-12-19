/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "../resource/web_url.h"
#if NET_ENABLE && HTTP_ENABLE
#include "../net/cookies.h"
#endif
#include "window_bytecode.inc"
static AsterNode *next(AsterNode *n,AsterNode *root)
{if(n->first)return n->first;while(n!=root&&!n->next)n=n->parent;return n==root?NULL:n->next;}
static bool equal(AsterStringView s,const char *text,size_t length)
{return s.length==length&&length&&!memcmp(s.data,text,length);}
static bool named(AsterNode *n,const char *text,size_t length)
{return n->type==ASTER_NODE_ELEMENT&&(equal(dom_control_attr(n,"id",NULL),text,length)||(dom_name_in(n,"embed form img object")&&equal(dom_control_attr(n,"name",NULL),text,length)));}
static JSValue names(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);int32_t op;if(argc<1||JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    if(!s||!s->owner||s->owner->closed)return op==2?JS_NewArray(ctx):op==0?JS_NewInt32(ctx,0):JS_UNDEFINED;
    JSValue list=op==2?JS_NewArray(ctx):JS_UNDEFINED;if(JS_IsException(list))return list;
    size_t length=0,member_length=0;const char *key=op!=2&&argc>1?JS_ToCStringLen(ctx,&length,argv[1]):NULL,*member=NULL;
    if(op!=2&&!key)return JS_EXCEPTION;
    int64_t wanted=-1;if(op==1&&(argc<3||JS_ToInt64(ctx,&wanted,argv[2])<0)){JS_FreeCString(ctx,key);return JS_EXCEPTION;}
    if(op==3){member=argc>2?JS_ToCStringLen(ctx,&member_length,argv[2]):NULL;if(!member){JS_FreeCString(ctx,key);return JS_EXCEPTION;}}
    int64_t count=0;uint32_t keys=0;AsterNode *root=s->document->root,*found=NULL;bool failed=false;
    for(AsterNode *n=root->first;n;n=next(n,root)){
        if(op==2){
            if(n->type!=ASTER_NODE_ELEMENT)continue;
            AsterStringView candidates[]={dom_name_in(n,"embed form img object")?dom_control_attr(n,"name",NULL):(AsterStringView){0},dom_control_attr(n,"id",NULL)};
            for(size_t i=0;i<2;++i)if(candidates[i].length){JSValue v=JS_NewStringLen(ctx,candidates[i].data,candidates[i].length);if(JS_IsException(v)||JS_SetPropertyUint32(ctx,list,keys++,v)<0){failed=true;break;}}
            if(failed)break;
        }else if(named(n,key,length)){
            if(op==3){if(equal(dom_control_attr(n,"id",NULL),member,member_length)||(n->ns==ASTER_NS_HTML&&equal(dom_control_attr(n,"name",NULL),member,member_length))){found=n;break;}}
            else if(count++==wanted){found=n;break;}
        }
    }
    JS_FreeCString(ctx,key);JS_FreeCString(ctx,member);
    if(failed){JS_FreeValue(ctx,list);return JS_EXCEPTION;}
    return op==2?list:op==0?JS_NewInt64(ctx,count):script_wrap(s,found);
}
static JSValue history_op(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);
    if(!s||!s->owner||s->owner->closed)return JS_NewUint32(ctx,0);
    if(!argc)return JS_NewUint32(ctx,dom_history_length(s->document));
    int32_t delta;
    if(JS_ToInt32(ctx,&delta,argv[0])<0)return JS_EXCEPTION;
    return script_status(ctx,aster_document_history_go(s->document,delta));
}
static JSValue viewport_size(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    AsterScript *s=script_context(ctx);
    if(!s||!s->document)return JS_NewUint32(ctx,0);
    AsterDocument *d=s->document;
    int32_t metric;
    if(argc!=1 || JS_ToInt32(ctx,&metric,argv[0])<0)return JS_EXCEPTION;
    if(metric==2)return JS_NewFloat64(ctx,d->view?d->view_pixel_ratio:1);
    return JS_NewUint32(ctx,d->view_dimension?d->view_dimension(d->view,metric==1):0);
}
enum { SCREEN_WIDTH, SCREEN_HEIGHT, SCREEN_AVAIL_WIDTH, SCREEN_AVAIL_HEIGHT, SCREEN_DEPTH };
static JSValue screen_get(JSContext *ctx,JSValueConst self,int field)
{
    AsterScript *s=script_context(ctx);
    if(!s||!s->owner||!JS_IsObject(self) || JS_VALUE_GET_PTR(self)!=JS_VALUE_GET_PTR(s->screen))
        return JS_ThrowTypeError(ctx,"Illegal Screen receiver");
    const AsterScreenInfo *screen=s->owner->config.platform.screen;
    if(field==SCREEN_DEPTH)return JS_NewUint32(ctx,screen && screen->color_depth?screen->color_depth:24);
    bool height=field==SCREEN_HEIGHT || field==SCREEN_AVAIL_HEIGHT;
    if(!screen || screen->width<=0 || screen->height<=0){
        AsterDocument *d=s->document;
        uint32_t size=d->view_dimension?d->view_dimension(d->view,height):0;
        return JS_NewInt32(ctx,size>INT32_MAX?INT32_MAX:(int32_t)size);
    }
    int32_t size=height?screen->height:screen->width;
    if(field==SCREEN_AVAIL_WIDTH || field==SCREEN_AVAIL_HEIGHT){
        int32_t avail=height?screen->avail_height:screen->avail_width;
        if(avail<size)size=avail<0?0:avail;
    }
    return JS_NewInt32(ctx,size);
}
static JSValue bind_screen(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    AsterScript *s=script_context(ctx);
    if(argc!=2 || !JS_IsUndefined(s->screen))return JS_ThrowTypeError(ctx,"Invalid Screen binding");
    s->screen=JS_DupValue(ctx,argv[1]);
    static const struct { const char *name; int field; } fields[]={
        {"width",SCREEN_WIDTH},{"height",SCREEN_HEIGHT},{"availWidth",SCREEN_AVAIL_WIDTH},
        {"availHeight",SCREEN_AVAIL_HEIGHT},{"colorDepth",SCREEN_DEPTH},{"pixelDepth",SCREEN_DEPTH}
    };
    for(size_t i=0;i<sizeof(fields)/sizeof(*fields);++i){
        JSCFunctionListEntry entry=JS_CGETSET_MAGIC_DEF(fields[i].name,screen_get,NULL,fields[i].field);
        entry.prop_flags|=JS_PROP_ENUMERABLE;
        if(JS_SetPropertyFunctionList(ctx,argv[0],&entry,1)<0)return JS_EXCEPTION;
    }
    return JS_UNDEFINED;
}
enum { VISUAL_OFFSET_X,VISUAL_OFFSET_Y,VISUAL_PAGE_X,VISUAL_PAGE_Y,VISUAL_WIDTH,VISUAL_HEIGHT,VISUAL_SCALE };
static JSValue visual_metric(JSContext *ctx,JSValueConst receiver,int field)
{
    AsterScript *s=script_context(ctx);
    if(!s||!s->document||!JS_IsObject(receiver) || JS_VALUE_GET_PTR(receiver)!=JS_VALUE_GET_PTR(s->visual_viewport))
        return JS_ThrowTypeError(ctx,"Illegal VisualViewport receiver");
    AsterDocument *d=s->document;
    if(!d->view)return JS_NewInt32(ctx,0);
    /* The top-level desktop host displays the whole layout viewport. Device
     * pixel density is independent of visual magnification. */
    if(field==VISUAL_SCALE)return JS_NewInt32(ctx,1);
    if(field==VISUAL_OFFSET_X || field==VISUAL_OFFSET_Y)return JS_NewInt32(ctx,0);
    if(field==VISUAL_PAGE_X || field==VISUAL_PAGE_Y){
        double metrics[4]={0};
        AsterStatus status=d->view_scroll_metrics(d->view,NULL,metrics);
        if(status!=ASTER_OK)return script_status(ctx,status);
        return JS_NewFloat64(ctx,metrics[field==VISUAL_PAGE_Y]);
    }
    AsterStatus status=d->view_flush(d->view,true);
    return status==ASTER_OK?JS_NewUint32(ctx,d->view_dimension(d->view,field==VISUAL_HEIGHT)):script_status(ctx,status);
}
static JSValue bind_visual_viewport(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    AsterScript *s=script_context(ctx);
    if(argc!=2 || !JS_IsUndefined(s->visual_viewport))return JS_ThrowTypeError(ctx,"Invalid VisualViewport binding");
    s->visual_viewport=JS_DupValue(ctx,argv[1]);
    static const char *const names[]={"offsetLeft","offsetTop","pageLeft","pageTop","width","height","scale"};
    for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);++i){
        JSCFunctionListEntry entry=JS_CGETSET_MAGIC_DEF(names[i],visual_metric,NULL,(int)i);
        entry.prop_flags|=JS_PROP_ENUMERABLE;
        if(JS_SetPropertyFunctionList(ctx,argv[0],&entry,1)<0)return JS_EXCEPTION;
    }
    return JS_UNDEFINED;
}
static JSValue close_window(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;(void)argc;(void)argv;
    AsterScript *s=script_context(ctx);
    if(!s||!s->document)return JS_UNDEFINED;
    AsterNavigationHost *host=&s->document->navigation_host;
    if(host->close)host->close(host->context);
    return JS_UNDEFINED;
}
/* Window identities are opaque to page scripts. Each JS realm creates its
 * own handles; no QuickJS object crosses runtime or allocator boundaries. */
static JSValue open_target(JSContext *ctx,JSValueConst receiver,int argc,JSValueConst *argv)
{
    (void)receiver;
    if(argc!=3)return JS_ThrowTypeError(ctx,"Invalid window arguments");
    AsterStringView args[3]={0};
    JSValue result=JS_EXCEPTION;
    for(int i=0;i<3;++i){
        args[i].data=JS_ToCStringLen(ctx,&args[i].length,argv[i]);
        if(!args[i].data)goto done;
    }
    uint32_t id=0;bool self=false;
    AsterScript *s=script_context(ctx);
    if(!s||!s->document){result=JS_NULL;goto done;}
    AsterDocument *d=s->document;
    AsterStatus st=dom_window_open(d,args[0],args[1],args[2],&id,&self);
    if(st==ASTER_INVALID)result=script_dom_error(ctx,"SyntaxError","Invalid window URL");
    else if(st==ASTER_DENIED)result=script_dom_error(ctx,"SecurityError","Navigation denied by policy");
    else if(st==ASTER_OK || st==ASTER_UNSUPPORTED)
        result=self?JS_GetGlobalObject(ctx):JS_NewUint32(ctx,id);
    else result=script_status(ctx,st);
done:
    for(int i=0;i<3;++i)JS_FreeCString(ctx,args[i].data);
    return result;
}
static JSValue window_relation(JSContext *ctx,JSValueConst receiver,int argc,JSValueConst *argv)
{
    (void)receiver;
    AsterScript *s=script_context(ctx);
    if(!s||!s->document)return JS_NewUint32(ctx,0);
    AsterWindowHost *host=&s->document->window_host;
    uint32_t op,id;
    if(argc!=2 || JS_ToUint32(ctx,&op,argv[0])<0 || JS_ToUint32(ctx,&id,argv[1])<0)return JS_EXCEPTION;
    if(!id)id=host->self;
    switch(op){
    case 0:return JS_NewUint32(ctx,host->self);
    case 1:return JS_NewUint32(ctx,host->opener?host->opener(host->context,id):0);
    case 2:return JS_NewBool(ctx,host->closed && host->closed(host->context,id));
    case 3:if(host->close)host->close(host->context,id);break;
    case 4:if(host->disown)host->disown(host->context);break;
    default:return JS_ThrowTypeError(ctx,"Unknown window operation");
    }
    return JS_UNDEFINED;
}
static JSValue location_access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);int32_t op;
    if(!s||!s->owner||!s->document)return JS_NewString(ctx,"");
    if(!argc || JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    HtmlBuffer buf={0};Aster *a=s->owner;AsterStatus st;
    if(argc==1){
        st=dom_location_read(s->document,(DomLocationPart)op,&buf);
        JSValue result=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&buf),buf.length):script_status(ctx,st);
        html_buffer_free(a,&buf);return result;
    }
    size_t length;const char *value=JS_ToCStringLen(ctx,&length,argv[1]);
    if(!value)return JS_EXCEPTION;
    st=ASTER_OK;
    const char *at=value,*end=value+length,*nul;
    while((nul=memchr(at,0,(size_t)(end-at)))){
        if(!html_buffer_append(a,&buf,at,(size_t)(nul-at)) || !html_buffer_append(a,&buf,"%00",3)){st=ASTER_NOMEM;break;}
        at=nul+1;
    }
    if(st==ASTER_OK && at!=value && !html_buffer_append(a,&buf,at,(size_t)(end-at)))st=ASTER_NOMEM;
    if(st==ASTER_OK)st=dom_location_write(s->document,(DomLocationPart)op,at==value?value:html_string(&buf));
    JS_FreeCString(ctx,value);html_buffer_free(a,&buf);
    if(st==ASTER_INVALID)return script_dom_error(ctx,"SyntaxError","Invalid location URL");
    if(st==ASTER_DENIED)return script_dom_error(ctx,"SecurityError","Navigation denied by policy");
    return st==ASTER_OK || st==ASTER_UNSUPPORTED?JS_UNDEFINED:script_status(ctx,st);
}
static JSValue document_location(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int setter)
{
    AsterScript *s=script_context(ctx);AsterNode *node=script_node(ctx,self);
    if(!node)return JS_EXCEPTION;
    if(node->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
    if(node->document!=s->document)return setter?JS_UNDEFINED:JS_NULL;
    JSValue global=JS_GetGlobalObject(ctx);
    JSValue result;
    if(setter){int ok=JS_SetPropertyStr(ctx,global,"location",argc?JS_DupValue(ctx,argv[0]):JS_UNDEFINED);result=ok<0?JS_EXCEPTION:JS_UNDEFINED;}
    else result=JS_GetPropertyStr(ctx,global,"location");
    JS_FreeValue(ctx,global);return result;
}
static JSValue node_address(JSContext *ctx,JSValueConst self,int magic)
{
    AsterNode *n=script_node(ctx,self);if(!n)return JS_EXCEPTION;
    if(!magic && n->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
    HtmlBuffer buf={0};
    AsterStatus st=magic?dom_address_base(n->document,&buf):dom_location_read(n->document,LOC_HREF,&buf);
    JSValue v=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&buf),buf.length):script_status(ctx,st);
    html_buffer_free(n->document->owner,&buf);return v;
}
static JSValue document_referrer(JSContext *ctx,JSValueConst self)
{
    AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    if(n->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
    return JS_NewString(ctx,n->document->referrer?n->document->referrer:"");
}
static JSValue document_domain(JSContext *ctx,JSValueConst self)
{
    AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    if(n->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
    return JS_NewString(ctx,n->document->origin_host?n->document->origin_host:"");
}
static JSValue set_document_domain(JSContext *ctx,JSValueConst self,JSValueConst input)
{
    AsterNode *n=script_node(ctx,self);
    if(!n)return JS_EXCEPTION;
    if(n->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
    AsterDocument *d=n->document;
    size_t length;
    const char *value=JS_ToCStringLen(ctx,&length,input);
    if(!value)return JS_EXCEPTION;
    bool valid=false;
    HtmlBuffer candidate={0};
    AsterStatus st=ASTER_OK;
    if(d->script && d->origin_host && length){
        st=web_url_host(d->owner,value,length,true,&candidate);
        if(st==ASTER_OK){
#if NET_ENABLE && HTTP_ENABLE
            valid=net_registrable_suffix(d->origin_host,html_string(&candidate));
#else
            valid=!strcmp(d->origin_host,html_string(&candidate));
#endif
        }
    }
    html_buffer_free(d->owner,&candidate);JS_FreeCString(ctx,value);
    if(st==ASTER_NOMEM)return JS_ThrowOutOfMemory(ctx);
    if(!valid)return script_dom_error(ctx,"SecurityError","Invalid document domain for this origin");
    /* Each active Aster window has an origin-keyed agent. Valid writes have
     * no effect on the effective domain or the authority of its requests. */
    return JS_UNDEFINED;
}
static JSValue document_cookie(JSContext *ctx,JSValueConst self)
{
    AsterNode *node=script_node(ctx,self);
    if(!node)return JS_EXCEPTION;
    if(node->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
#if NET_ENABLE && HTTP_ENABLE
    AsterDocument *d=node->document;char *value=NULL;
    if(d->script && d->address){
        AsterStatus st=net_cookie_document_get(d->owner,d->address,&value);
        if(st!=ASTER_OK)return script_status(ctx,st);
    }
    JSValue result=JS_NewString(ctx,value?value:"");aster_free(d->owner,value);return result;
#else
    return JS_NewString(ctx,"");
#endif
}
static JSValue set_document_cookie(JSContext *ctx,JSValueConst self,JSValueConst input)
{
    AsterNode *node=script_node(ctx,self);
    if(!node)return JS_EXCEPTION;
    if(node->type!=ASTER_NODE_DOCUMENT)return JS_ThrowTypeError(ctx,"Document receiver required");
    size_t size;const char *value=JS_ToCStringLen(ctx,&size,input);
    if(!value)return JS_EXCEPTION;
    AsterStatus st=ASTER_OK;
#if NET_ENABLE && HTTP_ENABLE
    AsterDocument *d=node->document;
    if(d->script && d->address)st=net_cookie_document_set(d->owner,d->address,value,size);
#endif
    JS_FreeCString(ctx,value);return st==ASTER_OK?JS_UNDEFINED:script_status(ctx,st);
}
int script_document_address_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    s->location_get=JS_NewCFunctionMagic(ctx,document_location,"get location",0,JS_CFUNC_generic_magic,0);
    s->location_set=JS_NewCFunctionMagic(ctx,document_location,"set location",1,JS_CFUNC_generic_magic,1);
    static const JSCFunctionListEntry doc[]={
        JS_CGETSET_MAGIC_DEF("URL",node_address,NULL,0),JS_CGETSET_MAGIC_DEF("documentURI",node_address,NULL,0),
        JS_CGETSET_DEF("cookie",document_cookie,set_document_cookie)
    };
    JSCFunctionListEntry domain=JS_CGETSET_DEF("domain",document_domain,set_document_domain);
    JSCFunctionListEntry referrer=JS_CGETSET_DEF("referrer",document_referrer,NULL);
    referrer.prop_flags|=JS_PROP_ENUMERABLE;
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[1],&referrer,1)<0)return -1;
    domain.prop_flags|=JS_PROP_ENUMERABLE;
    static const JSCFunctionListEntry node[]={JS_CGETSET_MAGIC_DEF("baseURI",node_address,NULL,1)};
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[1],&domain,1)<0)return -1;
    if(JS_IsException(s->location_get) || JS_IsException(s->location_set))return -1;
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[1],doc,sizeof(doc)/sizeof(doc[0]))<0)return -1;
    return JS_SetPropertyFunctionList(ctx,s->prototypes[0],node,1);
}
/* The profile's default User-Agent is shared with HTTP. Its non-Mozilla
 * spelling selects the HTML NavigatorID compatibility values below. */
enum { NAV_AGENT,NAV_PLATFORM,NAV_OSCPU,NAV_LANGUAGE,NAV_LANGUAGES,NAV_COOKIES,NAV_PLUGINS,NAV_MIME_TYPES,NAV_PDF };
static const struct {const char *name,*literal;} navigator_fields[]={
    {"userAgent",NULL},{"platform",NULL},{"oscpu",NULL},{"language",NULL},{"languages",NULL},{"cookieEnabled",NULL},
    {"plugins",NULL},{"mimeTypes",NULL},{"pdfViewerEnabled",NULL},
    {"appCodeName","Mozilla"},{"appName","Netscape"},{"appVersion",""},{"product","Gecko"},
    {"productSub","20100101"},{"vendor",""},{"vendorSub",""}
};
static bool navigator_receiver(AsterScript *s,JSValueConst object)
{return JS_IsObject(object) && JS_VALUE_GET_PTR(object)==JS_VALUE_GET_PTR(s->navigator);}
static JSValue navigator_get(JSContext *ctx,JSValueConst self,int field)
{
    AsterScript *s=script_context(ctx);Aster *a=s->owner;
    if(!navigator_receiver(s,self))return JS_ThrowTypeError(ctx,"Illegal Navigator receiver");
    switch(field){
    case NAV_AGENT:return JS_NewString(ctx,aster_user_agent(a));
    case NAV_PLATFORM:case NAV_OSCPU:return JS_NewString(ctx,a->config.platform.platform_name?a->config.platform.platform_name:"Unknown");
    case NAV_LANGUAGE:return JS_NewString(ctx,a->config.preferred_language);
    case NAV_LANGUAGES:return JS_DupValue(ctx,s->navigator_languages);
    case NAV_PLUGINS:case NAV_MIME_TYPES:return script_navigator_collection(s,field==NAV_PLUGINS);
    case NAV_PDF:return JS_FALSE;
    case NAV_COOKIES:
#if NET_ENABLE && HTTP_ENABLE
        return JS_NewBool(ctx,a->config.policy.network && (a->network!=NULL
#if ENABLE_IFRAME
            || (a->presentation_owner && a->presentation_owner->network!=NULL)
#endif
        ));
#else
        return JS_FALSE;
#endif
    default:return JS_NewString(ctx,navigator_fields[field].literal);
    }
}
static JSValue navigator_false(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    return navigator_receiver(script_context(ctx),self)?JS_FALSE:JS_ThrowTypeError(ctx,"Illegal Navigator receiver");
}
static JSValue activation_state(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    const AsterDocument *d=script_context(ctx)->document;
    return JS_NewBool(ctx,argc && JS_ToBool(ctx,argv[0])?d->ever_activated:dom_transient_activation(d));
}
static JSValue bind_navigator(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);
    if(argc!=3 || !JS_IsUndefined(s->navigator))return JS_ThrowTypeError(ctx,"Invalid Navigator binding");
    s->navigator=JS_DupValue(ctx,argv[1]);s->navigator_languages=JS_DupValue(ctx,argv[2]);
    for(int i=0;i<(int)(sizeof(navigator_fields)/sizeof(*navigator_fields));++i){
        JSCFunctionListEntry entry=JS_CGETSET_MAGIC_DEF(navigator_fields[i].name,navigator_get,NULL,i);
        entry.prop_flags|=JS_PROP_ENUMERABLE;
        if(JS_SetPropertyFunctionList(ctx,argv[0],&entry,1)<0)return JS_EXCEPTION;
    }
    static const JSCFunctionListEntry methods[]={
        {"taintEnabled",JS_PROP_C_W_E,JS_DEF_CFUNC,0,.u.func={0,JS_CFUNC_generic,{.generic=navigator_false}}},
        {"javaEnabled",JS_PROP_C_W_E,JS_DEF_CFUNC,0,.u.func={0,JS_CFUNC_generic,{.generic=navigator_false}}}
    };
    if(JS_SetPropertyFunctionList(ctx,argv[0],methods,2)<0 || script_navigator_plugins_init(s)<0)return JS_EXCEPTION;
    return JS_NewCFunction(ctx,activation_state,"activationState",1);
}
static JSValue fill_random(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    uint8_t *bytes = NULL;
    size_t length = 0;
    AsterQJSViewKind kind = argc ? aster_qjs_fixed_view(argv[0], &bytes, &length) : ASTER_QJS_INVALID_VIEW;
    if (kind == ASTER_QJS_INVALID_VIEW)
        return JS_ThrowTypeError(ctx, "Expected a fixed, unshared ArrayBufferView");
    if (kind == ASTER_QJS_OTHER_VIEW)
        return script_dom_error(ctx, "TypeMismatchError", "Expected an integer typed array");
    if (length > 65536)
        return JS_NULL; /* The binding raises the realm's QuotaExceededError. */
    if (length) {
        Aster *owner = script_context(ctx)->owner;
        AsterPlatform *platform = &owner->config.platform;
        if (!platform->random_bytes)
            return script_dom_error(ctx, "OperationError", "Secure random bytes unavailable");
        /* Providers can fail after a short read. Publish the result atomically. */
        uint8_t local[64];
        uint8_t *output = length <= sizeof(local) ? local : aster_allocate(owner, length);
        if (!output) return JS_ThrowOutOfMemory(ctx);
        AsterStatus status = platform->random_bytes(platform->context, output, length);
        if (status == ASTER_OK) memcpy(bytes, output, length);
        if (output != local) aster_free(owner, output);
        if (status != ASTER_OK)
            return script_dom_error(ctx, "OperationError", "Secure random bytes unavailable");
    }
    return JS_DupValue(ctx, argv[0]);
}

static JSValue random_uuid(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)argc;(void)argv;
    AsterScript *s=script_context(ctx);
    if(!JS_StrictEq(ctx,self,s->crypto))return JS_ThrowTypeError(ctx,"Crypto receiver required");
    AsterPlatform *p=&s->owner->config.platform;
    uint8_t bytes[16];
    if(!p->random_bytes || p->random_bytes(p->context,bytes,sizeof(bytes))!=ASTER_OK)
        return script_dom_error(ctx,"OperationError","Secure random bytes unavailable");
    bytes[6]=(uint8_t)((bytes[6]&15)|0x40);bytes[8]=(uint8_t)((bytes[8]&63)|0x80);
    static const char hex[]="0123456789abcdef";
    char uuid[36];size_t at=0;
    for(size_t i=0;i<sizeof(bytes);++i){
        if(i==4 || i==6 || i==8 || i==10)uuid[at++]='-';
        uuid[at++]=hex[bytes[i]>>4];uuid[at++]=hex[bytes[i]&15];
    }
    return JS_NewStringLen(ctx,uuid,sizeof(uuid));
}
AsterStatus script_secure_context(void *opaque,bool secure)
{
    AsterScript *s=opaque;JSContext *ctx=s->context;
    uint64_t failures=s->owner->memory.allocation_failures;
    JSAtom key=JS_NewAtom(ctx,"randomUUID");
    if(!key){
        if(JS_HasException(ctx))JS_FreeValue(ctx,JS_GetException(ctx));
        return ASTER_NOMEM;
    }
    if(secure){
        JSValue method=JS_NewCFunction(ctx,random_uuid,"randomUUID",0);
        if(JS_IsException(method)){
            JS_FreeAtom(ctx,key);
            if(JS_HasException(ctx))JS_FreeValue(ctx,JS_GetException(ctx));
            return ASTER_NOMEM;
        }
        int defined=JS_DefinePropertyValue(ctx,s->crypto_prototype,key,method,JS_PROP_C_W_E);
        if(defined<=0){
            JS_FreeAtom(ctx,key);
            if(JS_HasException(ctx))JS_FreeValue(ctx,JS_GetException(ctx));
            return s->owner->memory.allocation_failures!=failures?ASTER_NOMEM:ASTER_INVALID;
        }
        AsterStatus status=script_crypto_secure_context(s,true);
        if(status!=ASTER_OK)(void)JS_DeleteProperty(ctx,s->crypto_prototype,key,0);
        JS_FreeAtom(ctx,key);
        return status;
    }
    AsterStatus status=script_crypto_secure_context(s,false);
    if(status!=ASTER_OK){
        JS_FreeAtom(ctx,key);
        return status;
    }
    int ok=JS_DeleteProperty(ctx,s->crypto_prototype,key,0);
    JS_FreeAtom(ctx,key);
    if(ok>0)return ASTER_OK;
    if(JS_HasException(ctx))JS_FreeValue(ctx,JS_GetException(ctx));
    (void)script_crypto_secure_context(s,true);
    return s->owner->memory.allocation_failures!=failures?ASTER_NOMEM:ASTER_INVALID;
}
static JSValue is_secure_context(JSContext *ctx,JSValueConst self)
{
    JSValue global=JS_GetGlobalObject(ctx);
    bool window=JS_IsUndefined(self) || JS_StrictEq(ctx,self,global);
    JS_FreeValue(ctx,global);
    return window?JS_NewBool(ctx,script_context(ctx)->document->secure_context):JS_ThrowTypeError(ctx,"Window receiver required");
}
static JSValue structured_clone(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    if(!argc)return JS_ThrowTypeError(ctx,"structuredClone requires a value");
    if(!JS_IsUndefined(self) && !JS_IsNull(self)){
        JSValue global=JS_GetGlobalObject(ctx);
        bool valid=JS_StrictEq(ctx,self,global);
        JS_FreeValue(ctx,global);
        if(!valid)return JS_ThrowTypeError(ctx,"Window required");
    }
    int uncloneable=0;
    JSValue copy=aster_qjs_structured_clone(ctx,argv[0],argc>1?argv[1]:JS_UNDEFINED,&uncloneable);
    return uncloneable?script_dom_error(ctx,"DataCloneError","Value cannot be cloned or transferred"):copy;
}
int script_window_init(AsterScript *s)
{
    if(script_encoding_init(s->context)<0 || script_base64_init(s->context)<0 || script_media_init(s)<0 || aster_qjs_enable_regexp_captures(s->context)<0)return -1;
    JSContext *ctx=s->context;JSValue init=script_eval_builtin(ctx,window_bytecode,sizeof(window_bytecode));
    JSValue args[]={JS_NewCFunction(ctx,names,"windowNames",1),JS_DupValue(ctx,s->helpers),
        JS_NewCFunction(ctx,history_op,"sessionHistory",1),JS_NewCFunction(ctx,viewport_size,"viewportSize",1),
        JS_NewCFunction(ctx,close_window,"close",0),JS_NewCFunction(ctx,location_access,"locationAccess",2),
        JS_NewCFunction(ctx,bind_navigator,"bindNavigator",3),JS_NewString(ctx,s->owner->config.preferred_language),
        JS_NewCFunction(ctx,script_storage_access,"storageAccess",2),
        JS_NewCFunction(ctx,script_history_access,"historyState",3),
        JS_NewCFunction(ctx,script_media_access,"mediaQuery",2),
        JS_NewCFunction(ctx,fill_random,"fillRandom",1),script_timing_bindings(s),
        JS_NewCFunction(ctx,open_target,"openTarget",3),
        JS_NewCFunction(ctx,window_relation,"windowRelation",2),JS_NewCFunction(ctx,bind_screen,"bindScreen",2),
        JS_NewCFunction(ctx,bind_visual_viewport,"bindViewport",2),
        JS_NewCFunction(ctx,script_task_bridge,"taskBridge",4),
#if ENABLE_IFRAME
        JS_NewCFunction(ctx,script_iframe_bridge,"frameBridge",4)
#else
        JS_NULL
#endif
    };
    int count=(int)(sizeof(args)/sizeof(args[0]));bool failed=JS_IsException(init);
    for(int i=0;i<count;++i)failed|=JS_IsException(args[i]);
    JSValue result=failed?JS_EXCEPTION:JS_Call(ctx,init,JS_UNDEFINED,count,args);
    int error=JS_IsException(result)?-1:0;
    if(!error){
        s->media_notify=JS_DupValue(ctx,result);
        JSValue global=JS_GetGlobalObject(ctx);
        s->crypto=JS_GetPropertyStr(ctx,global,"crypto");
        if(!JS_IsException(s->crypto))s->crypto_prototype=JS_GetPrototype(ctx,s->crypto);
        JSCFunctionListEntry secure=JS_CGETSET_DEF("isSecureContext",is_secure_context,NULL);
        JSValue clone=JS_NewCFunction(ctx,structured_clone,"structuredClone",1);
        int clone_status=JS_IsException(clone)?-1:JS_DefinePropertyValueStr(ctx,global,"structuredClone",clone,JS_PROP_C_W_E);
        secure.prop_flags|=JS_PROP_ENUMERABLE;
        if(JS_IsException(s->crypto) || JS_IsException(s->crypto_prototype) ||
           clone_status<0 ||
           JS_SetPropertyFunctionList(ctx,global,&secure,1)<0 ||
           script_crypto_init(s)<0 ||
           (s->document->secure_context && script_secure_context(s,true)!=ASTER_OK))error=-1;
        JS_FreeValue(ctx,global);
    }
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,init);for(int i=0;i<count;++i)JS_FreeValue(ctx,args[i]);return error;
}
