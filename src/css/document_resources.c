/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../resource/resource_internal.h"
#include "../resource/data_url.h"
#include "document_style_internal.h"
typedef struct CssSheetRequest CssSheetRequest;
typedef struct CssSheetFile {
    struct CssSheetFile *next,*parent;
    struct CssSheetFile *wait_prev,*wait_next;
    CssSheetRequest *request;
    CssSheet **slot;
    HtmlBuffer url;
    AsterResourceLoad *download;
    unsigned depth;
    bool done,opaque,waiting;
} CssSheetFile;
struct CssSheetRequest {
    CssDocumentStyle *styles;
    AsterNode *node;
    CssSheetFile *first,*last;
    AsterDeferred completion;
    AsterStatus status;
    size_t count,pending;
    bool driving;
};
struct CssLinkedSheet {
    HtmlBuffer href,url;
    CssSheetRequest *request;
    AsterStatus status;
    uint64_t seen;
    bool matching;
};
enum { CSS_IMPORT_DEPTH=32,CSS_IMPORT_FILES=256,CSS_DOWNLOADS=2,CSS_DOWNLOADS_DESKTOP=16 };
static size_t css_download_limit(const Aster *a)
{return a && aster_memory_stats(a).limit_bytes>16u*1024u*1024u?CSS_DOWNLOADS_DESKTOP:CSS_DOWNLOADS;}
static void drive(CssSheetRequest *);
static void report(Aster *a,AsterStatus status)
{if(a->task_error==ASTER_OK && status!=ASTER_OK && status!=ASTER_INVALID && status!=ASTER_CLOSED)a->task_error=status;}
static bool remote(const char *url)
{return !strncmp(url,"http://",7) || !strncmp(url,"https://",8);}
static void changed(CssDocumentStyle *d)
{d->dirty=true;d->source_revision=0;dom_changed(d->document);}
static void admit_sheets(Aster *,void *);

