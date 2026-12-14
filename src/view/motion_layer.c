/* Aster | Retained surfaces for moving CSS stacking contexts | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "layer_content.h"
#include "filter_layer.h"
#include "../css/transition.h"
#include "backdrop.h"
#include "../image/bitmap_internal.h"
#include <math.h>

typedef struct {int x,y,right,bottom;} PixelBox;
typedef struct ViewMotionLayer {
    struct ViewMotionLayer *next;
    AsterNode *owner;
    uint32_t index;
    AsterDrawNode *group,*picture,*first,*last;
    AsterImage *image;
    AsterBitmap *bitmap;
    LayerContent content;
    PixelBox window;
    double scale_x,scale_y;
    bool composed;
    bool shrinking;
} ViewMotionLayer;

static bool empty(PixelBox b){return b.x>=b.right || b.y>=b.bottom;}
static PixelBox intersect(PixelBox a,PixelBox b)
{
    return (PixelBox){a.x>b.x?a.x:b.x,a.y>b.y?a.y:b.y,
        a.right<b.right?a.right:b.right,a.bottom<b.bottom?a.bottom:b.bottom};
}
static size_t pixels(PixelBox b){return empty(b)?0:(size_t)(b.right-b.x)*(b.bottom-b.y);}
static ViewMotionLayer *lookup(const ViewCompositor *c,const AsterNode *n)
{
    for(ViewMotionLayer *l=c->layers;l;l=l->next)if(l->owner==n)return l;
    return NULL;
}
bool view_layer_candidate(AsterView *v,uint32_t index)
{
    ViewNode *n=v->nodes+index;
    if(!index || !view_node_real(n) || !n->transform || v->compositor.limit<65536)return false;
    if(!view_clips(v,index,0) || !view_clips(v,index,1) || view_has_filter(n) || view_has_backdrop(n) ||
       n->transform->a!=1 || n->transform->d!=1 || n->transform->b || n->transform->c)return false;
    /* The opaque rectangular base permits independent rasterization without
     * changing how overlapping translucent children blend with the backdrop. */
    if(view_paint_color(n->style,CSS_BACKGROUND_COLOR).a!=255)return false;
    if(!(n->style->animation_active&CSS_MOTION_TRANSFORM_MASK) && !lookup(&v->compositor,n->node)){
        CssTransitionParameters timing;
        if((!css_transition_match(n->style,CSS_TRANSFORM,&timing) || timing.duration<=0) &&
           (!css_transition_match(n->style,CSS_TRANSLATE,&timing) || timing.duration<=0))return false;
    }
    for(uint32_t i=index+1;i<n->subtree_end;++i){
        const ViewNode *child=&v->nodes[i];
        if(child->style && (view_has_filter(child) || view_has_backdrop(child)))return false;
    }
    for(uint32_t i=index;i!=UINT32_MAX;i=view_effect_parent(v,i)){
        const ViewNode *ancestor=v->nodes+i;
        if(ancestor->style && (view_has_filter(ancestor) || view_has_backdrop(ancestor)))return false;
        if(ancestor->transform && (ancestor->transform->a<=0 || ancestor->transform->d<=0 ||
           ancestor->transform->b || ancestor->transform->c))return false;
        if(view_clips(v,i,0)||view_clips(v,i,1)){
            double radii[4][2];view_corner_radii(ancestor,radii);
            for(unsigned j=0;j<4;j++)if(radii[j][0] && radii[j][1])return false;
        }
        if(!i)break;
    }
    return true;
}
bool view_layer_overlaps(const ViewCompositor *c,const AsterDrawNode *group)
{
    for(const ViewMotionLayer *l=c->layers;l;l=l->next){
        if(!l->group)continue;
        for(const AsterDrawNode *p=group;p;p=p->parent)if(p==l->group)return true;
        for(const AsterDrawNode *p=l->group;p;p=p->parent)if(p==group)return true;
    }
    return false;
}
void view_layer_bind(AsterView *v,uint32_t index,AsterDrawNode *group)
{
    ViewCompositor *c=&v->compositor;AsterNode *owner=v->nodes[index].node;
    bool locked=c->locked;c->locked=true;
    ViewMotionLayer *l=lookup(c,owner);
    if(!l){
        l=aster_allocate(v->owner,sizeof(*l));
        if(l && aster_node_retain(owner)==ASTER_OK){
            *l=(ViewMotionLayer){.next=c->layers,.owner=owner};c->layers=l;
        }else{aster_free(v->owner,l);l=NULL;}
    }
    if(l){l->group=group;l->index=index;}
    c->locked=locked;
}
static void release_picture(ViewMotionLayer *l)
{
    if(l->picture)aster_draw_destroy(l->picture);
    if(l->image)aster_image_destroy(l->image);
    l->picture=NULL;l->image=NULL;
}
static void release_pixels(ViewCompositor *c,ViewMotionLayer *l)
{
    release_picture(l);
    c->layer_bytes-=pixels(l->window)*4;l->window=(PixelBox){0};
    aster_bitmap_release(l->bitmap);l->bitmap=NULL;
}
static void remove_layer(ViewCompositor *c,ViewMotionLayer **slot)
{
    ViewMotionLayer *l=*slot;*slot=l->next;release_pixels(c,l);
    aster_free(c->owner,l->content.marks);aster_node_release(l->owner);aster_free(c->owner,l);
}
void view_layers_unbind(ViewCompositor *c)
{
    for(ViewMotionLayer *l=c->layers;l;l=l->next){release_picture(l);l->group=NULL;}
}
void view_layers_trim(ViewCompositor *c)
{
    for(ViewMotionLayer *l=c->layers;l;l=l->next){
        release_pixels(c,l);aster_free(c->owner,l->content.marks);l->content=(LayerContent){0};
    }
}
void view_layers_clear(ViewCompositor *c){while(c->layers)remove_layer(c,&c->layers);}
static bool motion_node_in_subtree(const AsterNode *node,const AsterNode *root)
{
    for(const AsterNode *p=node;p;p=p->parent?p->parent:dom_shadow_host(p))if(p==root)return true;
    return false;
}
void view_layers_detach_node(ViewCompositor *c,const AsterNode *root)
{
    if(!c || !root || !c->layers)return;
    bool locked=c->locked;c->locked=true;
    for(ViewMotionLayer **slot=&c->layers;*slot;){
        if((*slot)->owner && motion_node_in_subtree((*slot)->owner,root))remove_layer(c,slot);
        else slot=&(*slot)->next;
    }
    c->locked=locked;
}
void view_layers_remap_nodes(ViewCompositor *c,uint32_t pos,int32_t delta)
{
    for(ViewMotionLayer *l=c->layers;l;l=l->next)if(l->index>=pos)l->index=(uint32_t)((int32_t)l->index+delta);
}

