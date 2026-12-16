/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "image.h"
#include "edit.h"
#include "image_candidates.h"
#include <math.h>
#include "image_resource.h"
#include "../resource/resource_internal.h"
typedef struct DomImageRequest {
    AsterNode *node;
    AsterDocument *document;
    DomImageLoad *load;
    DomImageAsset *cached;
    HtmlBuffer url;
    double density;
    uintptr_t dimension_source;
    bool present,executing,cancelled;
} DomImageRequest;
typedef struct DomImage {
    DomImageAsset *current;
    DomImageRequest *request,*adoption;
    HtmlBuffer current_url;
    double density;
    /* A non-owning sibling identity. Always resolve it through the current
     * parent before using it, including after a failed mutation. */
    uintptr_t dimension_source;
    bool available,adopting,adoption_created,broken;
} DomImage;
static void release_request(DomImageRequest *r)
{
    Aster *a=r->document->owner;dom_image_load_release(r->load);dom_image_asset_release(r->cached);
    html_buffer_free(a,&r->url);aster_node_release(r->node);aster_free(a,r);
}
static void cancel(DomImageRequest *r)
{if(!r)return;r->cancelled=true;if(!r->executing)release_request(r);}
static void report(Aster *a,AsterStatus status)
{if(a->task_error==ASTER_OK&&status!=ASTER_OK&&status!=ASTER_INVALID)a->task_error=status;}
static void finish(DomImageLoad *load,AsterStatus status,void *context)
{
    DomImageRequest *r=context;AsterNode *n=r->node;AsterDocument *d=r->document;Aster *a=d->owner;DomImage *image=n->image;r->executing=true;
    DomImageAsset *asset=dom_image_load_asset(load);
    if(asset){status=dom_image_asset_retain(asset);if(status!=ASTER_OK){asset=NULL;report(a,status);}}
    bool pixels_changed=image->current!=asset || image->density!=r->density;
    image->density=r->density;
    dom_image_asset_release(image->current);image->current=asset;image->available=true;image->broken=r->present&&status!=ASTER_OK;
    html_buffer_free(a,&image->current_url);image->current_url=r->url;r->url=(HtmlBuffer){0};
    if(pixels_changed && d->view_image_changed)d->view_image_changed(d->view,n);
    if(!dom_is(n,"video") && d->script_ui_event&&!a->closed&&(status==ASTER_OK||r->present)){
        DomUIEvent event={.kind=DOM_UI_EVENT,.timestamp_ns=aster_now_ns(a)};
        report(a,d->script_ui_event(d->script,n,status==ASTER_OK?"load":"error",&event,NULL));
    }
    /* Event code may replace src or adopt the node. The shared loader keeps
     * this callback frame alive until it has settled the document blocker. */
    if(n->image&&n->image->request==r)n->image->request=NULL;
    dom_binding_changed(n);release_request(r);
}
static bool mime_is(AsterStringView value,const char *type)
{
    if(value.length!=strlen(type))return false;
    for(size_t i=0;i<value.length;++i)
        if(html_lower((unsigned char)value.data[i])!=(unsigned char)type[i])return false;
    return true;
}
static bool supported_type(AsterNode *source)
{
    bool present;
    AsterStringView value=dom_control_attr(source,"type",&present);
    if(!present || !value.length)return true;
    while(value.length && html_space((unsigned char)*value.data)){++value.data;--value.length;}
    const char *params=memchr(value.data,';',value.length);
    if(params)value.length=(size_t)(params-value.data);
    while(value.length && html_space((unsigned char)value.data[value.length-1]))--value.length;
    return mime_is(value,"image/png") || mime_is(value,"image/jpeg")
#if SVG_ENABLE && XML_ENABLE
        || mime_is(value,"image/svg+xml")
#endif
#if ASTER_WEBP_ENABLE
        || mime_is(value,"image/webp")
#endif
        ;
}
typedef struct {
    DomImageCandidate candidate;
    uintptr_t dimension_source;
    bool present;
} Selection;
static AsterStatus select_source(AsterNode *img,AsterDocument *d,bool keep_parent,Selection *choice)
{
    AsterStringView src=dom_control_attr(img,dom_is(img,"video")?"poster":"src",&choice->present);
    choice->candidate=(DomImageCandidate){src,1};
    choice->dimension_source=0;
    if(!dom_is(img,"img"))return ASTER_OK;
    bool picture=keep_parent && dom_is(img->parent,"picture");
    AsterStringView img_set=dom_control_attr(img,"srcset",NULL);
    if(!picture && !img_set.length)return ASTER_OK;
    d->has_responsive_images=true;
    AsterStringView img_sizes=dom_control_attr(img,"sizes",NULL);
    double ratio=d->image_device_scale;
    if(!(ratio>0))ratio=d->owner->config.platform.device_pixel_ratio;
    if(!(ratio>0))ratio=1;
    for(AsterNode *s=picture?img->parent->first:img;s;s=s->next){
        bool own=s==img;
        if(!own && (!dom_is(s,"source") || !supported_type(s)))continue;
        AsterStringView set=own?img_set:dom_control_attr(s,"srcset",NULL);
        if(!set.length){if(own)break;continue;}
        AsterStringView sizes=img_sizes,media={0};
        if(!own){
            bool present;
            AsterStringView specified=dom_control_attr(s,"sizes",&present);
            if(present)sizes=specified;
            media=dom_control_attr(s,"media",NULL);
        }
        double slot=d->image_viewport_width;
        if(media.length || sizes.length){
            bool matches=!media.length;
            if(d->image_environment){
                AsterStatus st=d->image_environment(d->style,media,sizes,&matches,&slot);
                if(st!=ASTER_OK)return st;
            }
            if(!matches)continue;
        }
        DomImageCandidate candidate;
        AsterStatus st=dom_image_candidates(d->owner,set,own?src:(AsterStringView){0},slot,ratio,&candidate);
        if(st!=ASTER_OK)return st;
        if(candidate.url.length){
            choice->candidate=candidate;
            choice->present=true;
            if(!own){
                bool w,h;
                dom_control_attr(s,"width",&w);dom_control_attr(s,"height",&h);
                if(w || h)choice->dimension_source=(uintptr_t)s;
            }
            break;
        }
        if(own)break;
    }
    return ASTER_OK;
}
static AsterStatus prepare(AsterNode *n,AsterDocument *d,const Selection *choice,DomImageRequest **out)
{
    *out=NULL;if(d->script_created||d->inert_template)return ASTER_OK;
    bool present=choice->present;AsterStringView src=choice->candidate.url;
    if(!present&&(!n->image||(!n->image->current&&!n->image->request)))return ASTER_OK;
    DomImageRequest *r=aster_allocate(d->owner,sizeof(*r));if(!r)return ASTER_NOMEM;
    *r=(DomImageRequest){.node=n,.document=d,.present=present,.density=choice->candidate.density,.dimension_source=choice->dimension_source};AsterStatus status=aster_node_retain(n);
    if(status!=ASTER_OK){aster_free(d->owner,r);return status;}
    bool has_cors=false;
    AsterStringView cors=dom_control_attr(n,"crossorigin",&has_cors);
    bool cors_credentials=has_cors && mime_is(cors,"use-credentials");
    bool anonymous=has_cors && !cors_credentials;
    AsterStringView ref_attr=dom_control_attr(n,"referrerpolicy",NULL);
    DomImageOptions options={.url=src,.referrer_policy=resource_referrer_policy(ref_attr.data,ref_attr.length),
        .block_document_load=!dom_is(n,"video"),.anonymous=anonymous,.cors_credentials=cors_credentials};
    status=dom_image_load_create(d,&options,finish,r,&r->load);
    if(status==ASTER_OK){AsterStringView url=dom_image_load_url(r->load);
        if(!html_buffer_append(d->owner,&r->url,url.data,url.length))status=ASTER_NOMEM;}
    if(status==ASTER_OK){DomImageAsset *asset=dom_image_load_asset(r->load);
        if(asset){status=dom_image_asset_retain(asset);if(status==ASTER_OK)r->cached=asset;}}
    if(status!=ASTER_OK){release_request(r);return status;}*out=r;return ASTER_OK;
}
static void install(AsterNode *n,DomImageRequest *r)
{
    dom_binding_changed(n);
    DomImage *image=n->image;cancel(image->request);image->request=r;image->available=r&&r->cached;image->broken=false;
    if(r&&r->cached){image->density=r->density;dom_image_asset_release(image->current);image->current=r->cached;r->cached=NULL;}
}
bool dom_image_input(const AsterNode *n)
{return dom_is(n,"input") && dom_input_type(n)==DOM_INPUT_IMAGE;}

