/* Aster | Isolated CPU group backing | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../graphics/gfx_internal.h"
#include <math.h>

/* An already isolated opacity group can reuse premultiplied pixels at device
 * resolution. The retained draw list stays authoritative for paint order,
 * clips, mutations and hit testing. Only substitute the backing during draw. */
struct ViewGroupBacking {
    ViewGroupBacking *next;
    AsterDrawNode *group,*picture,*first,*last;
    uint32_t node;
    size_t bytes;
    unsigned kind;
    bool used,partial,selected,final_commit,has_clip_region;
    AsterBounds patch;
    AsterImage *image;
    uint64_t revision,path_epoch;
};
static bool integer_translation(AsterTransform t,double ratio)
{
    return t.a==1 && t.b==0 && t.c==0 && t.d==1 && trunc(t.e*ratio)==t.e*ratio && trunc(t.f*ratio)==t.f*ratio;
}
static bool chain_eligible(AsterView *v,AsterDrawNode *group)
{
    if(group->graphics!=v->graphics || group->clip || group->clip_region)return false;
    for(AsterDrawNode *p=group;p;p=p->parent){
        /* Ancestor antialiased masks can affect each individual paint. */
        if(p->clip_region || p->clip)return false;
        if(p==aster_graphics_root(v->graphics)){
            AsterTransform t=p->transform;
            if(t.a!=(float)v->pixel_ratio || t.d!=t.a || t.b || t.c || t.e || t.f)return false;
        }else if(!integer_translation(p->transform,v->pixel_ratio))return false;
    }
    return true;
}
static bool eligible(AsterView *v,AsterDrawNode *group,uint32_t index,unsigned kind)
{
    if(kind!=1 && kind!=2)return false;
    CssMotionMask motion=v->nodes[index].style->animation_active;
    if(kind==2){
        if(!(motion&1) || !group->opacity || group->opacity==255)return false;
        /* When transform is animating simultaneously on the same element, the
         * backing's content_revision misses every frame; let HW opacity-group
         * composite handle it without wasting per-frame offscreen captures. */
        if(motion&2)return false;
    }
    else if(kind!=1 || !(motion&2) || group->opacity!=255)return false;
    return chain_eligible(v,group);
}
static bool final_commit_eligible(AsterView *v,AsterDrawNode *group,uint32_t index,unsigned kind)
{
    if(kind!=2 || group->opacity!=255)return false;
    CssMotionMask motion=v->nodes[index].style->animation_active;
    if((motion&1) || (motion&2))return false;
    return chain_eligible(v,group);
}
/* Flattening an unisolated subtree could change how translucent paints blend
 * with the backdrop. Promote integer motion only when the first actual paint
 * is an opaque device-aligned rectangle underneath every subsequent paint. */
static bool opaque_base(AsterDrawNode *group,AsterBounds bounds,double ratio)
{
    const AsterTransform identity=ASTER_TRANSFORM_IDENTITY;
    AsterDrawNode *n=group->first;
    while(n && n->kind==ASTER_NODE_GROUP){
        if(n->clip || n->clip_region || n->opacity!=255 ||
           memcmp(&n->transform,&identity,sizeof(AsterTransform)))return false;
        n=n->first;
    }
    if(!n || n->kind!=ASTER_NODE_PATH || n->style.fill.kind!=ASTER_BRUSH_SOLID ||
       n->style.fill.color.a!=255 || n->style.stroke.kind!=ASTER_BRUSH_NONE || n->clip || n->clip_region ||
       n->opacity!=255 || memcmp(&n->transform,&identity,sizeof(AsterTransform)))return false;
    if(trunc(bounds.x1*ratio)!=bounds.x1*ratio || trunc(bounds.y1*ratio)!=bounds.y1*ratio ||
       trunc(bounds.x2*ratio)!=bounds.x2*ratio || trunc(bounds.y2*ratio)!=bounds.y2*ratio)return false;
    AsterPathCommand rect[10];double radii[4][2]={{0}};
    size_t count=view_round_rect(rect,bounds.x1,bounds.y1,bounds.x2-bounds.x1,bounds.y2-bounds.y1,radii);
    if(n->path->count!=count)return false;
    for(size_t i=0;i<count;++i){
        const AsterPathCommand *cmd=n->path->commands+i;
        unsigned coords=rect[i].op==ASTER_CUBIC?6:rect[i].op==ASTER_CLOSE?0:2;
        if(cmd->op!=rect[i].op || memcmp(cmd->p,rect[i].p,coords*sizeof(*cmd->p)))return false;
    }
    return true;
}
/* Scene topology is stable between rebuilds. For a fixed list, individual
 * revisions only increase. Include borrowed paths/images; a pure change to
 * the owning group's opacity or translation is intentionally excluded. */
