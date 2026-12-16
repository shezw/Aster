/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../resource/resource_internal.h"
#include "image_resource.h"
#include "../image/bitmap_internal.h"
#include "../resource/data_url.h"
#include <stdlib.h>
#if SVG_ENABLE && XML_ENABLE
#include "../svg/document.h"
#endif
struct DomImageAsset {
    DomImageAsset *next,*idle_prev,*idle_next;
    size_t idle_bytes;
    Aster *owner;
    AsterDocument *document;
    AsterBitmap *bitmap;
#if SVG_ENABLE && XML_ENABLE
    AsterDocument *vector;
#endif
    HtmlBuffer url,referrer;
    size_t references;
    AsterStatus status;
    AsterDeferred work;
    AsterResourceLoad *download;
    DomImageLoad *waiting;
    AsterReferrerPolicy referrer_policy;
    bool remote,remote_initiator,invalid_source,css,anonymous,cors_credentials,local_queued;
};
struct DomImageLoad {
    DomImageLoad *next,*waiting_next;
    AsterDocument *document;
    DomImageAsset *asset;
    AsterDeferred delivery;
    DomImageLoaded callback;
    void *context;
    bool pending,dispatching,released;
};
static void report(Aster *a,AsterStatus status)
{if(a->task_error==ASTER_OK&&status!=ASTER_OK&&status!=ASTER_INVALID)a->task_error=status;}
static void settled(DomImageLoad *r)
{
    if(!r->pending)return;r->pending=false;
    --r->document->pending_images;r->document->image_completion_pending=true;
}
static void dispose(DomImageLoad *r)
{
    AsterDocument *d=r->document;aster_deferred_cancel(d->owner,&r->delivery);
    DomImageLoad **p=&d->image_loads;while(*p!=r)p=&(*p)->next;*p=r->next;
    p=&r->asset->waiting;while(*p&&*p!=r)p=&(*p)->waiting_next;if(*p)*p=r->waiting_next;
    settled(r);dom_image_asset_release(r->asset);aster_free(d->owner,r);
}
void dom_image_load_release(DomImageLoad *r)
{if(!r)return;if(r->dispatching)r->released=true;else dispose(r);}
static void deliver(Aster *a,void *context)
{
    DomImageLoad *r=context;AsterDocument *d=r->document;r->dispatching=true;++a->callback_depth;
    DomImageAsset *asset=r->asset;
    /* A bad URL or inline payload breaks this image. Keep the native budget
     * diagnostic for oversized file and network assets. */
    if(asset->status==ASTER_NOMEM || (asset->status==ASTER_LIMIT && !asset->invalid_source &&
       strncmp(html_string(&asset->url),"data:",5)))report(a,asset->status);
    r->callback(r,r->asset->status,r->context);settled(r);
    if(!a->closed&&d->resources_complete)report(a,d->resources_complete(d->script));
    r->dispatching=false;if(r->released)dispose(r);--a->callback_depth;
}
static void complete(DomImageAsset *asset,AsterStatus status)
{
    asset->status=status;DomImageLoad *ordered=NULL;
    while(asset->waiting){DomImageLoad *r=asset->waiting;asset->waiting=r->waiting_next;r->waiting_next=ordered;ordered=r;}
    while(ordered){DomImageLoad *r=ordered;ordered=r->waiting_next;r->waiting_next=NULL;
        (void)aster_defer(asset->document->owner,&r->delivery,deliver,r);}
}
static void unlink_idle(DomImageAsset *asset)
{
    AsterDocument *d=asset->document;
    if(asset->idle_prev)asset->idle_prev->idle_next=asset->idle_next;else d->idle_images=asset->idle_next;
    if(asset->idle_next)asset->idle_next->idle_prev=asset->idle_prev;else d->last_idle_image=asset->idle_prev;
    d->idle_image_bytes-=asset->idle_bytes;
    asset->idle_bytes=0;asset->idle_prev=asset->idle_next=NULL;
}
AsterStatus dom_image_asset_retain(DomImageAsset *asset)
{
    if(!asset)return ASTER_INVALID;
    if(asset->references==SIZE_MAX)return ASTER_LIMIT;
    if(asset->idle_bytes)unlink_idle(asset);
    ++asset->references;return ASTER_OK;
}
static void destroy_asset(DomImageAsset *asset)
{
    AsterDocument *d=asset->document;Aster *a=asset->owner;
    if(d){DomImageAsset **p=&d->images;while(*p!=asset)p=&(*p)->next;*p=asset->next;}
    aster_deferred_cancel(a,&asset->work);aster_resource_load_release(asset->download);
    aster_bitmap_release(asset->bitmap);
#if SVG_ENABLE && XML_ENABLE
    dom_document_destroy(asset->vector);
#endif
    html_buffer_free(a,&asset->url);html_buffer_free(a,&asset->referrer);aster_free(a,asset);
}
void dom_image_cache_trim(AsterDocument *d,size_t remaining)
{
    while(d->idle_image_bytes>remaining){
        DomImageAsset *asset=d->last_idle_image;
        unlink_idle(asset);destroy_asset(asset);
    }
}
void dom_image_asset_release(DomImageAsset *asset)
{
    if(!asset || --asset->references)return;
    AsterDocument *d=asset->document;
    if(d && d->view_cache_image && asset->status==ASTER_OK && asset->bitmap &&
       (!strncmp(html_string(&asset->url),"data:",5) || (!asset->remote && resource_mounted_archive(asset->owner)))){
        AsterImageSize size=aster_bitmap_size(asset->bitmap);
        uint64_t bytes=(uint64_t)size.width*size.height*4+sizeof(*asset)+asset->url.capacity;
        if(bytes<=SIZE_MAX && d->view_cache_image(d->view,(size_t)bytes)){
            asset->idle_bytes=(size_t)bytes;d->idle_image_bytes+=asset->idle_bytes;
            asset->idle_next=d->idle_images;
            if(d->idle_images)d->idle_images->idle_prev=asset;else d->last_idle_image=asset;
            d->idle_images=asset;return;
        }
    }
    destroy_asset(asset);
}
static DomImageAsset *find(AsterDocument *d,const char *url,bool anonymous,bool cors_credentials,AsterReferrerPolicy policy)
{
    /* Failed requests do not poison a future retry. Completed and in-flight
     * resources share identity; fragment/query stay part of that identity. */
    for(DomImageAsset *r=d->images;r;r=r->next)
        if(r->anonymous==anonymous && r->cors_credentials==cors_credentials && r->referrer_policy==policy &&
           (r->status==ASTER_OK||r->status==ASTER_BUSY)&&!strcmp(html_string(&r->url),url))return r;
    return NULL;
}
static uint32_t initial_jpeg_max_dim(void)
{
    static int cached = -1;
    if (cached < 0) {
        const char *env = getenv("ASTER_IMAGE_INITIAL_MAX_DIM");
        if (env && *env) {
            long v = strtol(env, NULL, 10);
            cached = (v <= 0) ? 0 : (v > 8192 ? 8192 : (int)v);
        } else {
            cached = 512;
        }
    }
    return (uint32_t)cached;
}
static AsterStatus decode_scaled(DomImageAsset *asset,const AsterResourceLoadResult *download,uint32_t max_dim)
{
    if(download&&download->status!=ASTER_OK)return download->status;
    Aster *a=asset->document->owner;size_t end=strcspn(html_string(&asset->url),"?#");char saved=asset->url.data[end];asset->url.data[end]=0;
    AsterStatus status=download?aster_bitmap_decode(a,download->data,download->length,&asset->bitmap):aster_bitmap_load_scaled(a,asset->url.data,max_dim,&asset->bitmap);
    asset->url.data[end]=saved;
#if SVG_ENABLE && XML_ENABLE
    if(status==ASTER_CORRUPT&&(!download||svg_document_mime(download->content_type))){
        if(download)status=svg_document_decode(a,download->data,download->length,download->url,&asset->vector);
        else{char *path=aster_allocate(a,end+1);if(!path)status=ASTER_NOMEM;
            else{memcpy(path,html_string(&asset->url),end);path[end]=0;status=svg_document_load(a,path,html_string(&asset->url),&asset->vector);aster_free(a,path);}}
    }
    if(status==ASTER_OK&&download&&asset->vector){const char *fragment=strchr(html_string(&asset->url),'#');
        if(fragment)status=aster_document_set_fragment(asset->vector,fragment+1,strlen(fragment+1));}
#endif
    if(status!=ASTER_OK){aster_bitmap_release(asset->bitmap);asset->bitmap=NULL;
#if SVG_ENABLE && XML_ENABLE
        dom_document_destroy(asset->vector);asset->vector=NULL;
#endif
    }
    return status;
}
static AsterStatus decode(DomImageAsset *asset,const AsterResourceLoadResult *download)
{
    return decode_scaled(asset,download,download?0u:initial_jpeg_max_dim());
}
static void downloaded(Aster *a,const AsterResourceLoadResult *result,void *context)
{
    (void)a;DomImageAsset *asset=context;AsterStatus status=decode(asset,result);
    AsterResourceLoad *download=asset->download;asset->download=NULL;aster_resource_load_release(download);complete(asset,status);
}
enum { IMG_PAR_BATCH_MAX = 32, IMG_PAR_FILE_MAX = 4 * 1024 * 1024 };
typedef struct {
    DomImageAsset *asset;
    unsigned char *raw_bytes;
    size_t raw_len;
    uint32_t *pixels;
    uint32_t w, h, nat_w, nat_h;
    bool downsampled, parallel_ok;
    AsterStatus status;
} ParallelImageItem;
typedef struct {
    ParallelImageItem *items;
    uint32_t max_dim;
} ParallelImageBatch;
static void parallel_image_worker(void *user, uint32_t begin_i, uint32_t end_i, uint32_t worker_id)
{
    (void)worker_id;
    ParallelImageBatch *b = (ParallelImageBatch *)user;
    for (uint32_t i = begin_i; i < end_i; ++i) {
        ParallelImageItem *it = &b->items[i];
        if (!it->parallel_ok || !it->raw_bytes) continue;
        it->status = aster_image_decode_mem_raw(it->raw_bytes, it->raw_len, b->max_dim,
                                                &it->pixels, &it->w, &it->h,
                                                &it->nat_w, &it->nat_h, &it->downsampled);
    }
}
static bool read_local_raw_bytes(Aster *a, DomImageAsset *asset, unsigned char **out_buf, size_t *out_len)
{
    *out_buf = NULL; *out_len = 0;
    size_t end = strcspn(html_string(&asset->url), "?#");
    char saved = asset->url.data[end]; asset->url.data[end] = 0;
    AsterResource *res = NULL;
    AsterStatus st = aster_resource_open(a, asset->url.data, &res);
    asset->url.data[end] = saved;
    if (st != ASTER_OK || !res) return false;
    uint64_t sz = aster_resource_size(res);
    if (!sz || sz > IMG_PAR_FILE_MAX) { aster_resource_close(res); return false; }
    unsigned char *buf = (unsigned char *)aster_allocate(a, (size_t)sz);
    if (!buf) { aster_resource_close(res); return false; }
    size_t total = 0;
    while (total < (size_t)sz) {
        size_t got = 0;
        st = aster_resource_read(res, buf + total, (size_t)sz - total, &got);
        total += got;
        if (st == ASTER_EOF || !got) break;
        if (st != ASTER_OK) { aster_free(a, buf); aster_resource_close(res); return false; }
    }
    aster_resource_close(res);
    if (total < 8 ||
        !((buf[0] == 0xff && buf[1] == 0xd8) || !memcmp(buf, "\x89PNG\r\n\x1a\n", 8))) {
        aster_free(a, buf);
        return false;
    }
    *out_buf = buf;
    *out_len = total;
    return true;
}
static void begin(Aster *a,void *context)
{
    DomImageAsset *asset=context;
    asset->local_queued=false;
    if(!strncmp(html_string(&asset->url),"data:",5)){
        HtmlBuffer bytes={0};AsterStringView type={0};
        AsterResourceLoadResult data={.url=html_string(&asset->url)};
        AsterStatus status=web_data_url_decode(a,data.url,&bytes,&type);
        if(status==ASTER_OK){
            data.content_type=web_mime_is(type,"image/svg+xml")?"image/svg+xml":"";
            data.data=(const unsigned char *)bytes.data;data.length=bytes.length;
            status=data.length?decode(asset,&data):ASTER_CORRUPT;
        }
        html_buffer_free(a,&bytes);
        complete(asset,status);
    }else if(asset->remote){AsterResourceLoadOptions options={.url=html_string(&asset->url),
            .referrer=asset->referrer.length?html_string(&asset->referrer):NULL,
            .referrer_policy=asset->referrer_policy,
            .remote_initiator=asset->remote_initiator};
        AsterStatus status=dom_load_subresource(asset->document,&options,asset->css?"css":"img",downloaded,asset,&asset->download);
        if(status==ASTER_OK && (asset->anonymous || asset->cors_credentials))resource_set_cors(asset->download,asset->cors_credentials);
        if(status!=ASTER_OK)complete(asset,status);
    }else if(aster_parallel_workers(a)>1u && asset->document){
        ParallelImageItem items[IMG_PAR_BATCH_MAX];
        uint32_t count=0;
        memset(&items[count],0,sizeof(items[count]));
        items[count++].asset=asset;
        for(DomImageAsset *other=asset->document->images;other && count<IMG_PAR_BATCH_MAX;other=other->next){
            if(other!=asset && other->local_queued && other->status==ASTER_BUSY && !other->remote){
                other->local_queued=false;
                aster_deferred_cancel(a,&other->work);
                memset(&items[count],0,sizeof(items[count]));
                items[count++].asset=other;
            }
        }
        if(count<2u){
            complete(asset,decode(asset,NULL));
            return;
        }
        uint32_t max_dim=initial_jpeg_max_dim();
        uint32_t par_ready=0;
        for(uint32_t i=0;i<count;++i){
            if(read_local_raw_bytes(a,items[i].asset,&items[i].raw_bytes,&items[i].raw_len)){
                items[i].parallel_ok=true;
                ++par_ready;
            }
        }
        if(par_ready>=2u){
            ParallelImageBatch batch={.items=items,.max_dim=max_dim};
            aster_parallel_for(a,count,1u,parallel_image_worker,&batch);
        }else{
            for(uint32_t i=0;i<count;++i){
                if(items[i].parallel_ok){
                    items[i].status=aster_image_decode_mem_raw(items[i].raw_bytes,items[i].raw_len,max_dim,
                        &items[i].pixels,&items[i].w,&items[i].h,&items[i].nat_w,&items[i].nat_h,&items[i].downsampled);
                }
            }
        }
        for(uint32_t i=0;i<count;++i){
            aster_free(a,items[i].raw_bytes);
            items[i].raw_bytes=NULL;
            DomImageAsset *it=items[i].asset;
            AsterStatus st;
            if(items[i].parallel_ok && items[i].status==ASTER_OK && items[i].pixels){
                st=aster_bitmap_from_raw_pixels(a,items[i].pixels,items[i].w,items[i].h,
                                                items[i].nat_w,items[i].nat_h,items[i].downsampled,&it->bitmap);
                aster_image_free_raw_pixels(items[i].pixels);
                items[i].pixels=NULL;
            }else{
                aster_image_free_raw_pixels(items[i].pixels);
                items[i].pixels=NULL;
                st=decode_scaled(it,NULL,max_dim);
            }
            complete(it,st);
        }
    }else complete(asset,decode(asset,NULL));
}
static bool remote_url(const char *url)
{
    const char *const schemes[]={"http://","https://"};
    for(unsigned k=0;k<2;++k){size_t i=0;while(schemes[k][i]&&url[i]&&html_lower((unsigned char)url[i])==(unsigned char)schemes[k][i])++i;
        if(!schemes[k][i])return true;}return false;
}
static AsterStatus source(AsterDocument *d,const DomImageOptions *options,HtmlBuffer *url,bool *remote,bool *initiator)
{
    *remote=false;
    const char *doc_base=dom_resource_path(d);
    const char *base=options->base?options->base:doc_base;
    *initiator=remote_url(options->base?options->base:doc_base);
    if(!options->url.length)return ASTER_INVALID;
    if(memchr(options->url.data,0,options->url.length))return ASTER_DENIED;
    if(d->script_created||d->inert_template)return ASTER_DENIED;
    AsterStatus inline_status=web_data_url_name(d->owner,options->url,url);
    if(inline_status!=ASTER_NOT_FOUND)return inline_status;
    HtmlBuffer base_buf={0};
    if(!options->base && (d->base_element || d->clone_base)){
        AsterStatus base_st=dom_address_base(d,&base_buf);
        if(base_st!=ASTER_OK)return base_st;
        base=html_string(&base_buf);
    }
    /* Options accept length-delimited strings; callers need no trailing NUL. */
    HtmlBuffer request={0};
    if(!html_buffer_append(d->owner,&request,options->url.data,options->url.length)){html_buffer_free(d->owner,&base_buf);return ASTER_NOMEM;}
    AsterStatus status=dom_resource_name(d->owner,base,html_string(&request),url);
    html_buffer_free(d->owner,&request);html_buffer_free(d->owner,&base_buf);
    if(status!=ASTER_OK)return status;*remote=remote_url(html_string(url));
    const AsterPolicy *policy=&d->owner->config.policy;
    if(*remote){if(!policy->network||!policy->remote_resources)return ASTER_DENIED;
#if !(NET_ENABLE && HTTP_ENABLE)
        return ASTER_UNSUPPORTED;
#endif
    }else if(!policy->local_files||(*initiator&&!policy->remote_to_local))return ASTER_DENIED;
    return ASTER_OK;
}
AsterStatus dom_image_load_create(AsterDocument *d,const DomImageOptions *options,DomImageLoaded callback,void *context,DomImageLoad **out)
{
    if(out)*out=NULL;if(!d||!options||!out||!callback||(!options->url.data&&options->url.length))return ASTER_INVALID;
    Aster *a=d->owner;if(a->closed||d->destroying)return ASTER_CLOSED;
    if(options->block_document_load&&d->pending_images==SIZE_MAX)return ASTER_LIMIT;
    HtmlBuffer url={0};bool remote=false,initiator=false;AsterStatus status=source(d,options,&url,&remote,&initiator);
    if(status==ASTER_NOMEM){html_buffer_free(a,&url);return status;}
    /* Keep the requested spelling on failure, matching img.currentSrc. */
    if(status!=ASTER_OK){html_buffer_clear(&url);if(!html_buffer_append(a,&url,options->url.data,options->url.length)){html_buffer_free(a,&url);return ASTER_NOMEM;}}
    DomImageLoad *r=aster_allocate(a,sizeof(*r));if(!r){html_buffer_free(a,&url);return ASTER_NOMEM;}
    *r=(DomImageLoad){.document=d,.callback=callback,.context=context,.pending=options->block_document_load};
    DomImageAsset *asset=status==ASTER_OK?find(d,html_string(&url),options->anonymous,options->cors_credentials,options->referrer_policy):NULL;bool created=!asset;
    if(asset){AsterStatus st=dom_image_asset_retain(asset);if(st!=ASTER_OK){html_buffer_free(a,&url);aster_free(a,r);return st;}}
    else{HtmlBuffer ref={0};
        if(status==ASTER_OK && remote && options->css && options->base && remote_url(options->base) &&
           !html_buffer_append(a,&ref,options->base,strlen(options->base))){html_buffer_free(a,&url);aster_free(a,r);return ASTER_NOMEM;}
        asset=aster_allocate(a,sizeof(*asset));if(!asset){html_buffer_free(a,&ref);html_buffer_free(a,&url);aster_free(a,r);return ASTER_NOMEM;}
        *asset=(DomImageAsset){.owner=a,.document=d,.references=1,.url=url,.referrer=ref,.invalid_source=status!=ASTER_OK,.status=status==ASTER_OK?ASTER_BUSY:status,.referrer_policy=options->referrer_policy,.remote=remote,.remote_initiator=initiator,.css=options->css,.anonymous=options->anonymous,.cors_credentials=options->cors_credentials,.next=d->images};
        url=(HtmlBuffer){0};d->images=asset;}
    html_buffer_free(a,&url);r->asset=asset;r->next=d->image_loads;d->image_loads=r;if(r->pending)++d->pending_images;
    if(asset->status==ASTER_BUSY){r->waiting_next=asset->waiting;asset->waiting=r;
        if(created){
            if(!asset->remote && strncmp(html_string(&asset->url),"data:",5)!=0)asset->local_queued=true;
            status=aster_defer(a,&asset->work,begin,asset);
        }else status=ASTER_OK;
    }else status=aster_defer(a,&r->delivery,deliver,r);
    if(status!=ASTER_OK){dispose(r);return status;}*out=r;return ASTER_OK;
}
AsterStringView dom_image_load_url(const DomImageLoad *r)
{return r?(AsterStringView){html_string(&r->asset->url),r->asset->url.length}:(AsterStringView){0};}
DomImageAsset *dom_image_load_asset(const DomImageLoad *r)
{return r&&r->asset->status==ASTER_OK?r->asset:NULL;}
AsterBitmap *dom_image_asset_bitmap(const DomImageAsset *asset){return asset?asset->bitmap:NULL;}
AsterBitmap *dom_image_asset_ensure_resolution(DomImageAsset *asset,uint32_t need_w,uint32_t need_h)
{
    if(!asset || !asset->bitmap)return NULL;
    AsterBitmap *b=asset->bitmap;
    if(!b->downsampled || (b->width>=need_w && b->height>=need_h))return b;
    if(asset->remote || !asset->document || !strncmp(html_string(&asset->url),"data:",5))return b;
    uint32_t want=need_w>need_h?need_w:need_h;
    uint32_t nat_max=b->natural_width>b->natural_height?b->natural_width:b->natural_height;
    if(want>=nat_max)want=0;
    size_t end=strcspn(html_string(&asset->url),"?#");
    char saved=asset->url.data[end];asset->url.data[end]=0;
    AsterBitmap *upgraded=NULL;
    AsterStatus st=aster_bitmap_load_scaled(asset->owner,asset->url.data,want,&upgraded);
    asset->url.data[end]=saved;
    if(st==ASTER_OK && upgraded){
        aster_bitmap_release(asset->bitmap);
        asset->bitmap=upgraded;
        return upgraded;
    }
    return b;
}
#if SVG_ENABLE && XML_ENABLE
AsterDocument *dom_image_asset_vector(const DomImageAsset *asset){return asset?asset->vector:NULL;}
#endif
void dom_image_loads_destroy(AsterDocument *d)
{
    while(d->image_loads)dom_image_load_release(d->image_loads);
    dom_image_cache_trim(d,0);
    /* A retained immutable asset can outlive the source document, just like
     * an immutable bitmap held by a draw command. Its cache link is weak. */
    while(d->images){DomImageAsset *asset=d->images;d->images=asset->next;asset->document=NULL;asset->next=NULL;}
}
