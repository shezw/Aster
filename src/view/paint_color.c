/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "control.h"
#include "text_shadow.h"
#include "../css/sparse_style.h"
#include "../graphics/gfx_internal.h"
#include "document_selection.h"
#include "../text/visibility.h"
#include <math.h>
struct ViewColorDraw {
    struct ViewColorDraw *next;
    AsterDrawNode *draw;
    uint32_t node;
    CssProperty property;
    int8_t shade;
    bool stroke;
    AsterColor color;
    uint8_t border_mask;
};
struct ViewTextDraw {
    struct ViewTextDraw *next;
    AsterDrawNode *draw;
    AsterImage *image;
    AsterTextLayout *layout;
    ViewParagraph *paragraph;
    uint32_t node;
    float x,y;
    AsterColor color;
    bool owned;
    bool cached;
};

static size_t text_img_cache_budget(const AsterView *v)
{
    if (!v || !v->graphics) return 0u;
    if (!MCU_OPTIMIZE && v->graphics->backend == ASTER_GPU) return 0u;
    if (!MCU_OPTIMIZE &&
        (v->compositor.configured_limit == 0u ||
         aster_budget_tier(v->owner) != ASTER_BUDGET_TIER_DESKTOP) &&
        (!v->graphics->domain || !v->graphics->domain->acc2d_active))
        return 0u;
    size_t mem = aster_memory_stats(v->owner).limit_bytes;
    size_t cap = MCU_OPTIMIZE ? (size_t)160u * 1024u : (size_t)2u * 1024u * 1024u;
    if (!MCU_OPTIMIZE && v->compositor.configured_limit > 0u &&
        v->compositor.configured_limit != ASTER_VIEW_CACHE_AUTO &&
        v->compositor.configured_limit != ASTER_VIEW_CACHE_UNLIMITED &&
        cap > v->compositor.limit / 2u) {
        cap = v->compositor.limit / 2u;
    }
    if (mem > 0 && cap > mem / 16u) cap = mem / 16u;
    return cap >= 8192u ? cap : 0u;
}

static unsigned text_img_cache_max_entries(void)
{
    return MCU_OPTIMIZE ? 36u : 256u;
}

static inline size_t text_img_hash(const AsterTextLayout *layout, uint32_t rgba, size_t buckets)
{
    uint64_t h = ((uint64_t)(uintptr_t)layout >> 4) * UINT64_C(11400714819323198485);
    h ^= (uint64_t)rgba * UINT64_C(2654435761);
    return (size_t)(h ^ (h >> 32)) & (buckets - 1u);
}

static void text_img_unlink(AsterView *v, ViewTextImageEntry *e)
{
    if (e->prev) e->prev->next = e->next; else v->text_img_first = e->next;
    if (e->next) e->next->prev = e->prev; else v->text_img_last = e->prev;
    e->prev = e->next = NULL;
    if (v->text_img_buckets && v->text_img_bucket_count) {
        size_t b = text_img_hash(e->layout, e->rgba, v->text_img_bucket_count);
        for (ViewTextImageEntry **link = &v->text_img_buckets[b]; *link; link = &(*link)->hash_next) {
            if (*link == e) {
                *link = e->hash_next;
                break;
            }
        }
        e->hash_next = NULL;
    }
}

static void text_img_touch(AsterView *v, ViewTextImageEntry *e)
{
    if (v->text_img_first == e) return;
    if (e->prev) e->prev->next = e->next; else v->text_img_first = e->next;
    if (e->next) e->next->prev = e->prev; else v->text_img_last = e->prev;
    e->prev = NULL;
    e->next = v->text_img_first;
    if (v->text_img_first) v->text_img_first->prev = e; else v->text_img_last = e;
    v->text_img_first = e;
}

static void text_img_release_entry(AsterView *v, ViewTextImageEntry *e)
{
    text_img_unlink(v, e);
    if (v->text_img_bytes >= e->bytes) v->text_img_bytes -= e->bytes;
    else v->text_img_bytes = 0;
    if (v->text_img_count) --v->text_img_count;
    if (e->image) {
        e->image->persistent = false;
        if (!e->image->users) (void)aster_image_destroy(e->image);
    }
    if (e->layout) aster_text_layout_destroy(e->layout);
    aster_free(v->owner, e);
}

void view_text_image_cache_clear(AsterView *v)
{
    if (!v) return;
    while (v->text_img_first) text_img_release_entry(v, v->text_img_first);
    if (v->text_img_buckets) {
        aster_free(v->owner, v->text_img_buckets);
        v->text_img_buckets = NULL;
        v->text_img_bucket_count = 0;
    }
}

static inline uint32_t pack_rgba(AsterColor c)
{
    return ((uint32_t)c.a << 24) | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | (uint32_t)c.b;
}

static ViewTextImageEntry *text_img_cache_get(AsterView *v, const AsterTextLayout *layout,
                                              AsterColor color, float scale)
{
    if (!v->text_img_first || !v->text_img_buckets || !v->text_img_bucket_count) return NULL;
    uint32_t rgba = pack_rgba(color);
    size_t b = text_img_hash(layout, rgba, v->text_img_bucket_count);
    for (ViewTextImageEntry *e = v->text_img_buckets[b]; e; e = e->hash_next) {
        if (e->layout == layout && e->rgba == rgba && e->scale == scale &&
            e->image && e->image->graphics == v->graphics) {
            text_img_touch(v, e);
            return e;
        }
    }
    return NULL;
}