static bool replace_window(AsterView *v,ViewMotionLayer *l,PixelBox window,PixelBox kept)
{
    ViewCompositor *c=&v->compositor;
    size_t bytes=pixels(window)*4;
    if(bytes>c->limit-c->group_bytes-(c->layer_bytes-pixels(l->window)*4))return false;
    AsterBitmap *b=aster_allocate(v->owner,sizeof(*b));if(!b)return false;
    *b=(AsterBitmap){.owner=v->owner,.width=window.right-window.x,.height=window.bottom-window.y,.references=1};
    if(!aster_bitmap_alloc_pixels(b,b->width,b->height,1u<<3,false)){aster_bitmap_release(b);return false;}
    if(!empty(kept)){
        for(int y=kept.y;y<kept.bottom;y++)
            memcpy(b->pixels+(size_t)(y-window.y)*b->width+kept.x-window.x,
                   l->bitmap->pixels+(size_t)(y-l->window.y)*l->bitmap->width+kept.x-l->window.x,
                   (size_t)(kept.right-kept.x)*4);
    }
    release_pixels(c,l);
    l->bitmap=b;l->window=window;c->layer_bytes+=bytes;
    size_t used=c->layer_bytes+c->group_bytes+c->tiles_bytes+c->document->idle_image_bytes;
    if(c->stats.peak_bytes<used)c->stats.peak_bytes=used;
    return true;
}
static bool box_for(AsterRect r,double sx,double sy,int fringe,PixelBox *out)
{
    double x=floor(r.x*sx)-fringe,y=floor(r.y*sy)-fringe;
    double right=ceil((r.x+r.width)*sx)+fringe,bottom=ceil((r.y+r.height)*sy)+fringe;
    if(!(x>=-0x1p25 && right<=0x1p25 && y>=-0x1p25 && bottom<=0x1p25))return false;
    *out=(PixelBox){x,y,right,bottom};return true;
}
static bool visible_window(AsterView *v,ViewMotionLayer *l,CssAffine matrix,PixelBox *out)
{
    double sx=matrix.a*v->pixel_ratio,sy=matrix.d*v->pixel_ratio;
    AsterBounds ink=aster_node_local_bounds(l->group);
    PixelBox all,visible;
    /* Reserve >=2px transparent footprint around ink so snapped device coords stay
     * >= 2px from buffer edges (Rockchip RGA2 rejects rect.x==1 or rect.y==1). */
    if(!ink.valid || !box_for((AsterRect){ink.x1,ink.y1,ink.x2-ink.x1,ink.y2-ink.y1},sx,sy,3,&all))return false;
    CssAffine inv;if(!css_affine_inverse(matrix,&inv))return false;
    AsterRect viewport=view_matrix_rect(inv,(AsterRect){0,0,v->width,v->height});
    if(!box_for(viewport,sx,sy,2,&visible))return false;
    /* Quantize the moving window to reduce reallocations on small steps. */
    visible.x=(int)floor(visible.x/32.)*32;visible.y=(int)floor(visible.y/32.)*32;
    visible.right=(int)ceil(visible.right/32.)*32;visible.bottom=(int)ceil(visible.bottom/32.)*32;
    *out=intersect(all,visible);return true;
}
static AsterStatus repaint(AsterView *v,ViewMotionLayer *l,PixelBox box,bool repair)
{
    PixelBox b=intersect(l->window,box);if(empty(b))return ASTER_OK;
    AsterPixelRect rect={b.x-l->window.x,b.y-l->window.y,b.right-b.x,b.bottom-b.y};
    AsterStatus s=aster_graphics_render_region(v->graphics,(AsterColor){0},rect);
    if(s==ASTER_OK){
        v->compositor.stats.layer_raster_pixels+=pixels(b);
        if(repair)v->compositor.stats.layer_repair_pixels+=pixels(b);
    }
    return s;
}
static bool update(AsterView *v,ViewMotionLayer *l)
{
    CssAffine m=view_client_matrix(v,l->index);double sx=m.a*v->pixel_ratio,sy=m.d*v->pixel_ratio;
    if(!(sx>0 && sy>0) || m.b || m.c)return false;
    PixelBox window;
    if(!visible_window(v,l,m,&window))return false;
    if(empty(window)){release_pixels(&v->compositor,l);return false;}
    if((uint64_t)(window.right-window.x)*(unsigned)(window.bottom-window.y)>v->compositor.limit/4)return false;
    LayerChanges changed={0};
    if(!view_layer_changes(v,l->group,&l->content,&changed)){release_pixels(&v->compositor,l);return false;}
    PixelBox kept={0};
    if(l->scale_x==sx && l->scale_y==sy)kept=intersect(window,l->window);
    bool reused=!empty(kept);
    if(!l->bitmap || memcmp(&window,&l->window,sizeof window)){
        if(!replace_window(v,l,window,kept)){release_pixels(&v->compositor,l);return false;}
    }
    l->scale_x=sx;l->scale_y=sy;
    if(!l->picture){
        if(aster_image_from_bitmap(v->graphics,l->bitmap,&l->image)!=ASTER_OK ||
           aster_draw_image(v->graphics,l->image,&l->picture)!=ASTER_OK){release_pixels(&v->compositor,l);return false;}
    }
    AsterStatus status=ASTER_OK;
    if(!reused || memcmp(&window,&kept,sizeof window) || changed.count){
        AsterGraphics *g=v->graphics;AsterDrawTarget original=g->target;Aster2DSurface *saved_surface=g->target_surface;
        AsterDrawNode *root=g->root;AsterTransform transform=l->group->transform;
        g->ops->reset(g);g->root=l->group;l->group->transform=(AsterTransform){sx,0,0,sy,-window.x,-window.y};
        AsterAcc2DOwnedSurface *bm_hw=(AsterAcc2DOwnedSurface *)l->bitmap->hw_surface;
        if(bm_hw) status=aster_graphics_target_surface(g,&bm_hw->surface);
        else status=aster_graphics_target(g,(AsterDrawTarget){l->bitmap->pixels,l->bitmap->width,l->bitmap->height,l->bitmap->width});
        if(status==ASTER_OK && !reused)status=repaint(v,l,window,false);
        if(status==ASTER_OK && reused){
            PixelBox strips[]={{window.x,window.y,window.right,kept.y},{window.x,kept.bottom,window.right,window.bottom},
                {window.x,kept.y,kept.x,kept.bottom},{kept.right,kept.y,window.right,kept.bottom}};
            for(unsigned i=0;i<4 && status==ASTER_OK;i++)status=repaint(v,l,strips[i],false);
            for(unsigned i=0;i<changed.count && status==ASTER_OK;i++){
                PixelBox dirty;
                if(!box_for(changed.rects[i],sx,sy,2,&dirty))dirty=kept;
                status=repaint(v,l,intersect(dirty,kept),true);
            }
        }
        g->ops->reset(g);g->root=root;g->target=original;g->target_surface=saved_surface;g->target_changed=g->topology_changed=true;
        l->group->transform=transform;++l->image->revision;
        if(!bm_hw) aster_bitmap_mark_cpu_dirty(l->bitmap);
        if(status!=ASTER_OK){release_pixels(&v->compositor,l);return false;}
    }
    l->picture->transform=(AsterTransform){1/sx,0,0,1/sy,window.x/sx,window.y/sy};
    if(reused)++v->compositor.stats.layer_reuses;else ++v->compositor.stats.layer_captures;
    return true;
}
void view_layers_prepare(AsterView *v)
{
    ViewCompositor *c=&v->compositor;
    for(ViewMotionLayer **slot=&c->layers;*slot;){
        ViewMotionLayer *l=*slot;
        if(!l->group){remove_layer(c,slot);continue;}
        PixelBox next;
        l->shrinking=l->bitmap && visible_window(v,l,view_client_matrix(v,l->index),&next) &&
            pixels(next)<pixels(l->window);
        slot=&l->next;
    }
    if(v->filters || v->backdrop_painted)return;
    /* Return outgoing coverage first. Otherwise a growing incoming page can
     * transiently lose its useful pixels at every budget crossing. */
    for(unsigned pass=0;pass<2;pass++)for(ViewMotionLayer *l=c->layers;l;l=l->next){
        if(l->shrinking!=(pass==0) || !update(v,l))continue;
        l->first=l->group->first;l->last=l->group->last;
        l->group->first=l->group->last=l->picture;l->picture->parent=l->group;l->composed=true;
        aster_draw_invalidate_bounds(l->group);
        v->graphics->topology_changed=true;
    }
}
void view_layers_restore(AsterView *v)
{
    for(ViewMotionLayer *l=v->compositor.layers;l;l=l->next)if(l->composed){
        l->group->first=l->first;l->group->last=l->last;l->picture->parent=NULL;l->composed=false;
        aster_draw_invalidate_bounds(l->group);
        v->graphics->topology_changed=true;
    }
}