static uint64_t content_revision(AsterDrawNode *group,unsigned *leaves,bool *has_clip_region)
{
    uint64_t sum=0;
    if(has_clip_region)*has_clip_region=false;
    for(AsterDrawNode *n=group->first;n;){
        sum+=n->revision;
        if(n->image)sum+=n->image->revision;
        if(n->path)sum+=n->path->revision;
        if(n->clip)sum+=n->clip->revision;
        if(n->clip_region && has_clip_region)*has_clip_region=true;
        if(n->kind!=ASTER_NODE_GROUP)++*leaves;
        if(n->first){n=n->first;continue;}
        while(n!=group && !n->next)n=n->parent;
        if(n==group)break;
        n=n->next;
    }
    return sum;
}
static void drop(ViewCompositor *c,ViewGroupBacking **slot)
{
    ViewGroupBacking *b=*slot;*slot=b->next;c->group_bytes-=b->bytes;
    aster_draw_destroy_detached(b->picture);aster_image_destroy(b->image);aster_free(c->owner,b);
}
void view_group_forget(ViewCompositor *c)
{
    bool locked=c->locked;c->locked=true;
    while(c->groups)drop(c,&c->groups);
    c->locked=locked;
}
void view_group_finish_frame(ViewCompositor *c)
{
    if(!c || !c->groups)return;
    bool locked=c->locked;c->locked=true;
    for(ViewGroupBacking **slot=&c->groups;*slot;){
        if((*slot)->final_commit)drop(c,slot);
        else slot=&(*slot)->next;
    }
    c->locked=locked;
}
void view_group_remap_nodes(ViewCompositor *c,uint32_t pos,int32_t delta)
{
    for(ViewGroupBacking *b=c->groups;b;b=b->next)if(b->node>=pos)b->node=(uint32_t)((int32_t)b->node+delta);
}
/* Restrict an oversized source to the part requested by this submission.
 * The group and every ancestor were checked for device-integral translation.
 * A patch may replace the original children only if it covers the entire
 * intersection of the current damage and the group's ink. */
