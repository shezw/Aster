/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "prof_internal.h"
/* Private completion payload shared by the header and EOF paths. */
typedef struct { AsterHttpResult result; ResourceWireTiming wire; } HttpCompletion;
const ResourceWireTiming *web_http_result_timing(const AsterHttpResult *result)
{return &((const HttpCompletion *)result)->wire;}
static void unlink_request(HttpRequest *r)
{NetSystem *s=r->system;HttpRequest **p=&s->requests;while(*p!=r)p=&(*p)->next;*p=r->next;--s->stats.requests;}
static void release(HttpRequest *r)
{
    Aster *a=r->system->owner;http_disconnect(r);net_url_free(a,&r->url);
    net_buffer_free(a,&r->output);net_buffer_free(a,&r->body);net_buffer_free(a,&r->headers);net_buffer_free(a,&r->reason);
    aster_free(a,r->cache_variant);aster_free(a,r->cookie_top_host);aster_free(a,r->offsets);aster_free(a,r->fields);aster_free(a,r);
}
#if ASTER_INSPECTOR_ENABLE
static AsterNetPhase http_prof_phase(const HttpRequest *r)
{
    switch (r->phase) {
    case NET_HTTP_CONNECT: return ASTER_NET_PHASE_CONNECTING;
    case NET_HTTP_TLS:     return ASTER_NET_PHASE_TLS;
    case NET_HTTP_SEND:    return ASTER_NET_PHASE_SENDING;
    case NET_HTTP_RECEIVE: return r->final_headers ? ASTER_NET_PHASE_RECEIVING : ASTER_NET_PHASE_WAITING;
    case NET_HTTP_CACHED:  return ASTER_NET_PHASE_RECEIVING;
    default:               return ASTER_NET_PHASE_CONNECTING;
    }
}
static const char *http_prof_find_ctype_raw(const HttpRequest *r)
{
    if (!r || !r->final_headers || !r->headers.data || !r->offsets) return "";
    for (size_t i = 0; i < r->response_fields; ++i) {
        const char *k = r->headers.data + r->offsets[i].name;
        const char *ref = "content-type";
        size_t j = 0;
        while (k[j] && ref[j]) {
            unsigned char c = (unsigned char)k[j];
            if (c >= 'A' && c <= 'Z') c += 32;
            if (c != (unsigned char)ref[j]) break;
            ++j;
        }
        if (!k[j] && !ref[j]) return r->headers.data + r->offsets[i].value;
    }
    return "";
}
static void http_prof_sync(HttpRequest *r, uint64_t now)
{
    if (!r || !r->prof_net_id) return;
    AsterProfRecorder *rec = ASTER_PROF_REC(r->system->owner);
    if (!rec) return;
    AsterNetPhase ph = http_prof_phase(r);
    uint32_t code = r->final_headers ? (uint32_t)r->code : 0u;
    size_t bytes = r->body.length;
    bool changed = ((uint8_t)ph != r->prof_last_phase) || (code != r->prof_last_code) ||
                   (bytes > r->prof_last_bytes && now >= r->prof_last_update_ns && (now - r->prof_last_update_ns) >= UINT64_C(100000000));
    if (!changed) return;
    uint64_t expected = (r->final_headers && (r->parser.flags & F_CONTENT_LENGTH)) ? (uint64_t)r->parser.content_length : 0u;
    const char *ctype = (code && code != r->prof_last_code) ? http_prof_find_ctype_raw(r) : NULL;
    r->prof_last_phase = (uint8_t)ph;
    r->prof_last_code = code;
    r->prof_last_bytes = bytes;
    r->prof_last_update_ns = now;
    aster_prof_net_update(rec, r->prof_net_id, ph, code, bytes, expected, ctype, now);
}
static void http_prof_abort(HttpRequest *r)
{
    if (!r || !r->prof_net_id) return;
    Aster *a = r->system->owner;
    AsterProfRecorder *rec = ASTER_PROF_REC(a);
    uint64_t id = r->prof_net_id;
    r->prof_net_id = 0u;
    if (!rec) return;
    AsterNetRecord nrec = {0};
    nrec.start_ns = r->prof_start_ns ? r->prof_start_ns : r->timing.connect_start;
    nrec.end_ns = r->timing.end ? r->timing.end : aster_now_ns(a);
    nrec.bytes = r->body.length;
    nrec.encoded_bytes = r->body.length;
    nrec.http_status = r->code;
    nrec.status = (r->status != ASTER_OK) ? r->status : ASTER_CANCELLED;
    nrec.remote = true;
    aster_prof_copy_str(nrec.method, sizeof(nrec.method), r->prof_method[0] ? r->prof_method : "GET");
    aster_prof_copy_str(nrec.url, sizeof(nrec.url), r->url.original ? r->url.original : "");
    aster_prof_copy_str(nrec.kind, sizeof(nrec.kind), aster_prof_infer_kind(nrec.url, ""));
    aster_prof_net_finish(rec, id, &nrec);
}
#endif
void http_dispose(HttpRequest *r)
{NetSystem *s=r->system;aster_deferred_cancel(s->owner,&r->delivery);aster_deferred_cancel(s->owner,&r->headers_delivery);aster_deferred_cancel(s->owner,&r->progress_delivery);aster_deferred_cancel(s->owner,&r->upload_delivery);
#if ASTER_INSPECTOR_ENABLE
    http_prof_abort(r);
#endif
    if(r->dispatching){r->forgotten=true;http_disconnect(r);return;}
    unlink_request(r);release(r);net_stop_if_idle(s);}
