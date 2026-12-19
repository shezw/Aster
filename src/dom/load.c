/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../resource/resource_internal.h"
#include "dom_internal.h"
#include "prof_internal.h"
#include "navigation_source.h"
#include "../resource/data_url.h"
typedef struct DomDocumentLoad {
    AsterDocument *document;AsterResourceLoad *resource;AsterResource *file;
    AsterHTMLParser *parser;HtmlBuffer tail;size_t offset;
    AsterDeferred cancellation, resume_parse;
    AsterHTMLOptions options;AsterDocumentLoaded completion;void *context;
    bool prefix,final_input,cancelled;
} DomDocumentLoad;
static void dispose(DomDocumentLoad *load)
{
    AsterDocument *d=load->document;Aster *a=d->owner;d->loading=NULL;
    aster_deferred_cancel(a,&load->cancellation);aster_deferred_cancel(a,&load->resume_parse);
    aster_resource_load_release(load->resource);
    if(load->parser){html_parser_progress(load->parser,NULL,NULL);aster_html_parser_destroy(load->parser);}
    if(load->file)aster_resource_close(load->file);
    html_buffer_free(a,&load->tail);aster_free(a,load);
}
static AsterStatus finish(DomDocumentLoad *load,AsterStatus status)
{
    AsterDocument *d=load->document;Aster *a=d->owner;
    AsterDocumentLoaded completion=load->completion;void *context=load->context;
    if(status!=ASTER_OK && d->script_abort)d->script_abort(d->script);
    dispose(load);aster_document_collect(d);
    if(completion && !a->closed)completion(d,status,context);
    return status;
}
static AsterStatus progress(void *context,AsterStatus status);
static void resume_parse_task(Aster *a,void *context)
{
    AsterStatus st=progress(context,ASTER_OK);
    if(st!=ASTER_OK && st!=ASTER_CLOSED && st!=ASTER_CANCELLED && a->task_error==ASTER_OK)
        a->task_error=st;
}
static AsterStatus memory(DomDocumentLoad *load,const char *bytes,size_t length,bool owned)
{
    AsterDocument *d=load->document;AsterStatus status=ASTER_OK;size_t at=0;
    do {
        size_t count=length-at;if(count>4096)count=4096;
        load->final_input=at+count==length;
        status=aster_html_parser_feed(load->parser,bytes+at,count,load->final_input);at+=count;
        if(owned)load->offset+=count;
        if(load->cancelled)return ASTER_OK;
        if(status!=ASTER_OK)return finish(load,status);
        if(aster_html_parser_paused(load->parser)){
            /* Retain only the unread response tail when a script suspends;
             * subsequent resumes reuse this buffer instead of recopying it. */
            if(!owned && at<length && !html_buffer_append(d->owner,&load->tail,bytes+at,length-at))
                return finish(load,ASTER_NOMEM);
            return ASTER_OK;
        }
        /* Under a host turn budget, yield between 4 KiB HTML chunks so large
         * remote documents cannot monopolize the main thread or starve input. */
        if(at<length && aster_turn_budget_exhausted(d->owner)){
            if(!owned && !html_buffer_append(d->owner,&load->tail,bytes+at,length-at))
                return finish(load,ASTER_NOMEM);
            AsterStatus defer_st=aster_defer(d->owner,&load->resume_parse,resume_parse_task,load);
            if(defer_st!=ASTER_OK)return finish(load,defer_st);
            return ASTER_OK;
        }
    }while(at<length);
    return finish(load,ASTER_OK);
}
static AsterStatus file(DomDocumentLoad *load)
{
    unsigned char buffer[16384];size_t initial=0;
    while(!load->document->owner->closed){
        size_t count=0;AsterStatus read=aster_resource_read(load->file,buffer+initial,sizeof(buffer)-initial,&count);
        if(read!=ASTER_OK && read!=ASTER_EOF)return finish(load,read);
        count+=initial;
        if(load->prefix && count<3 && read!=ASTER_EOF){initial=count;continue;}
        size_t skip=load->prefix && count>=3 && !memcmp(buffer,"\xef\xbb\xbf",3)?3:0;
        load->prefix=false;initial=0;load->final_input=read==ASTER_EOF;
        AsterStatus status=aster_html_parser_feed(load->parser,(const char *)buffer+skip,count-skip,load->final_input);
        if(load->cancelled)return ASTER_OK;
        if(status!=ASTER_OK)return finish(load,status);
        if(aster_html_parser_paused(load->parser))return ASTER_OK;
        if(load->final_input)return finish(load,ASTER_OK);
    }
    return finish(load,ASTER_CLOSED);
}
static AsterStatus progress(void *context,AsterStatus status)
{
    DomDocumentLoad *load=context;
    if(load->cancelled)return ASTER_OK;
    if(status!=ASTER_OK)return finish(load,status);
    if(aster_html_parser_paused(load->parser))return ASTER_OK;
    if(load->final_input)return finish(load,status);
    if(load->file)return file(load);
    return memory(load,load->tail.data+load->offset,load->tail.length-load->offset,true);
}
static AsterStatus parser(DomDocumentLoad *load)
{
    AsterStatus status=aster_html_parser_create(load->document,NULL,&load->options,&load->parser);
    if(status==ASTER_OK)html_parser_progress(load->parser,progress,load);
    return status;
}
static DomDocumentLoad *create(AsterDocument *d,const AsterHTMLOptions *options,AsterDocumentLoaded completion,void *context)
{
    DomDocumentLoad *load=aster_allocate(d->owner,sizeof(*load));if(!load)return NULL;
    *load=(DomDocumentLoad){.document=d,.prefix=true,.options=options?*options:(AsterHTMLOptions){.scripting=d->script!=NULL},
        .completion=completion,.context=context};d->loading=load;return load;
}
static AsterStatus navigation_format(const AsterResourceLoadResult *result,bool *plain_text)
{
    *plain_text=false;
    if(result->status!=ASTER_OK || !result->remote)return result->status;
    const char *type=result->content_type;
    AsterStringView mime=web_mime_essence(type,type?strlen(type):0);
    *plain_text=web_mime_is(mime,"text/plain");
    /* Admit an HTTP error representation only to a supported document reader. */
    if(result->http_status>=300 && !*plain_text && !web_mime_is(mime,"text/html"))return ASTER_UNSUPPORTED;
    return ASTER_OK;
}
static AsterStatus begin_response(DomDocumentLoad *load,const char *url,AsterResourceLoad *request,bool plain_text)
{
    AsterDocument *d=load->document;
    if(d->root->first)return ASTER_BUSY;
    html_buffer_clear(&d->source_path);
    if(!html_buffer_append(d->owner,&d->source_path,url,strlen(url)))return ASTER_NOMEM;
    aster_free(d->owner,d->referrer);
    d->referrer=resource_take_referrer(request);
    d->incoming_policy=resource_request_policy(request);
    d->outgoing_policy=resource_response_policy(request);
    AsterStatus status=dom_address_install(d,url,resource_navigation_fragment(request));
    if(status==ASTER_OK && d->script_navigation_timing){
        unsigned redirects;
        ResourceTiming sample=resource_navigation_timing(request,&redirects);
        d->script_navigation_timing(d->script,d->address,&sample,redirects);
    }
    d->plain_text_document=plain_text;
    if(status==ASTER_OK)status=parser(load);
    if(status==ASTER_OK && plain_text)status=html_parser_begin_plain_text(load->parser);
    return status;
}
static void report_resource(void *context,const char *url,const char *kind,const ResourceTiming *timing)
{
    AsterDocument *d=context;
    if(d->script_resource_timing)d->script_resource_timing(d->script,url,kind,timing);
}
AsterStatus dom_load_subresource(AsterDocument *d,const AsterResourceLoadOptions *options,const char *kind,
                                 AsterResourceLoaded cb,void *context,AsterResourceLoad **out)
{
    AsterResourceLoadOptions effective=*options;
    if(effective.referrer_policy==ASTER_REFERRER_DEFAULT)effective.referrer_policy=d->outgoing_policy;
    if(!effective.referrer && effective.referrer_policy!=ASTER_REFERRER_NONE)effective.referrer=d->address;
    AsterStatus st=resource_document_load(d->owner,&effective,d->address,false,cb,context,out);
    if(st==ASTER_OK && d->script_resource_timing)resource_observe_timing(*out,kind,report_resource,d);
    return st;
}
AsterStatus dom_navigation_blank(AsterDocument *d,const AsterResourceLoadOptions *source)
{
    if(d->root->first || d->loading)return ASTER_BUSY;
    const char *creator=source->base;
    if(creator && !html_buffer_append(d->owner,&d->source_path,creator,strlen(creator)))return ASTER_NOMEM;
    AsterStatus st=dom_address_install(d,"about:blank",NULL);
    if(st==ASTER_OK)st=dom_origin_from_url(d->owner,creator,&d->origin_host);
    if(st==ASTER_OK)st=dom_set_context_origin(d,creator,d->origin_host);
    if(st==ASTER_OK && source->referrer_policy!=ASTER_REFERRER_NONE)
        st=resource_prepare_referrer(d->owner,source->referrer,&d->referrer);
    d->outgoing_policy=source->referrer_policy;
    AsterHTMLParser *parser=NULL;
    if(st==ASTER_OK)st=aster_html_parser_create(d,NULL,NULL,&parser);
    if(st==ASTER_OK)st=aster_html_parser_feed(parser,"",0,true);
    if(parser)aster_html_parser_destroy(parser);
    return st;
}
static size_t bom_length(const void *bytes,size_t length)
{return length>=3 && !memcmp(bytes,"\xef\xbb\xbf",3)?3:0;}
static void received(Aster *a,const AsterResourceLoadResult *result,void *context)
{
    (void)a;
    DomDocumentLoad *load=context;
    bool plain_text=false;
    AsterStatus status=load->cancelled?ASTER_CANCELLED:navigation_format(result,&plain_text);
    if(status==ASTER_OK)status=begin_response(load,result->url,load->resource,plain_text);
    aster_resource_load_release(load->resource);load->resource=NULL;
    if(status!=ASTER_OK){finish(load,status);return;}
    size_t skip=bom_length(result->data,result->length);
    memory(load,result->data?(const char *)result->data+skip:"",result->length-skip,false);
}
static AsterStatus fetch_entry(Aster *owner,const AsterResourceLoadOptions *source,
                               AsterResourceLoaded callback,void *context,AsterResourceLoad **request)
{
    const char *initiator=source->base?source->base:(source->remote_initiator?NULL:source->url);
    AsterStatus status=resource_document_load(owner,source,initiator,true,callback,context,request);
    if(status==ASTER_OK)status=resource_track_navigation_fragment(*request,source->url);
    return status;
}
AsterStatus aster_document_load_async(AsterDocument *d,const AsterResourceLoadOptions *source,
    const AsterHTMLOptions *options,AsterDocumentLoaded completion,void *context)
{
    if(!d || !source || !completion)return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;
    if(d->loading || d->parsers)return ASTER_BUSY;
    if(d->root->first)return ASTER_INVALID;
    DomDocumentLoad *load=create(d,options,completion,context);if(!load)return ASTER_NOMEM;
    AsterStatus status=fetch_entry(d->owner,source,received,load,&load->resource);
    if(status!=ASTER_OK)dispose(load);
    return status;
}
static void response_ready(Aster *owner,const AsterResourceLoadResult *result,void *opaque)
{
    (void)owner;
    DomNavigationSource *entry=opaque;
    entry->status=navigation_format(result,&entry->plain_text);entry->url=result->url;
    entry->length=result->length;entry->ready=true;
}
AsterStatus dom_navigation_prepare(Aster *owner,const AsterResourceLoadOptions *source,DomNavigationSource *entry)
{
    AsterStatus status=fetch_entry(owner,source,response_ready,entry,&entry->request);
    if(status==ASTER_OK)resource_retain_navigation_body(entry->request);
    return status;
}
void dom_navigation_dispose(DomNavigationSource *entry)
{
    aster_resource_load_release(entry->request);
    *entry=(DomNavigationSource){0};
}
AsterStatus dom_navigation_consume(AsterDocument *d,DomNavigationSource *entry,AsterDocumentLoaded completion,void *context)
{
    if(!entry->ready || entry->status!=ASTER_OK || !entry->request || d->loading)return ASTER_INVALID;
    DomDocumentLoad *load=create(d,NULL,completion,context);
    if(!load)return ASTER_NOMEM;
    AsterStatus status=begin_response(load,entry->url,entry->request,entry->plain_text);
    load->tail.data=(char *)resource_take_navigation_body(entry->request);
    load->tail.length=entry->length;
    dom_navigation_dispose(entry);
    if(status!=ASTER_OK)return finish(load,status);
    load->offset=bom_length(load->tail.data,load->tail.length);
    const char *text=load->tail.data?load->tail.data+load->offset:"";
    ++d->owner->callback_depth;
    status=memory(load,text,load->tail.length-load->offset,true);
    --d->owner->callback_depth;
    aster_document_collect(d);return status;
}
static void cancelled(Aster *a,void *context)
{(void)a;finish(context,ASTER_CANCELLED);}
bool aster_document_load_cancel(AsterDocument *d)
{
    if(!d || !d->loading || d->owner->closed || d->loading->cancelled)return false;
    DomDocumentLoad *load=d->loading;load->cancelled=true;
    if(d->script_abort)d->script_abort(d->script);
    if(load->resource && aster_resource_load_cancel(load->resource))return true;
    (void)aster_defer(d->owner,&load->cancellation,cancelled,load);return true;
}
void dom_load_destroy(AsterDocument *d)
{if(d->loading)dispose(d->loading);}
bool aster_document_loading(const AsterDocument *d)
{return d && d->loading;}
AsterStatus aster_document_load(AsterDocument *d,const char *path,const AsterHTMLOptions *options)
{
    if(!d)return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;
    if(d->loading || d->parsers)return ASTER_BUSY;
    if(d->root->first)return ASTER_INVALID;
    if(!path)path="index.html";
    DomDocumentLoad *load=create(d,options,NULL,NULL);if(!load)return ASTER_NOMEM;
    uint64_t start=aster_now_ns(d->owner);
    AsterStatus status=aster_resource_open(d->owner,path,&load->file);
    html_buffer_clear(&d->source_path);
    if(status==ASTER_OK && !html_buffer_append(d->owner,&d->source_path,path,strlen(path)))status=ASTER_NOMEM;
    if(status==ASTER_OK)status=dom_address_install(d,path,NULL);
    if(status==ASTER_OK && d->script_navigation_timing){
        ResourceTiming sample={.start=start,.fetch_start=start,.decoded=(size_t)aster_resource_size(load->file)};
        d->script_navigation_timing(d->script,d->address,&sample,0);
    }
#if ASTER_INSPECTOR_ENABLE
    if(ASTER_PROF_REC(d->owner)){
        AsterNetRecord nrec={0};
        nrec.start_ns=start;
        nrec.end_ns=aster_now_ns(d->owner);
        nrec.bytes=(status==ASTER_OK && load->file)?(size_t)aster_resource_size(load->file):0u;
        nrec.encoded_bytes=nrec.bytes;
        nrec.http_status=status==ASTER_OK?200u:0u;
        nrec.status=status;
        nrec.remote=false;
        aster_prof_copy_str(nrec.method,sizeof(nrec.method),"GET");
        aster_prof_copy_str(nrec.kind,sizeof(nrec.kind),"document");
        aster_prof_copy_str(nrec.content_type,sizeof(nrec.content_type),"text/html");
        aster_prof_copy_str(nrec.url,sizeof(nrec.url),d->address?d->address:path);
        aster_prof_record_net_rec(ASTER_PROF_REC(d->owner),&nrec);
    }
#endif
    if(status==ASTER_OK)status=parser(load);
    ++d->owner->callback_depth;
    status=status==ASTER_OK?file(load):finish(load,status);
    --d->owner->callback_depth;aster_document_collect(d);return status;
}
#if ENABLE_IFRAME
AsterStatus dom_document_load_buffer(AsterDocument *d,const char *url,const char *referrer,
                                     AsterReferrerPolicy incoming_policy,AsterReferrerPolicy outgoing_policy,
                                     const char *fragment,const char *bytes,size_t length,bool plain_text,
                                     const AsterHTMLOptions *options,AsterDocumentLoaded completion,void *context)
{
    if(!d)return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;
    if(d->loading || d->parsers)return ASTER_BUSY;
    if(d->root->first)return ASTER_INVALID;
    DomDocumentLoad *load=create(d,options,completion,context);
    if(!load)return ASTER_NOMEM;
    AsterStatus status=ASTER_OK;
    if(url && url[0]){
        html_buffer_clear(&d->source_path);
        if(!html_buffer_append(d->owner,&d->source_path,url,strlen(url)))status=ASTER_NOMEM;
    }
    if(status==ASTER_OK && referrer && referrer[0]){
        size_t rlen=strlen(referrer)+1;
        char *rcopy=aster_allocate(d->owner,rlen);
        if(!rcopy)status=ASTER_NOMEM;
        else {memcpy(rcopy,referrer,rlen);aster_free(d->owner,d->referrer);d->referrer=rcopy;}
    }
    d->incoming_policy=incoming_policy;
    d->outgoing_policy=outgoing_policy;
    if(status==ASTER_OK && url && url[0])status=dom_address_install(d,url,fragment);
    d->plain_text_document=plain_text;
    if(status==ASTER_OK)status=parser(load);
    if(status==ASTER_OK && plain_text)status=html_parser_begin_plain_text(load->parser);
    if(status!=ASTER_OK)return finish(load,status);
    const char *src=bytes?bytes:"";
    size_t skip=(length>=3 && !memcmp(src,"\xef\xbb\xbf",3))?3:0;
    ++d->owner->callback_depth;
    status=memory(load,src+skip,length-skip,false);
    --d->owner->callback_depth;
    aster_document_collect(d);
    return status;
}
#endif