static AsterBounds requested_ink(const AsterView *v,AsterDrawNode *group,AsterBounds ink,AsterPixelRect r)
{
    if(!r.width)r=(AsterPixelRect){0,0,v->pixel_width,v->pixel_height};
    double x=0,y=0;
    for(AsterDrawNode *n=group;n;n=n->parent){x+=n->transform.e;y+=n->transform.f;}
    x*=v->pixel_ratio;y*=v->pixel_ratio;
    ink.x1=fmax(ink.x1,r.x-x);ink.y1=fmax(ink.y1,r.y-y);
    ink.x2=fmin(ink.x2,(double)r.x+r.width-x);ink.y2=fmin(ink.y2,(double)r.y+r.height-y);
    ink.valid=ink.valid && ink.x2>ink.x1 && ink.y2>ink.y1;
    return ink;
}
static AsterBounds device_extent(AsterBounds b,double ratio)
{
    /* Reserve >=2px fringe so snapped device coords stay >=2px from buffer
     * edges (Rockchip RGA2 rejects dst/src rect.x==1 or rect.y==1). */
    return (AsterBounds){floor(b.x1*ratio)-2,floor(b.y1*ratio)-2,
        ceil(b.x2*ratio)+2,ceil(b.y2*ratio)+2,b.valid};
}
static bool fits(AsterBounds extent,size_t pixels)
{
    double w=extent.x2-extent.x1,h=extent.y2-extent.y1;
    return extent.valid && w>=1 && h>=1 && w<=INT32_MAX/4 && h<=INT32_MAX &&
        (uint64_t)w*(uint64_t)h<=pixels;
}
static bool covers(AsterBounds outer,AsterBounds inner)
{
    return inner.valid && outer.x1<=inner.x1 && outer.y1<=inner.y1 &&
        outer.x2>=inner.x2 && outer.y2>=inner.y2;
}
static bool has_hw_image_leaf(AsterDrawNode *group)
{
    for (AsterDrawNode *n = group->first; n; ) {
        if (n->kind == ASTER_NODE_IMAGE && n->image &&
            (n->image->hw_surface || (n->image->bitmap && !n->image->hw_import_failed))) {
            return true;
        }
        if (n->first) { n = n->first; continue; }
        while (n != group && !n->next) n = n->parent;
        if (n == group) break;
        n = n->next;
    }
    return false;
}
static bool capture(AsterView *v,const ViewScrollDraw *record,uint64_t revision,bool has_clip_region,AsterPixelRect region)
{
    ViewCompositor *c=&v->compositor;AsterGraphics *g=v->graphics;
    AsterDrawNode *group=record->draw;
    AsterBounds bounds=aster_node_local_bounds(group);
    if(record->kind==1 && !opaque_base(group,bounds,v->pixel_ratio))return false;
    if(!bounds.valid)return false;
    /* The fringe also contains antialiasing on the boundary of the ink.
     * Clamp to viewport bounds when exceeding pixel_width/pixel_height so a
     * full-width pane (1280px) never spills to 1282px past HW max_src_width. */
    AsterBounds extent=device_extent(bounds,v->pixel_ratio);
    bool clamped=false;
    if (extent.valid && (extent.x2 - extent.x1 > (double)v->pixel_width || extent.y2 - extent.y1 > (double)v->pixel_height)) {
        extent = requested_ink(v, group, extent, (AsterPixelRect){0, 0, v->pixel_width, v->pixel_height});
        clamped = true;
    }
    size_t overhead=sizeof(ViewGroupBacking)+sizeof(AsterDrawNode)+sizeof(AsterImage);
    size_t room=c->limit-c->layer_bytes-c->group_bytes;
    if(room<=overhead)return false;
    size_t pixels=(room-overhead)/4;
    bool partial=!fits(extent,pixels);
    if(partial){
        extent=requested_ink(v,group,extent,region);
        if(!fits(extent,pixels))return false;
    }
    partial = partial || clamped;
    double x=extent.x1,y=extent.y1,w=extent.x2-x,h=extent.y2-y;
    if(fabs(x)>0x1p20 || fabs(y)>0x1p20)return false;
    size_t required=(size_t)w*(size_t)h*4+overhead;
    ViewGroupBacking *b=aster_allocate(v->owner,sizeof(*b));if(!b)return false;
    *b=(ViewGroupBacking){.group=group,.node=record->node,.kind=record->kind,
        .bytes=required,.partial=partial,.selected=true,.has_clip_region=has_clip_region,.patch=extent,.revision=revision,.path_epoch=g->path_epoch};
    AsterStatus status=aster_image_create(g,(uint32_t)w,(uint32_t)h,&b->image);
    if(status==ASTER_OK)status=aster_draw_image(g,b->image,&b->picture);
    if(status!=ASTER_OK){aster_image_destroy(b->image);aster_free(v->owner,b);return false;}
    b->next=c->groups;c->groups=b;c->group_bytes+=required;
    size_t used=c->tiles_bytes+c->group_bytes+c->layer_bytes+c->document->idle_image_bytes;
    if(c->stats.peak_bytes<used)c->stats.peak_bytes=used;
    AsterDrawTarget target=g->target;Aster2DSurface *saved_surface=g->target_surface;AsterDrawNode *root=g->root;
    AsterTransform matrix=group->transform;uint8_t opacity=group->opacity;
    aster_graphics_reset_surface(g);
    g->root=group;
    group->transform=(AsterTransform){v->pixel_ratio,0,0,v->pixel_ratio,(float)-x,(float)-y};group->opacity=255;
    uint32_t *staging=NULL;
    if (b->image->hw_surface) {
        bool coherent = g->domain &&
            ((g->domain->acc2d_caps.mem_caps & ASTER_2D_MEM_CACHE_COHERENT) != 0u ||
             (b->image->hw_surface->surface.flags & ASTER_2D_SURFACE_CACHE_COHERENT) != 0u);
        /* Use cached CPU staging only for pure vector/text/CPU-image groups.
         * Groups containing HW-backed images (e.g. high-res JPEGs in CMA) need
         * the HW target so RGA accelerates downscaling instead of CPU-reading CMA. */
        if (!coherent && b->image->hw_surface->surface.vaddr &&
            b->image->hw_surface->surface.stride_bytes == (uint32_t)w * 4u &&
            !has_hw_image_leaf(group)) {
            staging = aster_allocate(v->owner, (size_t)w * (size_t)h * 4u);
        }
        if (staging) {
            g->target_surface = NULL;
            status = aster_graphics_target(g, (AsterDrawTarget){staging, (uint32_t)w, (uint32_t)h, (uint32_t)w});
        } else {
            status = aster_graphics_target_surface(g, &b->image->hw_surface->surface);
        }
    } else {
        g->target_surface = NULL;
        status=aster_graphics_target(g,(AsterDrawTarget){b->image->pixels,(uint32_t)w,(uint32_t)h,(uint32_t)w});
    }
    if(status==ASTER_OK){
        view_paint_cache_prepare(v,(AsterPixelRect){0});
        status=aster_graphics_render(g,(AsterColor){0});
        view_paint_cache_restore(v);
    }
    if (staging) {
        if (status == ASTER_OK) {
            memcpy(b->image->hw_surface->surface.vaddr, staging, (size_t)w * (size_t)h * 4u);
            b->image->hw_surface->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
        }
        aster_free(v->owner, staging);
    }
    aster_graphics_reset_surface(g);g->root=root;g->target=target;g->target_surface=saved_surface;g->target_changed=g->topology_changed=true;
    group->transform=matrix;group->opacity=opacity;
    b->picture->transform=(AsterTransform){1/v->pixel_ratio,0,0,1/v->pixel_ratio,x/v->pixel_ratio,y/v->pixel_ratio};
    b->picture->image_sampling=ASTER_IMAGE_NEAREST;
    if(status!=ASTER_OK){drop(c,&c->groups);return false;}
    ++c->stats.group_captures;return true;
}
static AsterStatus submit(AsterView *v,AsterGraphics *g,AsterPixelRect r)
{
    const AsterColor clear=v->transparent_background?(AsterColor){0,0,0,0}:(AsterColor){255,255,255,255};
    return r.width?aster_graphics_render_region(g,clear,r):aster_graphics_render(g,clear);
}
AsterStatus view_compositor_draw(AsterView *v,AsterPixelRect r)
{
    ViewCompositor *c=&v->compositor;AsterGraphics *g=v->graphics;
    c->locked=true;
    {
        bool lc_handled = false;
        AsterStatus lc_st = view_layer_comp_render(v, r, &lc_handled);
        if (lc_handled) {
            c->locked = false;
            return lc_st;
        }
        if (lc_st == ASTER_NOMEM) view_layer_comp_trim(c);
    }
    if(g->topology_changed)view_group_forget(c);
    unsigned count=0;
    for(ViewGroupBacking **slot=&c->groups;*slot;){
        ViewGroupBacking *b=*slot;unsigned leaves=0;bool hcr=false;
        bool active_ok=eligible(v,b->group,b->node,b->kind);
        bool final_ok=!active_ok && final_commit_eligible(v,b->group,b->node,b->kind);
        if((!active_ok && !final_ok) || (b->has_clip_region && b->path_epoch!=g->path_epoch) ||
           content_revision(b->group,&leaves,&hcr)!=b->revision){drop(c,slot);continue;}
        b->has_clip_region=hcr;
        b->final_commit=final_ok;
        bool previously_selected=b->selected;
        b->selected=true;
        if(b->partial){
            AsterBounds ink=device_extent(aster_node_local_bounds(b->group),v->pixel_ratio);
            b->selected=covers(b->patch,requested_ink(v,b->group,ink,r));
        }
        if(b->selected!=previously_selected)g->topology_changed=true;
        b->used=true;++count;slot=&b->next;
    }
    if(c->limit>=4096 && !v->filters && !v->backdrop_painted && !v->ui){
        for(ViewScrollDraw *record=v->scroll_draws;record && count<8;record=record->next){
            if(!eligible(v,record->draw,record->node,record->kind))continue;
            bool covered=view_layer_overlaps(c,record->draw);
            for(ViewGroupBacking *b=c->groups;b && !covered;b=b->next){
                for(AsterDrawNode *p=record->draw;p;p=p->parent)if(p==b->group){covered=true;break;}
                for(AsterDrawNode *p=b->group;p && !covered;p=p->parent)if(p==record->draw)covered=true;
            }
            if(covered)continue;
            unsigned leaves=0;bool hcr=false;uint64_t version=content_revision(record->draw,&leaves,&hcr);
            if(leaves>=2 && capture(v,record,version,hcr,r))++count;
        }
    }
    for(ViewGroupBacking *b=c->groups;b;b=b->next){
        if(!b->selected)continue;
        b->first=b->group->first;b->last=b->group->last;
        b->group->first=b->group->last=b->picture;b->picture->parent=b->group;
        aster_draw_invalidate_bounds(b->group);
        if(b->used)++c->stats.group_reuses;
    }
    view_layers_prepare(v);
    view_aster_cache_prepare(v,r);
    view_paint_cache_prepare(v,r);
    AsterStatus status=submit(v,g,r);
    view_paint_cache_restore(v);
    view_aster_cache_restore(v);
    view_layers_restore(v);
    for(ViewGroupBacking *b=c->groups;b;b=b->next){
        if(!b->selected)continue;
        b->group->first=b->first;b->group->last=b->last;b->picture->parent=NULL;
        aster_draw_invalidate_bounds(b->group);
    }
    if((c->groups || c->layers || c->paint_first || c->aster_first || c->layer_comp) && status==ASTER_NOMEM){
        view_group_forget(c);view_layers_trim(c);view_paint_cache_clear(c);view_aster_cache_clear(c);view_layer_comp_trim(c);status=submit(v,g,r);
    }
    c->locked=false;return status;
}