static bool same_url(const HtmlBuffer *a,const HtmlBuffer *b)
{
    return a->length==b->length && (!a->length || !memcmp(a->data,b->data,a->length));
}
typedef struct {
    AsterNode *node;
    DomImage *image;
    DomImageRequest *request;
    uintptr_t dimension_source;
} ImageUpdate;

static AsterStatus stage(AsterNode *n,ImageUpdate *update)
{
    *update=(ImageUpdate){.node=n};
    AsterDocument *d=n->document;
    if(d->destroying || d->owner->closed)return ASTER_OK;
    Selection choice;
    AsterStatus st=select_source(n,d,true,&choice);
    if(st!=ASTER_OK || (!choice.present && !n->image))return st;
    update->dimension_source=choice.dimension_source;
    update->image=n->image;
    if(!update->image){
        update->image=aster_allocate(d->owner,sizeof(*update->image));
        if(!update->image)return ASTER_NOMEM;
        *update->image=(DomImage){0};
    }
    return prepare(n,d,&choice,&update->request);
}
static void discard(ImageUpdate *update)
{
    cancel(update->request);
    if(!update->node->image)aster_free(update->node->document->owner,update->image);
}
static void apply(ImageUpdate *update,bool force)
{
    AsterNode *n=update->node;
    AsterDocument *d=n->document;
    DomImage *image=update->image;
    DomImageRequest *next=update->request;
    if(!image)return;
    n->image=image;
    if(image->dimension_source!=update->dimension_source){
        image->dimension_source=update->dimension_source;
        dom_attribute_changed(n,"width");
    }
    if(!force && next && next->url.length){
        if(image->request && same_url(&image->request->url,&next->url)){
            image->request->density=next->density;
            cancel(next);return;
        }
        if(!image->request && image->current && same_url(&image->current_url,&next->url)){
            bool changed=image->density!=next->density;
            image->density=next->density;cancel(next);
            if(changed && d->view_image_changed)d->view_image_changed(d->view,n);
            return;
        }
    }
    bool pixels_changed=next && next->cached && (next->cached!=image->current || next->density!=image->density);
    install(n,next);
    if(pixels_changed && d->view_image_changed)d->view_image_changed(d->view,n);
}
static AsterStatus refresh(AsterNode *n,bool force)
{
    ImageUpdate update;
    AsterStatus st=stage(n,&update);
    if(st==ASTER_OK)apply(&update,force);else discard(&update);
    return st;
}
void dom_image_siblings(AsterNode *parent,AsterNode *from)
{
    for(AsterNode *n=from;n;n=parent?n->next:NULL)
        if(dom_is(n,"img") && (!n->image || !n->image->adopting))report(n->document->owner,refresh(n,false));
}
void dom_image_environment_changed(AsterDocument *d,double width,double dpr)
{
    d->image_viewport_width=width;d->image_device_scale=dpr;
    if(!d->has_responsive_images || d->destroying)return;
    for(AsterNode *n=d->nodes;n;n=n->all_next)
        if(dom_is(n,"img") && (dom_is(n->parent,"picture") || dom_control_attr(n,"srcset",NULL).length))
            report(d->owner,refresh(n,false));
}
AsterNode *dom_image_dimensions(AsterNode *img)
{
    if(img->image && img->image->dimension_source && dom_is(img->parent,"picture"))
        for(AsterNode *s=img->prev;s;s=s->prev)
            if((uintptr_t)s==img->image->dimension_source)return s;
    return img;
}
/* An attribute setter can roll back on allocation failure. Stage all
 * consumers before committing any, with no array allocation for one img. */