static void schedule_admission(CssDocumentStyle *d)
{
    if(!d->sheet_wait_head){
        aster_deferred_cancel(d->owner,&d->sheet_admission);
    }else if(d->active_sheet_downloads<css_download_limit(d->owner) && !d->sheet_admission.queued_in && !d->owner->closed){
        report(d->owner,aster_defer(d->owner,&d->sheet_admission,admit_sheets,d));
    }
}
static void wait_for_slot(CssSheetFile *file)
{
    CssDocumentStyle *d=file->request->styles;
    file->waiting=true;
    file->wait_prev=d->sheet_wait_tail;
    if(d->sheet_wait_tail)d->sheet_wait_tail->wait_next=file;
    else d->sheet_wait_head=file;
    d->sheet_wait_tail=file;
}
static void unqueue_file(CssSheetFile *file)
{
    if(!file->waiting)return;
    CssDocumentStyle *d=file->request->styles;
    if(file->wait_prev)file->wait_prev->wait_next=file->wait_next;
    else d->sheet_wait_head=file->wait_next;
    if(file->wait_next)file->wait_next->wait_prev=file->wait_prev;
    else d->sheet_wait_tail=file->wait_prev;
    file->wait_next=file->wait_prev=NULL;file->waiting=false;
}
static void release_request(CssSheetRequest *r)
{
    CssDocumentStyle *d=r->styles;
    aster_deferred_cancel(d->owner,&r->completion);--d->pending_sheets;
    while(r->first){CssSheetFile *f=r->first;r->first=f->next;
        unqueue_file(f);
        if(f->download){aster_resource_load_release(f->download);--d->active_sheet_downloads;}
        html_buffer_free(d->owner,&f->url);aster_free(d->owner,f);}
    schedule_admission(d);
    aster_node_release(r->node);aster_free(d->owner,r);
}
static void cancel_link(CssDocumentStyle *d,NodeStyle *data)
{
    CssLinkedSheet *link=data->linked;if(!link)return;
    data->linked=NULL;if(link->request)release_request(link->request);
    html_buffer_free(d->owner,&link->href);html_buffer_free(d->owner,&link->url);aster_free(d->owner,link);
}
void css_link_forget(CssDocumentStyle *d,NodeStyle *data)
{
    bool had_sheet=data->linked!=NULL || data->association!=NULL || data->source.sheet!=NULL;
    cancel_link(d,data);
    css_sheet_disassociate(data);
    css_sheet_destroy(data->source.sheet);data->source.sheet=NULL;
    if(had_sheet)d->dirty=true;
}
static bool connected(const AsterNode *n,const AsterDocument *d)
{while(n->parent)n=n->parent;return n==d->root;}
static bool current_request(CssSheetRequest *r)
{
    /* Synchronizing native DOM mutations can cancel and free r. */
    CssDocumentStyle *d=r->styles;AsterNode *n=r->node;
    AsterStatus status=aster_node_retain(n);
    if(status!=ASTER_OK){r->status=status;return true;}
    status=css_document_sources(d);
    NodeStyle *data=n->style_data;
    bool current=data && data->linked && data->linked->request==r;
    aster_node_release(n);
    if(status!=ASTER_OK)report(d->owner,status);
    if(current && status!=ASTER_OK)r->status=status;
    return current;
}
static void complete(Aster *a,void *opaque)
{
    CssSheetRequest *r=opaque;if(!current_request(r))return;
    CssDocumentStyle *d=r->styles;AsterDocument *doc=d->document;
    AsterNode *n=r->node;NodeStyle *data=n->style_data;CssLinkedSheet *link=data?data->linked:NULL;
    if(!link || link->request!=r || n->document!=doc){release_request(r);return;}
    /* Each parsed resource has already published its sheet (or failure).
     * Dispatch completion without invalidating those same rules a second time. */
    link->request=NULL;link->status=r->status;
    /* Failed imports do not discard successfully parsed parent/sibling rules. */
    if(r->status==ASTER_NOMEM || r->status==ASTER_LIMIT){
        /* load() can retry a resource-limited sheet once its request retires. */
        changed(d);report(a,r->status);
    }
    if(!a->closed && connected(n,doc) && doc->script_ui_event){
        DomUIEvent event={.kind=DOM_UI_EVENT,.timestamp_ns=aster_now_ns(a)};
        report(a,doc->script_ui_event(doc->script,n,r->status==ASTER_OK?"load":"error",&event,NULL));
    }
    release_request(r);
    if(!a->closed && doc->resources_complete)report(a,doc->resources_complete(doc->script));
}
static void failed(CssSheetRequest *r,AsterStatus status)
{
    if(status==ASTER_OK)return;
    if(r->status==ASTER_OK || status==ASTER_NOMEM || status==ASTER_LIMIT)r->status=status;
}
static AsterStatus file_new(CssSheetRequest *r,CssSheetFile *parent,CssSheet **slot,const char *url)
{
    if(r->count>=CSS_IMPORT_FILES || (parent && parent->depth>=CSS_IMPORT_DEPTH))return ASTER_LIMIT;
    CssSheetFile *f=aster_allocate(r->styles->owner,sizeof(*f));if(!f)return ASTER_NOMEM;
    *f=(CssSheetFile){.request=r,.parent=parent,.slot=slot,.depth=parent?parent->depth+1:0};
    if(!html_buffer_append(r->styles->owner,&f->url,url,strlen(url))){html_buffer_free(r->styles->owner,&f->url);aster_free(r->styles->owner,f);return ASTER_NOMEM;}
    if(r->last)r->last->next=f;else r->first=f;r->last=f;++r->count;++r->pending;return ASTER_OK;
}
static bool cycle(CssSheetFile *parent,const char *url)
{
    size_t length=strcspn(url,"#");
    for(CssSheetFile *p=parent;p;p=p->parent){const char *base=html_string(&p->url);
        if(strcspn(base,"#")==length && !memcmp(url,base,length))return true;}
    return false;
}
static void imports(CssSheetFile *f)
{
    CssSheetRequest *r=f->request;CssSheet *sheet=*f->slot;Aster *a=r->styles->owner;
    for(size_t i=0;i<sheet->import_count;++i){CssImport *entry=&sheet->imports[i];if(!entry->enabled)continue;
        AsterStringView value=css_text(&sheet->syntax,entry->url);HtmlBuffer name={0},url={0};
        AsterStatus status=ASTER_OK;
        if(!value.length)continue;
        if(!html_buffer_append(a,&name,value.data,value.length))status=ASTER_NOMEM;
        if(status==ASTER_OK){
            AsterStatus inline_st=web_data_url_name(a,value,&url);
            if(inline_st!=ASTER_NOT_FOUND)status=inline_st;
            else status=dom_resource_name(a,html_string(&f->url),name.data,&url);
        }
        if(status==ASTER_OK && !cycle(f,html_string(&url)))status=file_new(r,f,&entry->sheet,html_string(&url));
        html_buffer_free(a,&name);html_buffer_free(a,&url);failed(r,status);
        if(status==ASTER_NOMEM || status==ASTER_LIMIT)break;
    }
}
static AsterStatus parse_sheet_cached(CssDocumentStyle *d,const char *text,size_t length,CssSheet **out)
{
    Aster *a=d->owner;
    if(!d->sheet_cache_probed && !d->document->script_created && !d->document->inert_template){
        d->sheet_cache_probed=true;
        const PbtMappedFile *pbt=aster_pbt_bundle(a);
        if(pbt && css_sheet_cache_create_borrowed(a,pbt->base,pbt->size,&d->sheet_cache)==ASTER_OK){
            /* Zero-copy view over shared mmap'd app.pbt (no heap copy, 1 open). */
        }else{
            static const char *const cache_names[]={"styles.cssb","styles.astc"};
            for(size_t ci=0;ci<sizeof(cache_names)/sizeof(*cache_names);++ci){
                unsigned char *bytes=NULL;size_t size=0;
                if(aster_resource_read_all(a,cache_names[ci],a->memory.limit_bytes,&bytes,&size)==ASTER_OK){
                    if(css_sheet_cache_create(a,bytes,size,&d->sheet_cache)==ASTER_OK)break;
                    aster_free(a,bytes);
                }
            }
        }
    }
    if(d->sheet_cache && css_sheet_cache_lookup(d->sheet_cache,a,text,length,out)==ASTER_OK)
        return ASTER_OK;
    return css_sheet_parse(a,text,length,out);
}
static CssSheet *find_existing_sheet(CssDocumentStyle *d,const HtmlBuffer *url,const unsigned char *bytes,size_t length)
{
    if(!d || !d->document || !url || !url->length)return NULL;
    const char *u=html_string(url);
    for(AsterNode *n=d->document->nodes;n;n=n->all_next){
        NodeStyle *st=n->style_data;
        CssSheet *s=st?st->source.sheet:NULL;
        if(!s || s->import_count)continue;
        if(s->base.length!=url->length || memcmp(html_string(&s->base),u,url->length)!=0)continue;
        if(s->syntax.input.length!=length)continue;
        if(length && memcmp(html_string(&s->syntax.input),bytes,length)!=0)continue;
        return s;
    }
    return NULL;
}
static void parsed(CssSheetFile *f,const unsigned char *bytes,size_t length,AsterStatus status)
{
    CssSheetRequest *r=f->request;CssSheet *sheet=NULL;Aster *a=r->styles->owner;
    if(status==ASTER_OK && f->parent && cycle(f->parent,html_string(&f->url))){f->done=true;--r->pending;return;}
    if(status==ASTER_OK){
        if(length>=3 && !memcmp(bytes,"\xef\xbb\xbf",3)){bytes+=3;length-=3;}
        CssSheet *shared=find_existing_sheet(r->styles,&f->url,bytes,length);
        if(shared){
            css_sheet_retain(shared);
            sheet=shared;
        }else{
            status=parse_sheet_cached(r->styles,(const char *)bytes,length,&sheet);
            if(status==ASTER_OK && !html_buffer_append(a,&sheet->base,html_string(&f->url),f->url.length))status=ASTER_NOMEM;
        }
    }
    if(!f->parent){
        NodeStyle *entry=r->node->style_data;
        css_sheet_disassociate(entry);entry->sheet_opaque=f->opaque;
    }
    css_sheet_destroy(*f->slot);*f->slot=NULL;
    if(status==ASTER_OK){*f->slot=sheet;imports(f);}else css_sheet_destroy(sheet);
    failed(r,status);f->done=true;--r->pending;changed(r->styles);
}
static bool css_type(const char *type)
{
    if(!type)return false;
    while(*type==' ' || *type=='\t')++type;
    const char *end=type+strcspn(type,";");while(end>type && (end[-1]==' ' || end[-1]=='\t'))--end;
    if(end-type!=8)return false;
    for(unsigned i=0;i<8;++i)if(html_lower((unsigned char)type[i])!=(unsigned char)"text/css"[i])return false;
    return true;
}
static void downloaded(Aster *a,const AsterResourceLoadResult *result,void *context)
{
    CssSheetFile *f=context;CssSheetRequest *r=f->request;if(!current_request(r))return;
    if(!f->parent)f->opaque=!resource_origin_clean(f->download);
    aster_resource_load_release(f->download);f->download=NULL;--r->styles->active_sheet_downloads;
    AsterStatus status=result->status;
    /* Import rules accept absent metadata; linked roots keep strict text/css. */
    if(status==ASTER_OK && !(f->parent && !*result->content_type) && !css_type(result->content_type))status=ASTER_UNSUPPORTED;
    if(status==ASTER_OK){HtmlBuffer final={0};
        if(!html_buffer_append(a,&final,result->url,strlen(result->url)))status=ASTER_NOMEM;
        else {html_buffer_free(a,&f->url);f->url=final;}}
    parsed(f,result->data,result->length,status);drive(r);
}
/* Only admitted files have a resource handle. The shared transport separately
 * bounds active sockets across styles, scripts and other document resources. */