static void text_img_cache_put(AsterView *v, AsterTextLayout *layout, AsterImage *image,
                               AsterColor color, float scale, float x, float y)
{
    size_t budget = text_img_cache_budget(v);
    if (!budget || !layout || !image || image->graphics != v->graphics) return;
    size_t bytes = (size_t)image->width * (size_t)image->height * 4u + sizeof(ViewTextImageEntry);
    if (bytes > budget / 2u || bytes > (size_t)256u * 1024u) return;
    if (!v->text_img_buckets) {
        size_t nb = MCU_OPTIMIZE ? 64u : 256u;
        ViewTextImageEntry **bk = (ViewTextImageEntry **)aster_allocate(v->owner, nb * sizeof(*bk));
        if (!bk) return;
        memset(bk, 0, nb * sizeof(*bk));
        v->text_img_buckets = bk;
        v->text_img_bucket_count = nb;
    }
    unsigned max_entries = text_img_cache_max_entries();
    while (v->text_img_last && (v->text_img_bytes + bytes > budget || v->text_img_count >= max_entries)) {
        ViewTextImageEntry *victim = v->text_img_last;
        while (victim && victim->image && victim->image->users > 0) victim = victim->prev;
        if (!victim) victim = v->text_img_last;
        text_img_release_entry(v, victim);
    }
    ViewTextImageEntry *e = (ViewTextImageEntry *)aster_allocate(v->owner, sizeof(*e));
    if (!e) return;
    uint32_t rgba = pack_rgba(color);
    size_t b = text_img_hash(layout, rgba, v->text_img_bucket_count);
    image->persistent = true;
    text_layout_retain(layout);
    *e = (ViewTextImageEntry){
        .prev = NULL, .next = v->text_img_first, .hash_next = v->text_img_buckets[b],
        .layout = layout, .image = image, .rgba = rgba,
        .scale = scale, .x = x, .y = y, .bytes = bytes
    };
    v->text_img_buckets[b] = e;
    if (v->text_img_first) v->text_img_first->prev = e; else v->text_img_last = e;
    v->text_img_first = e;
    v->text_img_bytes += bytes;
    ++v->text_img_count;
}
AsterColor view_paint_color(const CssComputed *s,CssProperty property)
{
    const float *c=css_used_rgba(&s->values[property], (float[4]){0});
    return (AsterColor){(uint8_t)lroundf(c[0]*255),(uint8_t)lroundf(c[1]*255),(uint8_t)lroundf(c[2]*255),(uint8_t)lroundf(c[3]*255)};
}
bool view_paint_color_active(const CssComputed *s,CssProperty property)
{int slot=css_motion_slot(property);return slot>=2 && slot<CSS_MOTION_WIDTH_SLOT && (s->animation_active&(1u<<slot));}
bool view_background_dynamic(const ViewNode *n)
{
    return view_paint_color_active(n->style,CSS_BACKGROUND_COLOR) ||
        (view_node_real(n) && (css_document_background_subject(n->node) || (n->style->animation_inherited&8u)));
}
static bool same(AsterColor a,AsterColor b){return !memcmp(&a,&b,sizeof(a));}
AsterStatus view_paint_bind_fill(AsterView *v,AsterDrawNode *draw,uint32_t node,CssProperty p,uint8_t border_mask)
{
    return view_paint_bind_ink(v,draw,(ViewPaintInk){.node=node,.property=p,.mask=border_mask});
}
AsterStatus view_paint_bind_ink(AsterView *v,AsterDrawNode *draw,ViewPaintInk ink)
{
    uint32_t node=ink.node;CssProperty p=ink.property;uint8_t border_mask=ink.mask;
    const CssComputed *s=v->nodes[node].style;
    bool in_place_prop=!v->filter_root && (p==CSS_BACKGROUND_COLOR || (p>=CSS_BORDER_TOP_COLOR && p<=CSS_BORDER_LEFT_COLOR) || p==CSS_OUTLINE_COLOR);
    if(!in_place_prop && !(p==CSS_BACKGROUND_COLOR && view_background_dynamic(&v->nodes[node])) && (border_mask?!(border_mask&(s->animation_active>>4)):!view_paint_color_active(s,p)))return ASTER_OK;
    ViewColorDraw *r=aster_allocate(v->owner,sizeof(*r));if(!r)return ASTER_NOMEM;
    *r=(ViewColorDraw){.next=v->color_draws,.draw=draw,.node=node,.property=p,.shade=ink.shade,.stroke=ink.stroke,.color=view_paint_color(s,p),.border_mask=border_mask};
    v->color_draws=r;return ASTER_OK;
}
static bool draw_in_subtree(const AsterDrawNode *node,const AsterDrawNode *root)
{
    for(const AsterDrawNode *p=node;p;p=p->parent)if(p==root)return true;
    return false;
}
void view_paint_colors_unlink_draw(AsterView *v,const AsterDrawNode *root)
{
    if(!root)return;
    ViewColorDraw **link=&v->color_draws;
    while(*link){
        ViewColorDraw *r=*link;
        if(draw_in_subtree(r->draw,root)){*link=r->next;aster_free(v->owner,r);}
        else link=&r->next;
    }
}
void view_paint_colors_unlink_range(AsterView *v,uint32_t first,uint32_t end)
{
    ViewColorDraw **clink=&v->color_draws;
    while(*clink){
        ViewColorDraw *r=*clink;
        if(r->node>=first && r->node<end){*clink=r->next;aster_free(v->owner,r);}
        else clink=&r->next;
    }
    ViewTextDraw **tlink=&v->text_draws;
    while(*tlink){
        ViewTextDraw *r=*tlink;
        if(r->node>=first && r->node<end){*tlink=r->next;if(r->owned)aster_text_layout_destroy(r->layout);aster_free(v->owner,r);}
        else tlink=&r->next;
    }
    for(unsigned k=0;k<v->bg_check_count;){
        if(v->bg_check_nodes[k]>=first && v->bg_check_nodes[k]<end)
            v->bg_check_nodes[k]=v->bg_check_nodes[--v->bg_check_count];
        else ++k;
    }
}
void view_paint_colors_remap_nodes(AsterView *v,uint32_t pos,int32_t delta)
{
    for(ViewColorDraw *r=v->color_draws;r;r=r->next)if(r->node>=pos)r->node=(uint32_t)((int32_t)r->node+delta);
    for(ViewTextDraw *r=v->text_draws;r;r=r->next)if(r->node>=pos)r->node=(uint32_t)((int32_t)r->node+delta);
    for(unsigned k=0;k<v->bg_check_count;++k)if(v->bg_check_nodes[k]>=pos)v->bg_check_nodes[k]=(uint32_t)((int32_t)v->bg_check_nodes[k]+delta);
}
void view_paint_colors_clear(AsterView *v)
{
    while(v->color_draws){ViewColorDraw *r=v->color_draws;v->color_draws=r->next;aster_free(v->owner,r);}
    while(v->text_draws){ViewTextDraw *r=v->text_draws;v->text_draws=r->next;if(r->owned)aster_text_layout_destroy(r->layout);aster_free(v->owner,r);}
    aster_free(v->owner,v->text_paints);v->text_paints=NULL;v->text_paint_capacity=0;v->text_paints_dirty=false;v->paint_canvas=UINT32_MAX;v->bg_check_count=0;
}
static AsterStatus ensure_text_paints_cap(AsterView *v,size_t count)
{
    if(count>v->text_paint_capacity){
        if(count>SIZE_MAX/sizeof(*v->text_paints))return ASTER_LIMIT;
        AsterTextPaint *next=aster_reallocate(v->owner,v->text_paints,count*sizeof(*next));if(!next)return ASTER_NOMEM;
        memset(next+v->text_paint_capacity,0,(count-v->text_paint_capacity)*sizeof(*next));
        v->text_paints=next;v->text_paint_capacity=count;
    }
    return ASTER_OK;
}
AsterStatus view_text_paints(AsterView *v,ViewParagraph *p,uint32_t node,bool opaque)
{
    AsterStatus st=ensure_text_paints_cap(v,p->count);
    if(st!=ASTER_OK)return st;
    v->text_paints_dirty=true;
    for(size_t i=0;i<p->count;++i){
        uint32_t index=p->runs[i].node;const CssComputed *s=v->nodes[index].style;double dx,dy;
        view_inline_shift(v,index,p->parent,&dx,&dy);
        AsterColor color=view_paint_color(s,CSS_COLOR);if(opaque)color.a=255;
        if(index!=node || !css_computed_keyword(s,CSS_VISIBILITY,"visible"))color.a=0;
        v->text_paints[i]=(AsterTextPaint){color,(float)dx,(float)dy};
    }
    return ASTER_OK;
}
static AsterStatus view_text_paints_range(AsterView *v,ViewParagraph *p,uint32_t node,bool opaque,size_t r0,size_t r1)
{
    AsterStatus st=ensure_text_paints_cap(v,p->count);
    if(st!=ASTER_OK)return st;
    if(v->text_paints_dirty){
        memset(v->text_paints,0,v->text_paint_capacity*sizeof(*v->text_paints));
        v->text_paints_dirty=false;
    }
    const CssComputed *ns=v->nodes[node].style;
    AsterColor ncolor=view_paint_color(ns,CSS_COLOR);
    if(opaque)ncolor.a=255;
    if(!css_computed_keyword(ns,CSS_VISIBILITY,"visible"))ncolor.a=0;
    double ndx=0,ndy=0;
    view_inline_shift(v,node,p->parent,&ndx,&ndy);
    for(size_t i=r0;i<r1;++i){
        if(p->runs[i].node==node){
            v->text_paints[i]=(AsterTextPaint){ncolor,(float)ndx,(float)ndy};
        }else{
            v->text_paints[i]=(AsterTextPaint){0};
        }
    }
    return ASTER_OK;
}
static void view_text_paints_zero_range(AsterView *v,size_t r0,size_t r1)
{
    if(v->text_paints && r0<r1 && r1<=v->text_paint_capacity){
        memset(v->text_paints+r0,0,(r1-r0)*sizeof(*v->text_paints));
    }
}
static AsterStatus bind_text(AsterView *v,AsterDrawNode *draw,AsterImage *image,AsterTextLayout *layout,ViewParagraph *p,uint32_t node,float x,float y,bool owned,bool cached)
{
    ViewTextDraw *r=aster_allocate(v->owner,sizeof(*r));if(!r)return ASTER_NOMEM;
    *r=(ViewTextDraw){.next=v->text_draws,.draw=draw,.image=image,.layout=layout,.paragraph=p,.node=node,.x=x,.y=y,.color=view_paint_color(v->nodes[node].style,CSS_COLOR),.owned=owned,.cached=cached};
    v->text_draws=r;return ASTER_OK;
}
static AsterStatus image_draw(AsterView *v,AsterDrawNode *parent,AsterImage *image,double x,double y,AsterDrawNode **out_draw)
{
    AsterDrawNode *draw=NULL;AsterStatus status=aster_draw_image(v->graphics,image,&draw);
    if(status==ASTER_OK)status=aster_draw_transform(draw,(AsterTransform){1/v->pixel_ratio,0,0,1/v->pixel_ratio,(float)x,(float)y});
    if(status==ASTER_OK)status=aster_draw_append(parent,draw);
    if(out_draw)*out_draw=(status==ASTER_OK)?draw:NULL;
    return status;
}
/* A raster clip can move with its scrollport, while damage is always
 * measured against the physical target. Follow the same containing-block
 * chain as the retained clip and transform draw groups. */