static AsterStatus source_changed(AsterNode *source,const char *attribute,bool dimension)
{
    size_t count=0;
    for(AsterNode *n=source->next;n;n=n->next)if(dom_is(n,"img"))++count;
    if(!count)return ASTER_OK;
    if(count>SIZE_MAX/sizeof(ImageUpdate))return ASTER_LIMIT;
    Aster *a=source->document->owner;
    ImageUpdate single,*updates=count==1?&single:aster_allocate(a,count*sizeof(*updates));
    if(!updates)return ASTER_NOMEM;
    AsterStatus st=ASTER_OK;
    size_t used=0;
    for(AsterNode *n=source->next;st==ASTER_OK && n;n=n->next)
        if(dom_is(n,"img"))st=stage(n,&updates[used++]);
    for(size_t i=0;i<used;++i){
        if(st!=ASTER_OK){discard(&updates[i]);continue;}
        apply(&updates[i],false);
        if(dimension && dom_image_dimensions(updates[i].node)==source)
            dom_attribute_changed(updates[i].node,attribute);
    }
    if(count>1)aster_free(a,updates);
    return st;
}
AsterStatus dom_image_attribute(AsterNode *n,AsterNamespace ns,const char *name,bool was_image_input)
{
    if(ns!=ASTER_NS_NONE)return ASTER_OK;
    if(dom_is(n,"source") && dom_is(n->parent,"picture")){
        bool dimension=!strcmp(name,"width") || !strcmp(name,"height");
        if(dimension || !strcmp(name,"media") || !strcmp(name,"type") || !strcmp(name,"srcset") || !strcmp(name,"sizes"))
            return source_changed(n,name,dimension);
        return ASTER_OK;
    }
    if(dom_is(n,"input")){
        if(!strcmp(name,"type")){
            if(dom_image_input(n)==was_image_input)return ASTER_OK;
            if(!dom_image_input(n)){dom_image_destroy(n);return ASTER_OK;}
        }else if(strcmp(name,"src") || !dom_image_input(n))return ASTER_OK;
    }else if(dom_is(n,"video")){
        if(strcmp(name,"poster") && strcmp(name,"crossorigin"))return ASTER_OK;
    }else if(!dom_is(n,"img") || (strcmp(name,"src") && strcmp(name,"srcset") && strcmp(name,"sizes") && strcmp(name,"crossorigin") && strcmp(name,"referrerpolicy")))return ASTER_OK;
    return refresh(n,!strcmp(name,"src") || !strcmp(name,"poster") || !strcmp(name,"crossorigin") || !strcmp(name,"referrerpolicy"));
}
void dom_image_destroy(AsterNode *n)
{
    DomImage *image=n->image;if(!image)return;
    cancel(image->request);cancel(image->adoption);dom_image_asset_release(image->current);
    html_buffer_free(n->document->owner,&image->current_url);aster_free(n->document->owner,image);n->image=NULL;
}
AsterStatus dom_image_adopt(AsterNode *n,AsterDocument *destination,unsigned phase,bool keep_parent)
{
    DomImage *image=n->image;
    if(phase==0){
        if(!image && !(keep_parent && dom_is(n,"img") && dom_is(n->parent,"picture")))return ASTER_OK;
        Selection choice;
        AsterStatus st=select_source(n,destination,keep_parent,&choice);
        if(st!=ASTER_OK || (!image && !choice.present))return st;
        if(!image){
            image=aster_allocate(destination->owner,sizeof(*image));
            if(!image)return ASTER_NOMEM;
            *image=(DomImage){.adoption_created=true};n->image=image;
        }
        st=prepare(n,destination,&choice,&image->adoption);
        image->adopting=st==ASTER_OK;
        return st;
    }
    if(!image)return ASTER_OK;
    if(phase==2){
        cancel(image->adoption);image->adoption=NULL;image->adopting=false;
        if(image->adoption_created){aster_free(n->document->owner,image);n->image=NULL;}
        return ASTER_OK;
    }
    if(!image->adopting)return ASTER_OK;
    dom_image_asset_release(image->current);image->current=NULL;
    html_buffer_free(n->document->owner,&image->current_url);
    image->dimension_source=image->adoption?image->adoption->dimension_source:0;
    install(n,image->adoption);image->adoption=NULL;image->adopting=image->adoption_created=false;
    return ASTER_OK;
}
bool dom_image_active(const AsterNode *n)
{return n->image && (n->image->request || n->image->adoption);}
AsterBitmap *dom_image_bitmap(const AsterNode *n)
{return n && n->image && n->image->current?dom_image_asset_bitmap(n->image->current):NULL;}
AsterBitmap *dom_image_ensure_resolution(const AsterNode *n,uint32_t need_w,uint32_t need_h)
{return n && n->image && n->image->current?dom_image_asset_ensure_resolution(n->image->current,need_w,need_h):NULL;}
#if SVG_ENABLE && XML_ENABLE
AsterDocument *dom_image_vector(const AsterNode *n)
{return n && n->image && n->image->current?dom_image_asset_vector(n->image->current):NULL;}
#endif
bool dom_image_has_content(const AsterNode *n)
{return n && n->image && n->image->current;}
double dom_image_css_length(const AsterNode *n,double pixels)
{
    if(!n || !n->image || !n->image->current || !(pixels>0))return pixels;
    /* A valid 0x descriptor denotes an unbounded CSS size. Saturate before
     * layout or WebIDL conversion, matching the engines' 26.6 extent. */
    double limit=INT32_MAX/64;
    double density=n->image->density;
    return density>0?fmin(limit,pixels/density):limit;
}
bool dom_image_broken(const AsterNode *n)
{return n && n->image && n->image->broken;}
AsterStringView dom_image_source(const AsterNode *n)
{
    if(!n || !n->image)return (AsterStringView){"",0};
    const DomImage *image=n->image;
    /* Decoded cache hits become available immediately. The load event and
     * ownership transfer of the URL buffer still run at the normal task. */
    const HtmlBuffer *url=image->available && image->request && !image->request->executing?
        &image->request->url:&image->current_url;
    return (AsterStringView){html_string(url),url->length};
}
bool dom_image_complete(const AsterNode *n)
{
    if(!n || n->document->script_created || n->document->inert_template)return true;AsterStringView src=dom_control_attr(n,"src",NULL);
    if(n->image && n->image->request && n->image->request->url.length)return n->image->available;
    return !src.length || (n->image && n->image->available);
}