static AsterStatus start_sheet(CssSheetFile *f)
{
    CssSheetRequest *r=f->request;
    CssDocumentStyle *d=r->styles;
    AsterReferrerPolicy policy=ASTER_REFERRER_DEFAULT;
    if(!f->parent){
        AsterStringView attr=aster_node_attribute(r->node,"referrerpolicy",NULL);
        policy=resource_referrer_policy(attr.data,attr.length);
    }
    AsterResourceLoadOptions options={.url=html_string(&f->url),
        .referrer=f->parent?html_string(&f->parent->url):NULL,
        .referrer_policy=policy,
        .remote_initiator=f->parent?remote(html_string(&f->parent->url)):remote(html_string(&d->document->source_path))};
    AsterStatus status=dom_load_subresource(d->document,&options,f->parent?"css":"link",downloaded,f,&f->download);
    if(status!=ASTER_OK)return status;
    ++d->active_sheet_downloads;
    if(!f->parent){
        bool present;AsterStringView mode=aster_node_attribute(r->node,"crossorigin",&present);
        if(present){
            const char *include="use-credentials";bool credentials=mode.length==strlen(include);
            for(size_t i=0;credentials && i<mode.length;++i)credentials=html_lower((unsigned char)mode.data[i])==(unsigned char)include[i];
            resource_set_cors(f->download,credentials);
        }
    }
    return ASTER_OK;
}
static void admit_sheets(Aster *a,void *opaque)
{
    CssDocumentStyle *d=opaque;
    while(!a->closed && d->sheet_wait_head && d->active_sheet_downloads<css_download_limit(a)){
        CssSheetFile *f=d->sheet_wait_head;
        CssSheetRequest *r=f->request;
        if(!current_request(r))continue; /* May unlink and free the waiting tree. */
        unqueue_file(f);
        AsterStatus status=start_sheet(f);
        if(status!=ASTER_OK){parsed(f,NULL,0,status);drive(r);}
    }
}
static void drive(CssSheetRequest *r)
{
    if(r->driving || r->styles->owner->closed)return;r->driving=true;
    Aster *a=r->styles->owner;
    for(CssSheetFile *f=r->first;f;f=f->next){
        if(f->done || f->download || f->waiting)continue;const char *url=html_string(&f->url);
        if(!strncmp(url,"data:",5)){
            if(!f->parent)f->opaque=false;
            HtmlBuffer bytes={0};AsterStringView type={0};
            AsterStatus status=web_data_url_decode(a,url,&bytes,&type);
            if(status==ASTER_OK && !web_mime_is(type,"text/css"))status=ASTER_UNSUPPORTED;
            parsed(f,(const unsigned char *)bytes.data,bytes.length,status);
            html_buffer_free(a,&bytes);
        }else if(remote(url)){
            if(r->styles->sheet_wait_head || r->styles->active_sheet_downloads>=css_download_limit(a)){
                wait_for_slot(f);
            }else{
                AsterStatus status=start_sheet(f);
                if(status!=ASTER_OK)parsed(f,NULL,0,status);
            }
        }else{
            if(!f->parent)f->opaque=remote(html_string(&r->styles->document->source_path));
            size_t end=strcspn(url,"?#");char saved=f->url.data[end];f->url.data[end]=0;
            unsigned char *bytes=NULL;size_t length=0;
            AsterStatus status=aster_resource_read_all(a,f->url.data,a->memory.limit_bytes,&bytes,&length);f->url.data[end]=saved;
            parsed(f,bytes,length,status);aster_free(a,bytes);
        }
    }
    r->driving=false;
    schedule_admission(r->styles);
    if(!r->pending)report(a,aster_defer(a,&r->completion,complete,r));
}
static bool same(const HtmlBuffer *old,AsterStringView text)
{return old->length==text.length && (!text.length || !memcmp(html_string(old),text.data,text.length));}
static AsterStatus load(CssDocumentStyle *d,AsterNode *node,NodeStyle *data,AsterStringView text,bool matching,bool inline_sheet)
{
    CssLinkedSheet *link=data->linked;
    if(same(inline_sheet?&data->sheet_source:link?&link->href:&data->sheet_source,text) &&
        (inline_sheet?data->source.sheet!=NULL:link!=NULL) &&
        (!link || link->request || (link->status!=ASTER_NOMEM && link->status!=ASTER_LIMIT))){
        if(link){link->seen=d->source_generation;link->matching=matching;}return ASTER_OK;
    }
    Aster *a=d->owner;CssSheet *sheet=NULL;HtmlBuffer saved={0};
    AsterStatus status=html_buffer_append(a,&saved,text.data,text.length)?ASTER_OK:ASTER_NOMEM;
    if(status==ASTER_OK && inline_sheet)status=parse_sheet_cached(d,text.data,text.length,&sheet);
    if(status!=ASTER_OK){css_sheet_destroy(sheet);html_buffer_free(a,&saved);return status;}
    const char *doc_base=dom_resource_path(d->document);
    HtmlBuffer base_buf={0};
    const char *base=doc_base;
    if(d->document->base_element || d->document->clone_base){
        status=dom_address_base(d->document,&base_buf);
        if(status!=ASTER_OK){css_sheet_destroy(sheet);html_buffer_free(a,&saved);return status;}
        base=html_string(&base_buf);
    }
    if(inline_sheet && !html_buffer_append(a,&sheet->base,base,strlen(base))){html_buffer_free(a,&base_buf);css_sheet_destroy(sheet);html_buffer_free(a,&saved);return ASTER_NOMEM;}
    if(inline_sheet && (!sheet->import_count || d->document->script_created || d->document->inert_template)){
        html_buffer_free(a,&base_buf);css_link_forget(d,data);css_sheet_destroy(data->source.sheet);data->source.sheet=sheet;
        html_buffer_free(a,&data->sheet_source);data->sheet_source=saved;return ASTER_OK;
    }
    CssLinkedSheet *next=aster_allocate(a,sizeof(*next));CssSheetRequest *r=aster_allocate(a,sizeof(*r));
    if(!next || !r){html_buffer_free(a,&base_buf);aster_free(a,next);aster_free(a,r);css_sheet_destroy(sheet);html_buffer_free(a,&saved);return ASTER_NOMEM;}
    *next=(CssLinkedSheet){.seen=d->source_generation,.matching=matching};
    *r=(CssSheetRequest){.styles=d,.node=node};
    if(inline_sheet)status=html_buffer_append(a,&next->url,base,strlen(base))?ASTER_OK:ASTER_NOMEM;
    else {
        next->href=saved;saved=(HtmlBuffer){0};
        if(memchr(text.data,0,text.length))status=ASTER_INVALID;
        else{
            AsterStatus inline_st=web_data_url_name(a,text,&next->url);
            if(inline_st!=ASTER_NOT_FOUND)status=inline_st;
            else{
                status=dom_resource_name(a,base,next->href.data,&next->url);
                if(status==ASTER_OK && !remote(html_string(&next->url)) && remote(doc_base) && !a->config.policy.remote_to_local)
                    status=ASTER_DENIED;
            }
        }
    }
    html_buffer_free(a,&base_buf);
    r->status=status;
    if(status!=ASTER_NOMEM)status=file_new(r,NULL,&data->source.sheet,html_string(&next->url));
    if(status==ASTER_OK)status=aster_node_retain(node);
    if(status!=ASTER_OK){
        while(r->first){CssSheetFile *f=r->first;r->first=f->next;html_buffer_free(a,&f->url);aster_free(a,f);}
        html_buffer_free(a,&next->href);html_buffer_free(a,&next->url);aster_free(a,next);aster_free(a,r);
        html_buffer_free(a,&saved);css_sheet_destroy(sheet);return status;
    }
    /* Keep the committed sheet (including its CSSOM identity and permissions)
     * until the replacement fetch succeeds or fails. */
    cancel_link(d,data);
    if(inline_sheet)css_sheet_disassociate(data);
    data->linked=next;next->request=r;++d->pending_sheets;
    if(inline_sheet){css_sheet_destroy(data->source.sheet);data->source.sheet=sheet;
        html_buffer_free(a,&data->sheet_source);data->sheet_source=saved;
        r->first->done=true;--r->pending;imports(r->first);
    }else if(r->status!=ASTER_OK)parsed(r->first,NULL,0,r->status);
    drive(r);next->status=r->status;
    return r->status==ASTER_NOMEM || r->status==ASTER_LIMIT?r->status:ASTER_OK;
}
AsterStatus css_link_sheet(CssDocumentStyle *d,AsterNode *node,NodeStyle *data,bool matching)
{
    if(d->document->script_created || d->document->inert_template)return ASTER_OK;
    AsterStringView href=aster_node_attribute(node,"href",NULL);
    if(!href.length){
        /* Discovery also runs on read-only CSSOM queries. An empty link with
         * no outstanding or committed sheet has no cascade state to remove. */
        if(data->linked || data->source.sheet || data->association)css_link_forget(d,data);
        return ASTER_OK;
    }
    return load(d,node,data,href,matching,false);
}
AsterStatus css_inline_sheet(CssDocumentStyle *d,AsterNode *node,NodeStyle *data,AsterStringView text,bool matching)
{return load(d,node,data,text,matching,true);}
void css_link_sweep(CssDocumentStyle *d)
{
    for(AsterNode *n=d->document->nodes;n;n=n->all_next){NodeStyle *data=n->style_data;
        if(data && data->linked && data->linked->seen!=d->source_generation)css_link_forget(d,data);}
}
bool css_link_pending(const CssDocumentStyle *d,bool blocking_only)
{
    if(!d || !d->pending_sheets)return false;
    if(!blocking_only)return true;
    for(AsterNode *n=d->document->nodes;n;n=n->all_next){NodeStyle *data=n->style_data;
        if(n->parser_stylesheet && data && data->linked && data->linked->request && data->linked->matching)return true;}
    return false;
}
bool css_document_resources_pending(const AsterDocument *d,bool blocking_only)
{return d && css_link_pending(d->style,blocking_only);}
void css_document_resources_cancel(AsterDocument *doc)
{
    CssDocumentStyle *d=doc?doc->style:NULL;if(!d)return;
    for(AsterNode *n=doc->nodes;n;n=n->all_next){NodeStyle *data=n->style_data;CssLinkedSheet *link=data?data->linked:NULL;
        if(link && link->request){CssSheetRequest *r=link->request;link->request=NULL;link->status=ASTER_CANCELLED;release_request(r);}}
    d->dirty=true;d->source_revision=0;
}