static void deliver_headers(Aster *a,void *context)
{
    HttpRequest *r=context;r->headers_sent=true;r->dispatching=true;
    for(size_t i=0;i<r->response_fields;++i)r->fields[i]=(AsterHttpHeader){r->headers.data+r->offsets[i].name,r->headers.data+r->offsets[i].value};
    HttpCompletion sample={.wire=r->timing,.result={.request_id=r->id,.status=ASTER_OK,.http_status=r->code,
        .url=r->url.original,.status_text=r->reason.data?r->reason.data:"",.headers=r->fields,.header_count=r->response_fields}};
    r->headers_completion(a,&sample.result,r->headers_context);r->dispatching=false;
    if(r->forgotten)http_dispose(r);
}
static void deliver_upload(Aster *a,void *context)
{
    HttpRequest *r=context;
    r->dispatching=true;
    r->upload_ns=aster_now_ns(a);
    r->upload_notified=r->sent-r->upload_offset;
    r->upload(a,r->upload_notified,r->headers_context);
    r->dispatching=false;
    if(r->forgotten)http_dispose(r);
}
static void deliver_progress(Aster *a,void *context)
{
    HttpRequest *r=context;
    r->dispatching=true;
    r->progress_ns=aster_now_ns(a);
    r->notified_bytes=r->body.length;
    r->progress(a,r->notified_bytes,r->headers_context);
    r->dispatching=false;
    if(r->forgotten)http_dispose(r);
}

