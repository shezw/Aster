/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_paint.h"
#include "../css/background_resource.h"
#include "../css/computed_value.h"
#if SVG_ENABLE && XML_ENABLE
#include "../svg/image_style.h"
#endif
typedef struct ViewBackgroundResource {
    struct ViewBackgroundResource *next;
    AsterView *view;
    HtmlBuffer base,url;
    DomImageLoad *load;
    bool used,fresh,anonymous;
} ViewBackgroundResource;
const CssBackgroundList *view_background_list(const CssComputed *style,CssProperty property)
{
    if(!style || !css_background_property(property))return NULL;
    const CssComputedValue *value=css_computed_value(style,property);
    return value->kind==CSS_COMPUTED_BACKGROUND?value->data.background:NULL;
}
bool view_background_images(const CssComputed *style)
{
    const CssBackgroundList *list=view_background_list(style,CSS_BACKGROUND_IMAGE);
    if(list && list->images)for(size_t i=0;i<list->images->count;++i)
        if(list->images->items[i].has_url || list->images->items[i].gradient)return true;
    return false;
}
static bool equal(const HtmlBuffer *a,const HtmlBuffer *b)
{return a->length==b->length && (!a->length || !memcmp(a->data,b->data,a->length));}
static ViewBackgroundResource *find(const AsterView *v,const CssBackgroundImages *images,size_t layer)
{
    for(ViewBackgroundResource *r=v->background_resources;r;r=r->next){
        /* Keep initiator provenance in the key: an already loaded local URL
         * must never let a remote stylesheet bypass its policy check. */
        if(r->anonymous==images->mask_source && equal(&r->base,&images->base) && equal(&r->url,&images->items[layer].url))return r;
    }
    return NULL;
}
static void completed(DomImageLoad *load,AsterStatus status,void *opaque)
{
    (void)load;(void)status;ViewBackgroundResource *r=opaque;
    AsterView *v=r->view;
    v->paint_dirty=true;
    for(size_t i=1;i<v->count && !v->damage_all;++i){
        ViewNode *n=v->nodes+i;
        if(!n->laid_out || n->kind==VIEW_TEXT)continue;
        const CssBackgroundList *list=view_background_list(n->style,r->anonymous?CSS_MASK_IMAGE:CSS_BACKGROUND_IMAGE);
        if(!list || !list->images)continue;
        for(size_t layer=0;layer<list->images->count;++layer){
            const CssBackgroundImage *image=list->images->items+layer;
            if(!image->has_url || !equal(&r->base,&list->images->base) || !equal(&r->url,&image->url))continue;
            if(!n->pseudo && dom_name_in(n->node,"body html"))view_damage_reason(v,"canvas-background");
            else view_damage_box(v,(uint32_t)i);
            break;
        }
    }
}
static void release(ViewBackgroundResource *r)
{
    Aster *a=r->view->owner;dom_image_load_release(r->load);
    html_buffer_free(a,&r->base);html_buffer_free(a,&r->url);aster_free(a,r);
}
static AsterStatus require(AsterView *v,CssBackgroundImages *images,size_t layer)
{
    /* Local fragment URLs designate an SVG mask element. They never fetch
     * the entire author document as an image. */
    if(images->mask_source && html_string(&images->items[layer].url)[0]=='#')return ASTER_OK;
    ViewBackgroundResource *r=find(v,images,layer);
    if(r){r->used=true;return ASTER_OK;}
    r=aster_allocate(v->owner,sizeof(*r));if(!r)return ASTER_NOMEM;
    *r=(ViewBackgroundResource){.view=v,.used=true,.fresh=true,.anonymous=images->mask_source};
    /* Retain only the resource key, not unrelated gradient/image layers from
     * the first style that happened to request this URL. */
    AsterStatus status=html_buffer_append(v->owner,&r->base,html_string(&images->base),images->base.length) &&
        html_buffer_append(v->owner,&r->url,html_string(&images->items[layer].url),images->items[layer].url.length)?ASTER_OK:ASTER_NOMEM;
    if(status==ASTER_OK)status=css_background_resource_load(v->document,images,layer,completed,r,&r->load);
    if(status!=ASTER_OK){release(r);return status;}
    r->next=v->background_resources;v->background_resources=r;return ASTER_OK;
}
AsterStatus view_background_resources_sync(AsterView *v)
{
    for(ViewBackgroundResource *r=v->background_resources;r;r=r->next)r->used=r->fresh=false;
    AsterStatus status=ASTER_OK;
    for(size_t i=1;i<v->count && status==ASTER_OK;++i){const ViewNode *n=&v->nodes[i];
        if(!n->laid_out || n->kind==VIEW_TEXT)continue;
        const CssProperty sources[]={CSS_BACKGROUND_IMAGE,CSS_MASK_IMAGE};
        for(size_t j=0;j<2 && status==ASTER_OK;++j){
            const CssBackgroundList *list=view_background_list(n->style,sources[j]);
            if(list && list->images)for(size_t layer=0;layer<list->images->count && status==ASTER_OK;++layer)
                if(list->images->items[layer].has_url)status=require(v,list->images,layer);
        }
    }
    /* Creation is transactional with respect to the previous resource set.
     * On OOM remove newly queued consumers, keeping the prior usable frame. */
    ViewBackgroundResource **link=&v->background_resources;
    while(*link){ViewBackgroundResource *r=*link;
        if(status==ASTER_OK?!r->used:r->fresh){*link=r->next;release(r);}
        else {r->fresh=false;link=&r->next;}}
    return status;
}
DomImageAsset *view_background_resource(const AsterView *v,const CssBackgroundImages *images,size_t layer)
{
    if(!images || layer>=images->count || !images->items[layer].has_url)return NULL;
    ViewBackgroundResource *r=find(v,images,layer);return r?dom_image_load_asset(r->load):NULL;
}
#if SVG_ENABLE && XML_ENABLE
AsterStatus view_background_vector_dimensions(const AsterView *v,const CssBackgroundImages *images,size_t layer,CssImageDimensions *out)
{
    ViewBackgroundResource *r=find(v,images,layer);if(!r)return ASTER_INVALID;
    AsterDocument *document=dom_image_asset_vector(dom_image_load_asset(r->load));if(!document)return ASTER_INVALID;
    return svg_image_intrinsic(document,&out->width,&out->height,&out->ratio);
}
#endif
void view_background_resources_clear(AsterView *v)
{
    while(v->background_resources){ViewBackgroundResource *r=v->background_resources;
        v->background_resources=r->next;release(r);}
}
