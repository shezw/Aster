/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "network_internal.h"
#include "prof_internal.h"
static int own(JSContext *ctx,JSValue object,const char *key,JSValue value)
{return JS_DefinePropertyValueStr(ctx,object,key,value,JS_PROP_C_W_E);}
#if NET_ENABLE && HTTP_ENABLE
static int own_index(JSContext *ctx,JSValue object,uint32_t key,JSValue value)
{return JS_DefinePropertyValueUint32(ctx,object,key,value,JS_PROP_C_W_E);}
#endif
#if NET_ENABLE && HTTP_ENABLE
#include "net_internal.h"
#include "cors.h"
typedef struct {
    AsterHttpRequest request;
    WebCookieRequest cookies;
    size_t owned_headers;
    uint64_t deadline;
    HtmlBuffer initiator,upload,method_copy,unsafe_names;
    const char *method;
    bool preflight;
} PendingFetch;
/* A single native trace follows the logical fetch across asynchronous redirects.
 * Each transport callback keeps the trace alive until that hop has finished. */
typedef struct {ResourceTiming sample;bool reported;char name[];} FetchTrace;
static JSClassID trace_class;
static void release_trace(JSRuntime *rt,JSValue object)
{js_free_rt(rt,JS_GetOpaque(object,trace_class));}
int script_fetch_timing_init(AsterScript *s)
{
    JS_NewClassID(&trace_class);
    JSClassDef def={.class_name="Fetch timing",.finalizer=release_trace};
    return script_ensure_class(s->runtime,trace_class,&def);
}
static JSValue new_trace(JSContext *ctx,JSValueConst url)
{
    size_t length;const char *name=JS_ToCStringLen(ctx,&length,url);if(!name)return JS_EXCEPTION;
    JSValue obj=JS_NewObjectClass(ctx,trace_class);
    FetchTrace *trace=JS_IsException(obj)?NULL:js_mallocz(ctx,sizeof(*trace)+length+1);
    if(trace){
        trace->sample.start=trace->sample.fetch_start=aster_now_ns(script_context(ctx)->owner);
        memcpy(trace->name,name,length+1);JS_SetOpaque(obj,trace);
    }else{JS_FreeValue(ctx,obj);obj=JS_EXCEPTION;}
    JS_FreeCString(ctx,name);return obj;
}
#endif
struct ScriptFetch {
    ScriptFetch *next;ScriptNetwork *network;uint64_t id,http_id;
#if NET_ENABLE && HTTP_ENABLE
    WebHttpWait wait;
    PendingFetch *pending;
    JSValue trace_handle;
    bool cross,redirect_response,discard_trace;
    AsterStatus admission_error;
    bool observe_progress,upload_listeners;
#endif
    JSValue callback;AsterDeferred delivery;AsterResource *resource;
    HtmlBuffer url,body,origin;size_t limit;unsigned phase;bool head_only,cancelled,cors,send_credentials,opaque;
#if ASTER_INSPECTOR_ENABLE
    uint64_t prof_start_ns;
#endif
};
static JSValue throw_status(JSContext *ctx,AsterStatus status)
{JSValue value=script_network_error(ctx,status);return JS_IsException(value)?value:JS_Throw(ctx,value);}
static void unlink_fetch(ScriptFetch *r)
{ScriptFetch **p=&r->network->fetches;while(*p!=r)p=&(*p)->next;*p=r->next;}
#if NET_ENABLE && HTTP_ENABLE
static void free_pending(ScriptFetch *r)
{
    PendingFetch *p=r->pending;
    if(!p)return;
    Aster *a=r->network->script->owner;
    for(size_t i=0;i<p->owned_headers;++i){
        aster_free(a,(void *)p->request.headers[i].name);
        aster_free(a,(void *)p->request.headers[i].value);
    }
    aster_free(a,(void *)p->request.headers);
    html_buffer_free(a,&p->initiator);html_buffer_free(a,&p->upload);
    html_buffer_free(a,&p->method_copy);html_buffer_free(a,&p->unsafe_names);
    aster_free(a,p);r->pending=NULL;
}
#endif
static void free_fetch(ScriptFetch *r)
{
    AsterScript *s=r->network->script;aster_deferred_cancel(s->owner,&r->delivery);
#if NET_ENABLE && HTTP_ENABLE
    web_http_unqueue(s->owner,&r->wait);free_pending(r);JS_FreeValueRT(s->runtime,r->trace_handle);
#endif
    if(r->resource)aster_resource_close(r->resource);
    html_buffer_free(s->owner,&r->url);html_buffer_free(s->owner,&r->body);html_buffer_free(s->owner,&r->origin);
    JS_FreeValueRT(s->runtime,r->callback);aster_free(s->owner,r);
}
static void notify(ScriptFetch *r,int type,JSValue value)
{
    AsterScript *s=r->network->script;JSContext *ctx=s->context;script_enter(s);
    if(JS_IsException(value)){value=JS_GetException(ctx);type=2;}
    JSValue args[]={JS_NewInt32(ctx,type),value};JSValue result=JS_Call(ctx,r->callback,JS_UNDEFINED,2,args);
    if(JS_IsException(result)){script_report_exception(s);s->owner->task_error=ASTER_INVALID;}
    JS_FreeValue(ctx,result);JS_FreeValue(ctx,value);script_leave(s);
}
static JSValue head_value(ScriptFetch *r,unsigned status,const char *reason,const char *url,JSValue headers)
{
    JSContext *ctx=r->network->script->context;JSValue value=JS_NewObject(ctx);
    if(JS_IsException(value)){JS_FreeValue(ctx,headers);return value;}
    if(own(ctx,value,"headers",headers)<0 ||
       own(ctx,value,"status",JS_NewUint32(ctx,status))<0 ||
       own(ctx,value,"statusText",script_network_latin1(ctx,reason,strlen(reason)))<0 ||
       own(ctx,value,"url",JS_NewString(ctx,url))<0){JS_FreeValue(ctx,value);return JS_EXCEPTION;}
    return value;
}
#if NET_ENABLE && HTTP_ENABLE
static void finish_trace(ScriptFetch *r,const AsterHttpResult *result)
{
    FetchTrace *trace=JS_GetOpaque(r->trace_handle,trace_class);
    if(!trace || trace->reported || r->discard_trace)return;
    ResourceTiming *v=&trace->sample;
    if(result){
        v->wire=*web_http_result_timing(result);v->decoded=result->body_length;v->status=result->http_status;
        v->timing_hidden|=result->status!=ASTER_OK;
        v->body_hidden=result->status!=ASTER_OK || r->opaque;
    }else{
        v->wire=(ResourceWireTiming){.end=aster_now_ns(r->network->script->owner)};
        v->body_hidden=v->timing_hidden=true;
    }
    Aster *owner=r->network->script->owner;
    char *fields=result && !v->timing_hidden?web_http_server_timing(owner,result):NULL;
    v->server_timing=fields;
    trace->reported=true;
    script_record_resource(r->network->script,trace->name,r->observe_progress?"xmlhttprequest":"fetch",v);
    v->server_timing=NULL;aster_free(owner,fields);
}
#endif
static void finished(ScriptFetch *r,AsterStatus status,const void *data,size_t length)
{
#if NET_ENABLE && HTTP_ENABLE
    if(status!=ASTER_OK)finish_trace(r,NULL);
    if(r->cors && r->url.data && status!=ASTER_OK && status!=ASTER_CANCELLED)
        cors_clear_grants(r->network->script->owner,&r->network->cors_grants,html_string(&r->origin),html_string(&r->url));
#endif
    JSContext *ctx=r->network->script->context;unlink_fetch(r);
    JSValue value=status==ASTER_OK?JS_NewArrayBufferCopy(ctx,data,length):script_network_error(ctx,status);
    notify(r,status==ASTER_OK?1:2,value);free_fetch(r);
}
static bool header_equal(const char *name,const char *key)
{
    while(*name && *key && html_lower((unsigned char)*name)==html_lower((unsigned char)*key)){++name;++key;}
    return !*name && !*key;
}
static bool simple_header(const char *name,const char *value)
{
    if(strlen(value)>128)return false;
    if(header_equal(name,"accept-language") || header_equal(name,"content-language"))
        return value[strspn(value,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 *,.-;=")]==0;
    if(header_equal(name,"range")){
        if(strncmp(value,"bytes=",6))return false;
        const char *first=value+6,*dash=first+strspn(first,"0123456789");
        if(dash==first || *dash!='-')return false;
        const char *last=dash+1,*end=last+strspn(last,"0123456789");
        if(*end)return false;
        if(last==end)return true;
        /* Compare decimal offsets without truncating to the native word size. */
        while(first<dash && *first=='0')++first;
        while(last<end && *last=='0')++last;
        size_t n=(size_t)(dash-first),m=(size_t)(end-last);
        return n<m || (n==m && memcmp(first,last,n)<=0);
    }
    if(!header_equal(name,"accept") && !header_equal(name,"content-type"))return false;
    for(const unsigned char *p=(const unsigned char *)value;*p;++p)
        if(*p==0x60 || (*p<32 && *p!=9) || *p==127 || strchr("\"():<>?@[\\]{}",*p))return false;
    if(header_equal(name,"accept"))return true;
    const char *types[]={"application/x-www-form-urlencoded","multipart/form-data","text/plain"};
    size_t n=strcspn(value,";");while(n && (value[n-1]==' ' || value[n-1]=='\t'))--n;
    for(size_t i=0;i<3;++i)if(strlen(types[i])==n){
        size_t j=0;while(j<n && html_lower((unsigned char)value[j])==(unsigned char)types[i][j])++j;
        if(j==n)return true;
    }
    return false;
}
static char *latin1_input(JSContext *ctx,JSValueConst value)
{
    size_t length;const char *text=JS_ToCStringLen(ctx,&length,value);if(!text)return NULL;
    Aster *a=script_context(ctx)->owner;char *bytes=aster_allocate(a,length+1);
    if(!bytes){JS_FreeCString(ctx,text);JS_ThrowOutOfMemory(ctx);return NULL;}
    size_t n=0;bool valid=true;
    for(size_t i=0;i<length;){unsigned c=(unsigned char)text[i++];
        if(c>=128){if((c!=194 && c!=195) || i==length || (unsigned char)text[i]<128 || (unsigned char)text[i]>191){valid=false;break;}c=((c&3)<<6)|((unsigned char)text[i++]&63);}
        if(!c){valid=false;break;}bytes[n++]=(char)c;
    }
    bytes[n]=0;JS_FreeCString(ctx,text);
    if(!valid){aster_free(a,bytes);JS_ThrowTypeError(ctx,"Invalid HTTP byte string");return NULL;}return bytes;
}
#if NET_ENABLE && HTTP_ENABLE
static bool exposed(const AsterHttpResult *result,const char *name,bool credentials)
{
    const char *simple[]={"cache-control","content-language","content-length","content-type","expires","last-modified","pragma"};
    for(size_t j=0;j<sizeof(simple)/sizeof(simple[0]);++j)if(!strcmp(name,simple[j]))return true;
    size_t length=strlen(name);
    for(size_t i=0;i<result->header_count;++i)if(!strcmp(result->headers[i].name,"access-control-expose-headers")){
        const char *p=result->headers[i].value;
        while(*p){
            while(*p==' ' || *p=='\t' || *p==',')++p;
            size_t n=strcspn(p,", \t"),j=0;
            if(!credentials && n==1 && *p=='*')return true;
            if(n==length){while(j<n && html_lower((unsigned char)p[j])==(unsigned char)name[j])++j;if(j==n)return true;}
            p+=strcspn(p,",");if(*p)++p;
        }
    }
    return false;
}
static JSValue headers_value(JSContext *ctx,const AsterHttpResult *result,bool cors,bool credentials)
{
    JSValue list=JS_NewArray(ctx);if(JS_IsException(list))return list;
    uint32_t index=0;
    for(size_t i=0;i<result->header_count;++i){
        const char *name=result->headers[i].name;
        if(!strcmp(name,"set-cookie") || !strcmp(name,"set-cookie2") || (cors && !exposed(result,name,credentials)))continue;
        JSValue pair=JS_NewArray(ctx);if(JS_IsException(pair))goto fail;
        const AsterHttpHeader *h=&result->headers[i];
        if(own_index(ctx,pair,0,JS_NewString(ctx,h->name))<0 ||
           own_index(ctx,pair,1,script_network_latin1(ctx,h->value,strlen(h->value)))<0){JS_FreeValue(ctx,pair);goto fail;}
        if(own_index(ctx,list,index++,pair)<0)goto fail;
    }
    return list;
fail:
    JS_FreeValue(ctx,list);return JS_EXCEPTION;
}
static void http_upload(Aster *a,size_t sent,void *context)
{
    (void)a;
    ScriptFetch *r=context;
    if(!r->cancelled)notify(r,4,JS_NewInt64(r->network->script->context,(int64_t)sent));
}
static void http_progress(Aster *a,size_t received,void *context)
{
    (void)a;
    ScriptFetch *r=context;
    if(!r->cancelled)notify(r,3,JS_NewInt64(r->network->script->context,(int64_t)received));
}
static void http_headers(Aster *a,const AsterHttpResult *result,void *context)
{
    ScriptFetch *r=context;JSContext *ctx=r->network->script->context;
    if(r->cors && !cors_origin_allowed(result,html_string(&r->origin),r->send_credentials)){
        net_http_forget(a,r->http_id);finished(r,ASTER_DENIED,NULL,0);return;
    }
    const char *redirect=NULL;
    switch(result->http_status){
    case 301:case 302:case 303:case 307:case 308:
        for(size_t i=0;i<result->header_count;++i)if(!strcmp(result->headers[i].name,"location")){
            redirect=result->headers[i].value;break;
        }
    }
    FetchTrace *trace=JS_GetOpaque(r->trace_handle,trace_class);
    if(trace){
        trace->sample.timing_hidden|=!web_http_timing_allowed(result,html_string(&r->origin),!r->cross);
        r->redirect_response=redirect!=NULL;
    }
    /* Redirects travel in the private callback. The Web Response receives only filtered fields. */
    JSValue headers=r->opaque?JS_NewArray(ctx):headers_value(ctx,result,r->cors,r->send_credentials);
    JSValue value=JS_IsException(headers)?JS_EXCEPTION:head_value(r,r->opaque?0:result->http_status,
        r->opaque?"":result->status_text,r->opaque?"":result->url,headers);
    if(!JS_IsException(value) &&
       (own(ctx,value,"type",JS_NewString(ctx,r->opaque?"opaque":r->cors?"cors":"basic"))<0 ||
        (redirect && (own(ctx,value,"redirectStatus",JS_NewUint32(ctx,result->http_status))<0 ||
                      own(ctx,value,"redirectTarget",script_network_latin1(ctx,redirect,strlen(redirect)))<0)))){
        JS_FreeValue(ctx,value);value=JS_EXCEPTION;
    }
    if(r->observe_progress && !redirect && !r->opaque && !JS_IsException(value)){
        HttpRequest *request=net_http_lookup(a,r->http_id);
        bool encoded=false;
        for(size_t i=0;i<result->header_count;++i)
            if(!strcmp(result->headers[i].name,"content-encoding") &&
               !header_equal(result->headers[i].value,"identity"))encoded=true;
        /* The content decoder delivers encoded representations at EOF. */
        if(request && !encoded)request->progress=http_progress;
    }
    bool failure=JS_IsException(value);notify(r,0,value);
    if(failure){net_http_forget(a,r->http_id);unlink_fetch(r);free_fetch(r);}
}
static void http_completed(Aster *a,const AsterHttpResult *result,void *context)
{
    (void)a;ScriptFetch *r=context;
    finish_trace(r,result);
    finished(r,result->status,r->opaque?NULL:result->body,r->opaque?0:result->body_length);
}
static void admission_error(Aster *a,void *context)
{
    (void)a;ScriptFetch *r=context;
    finished(r,r->cancelled?ASTER_CANCELLED:r->admission_error,NULL,0);
}
static void reject_waiter(void *context,AsterStatus status)
{
    ScriptFetch *r=context;
    free_pending(r);
    r->admission_error=status;
    (void)aster_defer(r->network->script->owner,&r->delivery,admission_error,r);
}
static AsterStatus admit_fetch(void *context);
static CorsRequest cors_request(ScriptFetch *r)
{
    PendingFetch *p=r->pending;
    return (CorsRequest){.url=p->request.url,.method=p->method,.origin=html_string(&r->origin),
        .unsafe_names=html_string(&p->unsafe_names),.credentials=r->send_credentials};
}
static void preflight_headers(Aster *a,const AsterHttpResult *res,void *context)
{
    ScriptFetch *r=context;
    PendingFetch *p=r->pending;
    Aster *owner=r->network->script->owner;
    CorsRequest cors=cors_request(r);
    bool allowed=cors_accept_preflight(owner,&r->network->cors_grants,&cors,res);
    /* The OPTIONS body is not exposed or needed. Forget its transport before
     * submitting the actual request; other queued resources retain FIFO order. */
    net_http_forget(a,r->http_id);r->http_id=0;
    if(!allowed){finished(r,ASTER_DENIED,NULL,0);return;}
    p->preflight=false;
    AsterStatus st=web_http_submit(owner,&r->wait,p->deadline,r,admit_fetch,reject_waiter);
    if(st!=ASTER_OK)finished(r,st,NULL,0);
}
static AsterStatus admit_fetch(void *context)
{
    ScriptFetch *r=context;
    PendingFetch *p=r->pending;
    Aster *a=r->network->script->owner;
    AsterHttpRequest request=p->request;
    if(p->deadline){
        /* The actual CORS request shares its admitted preflight's deadline. */
        uint64_t now=aster_now_ns(a);
        if(now>=p->deadline)return ASTER_TIMEOUT;
        request.timeout_ns=p->deadline-now;
    }
    WebCookieRequest cookies=p->cookies;
    const char *method=p->method;
    AsterHttpHeader fields[]={{"Origin",html_string(&r->origin)},{"Accept","*/*"},
        {"Access-Control-Request-Method",method},{"Access-Control-Request-Headers",html_string(&p->unsafe_names)}};
    if(p->preflight){
        method="OPTIONS";cookies.credentials=COOKIE_OMIT;
        request.headers=fields;request.header_count=p->unsafe_names.length?4:3;
        request.body=NULL;request.body_length=0;
    }
    AsterStatus st=net_web_http_fetch(a,&request,&cookies,method,http_completed,r,&r->http_id);
    if(st==ASTER_OK){
        if(p->preflight)p->deadline=net_http_lookup(a,r->http_id)->deadline;
        st=net_http_watch_headers(a,r->http_id,p->preflight?preflight_headers:http_headers,r);
        if(st!=ASTER_OK){net_http_forget(a,r->http_id);r->http_id=0;}
        else if(!p->preflight){
            if(r->upload_listeners && request.body_length){
                HttpRequest *wire=net_http_lookup(a,r->http_id);
                if(wire && wire->output.length>=request.body_length){
                    wire->upload=http_upload;
                    wire->upload_size=request.body_length;
                    wire->upload_offset=wire->output.length-request.body_length;
                }
            }
            free_pending(r);
        }
    }
    return st;
}
static AsterStatus unsafe_header_names(Aster *a,const AsterHttpHeader *fields,size_t count,HtmlBuffer *out)
{
    const char *names[32];size_t n=0,safe_bytes=0;
    for(size_t i=0;i<count;++i)
        if(simple_header(fields[i].name,fields[i].value))safe_bytes+=strlen(fields[i].value);
    for(size_t i=0;i<count;++i){
        if(safe_bytes<=1024 && simple_header(fields[i].name,fields[i].value))continue;
        size_t at=0;
        while(at<n && strcmp(names[at],fields[i].name)<0)++at;
        if(at<n && !strcmp(names[at],fields[i].name))continue;
        memmove(names+at+1,names+at,(n-at)*sizeof(*names));
        names[at]=fields[i].name;++n;
    }
    for(size_t i=0;i<n;++i){
        if((out->length && !html_buffer_cp(a,out,',')) ||
           !html_buffer_append(a,out,names[i],strlen(names[i])))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
static AsterStatus start_http(ScriptFetch *r,const char *url,const char *method,JSValueConst list,JSValueConst payload,int flags)
{
    AsterScript *s=r->network->script;JSContext *ctx=s->context;JSValue size=JS_GetPropertyStr(ctx,list,"length");uint32_t count=0;
    int converted=JS_ToUint32(ctx,&count,size);JS_FreeValue(ctx,size);if(converted<0)return ASTER_INVALID;
    if(count>32)return ASTER_LIMIT;AsterHttpHeader *fields=aster_allocate(s->owner,(count+1)*sizeof(*fields));
    if(!fields)return ASTER_NOMEM;memset(fields,0,(count+1)*sizeof(*fields));
    AsterStatus status=ASTER_OK;
    for(uint32_t i=0;i<count && status==ASTER_OK;++i){
        JSValue pair=JS_GetPropertyUint32(ctx,list,i);JSValue key=JS_IsException(pair)?JS_EXCEPTION:JS_GetPropertyUint32(ctx,pair,0);
        JSValue value=JS_IsException(pair)?JS_EXCEPTION:JS_GetPropertyUint32(ctx,pair,1);
        if(!JS_IsException(key) && !JS_IsException(value)){fields[i].name=latin1_input(ctx,key);if(fields[i].name)fields[i].value=latin1_input(ctx,value);}
        if(!fields[i].name || !fields[i].value)status=ASTER_INVALID;
        else for(char *c=(char *)fields[i].name;*c;++c)*c=(char)html_lower((unsigned char)*c);
        JS_FreeValue(ctx,pair);JS_FreeValue(ctx,key);JS_FreeValue(ctx,value);
    }
    size_t length=0;const unsigned char *data=NULL;
    if(status==ASTER_OK){data=JS_GetArrayBuffer(ctx,&length,payload);if(!data && JS_HasException(ctx))status=ASTER_INVALID;}
    WebCookieRequest cookies={.document_url=s->document->address,.credentials=(WebCredentials)(flags&3),
        .cross_origin_redirect=(flags&8)!=0,.cross_site_redirect=(flags&16)!=0,
        .cache_bypass_read=(flags&128)!=0,.cache_bypass_write=(flags&256)!=0,.cache_revalidate=(flags&512)!=0};
    bool cross=!cookie_urls_same_origin(url,cookies.document_url) || cookies.cross_origin_redirect;
    r->cross=cross;
    size_t header_count=count;
    bool web_document=cookies.document_url && (!strncmp(cookies.document_url,"http://",7) ||
                                              !strncmp(cookies.document_url,"https://",8));
    r->send_credentials=cookies.credentials==COOKIE_INCLUDE;
    if(status==ASTER_OK && cross && (web_document || r->send_credentials || (flags&4))){
        r->opaque=(flags&4)!=0;r->cors=!r->opaque;
        if(r->opaque && (flags&64))status=ASTER_DENIED;
        if(r->opaque)for(uint32_t i=0;i<count;++i)
            if(!simple_header(fields[i].name,fields[i].value)){status=ASTER_DENIED;break;}
        if(status==ASTER_OK && (r->cors || !strcmp(method,"POST"))){
            if(flags&32){
                if(!html_buffer_append(s->owner,&r->origin,"null",4))status=ASTER_NOMEM;
            }else status=dom_location_read(s->document,LOC_ORIGIN,&r->origin);
            if(status==ASTER_OK)fields[header_count++]=(AsterHttpHeader){"Origin",html_string(&r->origin)};
        }
    }
    if(status==ASTER_OK && cross && !r->origin.length && !(flags&32))
        status=dom_location_read(s->document,LOC_ORIGIN,&r->origin);
    NetSystem *transport=s->owner->network;
#if ENABLE_IFRAME
    if(!transport && s->owner->presentation_owner)transport=s->owner->presentation_owner->network;
#endif
    if(status==ASTER_OK && !s->owner->config.policy.network)status=ASTER_DENIED;
    if(status==ASTER_OK && !transport)status=ASTER_UNSUPPORTED;
    if(status==ASTER_OK && (length>transport->limits.request_bytes || header_count>transport->limits.header_count))status=ASTER_LIMIT;
    if(status==ASTER_OK && !(r->pending=aster_allocate(s->owner,sizeof(*r->pending))))status=ASTER_NOMEM;
    if(status!=ASTER_OK){
        for(uint32_t i=0;i<count;++i){aster_free(s->owner,(void *)fields[i].name);aster_free(s->owner,(void *)fields[i].value);}
        aster_free(s->owner,fields);return status;
    }
    PendingFetch *p=r->pending;
    *p=(PendingFetch){.method=method,.request={.url=url,.headers=fields,.header_count=header_count,
                      .body=data,.body_length=length},.cookies=cookies,.owned_headers=count};
    if(r->cors){
        status=unsafe_header_names(s->owner,fields,count,&p->unsafe_names);
        if(status!=ASTER_OK)return status;
        if(!html_buffer_append(s->owner,&r->url,url,strlen(url)))return ASTER_NOMEM;
        p->request.url=html_string(&r->url);
        CorsRequest cors=cors_request(r);
        p->preflight=r->upload_listeners || cors_requires_preflight(s->owner,&r->network->cors_grants,&cors);
    }
    /* With two transfers, snapshot the author's inputs before starting either.
     * Ordinary synchronous admission still copies the body directly to the transport. */
    bool preflight=p->preflight;
    if(!preflight){
        status=web_http_submit(s->owner,&r->wait,UINT64_MAX,r,admit_fetch,reject_waiter);
        if(status!=ASTER_OK || !r->wait.queued)return status;
    }
    if((!r->url.data && !html_buffer_append(s->owner,&r->url,url,strlen(url))) ||
       !html_buffer_append(s->owner,&p->method_copy,method,strlen(method)) ||
       (cookies.document_url && !html_buffer_append(s->owner,&p->initiator,cookies.document_url,strlen(cookies.document_url))) ||
       (length && !html_buffer_append(s->owner,&p->upload,(const char *)data,length)))return ASTER_NOMEM;
    p->request.url=html_string(&r->url);p->method=html_string(&p->method_copy);
    p->request.body=p->upload.data;
    p->cookies.document_url=cookies.document_url?html_string(&p->initiator):NULL;
    return preflight?web_http_submit(s->owner,&r->wait,UINT64_MAX,r,admit_fetch,reject_waiter):ASTER_OK;
}
#endif
static void local_step(Aster *a,void *context)
{
    ScriptFetch *r=context;JSContext *ctx=r->network->script->context;
    if(r->cancelled){finished(r,ASTER_CANCELLED,NULL,0);return;}
    if(!r->phase){
        r->phase=1;JSValue list=JS_NewArray(ctx);
        JSValue value=JS_IsException(list)?JS_EXCEPTION:head_value(r,200,"OK",html_string(&r->url),list);
        bool failed=JS_IsException(value);notify(r,0,value);
        if(failed){unlink_fetch(r);free_fetch(r);return;}
    }else{
        unsigned char bytes[4096];size_t count=0;AsterStatus st=r->head_only?ASTER_EOF:aster_resource_read(r->resource,bytes,sizeof(bytes),&count);
        if(st==ASTER_OK){
            if(count>r->limit || r->body.length>r->limit-count)st=ASTER_LIMIT;
            else if(!html_buffer_append(a,&r->body,(const char *)bytes,count))st=ASTER_NOMEM;
        }
        if(st!=ASTER_OK){
            AsterStatus final_st=st==ASTER_EOF?ASTER_OK:st;
#if ASTER_INSPECTOR_ENABLE
            if(ASTER_PROF_REC(a)){
                AsterNetRecord nrec={0};
                nrec.start_ns=r->prof_start_ns;
                nrec.end_ns=aster_now_ns(a);
                nrec.bytes=final_st==ASTER_OK?r->body.length:0u;
                nrec.encoded_bytes=nrec.bytes;
                nrec.http_status=final_st==ASTER_OK?200u:0u;
                nrec.status=final_st;
                nrec.remote=false;
                aster_prof_copy_str(nrec.method,sizeof(nrec.method),r->head_only?"HEAD":"GET");
                aster_prof_copy_str(nrec.kind,sizeof(nrec.kind),"fetch");
                aster_prof_copy_str(nrec.url,sizeof(nrec.url),html_string(&r->url));
                aster_prof_record_net_rec(ASTER_PROF_REC(a),&nrec);
            }
#endif
            finished(r,final_st,r->body.data,r->body.length);return;
        }
    }
    if(!a->closed)(void)aster_defer(a,&r->delivery,local_step,r);
}
static int hex(unsigned c)
{return c>='0'&&c<='9'?(int)c-'0':c>='a'&&c<='f'?(int)c-'a'+10:c>='A'&&c<='F'?(int)c-'A'+10:-1;}
static AsterStatus start_local(ScriptFetch *r,const char *url,const char *method)
{
    AsterScript *s=r->network->script;Aster *a=s->owner;
    if(strcmp(method,"GET") && strcmp(method,"HEAD"))return ASTER_UNSUPPORTED;
    const char *source=html_string(&s->document->source_path);
    if((!strncmp(source,"http:",5) || !strncmp(source,"https:",6)) && !a->config.policy.remote_to_local)return ASTER_DENIED;
    if(strncmp(url,"file:///",8))return ASTER_UNSUPPORTED;
    HtmlBuffer decoded={0},path={0};AsterStatus status=ASTER_OK;
    for(size_t i=7;url[i] && url[i]!='?' && url[i]!='#';++i){unsigned char c=(unsigned char)url[i];
        if(c=='%'){int h=hex((unsigned char)url[i+1]),l=url[i+1]?hex((unsigned char)url[i+2]):-1;
            if(h<0 || l<0){status=ASTER_INVALID;break;}c=(unsigned char)(h*16+l);i+=2;}
        if(!c || c=='\\'){status=ASTER_DENIED;break;}
        if(!html_buffer_append(a,&decoded,(const char *)&c,1)){status=ASTER_NOMEM;break;}
    }
    if(status==ASTER_OK)status=dom_resource_name(a,NULL,html_string(&decoded),&path);
    if(status==ASTER_OK)status=aster_resource_open(a,html_string(&path),&r->resource);
    if(status==ASTER_OK && aster_resource_size(r->resource)>r->limit)status=ASTER_LIMIT;
    if(status==ASTER_OK && !html_buffer_append(a,&r->url,url,strlen(url)))status=ASTER_NOMEM;
#if ASTER_INSPECTOR_ENABLE
    r->prof_start_ns=aster_now_ns(a);
#endif
    html_buffer_free(a,&decoded);html_buffer_free(a,&path);r->head_only=!strcmp(method,"HEAD");return status;
}
JSValue script_fetch_access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);ScriptNetwork *n=s->network_binding;
    int32_t op;if(argc<2 || JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
#if NET_ENABLE && HTTP_ENABLE
    if(op==5 && argc==2){
        int64_t id;
        if(JS_ToBigInt64(ctx,&id,argv[1])<0)return JS_EXCEPTION;
        for(ScriptFetch *r=n->fetches;r;r=r->next)if(r->id==(uint64_t)id && r->observe_progress && !r->cancelled){
            HttpRequest *request=net_http_lookup(s->owner,r->http_id);
            if(request && request->progress)
                return JS_NewArrayBufferCopy(ctx,(const uint8_t *)request->body.data,request->notified_bytes);
        }
        return JS_NULL;
    }
    if(op==3 && argc==3){
        const char *from=JS_ToCString(ctx,argv[1]);if(!from)return JS_EXCEPTION;
        const char *to=JS_ToCString(ctx,argv[2]);JSValue value=to?JS_NewBool(ctx,cookie_urls_same_site(from,to)):JS_EXCEPTION;
        JS_FreeCString(ctx,from);JS_FreeCString(ctx,to);return value;
    }
#endif
    if(op==4 && argc==3){
        const char *key=JS_ToCString(ctx,argv[1]);if(!key)return JS_EXCEPTION;
        char *value=latin1_input(ctx,argv[2]);
        JSValue allowed=value?JS_NewBool(ctx,!header_equal(key,"range") && simple_header(key,value)):JS_EXCEPTION;
        aster_free(s->owner,value);JS_FreeCString(ctx,key);return allowed;
    }
    if(op==6){
#if NET_ENABLE && HTTP_ENABLE
        return new_trace(ctx,argv[1]);
#else
        return JS_NULL;
#endif
    }
    if(op==2){int64_t id;if(JS_ToBigInt64(ctx,&id,argv[1])<0)return JS_EXCEPTION;
        for(ScriptFetch *r=n->fetches;r;r=r->next)if(r->id==(uint64_t)id){
            r->cancelled=true;
#if NET_ENABLE && HTTP_ENABLE
            if(r->redirect_response && argc>2 && JS_ToBool(ctx,argv[2])){
                FetchTrace *trace=JS_GetOpaque(r->trace_handle,trace_class);
                if(trace)trace->sample.redirect_end=trace->sample.fetch_start=aster_now_ns(s->owner);
                r->discard_trace=true;
            }
            if(r->http_id)return JS_NewBool(ctx,aster_http_cancel(s->owner,r->http_id));
            if(r->wait.queued){web_http_unqueue(s->owner,&r->wait);reject_waiter(r,ASTER_CANCELLED);}
#endif
            return JS_TRUE;
        }return JS_FALSE;
    }
    if(op!=1 || argc<6 || !JS_IsFunction(ctx,argv[5]))return JS_ThrowTypeError(ctx,"Invalid fetch request");
    if(!n->next_id)return throw_status(ctx,ASTER_LIMIT);
    size_t length;const char *url=JS_ToCStringLen(ctx,&length,argv[1]);if(!url)return JS_EXCEPTION;
    size_t method_length;const char *method=JS_ToCStringLen(ctx,&method_length,argv[2]);
    if(!method){JS_FreeCString(ctx,url);return JS_EXCEPTION;}
    if(memchr(method,0,method_length) || memchr(url,0,length)){
        JS_FreeCString(ctx,method);JS_FreeCString(ctx,url);return JS_ThrowTypeError(ctx,"Invalid fetch input");}
    ScriptFetch *r=aster_allocate(s->owner,sizeof(*r));
    if(!r){JS_FreeCString(ctx,method);JS_FreeCString(ctx,url);return JS_ThrowOutOfMemory(ctx);}
    *r=(ScriptFetch){.network=n,.id=n->next_id++,.callback=JS_DupValue(ctx,argv[5]),.limit=s->owner->config.resource_limit_bytes};
    AsterStatus status;
#if NET_ENABLE && HTTP_ENABLE
    r->trace_handle=argc>9?JS_DupValue(ctx,argv[9]):JS_NULL;
    r->observe_progress=argc>7 && JS_ToBool(ctx,argv[7]);
    r->upload_listeners=argc>8 && JS_ToBool(ctx,argv[8]);
#endif
    if(!strncmp(url,"http://",7) || !strncmp(url,"https://",8)){
#if NET_ENABLE && HTTP_ENABLE
        int32_t flags=COOKIE_SAME_ORIGIN;
        status=argc>6 && JS_ToInt32(ctx,&flags,argv[6])<0?ASTER_INVALID:start_http(r,url,method,argv[3],argv[4],flags);
#else
        status=ASTER_UNSUPPORTED;
#endif
    }else{
        size_t local=0;for(ScriptFetch *p=n->fetches;p;p=p->next)if(p->resource)++local;
        status=local>=4?ASTER_LIMIT:start_local(r,url,method);
    }
    JS_FreeCString(ctx,method);JS_FreeCString(ctx,url);
    if(status!=ASTER_OK){free_fetch(r);if(JS_HasException(ctx))return JS_EXCEPTION;
        if(status==ASTER_NOMEM)return JS_ThrowOutOfMemory(ctx);return throw_status(ctx,status);}
    r->next=n->fetches;n->fetches=r;JSValue id=JS_NewBigUint64(ctx,r->id);
    if(JS_IsException(id)){
#if NET_ENABLE && HTTP_ENABLE
        if(r->http_id)net_http_forget(s->owner,r->http_id);
#endif
        unlink_fetch(r);free_fetch(r);return id;
    }
    if(r->resource)(void)aster_defer(s->owner,&r->delivery,local_step,r);
    return id;
}
void script_fetch_destroy(ScriptNetwork *n)
{
#if NET_ENABLE && HTTP_ENABLE
    cors_clear_grants(n->script->owner,&n->cors_grants,NULL,NULL);
#endif
    while(n->fetches){ScriptFetch *r=n->fetches;
#if NET_ENABLE && HTTP_ENABLE
        if(r->http_id)net_http_forget(n->script->owner,r->http_id);
#endif
        unlink_fetch(r);free_fetch(r);
    }
}