static void deliver(Aster *a,void *context)
{
    HttpRequest *r=context;aster_deferred_cancel(a,&r->headers_delivery);aster_deferred_cancel(a,&r->progress_delivery);aster_deferred_cancel(a,&r->upload_delivery);unlink_request(r);
    for(size_t i=0;i<r->response_fields;++i)r->fields[i]=(AsterHttpHeader){r->headers.data+r->offsets[i].name,r->headers.data+r->offsets[i].value};
    if(!r->timing.cached && !r->timing.validated){
        r->timing.encoded=r->body.length;
        if(r->status==ASTER_OK)r->status=http_decode_content(r);
    }
    if(r->status==ASTER_OK && r->cache_variant && !r->timing.cached)http_cache_save(r);
    HttpCompletion sample={.wire=r->timing,.result={.request_id=r->id,.status=r->status,.tls_error=r->tls_error,.http_status=r->code,
        .url=r->url.original,.status_text=r->status==ASTER_OK && r->reason.data?r->reason.data:"",.headers=r->fields,
        .header_count=r->status==ASTER_OK?r->response_fields:0,.body=r->body.data,.body_length=r->status==ASTER_OK?r->body.length:0}};
    if((r->timing.cached || r->timing.validated) && sample.result.status==ASTER_OK){
        ++r->system->stats.file_cache_hits;
        if(r->timing.validated)++r->system->validated_cache_hits;
        r->system->stats.file_cache_body_bytes+=r->body.length;
    }
    if(r->body_recipient && sample.result.status==ASTER_OK){
        *r->body_recipient=(unsigned char *)r->body.data;
        r->body=(NetBuffer){0};
    }
#if ASTER_INSPECTOR_ENABLE
    if(ASTER_PROF_REC(a)){
        AsterNetRecord nrec={0};
        nrec.start_ns=r->prof_start_ns?r->prof_start_ns:r->timing.connect_start;
        nrec.end_ns=r->timing.end?r->timing.end:aster_now_ns(a);
        if(r->timing.connect_end>r->timing.connect_start)nrec.connect_ns=r->timing.connect_end-r->timing.connect_start;
        if(r->timing.tls_start && r->timing.connect_end>r->timing.tls_start)nrec.tls_ns=r->timing.connect_end-r->timing.tls_start;
        if(r->timing.headers>r->timing.request_start && r->timing.request_start)nrec.ttfb_ns=r->timing.headers-r->timing.request_start;
        if(r->timing.end>r->timing.headers && r->timing.headers)nrec.download_ns=r->timing.end-r->timing.headers;
        nrec.bytes=sample.result.body_length;
        nrec.encoded_bytes=r->timing.encoded;
        nrec.expected_bytes=(r->parser.flags & F_CONTENT_LENGTH)?(uint64_t)r->parser.content_length:0u;
        nrec.http_status=r->code;
        nrec.status=sample.result.status;
        nrec.remote=true;
        nrec.cached=r->timing.cached;
        nrec.validated=r->timing.validated;
        aster_prof_copy_str(nrec.method,sizeof(nrec.method),r->prof_method[0]?r->prof_method:"GET");
        aster_prof_copy_str(nrec.url,sizeof(nrec.url),r->url.original?r->url.original:"");
        const char *ctype="";
        for(size_t i=0;i<sample.result.header_count;++i){
            const char *k=sample.result.headers[i].name;
            if(!k)continue;
            const char *ref="content-type";
            size_t j=0;
            while(k[j] && ref[j]){unsigned char c=(unsigned char)k[j];if(c>='A'&&c<='Z')c+=32;if(c!=(unsigned char)ref[j])break;++j;}
            if(!k[j] && !ref[j]){ctype=sample.result.headers[i].value?sample.result.headers[i].value:"";break;}
        }
        aster_prof_copy_str(nrec.content_type,sizeof(nrec.content_type),ctype);
        aster_prof_copy_str(nrec.kind,sizeof(nrec.kind),aster_prof_infer_kind(nrec.url,ctype));
        uint64_t nid=r->prof_net_id;
        r->prof_net_id=0u;
        aster_prof_net_finish(ASTER_PROF_REC(a),nid,&nrec);
    }
#endif
    r->completion(a,&sample.result,r->context);release(r);
}
void http_finish(HttpRequest *r,AsterStatus status)
{
    r->timing.end=aster_now_ns(r->system->owner);
    r->ready=true;r->status=status;
    if(status==ASTER_OK && r->keep_alive && r->persistent_response)http_park(r);
    http_disconnect(r);net_buffer_free(r->system->owner,&r->output);
    if(!r->delivery.queued_in)(void)aster_defer(r->system->owner,&r->delivery,deliver,r);
    net_stop_if_idle(r->system);
}
/* Drain readable bytes before yielding to the next transport poll. Bound both
 * CPU work and calls so another connection can advance even with a slow clock.
 * Header and progress observers keep their existing delivery checkpoints. */