static uint32_t raster_space(const AsterView *v,uint32_t node)
{
    if(!v->has_raster_ports)return UINT32_MAX;
    if(node && v->nodes[node].raster_port && v->nodes[node].style &&
       v->nodes[node].style->aster.item==ASTER_ITEM_CARD)
        return node;
    for(uint32_t i=view_effect_parent(v,node);i && i!=UINT32_MAX;i=view_effect_parent(v,i))
        if(v->nodes[i].raster_port)return i;
    return UINT32_MAX;
}
void view_raster_clipped(AsterView *v,uint32_t node)
{
    v->paint_clipped=true;
    uint32_t space=raster_space(v,node);
    bool external=true;
    for(uint32_t i=node;i!=UINT32_MAX;i=view_effect_parent(v,i)){
        if(i==space)external=false;
        if(external){
            if(!v->has_raster_ports && v->nodes[i].clip_dependent)break;
            v->nodes[i].clip_dependent=true;
        }else{
            if(v->nodes[i].linear_clip_dependent)break;
            v->nodes[i].linear_clip_dependent=true;
        }
    }
}
static bool visible_clip(const AsterView *v,uint32_t node,uint32_t space,bool fringe,AsterRect *out)
{
    if(v->filter_root)return false; /* Pixels outside the final clip can contribute to a blur. */
    if(space!=UINT32_MAX && node==space)return false; /* Card's own box lives unclipped in card-local space. */
    CssAffine inverse;if(!css_affine_inverse(view_relative_matrix(v,node,space),&inverse))return false;
    /* Prepare a small margin of moving content. Clips inside the scrolling
     * subtree travel with it. The scroller and its outer clips stay fixed. */
    double margin=0;
    if(v->building_overscan)
        for(uint32_t i=view_effect_parent(v,node);i && i!=UINT32_MAX;i=view_effect_parent(v,i))
            if(i==v->overscan_node){margin=v->overscan_pixels;break;}
    double left=0,top=-margin,right=v->width,bottom=v->height+margin;
    if(space!=UINT32_MAX){
        /* The port supplies the outer clip in its own coordinates. */
        left=top=-INFINITY;right=bottom=INFINITY;
    }
    double fixed_margin=0;
    for(uint32_t i=view_effect_parent(v,node);i && i!=UINT32_MAX;i=view_effect_parent(v,i)){
        /* A rotated rectangle's AABB is conservative. Single-axis transformed
         * clips are left to the backend rather than incorrectly tightening. */
        if(i==v->overscan_node)fixed_margin=margin;
        if(view_clips(v,i,0) && view_clips(v,i,1)){
            const ViewNode *n=&v->nodes[i];AsterRect r={n->x+n->box.border[VIEW_LEFT],n->y+n->box.border[VIEW_TOP],
                n->box.content_width+n->box.padding[VIEW_LEFT]+n->box.padding[VIEW_RIGHT],n->box.content_height+n->box.padding[VIEW_TOP]+n->box.padding[VIEW_BOTTOM]};
            r=view_matrix_rect(view_relative_matrix(v,i,space),r);left=fmax(left,r.x);top=fmax(top,r.y-fixed_margin);right=fmin(right,r.x+r.width);bottom=fmin(bottom,r.y+r.height+fixed_margin);
        }
        if(i==space)break;
    }
    if(!isfinite(left) || !isfinite(top) || !isfinite(right) || !isfinite(bottom))return false;
    /* Preflight includes one device pixel around the clip, because separately
     * antialiased shape/clip masks can both cover an edge pixel. Expand before
     * inversion so very small scales do not shrink this safety margin. */
    double pad=fringe?1:0;
    AsterRect r=view_matrix_rect(inverse,(AsterRect){left-pad,top-pad,fmax(0,right-left)+2*pad,fmax(0,bottom-top)+2*pad});
    *out=r;return true;
}
bool view_paint_screen_clip(const AsterView *v,uint32_t node,bool fringe,AsterRect *out)
{
    return visible_clip(v,node,UINT32_MAX,fringe,out);
}
static inline uint32_t fast_effect_parent(const AsterView *v,uint32_t i)
{
    const ViewNode *n=&v->nodes[i];
    if(n->style && n->style->values[CSS_POSITION].keyword<CSS_POSITION_ABSOLUTE)return n->parent;
    return view_effect_parent(v,i);
}
static inline bool fast_node_no_clip(const ViewNode *kn)
{
    if(kn->kind==VIEW_INLINE || kn->kind==VIEW_TEXT)return true;
    if(kn->control || !kn->style)return false;
    return kn->style->values[CSS_OVERFLOW_X].keyword==CSS_OVERFLOW_VISIBLE &&
           kn->style->values[CSS_OVERFLOW_Y].keyword==CSS_OVERFLOW_VISIBLE &&
           kn->style->values[CSS_CONTENT_VISIBILITY].keyword==CSS_CONTENT_VISIBLE &&
           !kn->style->sparse;
}
bool view_paint_visible_clip(const AsterView *v,uint32_t node,bool fringe,AsterRect *out)
{
    if(v->clip_cache && !v->filter_root && !v->has_raster_ports && node < v->count){
        const ViewNode *n=&v->nodes[node];
        if(!n->transform && !n->sticky_slot){
            uint32_t key=fast_effect_parent(v,node);
            for(unsigned hops=0;hops<8 && key && key!=UINT32_MAX;++hops){
                const ViewNode *kn=&v->nodes[key];
                if(kn->transform || kn->sticky_slot || kn->scroll ||
                   (v->building_overscan && key==v->overscan_node))break;
                if(!fast_node_no_clip(kn) && (view_clips(v,key,0) || view_clips(v,key,1)))break;
                key=fast_effect_parent(v,key);
            }
            if(key!=UINT32_MAX){
                size_t slot=((size_t)key*2654435761u ^ (fringe?1u:0u)) & 63u;
                ViewClipCacheEntry *e=&v->clip_cache->entries[slot];
                if(e->valid && e->key==key && e->fringe==(uint8_t)fringe){
                    if(e->has_clip)*out=e->rect;
                    return e->has_clip;
                }
                bool has=visible_clip(v,node,UINT32_MAX,fringe,out);
                e->key=key;e->fringe=(uint8_t)fringe;e->valid=true;e->has_clip=has;
                if(has)e->rect=*out;
                return has;
            }
        }
    }
    return visible_clip(v,node,raster_space(v,node),fringe,out);
}
bool view_paint_text_visible(const AsterView *v,const ViewPaintItem *item)
{
    const ViewParagraph *p=item->paragraph;AsterRect clip;
    if(!view_paint_visible_clip(v,item->node,true,&clip))return true;
    const ViewNode *tn=&v->nodes[item->node];
    double x=0,y=0;
    if(tn->kind==VIEW_TEXT && tn->parent==p->parent){
        /* Direct text child of the paragraph block has no inline ancestor shift. */
    }else if(tn->kind==VIEW_TEXT && tn->parent!=UINT32_MAX && v->nodes[tn->parent].parent==p->parent){
        if(v->nodes[tn->parent].kind==VIEW_INLINE){
            x=v->nodes[tn->parent].relative_x;
            y=v->nodes[tn->parent].relative_y;
        }
    }else{
        view_inline_shift(v,item->node,p->parent,&x,&y);
    }
    AsterRect local=clip;local.x-=p->x+x;local.y-=p->y+y;
    size_t r0=0,r1=p->count;
    if(tn->text_run_first<=tn->text_run_last && tn->text_run_last<p->count){
        r0=tn->text_run_first;r1=(size_t)tn->text_run_last+1u;
    }
    for(size_t i=r0;i<r1;++i)if(p->runs[i].node==item->node){
        if(aster_text_span_may_intersect(p->layout,(uint32_t)i,local))return true;
    }
    if(!tn->style || tn->style->values[CSS_TEXT_SHADOW].kind!=CSS_COMPUTED_SHADOW)return false;
    return view_text_shadow_visible(v,item,clip);
}
static bool span_of_item(void *context,uint32_t span)
{
    const ViewPaintItem *item=context;
    return item->paragraph->runs[span].node==item->node;
}
static bool propagates_decoration(const ViewNode *n)
{
    if(n->kind==VIEW_ATOMIC || !n->style)return false;
    if(css_computed_keyword(n->style,CSS_POSITION,"absolute") ||
       css_computed_keyword(n->style,CSS_POSITION,"fixed") ||
       !css_computed_keyword(n->style,CSS_FLOAT,"none"))return false;
    return true;
}
static size_t collect_decorations(const AsterView *v,uint32_t node,uint32_t out[8])
{
    size_t count=0;
    uint32_t cur=v->nodes[node].kind==VIEW_TEXT?v->nodes[node].parent:node;
    while(cur!=UINT32_MAX && count<8){
        const ViewNode *n=&v->nodes[cur];
        if(n->style && !n->owned_style && css_sparse_value(n->style,CSS_TEXT_DECORATION_LINE)->modifier)
            out[count++]=cur;
        if(!propagates_decoration(n))break;
        cur=n->parent;
    }
    return count;
}
static double decoration_thickness(const CssComputed *style,double font_size)
{
    double v=css_computed_length(style,CSS_TEXT_DECORATION_THICKNESS,font_size,0);
    return isfinite(v)?v:fmax(1.0,floor(font_size/14.0+0.5));
}
static double decoration_underline_offset(const CssComputed *style,double font_size)
{
    double v=css_computed_length(style,CSS_TEXT_UNDERLINE_OFFSET,font_size,0);
    return isfinite(v)?v:fmax(1.0,font_size*0.1);
}
double view_text_decoration_pad(const AsterView *v,uint32_t node)
{
    uint32_t ancestors[8];
    size_t count=collect_decorations(v,node,ancestors);
    if(!count)return 0;
    double pad=ceil(v->nodes[node].style->values[CSS_FONT_SIZE].data.number*0.35)+3.0;
    for(size_t i=0;i<count;++i){
        const CssComputed *style=v->nodes[ancestors[i]].style;
        double font_size=style->values[CSS_FONT_SIZE].data.number;
        double extra=ceil(fabs(decoration_underline_offset(style,font_size))+decoration_thickness(style,font_size))+3.0;
        if(extra>pad)pad=extra;
    }
    return pad;
}
static AsterColor decoration_color(const CssComputed *s)
{
    const CssComputedValue *v=css_sparse_value(s,CSS_TEXT_DECORATION_COLOR);
    if(v->kind==CSS_COMPUTED_CURRENT_COLOR)return view_paint_color(s,CSS_COLOR);
    const float *c=css_used_rgba(v,(float[4]){0});
    return (AsterColor){(uint8_t)lroundf(c[0]*255),(uint8_t)lroundf(c[1]*255),(uint8_t)lroundf(c[2]*255),(uint8_t)lroundf(c[3]*255)};
}
static AsterStatus paint_text_decorations(AsterView *v,const ViewPaintItem *item,AsterDrawNode *parent,bool over_text)
{
    if(!css_computed_keyword(v->nodes[item->node].style,CSS_VISIBILITY,"visible"))return ASTER_OK;
    uint32_t ancestors[8];
    size_t count=collect_decorations(v,item->node,ancestors);
    if(!count)return ASTER_OK;
    ViewParagraph *p=item->paragraph;
    AsterTextLayout *layout=view_ink_layout(p);
    AsterTextMetrics metrics=aster_text_metrics(layout);
    const AsterTextLine *lines=aster_text_lines(layout);
    const AsterGlyph *glyphs=aster_text_glyphs(layout);
    double dx=0,dy=0;
    view_inline_shift(v,item->node,p->parent,&dx,&dy);
    AsterStatus status=ASTER_OK;
    for(size_t a=count;a && status==ASTER_OK;--a){
        uint32_t source=ancestors[a-1];
        const CssComputed *style=v->nodes[source].style;
        unsigned mask=css_sparse_value(style,CSS_TEXT_DECORATION_LINE)->modifier;
        unsigned bits=over_text?(mask&CSS_TEXT_DECORATION_LINE_THROUGH):
            (mask&(CSS_TEXT_DECORATION_UNDERLINE|CSS_TEXT_DECORATION_OVERLINE));
        if(!bits)continue;
        bool current=css_sparse_value(style,CSS_TEXT_DECORATION_COLOR)->kind==CSS_COMPUTED_CURRENT_COLOR;
        uint32_t color_bind=current?source:UINT32_MAX;
        AsterColor color=decoration_color(style);
        if(!color.a && !(current && view_paint_color_active(style,CSS_COLOR)))continue;
        double font_size=style->values[CSS_FONT_SIZE].data.number;
        double thickness=decoration_thickness(style,font_size);
        if(thickness<=0)continue;
        double underline_offset=decoration_underline_offset(style,font_size);
        double x_height=style->metrics.ex>0?style->metrics.ex:font_size*0.5;
        for(size_t li=0;li<metrics.lines && status==ASTER_OK;++li){
            const AsterTextLine *line=&lines[li];
            bool active=false;
            double seg_left=0,seg_right=0,seg_baseline=0,seg_ascent=font_size*0.8;
            for(size_t gi=0;gi<=line->glyph_count && status==ASTER_OK;++gi){
                bool match=false;
                const AsterGlyph *g=NULL;
                if(gi<line->glyph_count){
                    g=&glyphs[line->first_glyph+gi];
                    match=g->font!=UINT32_MAX && g->font!=ASTER_TEXT_EDGE_FONT &&
                          !g->invisible && p->runs[g->span].node==item->node;
                }
                if(match){
                    double gx0=g->x,gx1=g->x+g->advance;
                    if(!active){
                        active=true;seg_left=gx0;seg_right=gx1;seg_baseline=g->y;
                        seg_ascent=p->runs[g->span].ascent>0?p->runs[g->span].ascent:font_size*0.8;
                    }else{
                        if(gx0<seg_left)seg_left=gx0;
                        if(gx1>seg_right)seg_right=gx1;
                    }
                }else if(active){
                    double width=seg_right-seg_left;
                    if(width>0){
                        double rx=p->x+dx+seg_left;
                        if((bits&CSS_TEXT_DECORATION_UNDERLINE) && status==ASTER_OK){
                            double ry=floor(p->y+dy+seg_baseline+underline_offset+0.5);
                            status=view_fill_rectangle(v,parent,rx,ry,width,thickness,color,color_bind);
                        }
                        if((bits&CSS_TEXT_DECORATION_OVERLINE) && status==ASTER_OK){
                            double ry=floor(p->y+dy+seg_baseline-seg_ascent+0.5);
                            status=view_fill_rectangle(v,parent,rx,ry,width,thickness,color,color_bind);
                        }
                        if((bits&CSS_TEXT_DECORATION_LINE_THROUGH) && status==ASTER_OK){
                            double ry=floor(p->y+dy+seg_baseline-x_height*0.55+0.5);
                            status=view_fill_rectangle(v,parent,rx,ry,width,thickness,color,color_bind);
                        }
                    }
                    active=false;
                }
            }
        }
    }
    return status;
}
AsterStatus view_paint_paragraph(AsterView *v,const ViewPaintItem *item,AsterDrawNode *parent)
{
    v->graphics->text_raster_scale=v->pixel_ratio;
    ViewParagraph *p=item->paragraph;bool active=view_paint_color_active(v->nodes[item->node].style,CSS_COLOR);
    ViewSelectionInk ink;
    AsterTextLayout *layout=view_ink_layout(p);
    uint32_t deco_check[8];
    bool has_deco=(collect_decorations(v,item->node,deco_check)!=0);
    AsterStatus status=view_selection_background(v,item,parent,&ink);
    if(status==ASTER_OK && v->nodes[item->node].style->values[CSS_TEXT_SHADOW].kind==CSS_COMPUTED_SHADOW)
        status=view_text_shadow_paragraph(v,item,parent);
    if(status==ASTER_OK && has_deco)status=paint_text_decorations(v,item,parent,false);
    AsterImage *image=NULL;float x=0,y=0;
    bool selected=ink.count!=0;
    bool from_cache=false;
    bool no_deco_shadow=(!v->filter_root &&
        v->nodes[item->node].style->values[CSS_TEXT_SHADOW].kind!=CSS_COMPUTED_SHADOW &&
        !has_deco);
    const ViewNode *tn=&v->nodes[item->node];
    bool use_span_range=(p->count>1u && !active && tn->text_run_first<=tn->text_run_last && tn->text_run_last<p->count);
    uint32_t span_r0=use_span_range ? tn->text_run_first : 0u;
    uint32_t span_r1=use_span_range ? (tn->text_run_last+1u) : 0u;
    if(status==ASTER_OK){
        status=use_span_range ? view_text_paints_range(v,p,item->node,false,span_r0,span_r1)
                              : view_text_paints(v,p,item->node,active && !selected);
    }
    /* GPU R8 Glyph Atlas fast path: zero per-paragraph CPU raster or texture upload. */
    if(status==ASTER_OK && !active && !selected && no_deco_shadow &&
       v->graphics && v->graphics->backend==ASTER_GPU){
        AsterRect clip,*limit=NULL;bool clipped=false;
        if(view_paint_visible_clip(v,item->node,false,&clip)){clip.x-=p->x;clip.y-=p->y;limit=&clip;}
        AsterDrawNode *gdraw=NULL;
        AsterStatus gs=text_draw_gpu_glyphs_spans(layout,v->graphics,v->text_paints,p->count,span_r0,span_r1,limit,&clipped,&gdraw);
        if(gs==ASTER_OK){
            if(use_span_range)view_text_paints_zero_range(v,span_r0,span_r1);
            if(clipped)view_raster_clipped(v,item->node);
            if(ink.rects!=ink.local)aster_free(v->owner,ink.rects);
            if(gdraw){
                float inv=(float)(1.0/v->pixel_ratio);
                status=aster_draw_transform(gdraw,(AsterTransform){inv,0,0,inv,(float)p->x,(float)p->y});
                if(status==ASTER_OK)status=aster_draw_append(parent,gdraw);
            }
            if(status==ASTER_OK && has_deco)status=paint_text_decorations(v,item,parent,true);
            return status;
        }
        /* Fall back cleanly to standard AsterImage path if atlas full or glyph > 256px. */
    }
    if(status==ASTER_OK){
        AsterTextMetrics lm=aster_text_metrics(layout);
        bool small_cacheable=(p->count==1 && !active && !selected && no_deco_shadow &&
            v->text_paints[0].color.a!=0 && v->text_paints[0].x==0.0f && v->text_paints[0].y==0.0f &&
            lm.lines<=3u && lm.width*lm.height<=65536.0f && text_img_cache_budget(v)>0u);
        if(small_cacheable){
            ViewTextImageEntry *hit=text_img_cache_get(v,layout,v->text_paints[0].color,(float)v->pixel_ratio);
            if(hit){
                image=hit->image; x=hit->x; y=hit->y; from_cache=true;
            }else{
                status=aster_text_image_positioned(layout,v->graphics,v->text_paints,1,&image,&x,&y);
                if(status==ASTER_OK && image){
                    text_img_cache_put(v,layout,image,v->text_paints[0].color,(float)v->pixel_ratio,x,y);
                    from_cache=image->persistent;
                }
            }
        }else{
            AsterRect clip,*limit=NULL;bool clipped=false;
            if(view_paint_visible_clip(v,item->node,false,&clip)){clip.x-=p->x;clip.y-=p->y;limit=&clip;}
            if(selected){
                TextHighlight high={ink.rects,ink.count,ink.foreground,span_of_item,(void *)item};
                status=text_highlight_spans_image(layout,v->graphics,v->text_paints,p->count,span_r0,span_r1,limit,&high,&image,&x,&y,&clipped);
            }else if(limit)status=text_image_spans_clipped(layout,v->graphics,v->text_paints,p->count,span_r0,span_r1,&clip,&image,&x,&y,&clipped);
            else if(use_span_range)status=text_image_spans_clipped(layout,v->graphics,v->text_paints,p->count,span_r0,span_r1,NULL,&image,&x,&y,&clipped);
            else status=aster_text_image_positioned(layout,v->graphics,v->text_paints,p->count,&image,&x,&y);
            if(clipped)view_raster_clipped(v,item->node);
        }
    }
    if(use_span_range)view_text_paints_zero_range(v,span_r0,span_r1);
    if(ink.rects!=ink.local)aster_free(v->owner,ink.rects);
    if(status==ASTER_OK && !image)return has_deco?paint_text_decorations(v,item,parent,true):ASTER_OK;
    AsterDrawNode *draw=NULL;
    if(status==ASTER_OK)status=image_draw(v,parent,image,p->x+x/v->pixel_ratio,p->y+y/v->pixel_ratio,&draw);
    if(status==ASTER_OK && active && !selected){
        status=view_text_paints(v,p,item->node,false);
        if(status==ASTER_OK)status=aster_text_image_repaint_positioned(layout,image,v->text_paints,p->count,x,y);
        if(status==ASTER_OK)status=bind_text(v,draw,image,layout,p,item->node,x,y,false,false);
    }
    if(status==ASTER_OK && !active && !selected && no_deco_shadow){
        if(p->count==1){
            p->paint_image=image;p->paint_draw=draw;p->paint_generation=v->paint_generation;p->image_x=x;p->image_y=y;
        }
        status=bind_text(v,draw,image,layout,p,item->node,x,y,false,from_cache);
    }
    if(status==ASTER_OK && has_deco)status=paint_text_decorations(v,item,parent,true);
    return status;
}
AsterStatus view_repaint_paragraph(AsterView *v,ViewParagraph *old,ViewParagraph *next,bool *done)
{
    *done=false;
    if(old->ellipsis || css_computed_keyword(v->nodes[old->parent].style,CSS_TEXT_OVERFLOW,"ellipsis") || !view_has_retained_target(v) || !old->paint_image || old->paint_generation!=v->paint_generation ||
       v->paint_dirty || v->overscan_ready || v->dirty || v->attribute_change || v->filters ||
       v->backdrop_painted || next->count!=1 || next->runs[0].node!=old->runs[0].node)return ASTER_OK;
    uint32_t node=next->runs[0].node;
    AsterStatus status=view_text_paints(v,next,node,false);
    if(status!=ASTER_OK)return status;
    if(old->paint_image->persistent){
        if(!old->paint_draw || old->paint_draw->graphics!=v->graphics)return ASTER_OK;
        AsterTextMetrics lm=aster_text_metrics(next->layout);
        if(lm.lines>3u || lm.width*lm.height>65536.0f || v->text_paints[0].x!=0.0f || v->text_paints[0].y!=0.0f || !v->text_paints[0].color.a)
            return ASTER_OK;
        v->graphics->text_raster_scale=v->pixel_ratio;
        AsterImage *img=NULL; float nx=0,ny=0;
        ViewTextImageEntry *hit=text_img_cache_get(v,next->layout,v->text_paints[0].color,(float)v->pixel_ratio);
        if(hit){
            img=hit->image; nx=hit->x; ny=hit->y;
        }else{
            status=aster_text_image_positioned(next->layout,v->graphics,v->text_paints,1,&img,&nx,&ny);
            if(status!=ASTER_OK || !img)return status;
            text_img_cache_put(v,next->layout,img,v->text_paints[0].color,(float)v->pixel_ratio,nx,ny);
        }
        aster_draw_replace_image(old->paint_draw,img);
        status=aster_draw_transform(old->paint_draw,(AsterTransform){1/v->pixel_ratio,0,0,1/v->pixel_ratio,(float)(next->x+nx/v->pixel_ratio),(float)(next->y+ny/v->pixel_ratio)});
        if(status!=ASTER_OK)return status;
        for(ViewTextDraw *r=v->text_draws;r;r=r->next){
            if(r->paragraph==old){r->image=img;r->layout=next->layout;r->x=nx;r->y=ny;r->cached=img->persistent;}
        }
        next->paint_image=img;next->paint_draw=old->paint_draw;next->paint_generation=old->paint_generation;
        next->image_x=nx;next->image_y=ny;*done=true;
        return ASTER_OK;
    }
    AsterRect clip,*limit=NULL;
    if(view_paint_visible_clip(v,node,false,&clip)){clip.x-=next->x;clip.y-=next->y;limit=&clip;}
    bool clipped=false;
    status=text_refresh_image(next->layout,old->paint_image,v->text_paints,limit,old->image_x,old->image_y,done,&clipped);
    if(status==ASTER_OK && *done){
        if(clipped)view_raster_clipped(v,node);
        next->paint_image=old->paint_image;next->paint_draw=old->paint_draw;next->paint_generation=old->paint_generation;
        next->image_x=old->image_x;next->image_y=old->image_y;
    }
    return status;
}
AsterStatus view_paint_label(AsterView *v,uint32_t node,AsterDrawNode *parent,AsterTextLayout *layout,bool owned,AsterColor color,bool current_color,AsterRect clip,double x,double y)
{
    return view_paint_styled_label(v,node,parent,layout,owned,v->nodes[node].style,color,current_color,clip,x,y);
}
AsterStatus view_paint_styled_label(AsterView *v,uint32_t node,AsterDrawNode *parent,AsterTextLayout *layout,bool owned,
                                    const CssComputed *style,AsterColor color,bool current_color,AsterRect clip,double x,double y)
{
    v->graphics->text_raster_scale=v->pixel_ratio;
    AsterImage *image=NULL;float ox=0,oy=0;
    AsterStatus status=view_text_shadow_label(v,node,style,parent,layout,clip,x,y);
    if(status==ASTER_OK)status=aster_text_image_clipped(layout,v->graphics,color,clip,&image,&ox,&oy);
    AsterDrawNode *draw=NULL;
    if(status==ASTER_OK && image)status=image_draw(v,parent,image,x+ox/v->pixel_ratio,y+oy/v->pixel_ratio,&draw);
    if(status==ASTER_OK && image && current_color && view_paint_color_active(v->nodes[node].style,CSS_COLOR)){
        status=bind_text(v,draw,image,layout,NULL,node,ox,oy,owned,false);
        if(status==ASTER_OK)owned=false;
    }
    if(owned)aster_text_layout_destroy(layout);
    return status;
}
AsterStatus view_paint_colors(AsterView *v)
{
    if(v->document_highlight){v->paint_dirty=true;return ASTER_OK;}
    /* Split a formerly uniform border only when its actual side colors diverge.
     * Inline fragments carry their own visible-side mask. */
    for(ViewColorDraw *r=v->color_draws;r;r=r->next)if(r->border_mask){
        const CssComputed *s=v->nodes[r->node].style;AsterColor c=view_paint_color(s,r->property);
        for(unsigned side=0;side<4;++side)if((r->border_mask&(1u<<side)) && !same(c,view_paint_color(s,(CssProperty)(CSS_BORDER_TOP_COLOR+side)))){
            v->paint_dirty=true;return ASTER_OK;
        }
    }
    uint8_t bg_checked=0;
    for(ViewColorDraw *r=v->color_draws;r;r=r->next){
        if(r->property==CSS_BACKGROUND_COLOR)
            for(unsigned k=0;k<v->bg_check_count;++k)if(v->bg_check_nodes[k]==r->node)bg_checked|=(uint8_t)(1u<<k);
        AsterColor c=view_paint_color(v->nodes[r->node].style,r->property);if(same(c,r->color))continue;
        AsterColor ink=r->shade?view_bevel_color(c,r->shade<0):c;
        AsterStatus status=aster_graphics_recolor(r->draw,r->stroke,ink);
        if(status!=ASTER_OK)return status;r->color=c;
    }
    if(v->bg_check_count){
        for(unsigned k=0;k<v->bg_check_count;++k)if(!(bg_checked&(1u<<k))){v->paint_dirty=true;break;}
        v->bg_check_count=0;
        if(v->paint_dirty)return ASTER_OK;
    }
    for(ViewTextDraw *r=v->text_draws;r;r=r->next){
        AsterColor c=view_paint_color(v->nodes[r->node].style,CSS_COLOR);if(same(c,r->color))continue;
        AsterStatus status;
        if(r->cached && r->draw && r->paragraph){
            status=view_text_paints(v,r->paragraph,r->node,false);
            if(status==ASTER_OK){
                if(!v->text_paints[0].color.a){v->paint_dirty=true;return ASTER_OK;}
                v->graphics->text_raster_scale=v->pixel_ratio;
                AsterImage *img=NULL; float nx=0,ny=0;
                ViewTextImageEntry *hit=text_img_cache_get(v,r->layout,v->text_paints[0].color,(float)v->pixel_ratio);
                if(hit){img=hit->image;nx=hit->x;ny=hit->y;}
                else{
                    status=aster_text_image_positioned(r->layout,v->graphics,v->text_paints,1,&img,&nx,&ny);
                    if(status==ASTER_OK && img)text_img_cache_put(v,r->layout,img,v->text_paints[0].color,(float)v->pixel_ratio,nx,ny);
                }
                if(status==ASTER_OK && img){
                    aster_draw_replace_image(r->draw,img);
                    status=aster_draw_transform(r->draw,(AsterTransform){1/v->pixel_ratio,0,0,1/v->pixel_ratio,(float)(r->paragraph->x+nx/v->pixel_ratio),(float)(r->paragraph->y+ny/v->pixel_ratio)});
                    r->image=img;r->x=nx;r->y=ny;r->cached=img->persistent;
                    r->paragraph->paint_image=img;r->paragraph->image_x=nx;r->paragraph->image_y=ny;
                }
            }
        }else if(r->paragraph){status=view_text_paints(v,r->paragraph,r->node,false);
            if(status==ASTER_OK)status=aster_text_image_repaint_positioned(r->layout,r->image,v->text_paints,r->paragraph->count,r->x,r->y);
        }else status=aster_text_image_repaint(r->layout,r->image,c,r->x,r->y);
        if(status!=ASTER_OK)return status;r->color=c;
    }
    return ASTER_OK;
}
