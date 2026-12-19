/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "resource_internal.h"
#include "prof_internal.h"
#if NET_ENABLE && HTTP_ENABLE
#include "../net/cookies.h"
#include "../net/cors.h"
/* Optional network bridge; keep llhttp and its types out of this layer. */
void net_http_forget(Aster *,uint64_t);
size_t net_http_response_limit(const Aster *);
#endif
#define RESOURCE_DEFAULT_TIMEOUT_NS UINT64_C(15000000000)

struct AsterResourceLoad {
    AsterResourceLoad *next, **owner_link;
#if NET_ENABLE && HTTP_ENABLE
    WebHttpWait wait;
    bool timeout_on_admission;
    WebCookieRequest cookies;
    char *initiator_origin,*first_url,*server_timing;
    ResourceTiming timing;
    ResourceTimingReport timing_report;
    void *timing_context;
    const char *timing_kind;
#endif
    char *referrer; /* Progressively stripped across redirects; also the committed document value. */
    AsterReferrerPolicy request_policy,response_policy;
    bool native_handle,require_cors,opaque_origin;
    Aster *owner;AsterDeferred delivery;
    AsterResourceLoaded callback;void *context;
    AsterResource *file;char *url,*navigation_fragment;
    unsigned char *bytes;size_t size,received,limit;
    uint64_t deadline,http_id;
#if ASTER_INSPECTOR_ENABLE
    uint64_t prof_start_ns;
#endif
    AsterStatus status;unsigned redirects,http_status;
    bool remote,remote_initiator,ready,delivered,dispatching,released,track_fragment,retain_body,counted_active,http_started;
#if ENABLE_IFRAME && NET_ENABLE && HTTP_ENABLE
    ResourceFrameCheck frame_check;
    void *frame_check_ctx;
#endif
};
static void stop(AsterResourceLoad *r)
{
    if(r->file){aster_resource_close(r->file);r->file=NULL;}
#if NET_ENABLE && HTTP_ENABLE
    web_http_unqueue(r->owner,&r->wait);
    if(r->http_id){net_http_forget(r->owner,r->http_id);r->http_id=0;}
#endif
    aster_deferred_cancel(r->owner,&r->delivery);
}
static void dispose(AsterResourceLoad *r)
{
    Aster *a=r->owner;
    stop(r);
    *r->owner_link=r->next;
    if(r->next)r->next->owner_link=r->owner_link;
    if(r->counted_active){
        r->counted_active=false;
        if(a->load_active)--a->load_active;
        ++a->load_completed;
    }
    if(r->native_handle)--a->native_resource_handles;
#if NET_ENABLE && HTTP_ENABLE
    aster_free(a,r->server_timing);aster_free(a,r->initiator_origin);aster_free(a,r->first_url);
#endif
    aster_free(a,r->referrer);aster_free(a,r->bytes);aster_free(a,r->url);aster_free(a,r->navigation_fragment);aster_free(a,r);
}
AsterReferrerPolicy resource_referrer_policy(const char *text,size_t length)
{
    static const char *const names[]={NULL,"no-referrer","no-referrer-when-downgrade",
        "origin","origin-when-cross-origin","same-origin","strict-origin","strict-origin-when-cross-origin","unsafe-url"};
    for(size_t i=1;i<sizeof(names)/sizeof(*names);++i){
        if(strlen(names[i])!=length)continue;
        size_t j=0;
        for(;j<length;++j){
            unsigned char c=(unsigned char)text[j];
            if(c>='A' && c<='Z')c+='a'-'A';
            if(c!=(unsigned char)names[i][j])break;
        }
        if(j==length)return (AsterReferrerPolicy)i;
    }
    return ASTER_REFERRER_DEFAULT;
}
AsterStatus resource_prepare_referrer(Aster *a,const char *source,char **out)
{
    *out=NULL;
    if(!source || (strncmp(source,"http://",7) && strncmp(source,"https://",8)))return ASTER_OK;
    /* Navigation sources are serialized resource URLs. Strip credentials and
     * fragments even for a host-provided URL and bound the copied value. */
    const char *authority=strstr(source,"://")+3;
    const char *end=authority+strcspn(authority,"/?#");
    const char *host=authority;
    for(const char *p=authority;p<end;++p)if(*p=='@')host=p+1;
    size_t scheme=(size_t)(authority-source),host_size=(size_t)(end-host);
    if(!host_size || host_size>RESOURCE_URL_LIMIT-scheme)return ASTER_INVALID;
    size_t tail=strcspn(end,"#");
    bool root=*end!='/';
    /* W3C Referrer Policy §8.3: strip URLs longer than 4096 bytes to origin. */
    const size_t referrer_limit=4096u;
    if(scheme+host_size>referrer_limit || tail>referrer_limit-scheme-host_size || scheme+host_size+tail+root>referrer_limit){tail=0;root=true;}
    char *input=aster_allocate(a,scheme+host_size+tail+root+1);
    if(!input)return ASTER_NOMEM;
    memcpy(input,source,scheme);memcpy(input+scheme,host,host_size);
    size_t pos=scheme+host_size;
    if(root)input[pos++]='/';
    memcpy(input+pos,end,tail);input[pos+tail]=0;
    bool remote;
    AsterStatus st=aster_resource_resolve(a,NULL,input,out,&remote);
    aster_free(a,input);return st;
}
char *resource_take_referrer(AsterResourceLoad *r)
{char *value=r->referrer;r->referrer=NULL;return value;}
AsterReferrerPolicy resource_request_policy(const AsterResourceLoad *r)
{return r->request_policy;}
AsterReferrerPolicy resource_response_policy(const AsterResourceLoad *r)
{return r->response_policy;}
AsterStatus resource_track_navigation_fragment(AsterResourceLoad *r,const char *url)
{
    r->track_fragment=true;
    const char *hash=strchr(url,'#');
    if(!hash)return ASTER_OK;
    size_t bytes=strlen(hash+1)+1;
    char *fragment=aster_allocate(r->owner,bytes);
    if(!fragment)return ASTER_NOMEM;
    memcpy(fragment,hash+1,bytes);
    aster_free(r->owner,r->navigation_fragment);
    r->navigation_fragment=fragment;
    return ASTER_OK;
}
const char *resource_navigation_fragment(const AsterResourceLoad *r)
{ return r->navigation_fragment; }
ResourceTiming resource_navigation_timing(const AsterResourceLoad *r,unsigned *redirects)
{
    *redirects=0;
#if NET_ENABLE && HTTP_ENABLE
    if(r->remote){
        ResourceTiming timing=r->timing;
        if(r->cookies.cross_origin_redirect)timing.redirect_end=0;
        else *redirects=r->redirects;
        return timing;
    }
#endif
    uint64_t now=aster_now_ns(r->owner);
    return (ResourceTiming){.start=now,.fetch_start=now,.wire.end=now,.decoded=r->received};
}
void aster_resource_load_release(AsterResourceLoad *r)
{if(!r)return;if(r->dispatching)r->released=true;else dispose(r);}
bool resource_origin_clean(const AsterResourceLoad *r)
{
#if NET_ENABLE && HTTP_ENABLE
    if(r->remote)return r->status==ASTER_OK && (r->require_cors ||
        (r->initiator_origin && !r->cookies.cross_origin_redirect && cookie_urls_same_origin(r->initiator_origin,r->url)));
#endif
    return !r->remote;
}
void resource_set_cors(AsterResourceLoad *r,bool credentials)
{
    r->require_cors=true;
#if NET_ENABLE && HTTP_ENABLE
    r->cookies.credentials=credentials?COOKIE_INCLUDE:COOKIE_SAME_ORIGIN;
#else
    (void)credentials;
#endif
}
void resource_retain_navigation_body(AsterResourceLoad *r){r->retain_body=true;}
unsigned char *resource_take_navigation_body(AsterResourceLoad *r)
{
    unsigned char *body=r->bytes;r->bytes=NULL;return body;
}
void resource_observe_timing(AsterResourceLoad *r,const char *kind,ResourceTimingReport report,void *context)
{
#if NET_ENABLE && HTTP_ENABLE
    if(r->remote){
        r->timing.start=r->timing.fetch_start=aster_now_ns(r->owner);
        r->timing_report=report;r->timing_context=context;r->timing_kind=kind;
    }
#else
    (void)r;(void)kind;(void)report;(void)context;
#endif
}
static void deliver(AsterResourceLoad *r,const void *data,size_t length,const char *type)
{
    Aster *a=r->owner;r->ready=r->delivered=r->dispatching=true;
    if(r->counted_active){
        r->counted_active=false;
        if(a->load_active)--a->load_active;
        ++a->load_completed;
    }
    AsterResourceLoadResult result={r->status,r->url,type,data,r->status==ASTER_OK?length:0,r->http_status,r->remote};
    if(r->status!=ASTER_OK)result.data=NULL;
#if NET_ENABLE && HTTP_ENABLE
    if(r->timing_report){
        if(!r->timing.wire.end){
            r->timing.timing_hidden=r->timing.body_hidden=true;
            r->timing.wire.end=aster_now_ns(a);
        }
        r->timing_report(r->timing_context,r->first_url?r->first_url:r->url,r->timing_kind,&r->timing);
    }
#endif
#if ASTER_INSPECTOR_ENABLE
    if(ASTER_PROF_REC(a) && (!r->remote || (!r->http_started && r->http_status==0 && r->status!=ASTER_OK))){
        AsterNetRecord nrec={0};
        nrec.start_ns=r->prof_start_ns;
        nrec.end_ns=aster_now_ns(a);
        nrec.bytes=r->status==ASTER_OK?length:0u;
        nrec.encoded_bytes=nrec.bytes;
        nrec.http_status=r->http_status?r->http_status:(r->status==ASTER_OK && !r->remote?200u:0u);
        nrec.redirects=r->redirects;
        nrec.status=r->status;
        nrec.remote=r->remote;
        aster_prof_copy_str(nrec.method,sizeof(nrec.method),"GET");
        aster_prof_copy_str(nrec.content_type,sizeof(nrec.content_type),type?type:"");
        aster_prof_copy_str(nrec.url,sizeof(nrec.url),r->url?r->url:"");
        const char *k=NULL;
#if NET_ENABLE && HTTP_ENABLE
        k=r->timing_kind;
#endif
        aster_prof_copy_str(nrec.kind,sizeof(nrec.kind),k?k:aster_prof_infer_kind(r->url,type));
        aster_prof_record_net_rec(ASTER_PROF_REC(a),&nrec);
    }
#endif
    ++a->callback_depth;r->callback(a,&result,r->context);--a->callback_depth;
    r->dispatching=false;
    if(r->released)dispose(r);
    else if(!r->retain_body){aster_free(a,r->bytes);r->bytes=NULL;}
}
static void step(Aster *,void *);
static AsterStatus queue(AsterResourceLoad *r)
{return aster_defer(r->owner,&r->delivery,step,r);}
static AsterStatus policy(AsterResourceLoad *r)
{
    Aster *a=r->owner;
    if(r->remote){
        if(!a->config.policy.network || !a->config.policy.remote_resources)return ASTER_DENIED;
#if !(NET_ENABLE && HTTP_ENABLE)
        return ASTER_UNSUPPORTED;
#endif
    }else if(!a->config.policy.local_files || (r->remote_initiator && !a->config.policy.remote_to_local))return ASTER_DENIED;
    return ASTER_OK;
}
#if NET_ENABLE && HTTP_ENABLE
static bool equal(const char *a,const char *b)
{while(*a && *b){unsigned c=(unsigned char)*a++;if(c>='A'&&c<='Z')c+=32;if(c!=(unsigned char)*b++)return false;}return !*a && !*b;}
static AsterReferrerPolicy response_referrer_policy(const AsterHttpResult *v)
{
    AsterReferrerPolicy last=ASTER_REFERRER_DEFAULT;
    for(size_t i=0;i<v->header_count;++i)if(equal(v->headers[i].name,"referrer-policy")){
        const char *p=v->headers[i].value;
        while(*p){
            const char *end=p+strcspn(p,","),*first=p,*stop=end;
            while(first<stop && (*first==' ' || *first=='\t'))++first;
            while(stop>first && (stop[-1]==' ' || stop[-1]=='\t'))--stop;
            AsterReferrerPolicy value=resource_referrer_policy(first,(size_t)(stop-first));
            if(value!=ASTER_REFERRER_DEFAULT)last=value;
            p=*end?end+1:end;
        }
    }
    return last;
}
void resource_filter_referrer(Aster *a,char **source,AsterReferrerPolicy p,const char *destination)
{
    if(!*source)return;
    bool cross=!cookie_urls_same_origin(*source,destination);
    bool strict=p==ASTER_REFERRER_DEFAULT || p==ASTER_REFERRER_STRICT_ORIGIN_WHEN_CROSS ||
                p==ASTER_REFERRER_STRICT_ORIGIN || p==ASTER_REFERRER_DOWNGRADE;
    if(p==ASTER_REFERRER_NONE || (cross && p==ASTER_REFERRER_SAME_ORIGIN) ||
       (strict && net_url_trustworthy(*source) && !net_url_trustworthy(destination))){
        aster_free(a,*source);*source=NULL;
    }else if(p==ASTER_REFERRER_ORIGIN || p==ASTER_REFERRER_STRICT_ORIGIN ||
             (cross && (p==ASTER_REFERRER_DEFAULT || p==ASTER_REFERRER_ORIGIN_WHEN_CROSS ||
                        p==ASTER_REFERRER_STRICT_ORIGIN_WHEN_CROSS))){
        char *path=strchr(strstr(*source,"://")+3,'/');
        path[1]=0;
    }
}
static const char *header(const AsterHttpResult *v,const char *key)
{for(size_t i=0;i<v->header_count;++i)if(equal(v->headers[i].name,key))return v->headers[i].value;return NULL;}
static AsterStatus http_start(void *);
static void fail_waiting(void *context,AsterStatus status)
{
    AsterResourceLoad *r=context;
    r->status=status;r->ready=true;(void)queue(r);
}
static AsterStatus request_http(AsterResourceLoad *r)
{
    return web_http_submit(r->owner,&r->wait,r->deadline,r,http_start,fail_waiting);
}
static const char *cors_origin(const AsterResourceLoad *r)
{
    if(!r->require_cors)return NULL;
    if(r->opaque_origin || !r->initiator_origin)return "null";
    return cookie_urls_same_origin(r->initiator_origin,r->url)?NULL:r->initiator_origin;
}
static bool attachment_response(const char *value)
{
    if(!value)return false;
    value+=strspn(value," \t");
    const char *end=value+strcspn(value,";");
    while(end>value && (end[-1]==' ' || end[-1]=='\t'))--end;
    const char *token="attachment";
    if((size_t)(end-value)!=strlen(token))return false;
    for(;value<end;++value,++token){
        unsigned char c=(unsigned char)*value;
        if(c>='A' && c<='Z')c+='a'-'A';
        if(c!=(unsigned char)*token)return false;
    }
    return true;
}
static void http_done(Aster *net_a,const AsterHttpResult *v,void *context)
{
    (void)net_a;
    AsterResourceLoad *r=context;Aster *a=r->owner;r->http_id=0;r->http_status=v->http_status;r->status=v->status;
    if(aster_now_ns(a)>=r->deadline)r->status=ASTER_TIMEOUT;
    const char *origin=cors_origin(r);
    if(r->status==ASTER_OK && origin && !cors_origin_allowed(v,origin,r->cookies.credentials==COOKIE_INCLUDE))r->status=ASTER_DENIED;
    if(r->timing_report || r->track_fragment){
        bool basic=!r->cookies.cross_origin_redirect && r->initiator_origin && cookie_urls_same_origin(r->initiator_origin,r->url);
        const char *serialized=r->opaque_origin?"null":r->initiator_origin;
        r->timing.timing_hidden|=r->status!=ASTER_OK || (!r->track_fragment && !web_http_timing_allowed(v,serialized,basic));
        r->timing.body_hidden=r->status!=ASTER_OK || !(r->track_fragment || basic || r->require_cors);
        r->timing.wire=*web_http_result_timing(v);r->timing.decoded=v->body_length;r->timing.status=v->http_status;
    }
    bool redirect=v->http_status==301 || v->http_status==302 || v->http_status==303 ||
                  v->http_status==307 || v->http_status==308;
    const char *location=redirect?header(v,"location"):NULL;
    if(r->status==ASTER_OK && redirect && (location || !r->cookies.navigation)){
        aster_free(a,r->bytes);r->bytes=NULL; /* Discard an intermediate response body. */
        AsterReferrerPolicy redirect_policy=response_referrer_policy(v);
        if(redirect_policy!=ASTER_REFERRER_DEFAULT)r->request_policy=redirect_policy;
        char *next=NULL;bool remote=false;
        if(!location)r->status=ASTER_IO;
        else if(r->redirects++>=20)r->status=ASTER_LIMIT;
        else r->status=aster_resource_resolve(a,r->url,location,&next,&remote);
        if(r->status==ASTER_OK && !remote)r->status=ASTER_DENIED;
        if(r->status==ASTER_OK && r->track_fragment)r->status=resource_track_navigation_fragment(r,location);
        if(r->status==ASTER_OK && r->cookies.credentials!=COOKIE_OMIT){
            if(origin && !cookie_urls_same_origin(r->url,next))r->opaque_origin=true;
            r->cookies.cross_site_redirect|=!cookie_urls_same_site(r->url,next);
            r->cookies.cross_origin_redirect|=!cookie_urls_same_origin(r->url,next);
        }
        if(r->status==ASTER_OK){
            if(r->timing_report || r->track_fragment){
                r->timing.redirect_end=r->timing.fetch_start=aster_now_ns(a);
                r->timing.wire=(ResourceWireTiming){0};
                if(!r->first_url){r->first_url=r->url;r->url=NULL;}
            }
            aster_free(a,r->url);r->url=next;next=NULL;r->status=policy(r);
        }
        aster_free(a,next);
        if(r->status==ASTER_OK)r->status=request_http(r);
        if(r->status==ASTER_OK)return;
    }else if(r->status==ASTER_OK && r->cookies.navigation){
        if(v->http_status==204 || v->http_status==205 || attachment_response(header(v,"content-disposition")))
            r->status=ASTER_NO_DOCUMENT;
        else if(v->http_status<200 || v->http_status==304)r->status=ASTER_IO;
#if ENABLE_IFRAME
        else if(r->frame_check && !r->frame_check(r->frame_check_ctx,r->url,v->headers,v->header_count))
            r->status=ASTER_DENIED;
#endif
    }else if(r->status==ASTER_OK){
        if(v->http_status==404)r->status=ASTER_NOT_FOUND;
        else if(v->http_status<200 || v->http_status>=300)r->status=ASTER_IO;
    }
    if((r->timing_report || r->track_fragment) && r->status==ASTER_OK && !r->timing.timing_hidden){
        r->server_timing=web_http_server_timing(a,v);
        r->timing.server_timing=r->server_timing;
    }
    if(r->track_fragment || r->require_cors)r->response_policy=response_referrer_policy(v);
    const char *type=header(v,"content-type");
    deliver(r,v->body,v->body_length,type?type:"");
}
static AsterStatus http_start(void *context)
{
    AsterResourceLoad *r=context;
    AsterStatus allowed=policy(r);if(allowed!=ASTER_OK)return allowed;
    uint64_t now=aster_now_ns(r->owner),deadline=r->deadline;
    if(r->timeout_on_admission){
        deadline=now>UINT64_MAX-RESOURCE_DEFAULT_TIMEOUT_NS?UINT64_MAX:now+RESOURCE_DEFAULT_TIMEOUT_NS;
    }
    if(now>=deadline)return ASTER_TIMEOUT;
    size_t limit=net_http_response_limit(r->owner);if(!limit || limit>r->limit)limit=r->limit;
    AsterHttpRequest request={.url=r->url,.method=ASTER_HTTP_GET,.response_limit=limit,.timeout_ns=deadline-now};
    const char *origin=cors_origin(r);
    AsterHttpHeader fields[2];
    if(origin)fields[request.header_count++]=(AsterHttpHeader){"Origin",origin};
    resource_filter_referrer(r->owner,&r->referrer,r->request_policy,r->url);
    if(r->referrer)fields[request.header_count++]=(AsterHttpHeader){"Referer",r->referrer};
    request.headers=fields;
    unsigned char **recipient=(r->retain_body && r->owner->network!=NULL)?&r->bytes:NULL;
    AsterStatus status=net_web_http_receive(r->owner,&request,&r->cookies,http_done,r,&r->http_id,recipient);
    if(status==ASTER_OK){r->http_started=true;r->timeout_on_admission=false;r->deadline=deadline;}
    return status;
}
#endif
static void step(Aster *a,void *context)
{
    AsterResourceLoad *r=context;
    if(!r->ready){
        r->status=policy(r);
        if(r->status==ASTER_OK && aster_now_ns(a)>=r->deadline)r->status=ASTER_TIMEOUT;
        if(r->remote){
#if NET_ENABLE && HTTP_ENABLE
            if(r->status==ASTER_OK)r->status=request_http(r);
            if(r->status==ASTER_OK)return;
#endif
        }else if(r->status==ASTER_OK){
            if(!r->file){
                char *path=NULL;r->status=resource_local_path(a,r->url,&path);
                if(r->status==ASTER_OK)r->status=aster_resource_open(a,path,&r->file);
                aster_free(a,path);
                if(r->status==ASTER_OK){uint64_t length=aster_resource_size(r->file);
                    if(length>r->limit || length>=SIZE_MAX)r->status=ASTER_LIMIT;
                    else {r->size=(size_t)length;r->bytes=aster_allocate(a,r->size+1);if(!r->bytes)r->status=ASTER_NOMEM;}}
            }
            if(r->status==ASTER_OK){
                size_t remaining=r->size-r->received,capacity=remaining>4096?4096:remaining;
                size_t got=0;AsterStatus st=aster_resource_read(r->file,r->bytes+r->received,capacity?capacity:1,&got);
                if(got>capacity || (st==ASTER_EOF && got!=remaining))r->status=ASTER_IO;
                else if(st!=ASTER_OK && st!=ASTER_EOF)r->status=st;
                else if(st==ASTER_OK && !got)r->status=ASTER_IO;
                else {r->received+=got;if(st!=ASTER_EOF){(void)queue(r);return;}}
            }
        }
    }
    stop(r);deliver(r,r->bytes,r->received,"");
}
static AsterStatus start_load(Aster *a,const AsterResourceLoadOptions *options,AsterResourceLoaded cb,
                              void *context,AsterResourceLoad **out,bool document)
{
    if(out)*out=NULL;
    if(!a || !options || !options->url || !cb || !out)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    if((unsigned)options->referrer_policy>ASTER_REFERRER_UNSAFE_URL)return ASTER_INVALID;
    if(!document && a->native_resource_handles>=16)return ASTER_LIMIT;
    AsterResourceLoad *r=aster_allocate(a,sizeof(*r));if(!r)return ASTER_NOMEM;
    uint64_t now=aster_now_ns(a),timeout=options->timeout_ns?options->timeout_ns:RESOURCE_DEFAULT_TIMEOUT_NS;
    *r=(AsterResourceLoad){.owner=a,.callback=cb,.context=context,.remote_initiator=options->remote_initiator,
        .limit=options->max_bytes?options->max_bytes:a->config.resource_limit_bytes,.deadline=timeout>UINT64_MAX-now?UINT64_MAX:now+timeout};
#if ASTER_INSPECTOR_ENABLE
    r->prof_start_ns=now;
#endif
    AsterStatus st=aster_resource_resolve(a,options->base,options->url,&r->url,&r->remote);
    if(st==ASTER_OK)st=policy(r);
    if(st!=ASTER_OK){aster_free(a,r->url);aster_free(a,r);return st;}
    if(r->remote && options->referrer && options->referrer_policy!=ASTER_REFERRER_NONE){
        st=resource_prepare_referrer(a,options->referrer,&r->referrer);
        if(st!=ASTER_OK){aster_free(a,r->url);aster_free(a,r);return st;}
    }
    r->request_policy=options->referrer_policy;
    r->native_handle=!document || !r->remote;
    if(r->native_handle){
        if(a->native_resource_handles>=16){aster_free(a,r->referrer);aster_free(a,r->url);aster_free(a,r);return ASTER_LIMIT;}
        ++a->native_resource_handles;
    }
    r->owner_link=&a->resource_loads;
    r->next=a->resource_loads;
    if(r->next)r->next->owner_link=&r->next;
    a->resource_loads=r;
    if(a->load_active==0){a->load_started=0;a->load_completed=0;}
    ++a->load_active;++a->load_started;r->counted_active=true;
    st=queue(r);if(st!=ASTER_OK){dispose(r);return st;}
    *out=r;return ASTER_OK;
}
AsterResourceLoadStats aster_resource_load_stats(const Aster *a)
{
    if(!a)return (AsterResourceLoadStats){0};
    return (AsterResourceLoadStats){.active=a->load_active,.started=a->load_started,.completed=a->load_completed};
}
AsterStatus aster_resource_load(Aster *a,const AsterResourceLoadOptions *options,AsterResourceLoaded cb,
                                void *context,AsterResourceLoad **out)
{return start_load(a,options,cb,context,out,false);}
AsterStatus resource_document_load(Aster *a,const AsterResourceLoadOptions *options,const char *initiator,bool navigation,
                                   AsterResourceLoaded cb,void *context,AsterResourceLoad **out)
{
    AsterStatus status=start_load(a,options,cb,context,out,true);
#if NET_ENABLE && HTTP_ENABLE
    if(status!=ASTER_OK || !(*out)->remote)return status;
    AsterResourceLoad *r=*out;
    if(navigation)r->timing.start=r->timing.fetch_start=aster_now_ns(a);
    else if(!options->timeout_ns){
        /* The default transport budget begins at the first available socket.
         * A caller's explicit timeout also covers the wait for that socket. */
        r->timeout_on_admission=true;
        r->deadline=UINT64_MAX;
    }
    if(initiator && (!strncmp(initiator,"http://",7) || !strncmp(initiator,"https://",8))){
        const char *host=strstr(initiator,"://")+3;
        size_t length=(size_t)(host-initiator)+strcspn(host,"/?#");
        r->initiator_origin=aster_allocate(a,length+1);
        if(!r->initiator_origin){dispose(r);*out=NULL;return ASTER_NOMEM;}
        memcpy(r->initiator_origin,initiator,length);r->initiator_origin[length]=0;
    }
    r->cookies=(WebCookieRequest){.document_url=r->initiator_origin,.navigation=navigation,
        .credentials=navigation?COOKIE_INCLUDE:COOKIE_SAME_ORIGIN};
#else
    (void)initiator;(void)navigation;
#endif
    return status;
}
#if ENABLE_IFRAME && NET_ENABLE && HTTP_ENABLE
void resource_set_frame_check(AsterResourceLoad *r,ResourceFrameCheck check,void *ctx)
{
    if(!r)return;
    r->frame_check=check;
    r->frame_check_ctx=ctx;
}
#endif
bool aster_resource_load_cancel(AsterResourceLoad *r)
{
    if(!r || r->owner->closed || r->delivered || r->released)return false;
    stop(r);r->ready=true;r->status=ASTER_CANCELLED;(void)queue(r);return true;
}
void resource_loads_shutdown(Aster *a)
{while(a->resource_loads)aster_resource_load_release(a->resource_loads);}