static AsterStatus receive_available(HttpRequest *r,uint64_t started)
{
    NetSystem *s=r->system;
    Aster *a=s->owner;
#if MCU_OPTIMIZE
    unsigned char bytes[4096];
    const unsigned max_iters=8u;
    const uint64_t slice_ns=UINT64_C(1000000);
#else
    bool desktop_tier=aster_budget_tier(a)==ASTER_BUDGET_TIER_DESKTOP;
    unsigned char bytes[16384];
    const size_t chunk_cap=desktop_tier?sizeof(bytes):4096u;
    const unsigned max_iters=desktop_tier?64u:8u;
    const uint64_t slice_ns=desktop_tier?UINT64_C(3000000):UINT64_C(1000000);
#endif
    for(unsigned i=0;i<max_iters;++i){
        size_t count=0;
        AsterStatus status;
#if MCU_OPTIMIZE
        const size_t read_cap=sizeof(bytes);
#else
        const size_t read_cap=chunk_cap;
#endif
#if TLS_ENABLE
        if(r->tls)status=net_tls_read(r->tls,bytes,read_cap,&count,&r->tls_error);
        else
#endif
        status=s->transport.read(s->transport.context,r->connection,bytes,read_cap,&count);
        if(status==ASTER_EOF && !r->reused)return http_parse(r,NULL,0,true);
        if(status!=ASTER_OK)return status;
        if(!count || count>read_cap)return ASTER_IO;
        if(r->reused){r->reused=false;if(!r->conditional_offset)net_buffer_free(a,&r->output);}
        s->stats.received_bytes+=count;
        status=http_parse(r,bytes,count,false);
        if(status!=ASTER_OK || r->complete || a->closed)return status;
        if(r->progress || (r->headers_completion && r->final_headers && !r->headers_sent))break;
        uint64_t now=aster_now_ns(a);
        if(now>=r->deadline)return ASTER_TIMEOUT;
        if(now-started>=slice_ns)break;
    }
    return ASTER_OK;
}

/* Write a single chunk per transport poll. The first write may immediately
 * follow TCP or TLS setup, so check the deadline against the current clock. */
static AsterStatus send_chunk(HttpRequest *r)
{
    NetSystem *s=r->system;
    uint64_t now=aster_now_ns(s->owner);
    if(now>=r->deadline)return ASTER_TIMEOUT;
    if(!r->timing.request_start)r->timing.request_start=now;
    size_t remaining=r->output.length-r->sent;
    if(remaining>4096)remaining=4096;
    size_t count=0;
    AsterStatus status;
#if TLS_ENABLE
    if(r->tls)status=net_tls_write(r->tls,r->output.data+r->sent,remaining,&count,&r->tls_error);
    else
#endif
    status=s->transport.write(s->transport.context,r->connection,r->output.data+r->sent,remaining,&count);
    if(status!=ASTER_OK)return status;
    if(!count || count>remaining)return ASTER_IO;
    r->sent+=count;
    s->stats.sent_bytes+=count;
    if(r->sent==r->output.length){
        r->phase=NET_HTTP_RECEIVE;
        if(!r->reused && !r->conditional_offset)net_buffer_free(s->owner,&r->output);
    }
    return ASTER_OK;
}

static void step(HttpRequest *r)
{
    NetSystem *s=r->system;Aster *a=s->owner;AsterStatus st=ASTER_OK;
    uint64_t now=aster_now_ns(a);
    if(now>=r->deadline){http_finish(r,ASTER_TIMEOUT);return;}
    if(r->phase==NET_HTTP_CACHED){
        r->final_headers=true;r->timing.headers=now;
        if(r->headers_completion)(void)aster_defer(a,&r->headers_delivery,deliver_headers,r);
        http_finish(r,ASTER_OK);
        return;
    }
    if (r->pool_check_at && now>=r->pool_check_at &&
        (r->phase==NET_HTTP_CONNECT || r->phase==NET_HTTP_TLS)) {
        http_check_returned_connection(r);
        if (a->closed) return;
    }
    net_enter(s);
    if(r->phase==NET_HTTP_CONNECT){
        st=s->transport.poll(s->transport.context,r->connection);
        if(st==ASTER_OK && !a->closed){
            r->timing.connect_end=aster_now_ns(a);r->phase=NET_HTTP_SEND;
#if TLS_ENABLE
            if(r->url.tls){r->timing.tls_start=r->timing.connect_end;st=net_tls_connect(s,r->connection,r->url.host,&r->tls,&r->tls_error);r->phase=NET_HTTP_TLS;}
#endif
        }
    }
    /* Drive newly ready setup phases in this poll. Each request still gets
     * at most one handshake slice and one bounded write before yielding. */
#if TLS_ENABLE
    if(st==ASTER_OK && !a->closed && r->phase==NET_HTTP_TLS){
        st=net_tls_handshake(r->tls,&r->tls_error);
        if(st==ASTER_OK){r->timing.connect_end=aster_now_ns(a);r->phase=NET_HTTP_SEND;}
    }
#endif
    if(st==ASTER_OK && !a->closed){
        if(r->phase==NET_HTTP_SEND)st=send_chunk(r);
        else if(r->phase==NET_HTTP_RECEIVE)st=receive_available(r,now);
    }
    net_leave(s);
    if(a->closed)return;
    /* A peer can close just after checkout. A reused GET/HEAD may reconnect
     * once before any response bytes, within the original request deadline. */
    if(r->reused && (st==ASTER_EOF || st==ASTER_IO) &&
       (r->tls_error==ASTER_TLS_ERROR_NONE || r->tls_error==ASTER_TLS_ERROR_TRANSPORT)){
        http_disconnect(r);
        st=http_connect(r,false);
        if(a->closed)return;
    }
    if(r->upload && r->sent>=r->upload_offset &&
       r->sent-r->upload_offset>r->upload_notified && !r->upload_delivery.queued_in &&
       (r->sent-r->upload_offset==r->upload_size || aster_now_ns(a)-r->upload_ns>=50000000))
        (void)aster_defer(a,&r->upload_delivery,deliver_upload,r);
    if(r->conditional_offset && r->final_headers && r->code!=304){
        r->conditional_offset=0;
        net_buffer_free(a,&r->output);
    }
    if(r->conditional_offset && r->final_headers && r->code==304){
        if(st==ASTER_OK && r->complete){st=http_cache_validate(r);if(a->closed)return;}
        if(st!=ASTER_OK && st!=ASTER_BUSY){http_finish(r,st);return;}
        if(!r->complete)return;
    }
    if(r->headers_completion && r->final_headers && !r->headers_sent && !r->headers_delivery.queued_in)
        (void)aster_defer(a,&r->headers_delivery,deliver_headers,r);
    if(r->progress && !r->complete && r->body.length>r->notified_bytes &&
       !r->progress_delivery.queued_in && (!r->notified_bytes || aster_now_ns(a)-r->progress_ns>=50000000))
        (void)aster_defer(a,&r->progress_delivery,deliver_progress,r);
    if(st!=ASTER_OK && st!=ASTER_BUSY)http_finish(r,st);
    else if(r->complete)http_finish(r,ASTER_OK);
#if ASTER_INSPECTOR_ENABLE
    else http_prof_sync(r,aster_now_ns(a));
#endif
}
/* Resource loaders intersect their own per-file bound with this transport
 * bound. A larger caller upper bound does not reserve that much memory. */
size_t net_http_response_limit(const Aster *a)
{a=net_owner_const(a);const NetSystem *s=a?a->network:NULL;return s?s->limits.response_bytes:0;}
enum { HTTP_MAX_PER_HOST = 6 };
static bool host_busy(const NetSystem *s,const NetURL *u)
{
    if(s->limits.requests<=HTTP_MAX_PER_HOST)return false;
    size_t count=0;
    for(const HttpRequest *q=s->requests;q;q=q->next){
        if(q->ready || q->forgotten || q->phase==NET_HTTP_CACHED)continue;
        if(q->url.port==u->port && q->url.tls==u->tls && !strcmp(q->url.host,u->host)){
            if(++count>=HTTP_MAX_PER_HOST)return true;
        }
    }
    return false;
}
static AsterStatus start_request(Aster *a,const AsterHttpRequest *request,const WebCookieRequest *cookies,const char *method,
                                 AsterHttpCompletion completion,void *context,uint64_t *id,unsigned char **body_recipient)
{
    if(id)*id=0;if(!a || !request || !completion || !id)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    if(!a->config.policy.network)return ASTER_DENIED;
    a=net_owner(a);
    if(a->closed)return ASTER_CLOSED;
    NetSystem *s=a->network;if(!s)return ASTER_UNSUPPORTED;
    if(s->in_hook)return ASTER_BUSY;
    if(!s->next_id || request->response_limit>s->limits.response_bytes)return ASTER_LIMIT;
    if(s->stats.requests>=s->limits.requests)return ASTER_BUSY;
    HttpRequest *r=aster_allocate(a,sizeof(*r));if(!r)return ASTER_NOMEM;
    *r=(HttpRequest){.system=s,.body_recipient=body_recipient,.id=s->next_id++,.completion=completion,.context=context,.head_only=method && !strcmp(method,"HEAD"),.web_request=cookies!=NULL,
        .response_limit=request->response_limit?request->response_limit:s->limits.response_bytes};
    r->keep_alive=s->idle_timeout && method && (!strcmp(method,"GET") || r->head_only);
    AsterStatus st=net_url_parse(a,request->url,&r->url);
    if(st==ASTER_OK && r->url.websocket)st=ASTER_UNSUPPORTED;
    if(st==ASTER_OK && r->url.tls){
#if TLS_ENABLE
        if(!s->tls)st=ASTER_DENIED;
#else
        st=ASTER_UNSUPPORTED;
#endif
    }
    if(st==ASTER_OK && cookies)st=cookie_bind(r,cookies);
    if(st==ASTER_OK)st=http_build(r,request,method);
    if(st!=ASTER_OK){release(r);return st;}
    uint64_t timeout=request->timeout_ns?request->timeout_ns:s->limits.timeout_ns,now=aster_now_ns(a);
    r->deadline=UINT64_MAX-now<timeout?UINT64_MAX:now+timeout;http_parser_init(r);
    st=net_start_timer(s);if(st!=ASTER_OK){release(r);return st;}
    if(a->closed){release(r);net_stop_if_idle(s);return ASTER_CLOSED;}
    if(http_cache_prepare(r,request,cookies,method))r->phase=NET_HTTP_CACHED;
    else if(host_busy(s,&r->url))st=ASTER_BUSY;
    else st=http_connect(r,true);
    if(st!=ASTER_OK || a->closed){release(r);net_stop_if_idle(s);return a->closed?ASTER_CLOSED:st;}
    r->next=s->requests;s->requests=r;++s->stats.requests;*id=r->id;
#if ASTER_INSPECTOR_ENABLE
    if(ASTER_PROF_REC(a)){
        AsterNetRecord nrec={0};
        nrec.start_ns=r->prof_start_ns?r->prof_start_ns:now;
        nrec.end_ns=nrec.start_ns;
        nrec.status=ASTER_OK;
        nrec.phase=http_prof_phase(r);
        nrec.finished=false;
        nrec.remote=true;
        nrec.cached=(r->phase==NET_HTTP_CACHED);
        aster_prof_copy_str(nrec.method,sizeof(nrec.method),r->prof_method[0]?r->prof_method:(method?method:"GET"));
        aster_prof_copy_str(nrec.url,sizeof(nrec.url),r->url.original?r->url.original:"");
        aster_prof_copy_str(nrec.kind,sizeof(nrec.kind),aster_prof_infer_kind(nrec.url,""));
        r->prof_last_phase=(uint8_t)nrec.phase;
        r->prof_last_update_ns=nrec.start_ns;
        r->prof_net_id=aster_prof_net_start(ASTER_PROF_REC(a),&nrec);
    }
#endif
    return ASTER_OK;
}
AsterStatus net_web_http_fetch(Aster *a,const AsterHttpRequest *request,const WebCookieRequest *cookies,
                               const char *method,AsterHttpCompletion done,void *context,uint64_t *id)
{return start_request(a,request,cookies,method,done,context,id,NULL);}
AsterStatus net_web_http_receive(Aster *a,const AsterHttpRequest *request,const WebCookieRequest *cookies,
                                 AsterHttpCompletion done,void *context,uint64_t *id,unsigned char **body)
{
    static const char *const methods[]={"GET","POST","HEAD"};
    const char *method=request && (unsigned)request->method<=ASTER_HTTP_HEAD?methods[request->method]:NULL;
    return start_request(a,request,cookies,method,done,context,id,body);
}
AsterStatus net_web_http_start(Aster *a,const AsterHttpRequest *request,const WebCookieRequest *cookies,
                               AsterHttpCompletion completion,void *context,uint64_t *id)
{return net_web_http_receive(a,request,cookies,completion,context,id,NULL);}
AsterStatus aster_http_start(Aster *a,const AsterHttpRequest *request,AsterHttpCompletion completion,void *context,uint64_t *id)
{return net_web_http_start(a,request,NULL,completion,context,id);}
bool aster_http_cancel(Aster *a,uint64_t id)
{
    a=net_owner(a);
    NetSystem *s=a?a->network:NULL;if(!s || a->closed || s->in_hook)return false;
    for(HttpRequest *r=s->requests;r;r=r->next)if(r->id==id && !r->forgotten){aster_deferred_cancel(a,&r->headers_delivery);aster_deferred_cancel(a,&r->progress_delivery);aster_deferred_cancel(a,&r->upload_delivery);http_finish(r,ASTER_CANCELLED);return true;}
    return false;
}
void net_http_forget(Aster *a,uint64_t id)
{a=net_owner(a);NetSystem *s=a?a->network:NULL;for(HttpRequest *r=s?s->requests:NULL;r;r=r->next)if(r->id==id){http_dispose(r);return;}}
HttpRequest *net_http_lookup(Aster *a,uint64_t id)
{
    a=net_owner(a);
    NetSystem *s=a?a->network:NULL;
    for(HttpRequest *r=s?s->requests:NULL;r;r=r->next)
        if(r->id==id && !r->forgotten)return r;
    return NULL;
}
AsterStatus net_http_watch_headers(Aster *a,uint64_t id,AsterHttpCompletion completion,void *context)
{
    if(!a || !completion)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    a=net_owner(a);
    if(a->closed)return ASTER_CLOSED;
    NetSystem *s=a->network;if(!s)return ASTER_UNSUPPORTED;
    if(s->in_hook)return ASTER_BUSY;
    for(HttpRequest *r=s->requests;r;r=r->next)if(r->id==id && !r->forgotten){
        if(r->headers_completion || r->final_headers || r->ready)return ASTER_BUSY;
        r->headers_completion=completion;r->headers_context=context;return ASTER_OK;}
    return ASTER_NOT_FOUND;
}
bool http_active(NetSystem *s)
{for(HttpRequest *r=s->requests;r;r=r->next)if(!r->ready && !r->forgotten)return true;return false;}
void http_tick(NetSystem *s)
{for(HttpRequest *r=s->requests;r && !s->owner->closed;r=r->next)if(!r->ready && !r->forgotten)step(r);}
void http_shutdown(NetSystem *s){while(s->requests)http_dispose(s->requests);http_idle_clear(s);}
