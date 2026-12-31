/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "control.h"
#include "prof_internal.h"
#include "aster/acc2d.h"
#include "../graphics/gfx_internal.h"
#include "../graphics/acc2d_internal.h"
#include "ui.h"
#include "shadow.h"
#include "../css/shadow.h"
#include "../css/document_style.h"
#include "filter_layer.h"
#include "../text/visibility.h"
#if ENABLE_IFRAME
#include "../dom/iframe.h"
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static AsterPixelRect combine(AsterPixelRect a,AsterPixelRect b)
{
    if(!a.width)return b;
    if(!b.width)return a;
    uint32_t x=a.x<b.x?a.x:b.x,y=a.y<b.y?a.y:b.y;
    uint32_t right=a.x+a.width>b.x+b.width?a.x+a.width:b.x+b.width;
    uint32_t bottom=a.y+a.height>b.y+b.height?a.y+a.height:b.y+b.height;
    return (AsterPixelRect){x,y,right-x,bottom-y};
}
void view_damage_reason(AsterView *v,const char *reason)
{
    if(!v->damage_reason)v->damage_reason=reason;
    v->damage_all=true;
#if ENABLE_IFRAME
    if(v->document && v->document->host_iframe)
        dom_iframe_notify_view_dirty(v->document->host_iframe);
#endif
}
void view_damage_full(AsterView *v){view_damage_reason(v,"layout");}
void view_repaint_full(AsterView *v){view_damage_full(v);v->paint_dirty=true;}
static uint64_t area(AsterPixelRect r){return (uint64_t)r.width*r.height;}
static bool overlaps(AsterPixelRect a,AsterPixelRect b)
{
    return a.x<b.x+b.width && b.x<a.x+a.width && a.y<b.y+b.height && b.y<a.y+a.height;
}
static void insert_region(ViewRegions *set,AsterPixelRect rect)
{
    if(!rect.width || !rect.height)return;
    for(unsigned i=0;i<set->count;){
        AsterPixelRect old=set->rects[i],joined=combine(old,rect);
        /* Crossing thin strips can intersect while their bounding box is almost a full frame. */
        if(area(joined)<=area(old)+area(rect)){
            rect=joined;set->rects[i]=set->rects[--set->count];i=0;
        }else ++i;
    }
    if(set->count==VIEW_DAMAGE_LIMIT){
        /* Pick the minimum-waste pair across all VIEW_DAMAGE_LIMIT+1 rects so
         * an isolated new rect does not get forced into merging with a distant cluster. */
        AsterPixelRect all[VIEW_DAMAGE_LIMIT+1];
        for(unsigned i=0;i<VIEW_DAMAGE_LIMIT;++i)all[i]=set->rects[i];
        all[VIEW_DAMAGE_LIMIT]=rect;
        unsigned ba=0,bb=VIEW_DAMAGE_LIMIT;
        uint64_t least=UINT64_MAX;
        for(unsigned i=0;i<=VIEW_DAMAGE_LIMIT;++i){
            for(unsigned j=i+1;j<=VIEW_DAMAGE_LIMIT;++j){
                uint64_t comb=area(combine(all[i],all[j]));
                uint64_t both=area(all[i])+area(all[j]);
                uint64_t waste=comb>both?comb-both:0;
                if(waste<least){least=waste;ba=i;bb=j;}
            }
        }
        AsterPixelRect merged=combine(all[ba],all[bb]);
        if(bb==VIEW_DAMAGE_LIMIT){
            set->rects[ba]=set->rects[--set->count];
        }else{
            set->rects[bb]=rect;
            set->rects[ba]=set->rects[--set->count];
        }
        insert_region(set,merged);return;
    }
    set->rects[set->count++]=rect;
}
static AsterPixelRect pixels(AsterView *v,AsterRect r)
{
    if(!r.width || !r.height)return (AsterPixelRect){0};
    double x=fmax(0,floor(r.x*v->pixel_ratio)-1),y=fmax(0,floor(r.y*v->pixel_ratio)-1);
    double right=fmin(v->pixel_width,ceil(((double)r.x+r.width)*v->pixel_ratio)+1),bottom=fmin(v->pixel_height,ceil(((double)r.y+r.height)*v->pixel_ratio)+1);
    if(right>x && bottom>y)return (AsterPixelRect){(uint32_t)x,(uint32_t)y,(uint32_t)(right-x),(uint32_t)(bottom-y)};
    return (AsterPixelRect){0};
}
static bool finite_rect(AsterRect r)
{return isfinite(r.x)&&isfinite(r.y)&&isfinite(r.width)&&isfinite(r.height);}
static void add(AsterView *v,AsterRect r)
{
    if(!finite_rect(r)){view_damage_full(v);return;}
    AsterPixelRect rect=pixels(v,r);
    insert_region(&v->pending_regions,rect);v->damage=combine(v->damage,rect);
#if ENABLE_IFRAME
    if(rect.width && rect.height && v->document && v->document->host_iframe)
        dom_iframe_notify_view_dirty(v->document->host_iframe);
#endif
}
void view_effect_bounds(AsterView *v,uint32_t index,AsterRect rect)
{
    ViewEffectBounds *bounds=&v->effect_bounds;
    rect=view_client_rect(v,index,rect);
    if(!finite_rect(rect) || v->filter_root){bounds->unknown=true;return;}
    AsterPixelRect r=pixels(v,rect);
    if(!r.width)return;
    if(bounds->count==VIEW_DAMAGE_LIMIT)bounds->unknown=true;
    else bounds->rects[bounds->count++]=r;
}
bool view_effects_intersect_damage(const AsterView *v)
{
    if(!v->filters && !v->backdrop_painted)return false;
    if(v->damage_all || v->effect_bounds.unknown || v->presented_effects.unknown)return true;
    const ViewEffectBounds *sets[]={&v->presented_effects,&v->effect_bounds};
    for(unsigned s=0;s<2;++s)for(unsigned i=0;i<sets[s]->count;++i){
        AsterPixelRect r=sets[s]->rects[i];
        for(unsigned j=0;j<v->pending_regions.count;++j)
            if(overlaps(v->pending_regions.rects[j],r))return true;
    }
    return false;
}
static void expand_effects(AsterView *v)
{
    if(v->damage_all || !v->pending_regions.count)return;
    const ViewEffectBounds *sets[]={&v->presented_effects,&v->effect_bounds};
    if(sets[0]->unknown || sets[1]->unknown){view_damage_reason(v,"effect");return;}
    unsigned seen[2]={0};bool added;
    do{
        added=false;
        for(unsigned s=0;s<2;++s)for(unsigned i=0;i<sets[s]->count;++i){
            if(seen[s]&(1u<<i))continue;
            AsterPixelRect r=sets[s]->rects[i];
            for(unsigned j=0;j<v->pending_regions.count;++j)if(overlaps(v->pending_regions.rects[j],r)){
                insert_region(&v->pending_regions,r);v->damage=combine(v->damage,r);
                seen[s]|=1u<<i;added=true;break;
            }
        }
    }while(added);
}
void view_damage_pixel_rect(AsterView *v,AsterPixelRect rect)
{
    if(v->damage_all || !rect.width || !rect.height)return;
    insert_region(&v->pending_regions,rect);
    v->damage=combine(v->damage,rect);
}
static AsterPixelRect visible_rect_pixels(const AsterView *v,uint32_t index,AsterRect r,bool *ok)
{
    AsterRect clip;
    if(view_paint_screen_clip(v,index,true,&clip)){
        double x=fmax(r.x,clip.x),y=fmax(r.y,clip.y);
        double right=fmin(r.x+r.width,clip.x+clip.width),bottom=fmin(r.y+r.height,clip.y+clip.height);
        if(right<=x || bottom<=y)return (AsterPixelRect){0};
        r=(AsterRect){x,y,right-x,bottom-y};
    }
    AsterRect cr=view_client_rect(v,index,r);
    if(!finite_rect(cr)){*ok=false;return (AsterPixelRect){0};}
    return pixels((AsterView *)v,cr);
}
bool view_node_screen_rect(const AsterView *v,uint32_t index,AsterPixelRect *out)
{
    *out=(AsterPixelRect){0};
    const ViewNode *n=&v->nodes[index];
    if(!n->has_bounds)return true;
    bool ok=true;
    AsterPixelRect acc=visible_rect_pixels(v,index,view_range_bounds(n,view_shadow_bounds(n,view_outline_bounds(n,n->bounds))),&ok);
    if(!ok)return false;
    for(const ViewParagraph *p=n->paragraphs;p;p=p->next){
        for(size_t i=0;i<p->count;++i){
            uint32_t node=p->runs[i].node;
            const ViewNode *rn=&v->nodes[node];
            AsterRect ink;
            if(!text_span_bounds(p->layout,(uint32_t)i,&ink))return false;
            if(!ink.width)continue;
            double dx,dy;view_inline_shift(v,node,p->parent,&dx,&dy);
            ink.x+=p->x+dx;ink.y+=p->y+dy;
            double dec_pad=view_text_decoration_pad(v,node);
            if(dec_pad>0){ink.y-=dec_pad;ink.height+=2*dec_pad;}
            acc=combine(acc,visible_rect_pixels(v,node,ink,&ok));
            if(!ok)return false;
            const CssComputedValue *value=&rn->style->values[CSS_TEXT_SHADOW];
            if(value->kind==CSS_COMPUTED_SHADOW)for(size_t j=0;j<value->data.shadow->count;++j){
                const CssShadow *shadow=value->data.shadow->items+j;
                double pad=2*shadow->lengths[2]+3;
                acc=combine(acc,visible_rect_pixels(v,node,(AsterRect){ink.x+shadow->lengths[0]-pad,ink.y+shadow->lengths[1]-pad,
                    ink.width+2*pad,ink.height+2*pad},&ok));
                if(!ok)return false;
            }
        }
    }
    *out=acc;
    return true;
}
void view_damage_visible_bounds(AsterView *v,uint32_t index,AsterRect r)
{
    AsterRect clip;
    if(view_paint_screen_clip(v,index,true,&clip)){
        double x=fmax(r.x,clip.x),y=fmax(r.y,clip.y);
        double right=fmin(r.x+r.width,clip.x+clip.width),bottom=fmin(r.y+r.height,clip.y+clip.height);
        if(right<=x || bottom<=y)return;
        r=(AsterRect){x,y,right-x,bottom-y};
    }
    add(v,view_client_rect(v,index,r));
}
void view_damage_paragraph(AsterView *v,const ViewParagraph *p)
{
    if(v->damage_all || !p)return;
    for(size_t i=0;i<p->count;++i) {
        uint32_t node=p->runs[i].node;
        ViewNode *n=&v->nodes[node];
        AsterRect ink;
        if(!text_span_bounds(p->layout,(uint32_t)i,&ink)){view_damage_reason(v,"glyph-bounds");return;}
        if(!ink.width)continue;
        double dx,dy;view_inline_shift(v,node,p->parent,&dx,&dy);
        ink.x+=p->x+dx;ink.y+=p->y+dy;
        double dec_pad=view_text_decoration_pad(v,node);
        if(dec_pad>0){ink.y-=dec_pad;ink.height+=2*dec_pad;}
        view_damage_visible_bounds(v,node,ink);
        const CssComputedValue *value=&n->style->values[CSS_TEXT_SHADOW];
        if(value->kind==CSS_COMPUTED_SHADOW)for(size_t j=0;j<value->data.shadow->count;++j){
            const CssShadow *shadow=value->data.shadow->items+j;
            double pad=2*shadow->lengths[2]+3;
            view_damage_visible_bounds(v,node,(AsterRect){ink.x+shadow->lengths[0]-pad,ink.y+shadow->lengths[1]-pad,
                ink.width+2*pad,ink.height+2*pad});
        }
    }
}
bool view_has_retained_target(const AsterView *v)
{
    if(!v || !v->retained_target.width || !v->retained_target.height)return false;
    if(v->retained_target.pixels!=NULL)return true;
    return v->graphics && v->graphics->backend==ASTER_GPU &&
           v->graphics->domain && v->graphics->domain->gpu_surface!=NULL;
}
void view_damage_box(AsterView *v,uint32_t index)
{
    if(v->damage_all || !view_has_retained_target(v))return;
    ViewNode *root=&v->nodes[index];
    /* A transformed overflow box establishes the containing block even for
     * fixed descendants. Its own ink can extend beyond the content clip. */
    if(root->transform && root->has_bounds && !root->control && !view_svg(root) &&
       view_clips(v,index,0) && view_clips(v,index,1)){
        view_damage_visible_bounds(v,index,view_shadow_bounds(root,view_outline_bounds(root,root->bounds)));
        return;
    }
    /* A transformed, strip-x/y, or large/page container inside a dual-axis
     * clipping ancestor cannot paint any descendant outside that ancestor's
     * clip rect (unless an out-of-flow descendant escapes the clipping box).
     * Short-circuit to the clip rect in O(1) instead of walking hundreds of
     * descendants and paragraphs on every drag/transition frame. */
    bool is_strip=root->style && (root->style->aster.container==ASTER_CONTAINER_STRIP_X ||
                                  root->style->aster.container==ASTER_CONTAINER_STRIP_Y);
    bool is_page=root->style && root->style->aster.layer==ASTER_LAYER_PAGE;
    if((is_strip || is_page || root->subtree_end-index>32) &&
       root->has_bounds && !root->control && !view_svg(root)){
        uint32_t anc_clip_idx=UINT32_MAX;
        for(uint32_t p=view_effect_parent(v,index);p && p!=UINT32_MAX;p=view_effect_parent(v,p)){
            if(view_clips(v,p,0) && view_clips(v,p,1)){anc_clip_idx=p;break;}
        }
        bool contained=anc_clip_idx!=UINT32_MAX;
        if(contained && !is_strip && !root->transform){
            uint32_t clip_end=v->nodes[anc_clip_idx].subtree_end;
            for(uint32_t j=index+1;j<root->subtree_end;++j){
                const ViewNode *dn=&v->nodes[j];
                if(view_out_of_flow(dn) &&
                   (dn->positioning_parent<anc_clip_idx || dn->positioning_parent>=clip_end)){
                    contained=false;break;
                }
            }
        }
        AsterRect clip;
        if(contained && view_paint_screen_clip(v,index,true,&clip)){
            AsterRect sc=view_client_rect(v,index,clip);
            if(is_strip || is_page){
                add(v,sc);
                return;
            }
            AsterRect r=view_shadow_bounds(root,view_outline_bounds(root,root->bounds));
            double x0=fmax(r.x,clip.x),y0=fmax(r.y,clip.y);
            double x1=fmin(r.x+r.width,clip.x+clip.width),y1=fmin(r.y+r.height,clip.y+clip.height);
            if(x1>x0 && y1>y0){
                AsterRect sr=view_client_rect(v,index,(AsterRect){x0,y0,x1-x0,y1-y0});
                if(sc.width*sc.height<=sr.width*sr.height*1.5){
                    add(v,sc);
                    return;
                }
            }
        }
    }
    for(uint32_t i=index;i<root->subtree_end && !v->damage_all;++i){
        ViewNode *n=&v->nodes[i];
        if(!n->has_bounds)continue;
        /* A clipped inline SVG paints its content inside its CSS box.
         * Visible overflow can include strokes and referenced geometry
         * outside that box. Keep the conservative fallback for it. */
        if(view_svg(n) && !(view_clips(v,i,0) && view_clips(v,i,1))){view_damage_reason(v,"svg");return;}
        if((n->control || view_replaced(n)) && n->style->values[CSS_TEXT_SHADOW].kind==CSS_COMPUTED_SHADOW){view_damage_reason(v,"text-shadow");return;}
        view_damage_visible_bounds(v,i,view_range_bounds(n,view_shadow_bounds(n,view_outline_bounds(n,n->bounds))));
        if(i>index && n->transform && !n->control && !view_svg(n) &&
           view_clips(v,i,0) && view_clips(v,i,1)){
            i=n->subtree_end-1;
            continue;
        }
        for(ViewParagraph *p=n->paragraphs;p;p=p->next)view_damage_paragraph(v,p);
        if(n->kind==VIEW_TEXT && n->positioning_parent<v->count)
            for(ViewParagraph *p=v->nodes[n->positioning_parent].paragraphs;p;p=p->next)view_damage_paragraph(v,p);
    }
}
void view_damage_node(AsterView *v,const AsterNode *node)
{
    if(node && node->view_slot && node->document==v->document)view_damage_box(v,node->view_slot-1);
}
static bool has_scroll_draw(const AsterView *v, uint32_t index, uint8_t kind)
{
    for (const ViewScrollDraw *r = v->scroll_draws; r; r = r->next) {
        if (r->node == index && r->kind == kind) return true;
    }
    return false;
}
/* Check whether a positioned z-index:auto stacking context (e.g. a fading pane)
 * produces the exact same paint order after its opacity returns to 1.0 or its
 * transform returns to none, so its retained wrapper can be updated in place. */
static bool positioned_auto_z_order_preserved(const AsterView *v, uint32_t index)
{
    const ViewNode *root = &v->nodes[index];
    if (!root->style || root->kind == VIEW_TEXT || root->stack_context != index) return false;
    if (root->style->values[CSS_POSITION].keyword == 0) return false;
    if (!view_kw_is(root->style, CSS_Z_INDEX, 0)) return false;
    if (root->scroll || (root->style->values[CSS_OUTLINE_STYLE].keyword != 0 && view_outline_width(root) > 0))
        return false;
    bool has_pos_z = false;
    double max_pos_z = 0;
    for (uint32_t j = index + 1; j < root->subtree_end; ++j) {
        const ViewNode *d = &v->nodes[j];
        if (d->kind == VIEW_TEXT || !d->style) continue;
        if (!view_kw_is(d->style, CSS_Z_INDEX, 0)) {
            double z = d->style->values[CSS_Z_INDEX].data.number;
            if (z < 0) return false;
            if (z > 0) { has_pos_z = true; if (z > max_pos_z) max_pos_z = z; }
        }
    }
    if (has_pos_z) {
        if (root->parent == UINT32_MAX) return false;
        uint32_t parent_sc = v->nodes[root->parent].stack_context;
        if (parent_sc >= v->count) return false;
        const ViewNode *sc = &v->nodes[parent_sc];
        bool seen_self = false;
        for (uint32_t pi = sc->paint_begin; pi < sc->paint_end; ++pi) {
            const ViewPaintItem *it = &v->paint_items[pi];
            if (!seen_self) {
                if (it->kind == VIEW_PAINT_GROUP && it->node == index) seen_self = true;
                continue;
            }
            if (!it->visible) continue;
            if (it->phase < 6) return false;
            if (it->phase == 6) {
                const ViewNode *sn = &v->nodes[it->node];
                double sz = (sn->style && !view_kw_is(sn->style, CSS_Z_INDEX, 0))
                    ? sn->style->values[CSS_Z_INDEX].data.number : 0;
                if (sz <= max_pos_z) return false;
            }
        }
        if (!seen_self) return false;
    }
    return true;
}
static bool subtree_visually_hidden(const AsterView *v, uint32_t index)
{
    const ViewNode *root = &v->nodes[index];
    for (uint32_t j = index; j < root->subtree_end; ++j) {
        const ViewNode *n = &v->nodes[j];
        if (n->style && css_computed_keyword(n->style, CSS_VISIBILITY, "visible")) return false;
    }
#if SVG_ENABLE
    if (view_svg_subtree_drawn(v, index, root->subtree_end)) return false;
#endif
    return true;
}
/* A change in stacking can reuse layout. A new transform may also change
 * the containing block for absolute/fixed descendants; let layout handle it. */
bool view_motion_context(void *opaque,AsterNode *node,unsigned pseudo,bool transform_changed)
{
    AsterView *v=opaque;
    if(pseudo==CSS_PSEUDO_BACKDROP || pseudo==CSS_PSEUDO_SPIN_BUTTON || pseudo==CSS_PSEUDO_PLACEHOLDER || pseudo==CSS_PSEUDO_DETAILS_CONTENT)return false;
    if(node->ns!=ASTER_NS_HTML || !node->view_slot || !view_has_retained_target(v) ||
       (v->revision!=v->document->revision && (!v->attribute_change || v->covered_revision!=v->document->revision)) || dom_name_in(node,"html body"))return false;
    uint32_t index=node->view_slot-1;
    if(pseudo){
        index=(pseudo==CSS_PSEUDO_BEFORE || pseudo==CSS_PSEUDO_FILE_BUTTON || pseudo==CSS_PSEUDO_MARKER)?v->nodes[index].first:v->nodes[index].last;
        if(index==UINT32_MAX || v->nodes[index].pseudo!=pseudo || v->nodes[index].node!=node)return false;
    }
    ViewNode *root=&v->nodes[index];
    if(!root->laid_out || !root->has_bounds)return false;
    if(transform_changed){
        for(uint32_t i=index+1;i<root->subtree_end;++i)if(view_out_of_flow(&v->nodes[i])){v->motion_size_overflow=true;return false;}
    }
    if(root->parent && view_hidden_by_opacity(v,root->parent)){
        if(transform_changed){root->moved_damage=true;v->pending_motion|=2u;}
        return true;
    }
    if(transform_changed && !has_scroll_draw(v,index,1) && subtree_visually_hidden(v,index)){
        root->moved_damage=true;
        v->pending_motion|=2u;
        return true;
    }
    view_damage_box(v,index);
    root->moved_damage=true;
    /* If the node is already a stacking context with its retained motion wrapper
     * (e.g. z-index != auto with z_draw opacity wrapper, or a positioned z:auto
     * wrapper whose paint order is unchanged), update in place. */
    if (!transform_changed && (root->z_draw || (has_scroll_draw(v, index, 2) && positioned_auto_z_order_preserved(v, index)))) {
        v->pending_motion |= 1u;
        return true;
    }
    if (transform_changed && has_scroll_draw(v, index, 1) &&
        (root->z_draw || positioned_auto_z_order_preserved(v, index) || subtree_visually_hidden(v, index))) {
        v->pending_motion |= 2u;
        return true;
    }
    v->dirty=true; /* Rebuild paint order and record the bounds after transforms. */
    v->paint_dirty=true;
    return true;
}
void view_damage_style(void *opaque,AsterNode *node,unsigned pseudo,unsigned scope)
{
    AsterView *v=opaque;
    if(!pseudo && node && !dom_name_in(node,"body html")){
        uint32_t h=view_hidden_abs_container(v,node);
        if(h && v->nodes[h].node!=node){
            v->nodes[h].hidden_layout_dirty=true;
            v->has_hidden_layout_dirty=true;
            return;
        }
    }
#if SVG_ENABLE
    if(node->ns==ASTER_NS_SVG){
        view_svg_changed(v,node);
        for(AsterNode *p=node->parent;p;p=p->parent){
            if(p->view_slot && p->view_slot<=v->count){
                uint32_t b=view_dirty_boundary_for(v,p->view_slot-1,true);
                if(b)(void)view_record_dirty_boundary(v,b,VIEW_DIRTY_PAINT);
                break;
            }
        }
        return;
    }
#endif
    if(scope==DOM_DAMAGE_BACKGROUND){
        v->background_dirty=true;
        if(v->picker)v->paint_dirty=true;
    }
    if(pseudo==CSS_PSEUDO_PLACEHOLDER || pseudo==CSS_PSEUDO_SPIN_BUTTON){
        v->paint_dirty=true;
        v->dirty_boundary_overflow=true;
        view_damage_node(v,node);
        return;
    }
    if(pseudo==CSS_PSEUDO_BACKDROP){v->paint_dirty=true;v->dirty_boundary_overflow=true;view_damage_reason(v,"backdrop");return;}
    if(scope==DOM_DAMAGE_GLOBAL || (!pseudo && dom_name_in(node,"body html"))){
        v->motion_size_overflow=true;
        v->dirty_boundary_overflow=true;
        if(scope==DOM_DAMAGE_PAINT_REBUILD)v->paint_dirty=true;
        view_damage_reason(v,"style");return;
    }
    if(!pseudo && (scope==DOM_DAMAGE_MOTION_SIZE || scope==DOM_DAMAGE_GEOMETRY)){
        uint32_t h=view_hidden_abs_container(v,node);
        if(h){
            v->nodes[h].hidden_layout_dirty=true;
            v->has_hidden_layout_dirty=true;
            return;
        }
    }
    if(!node->view_slot){
        if(scope==DOM_DAMAGE_PAINT_REBUILD){v->paint_dirty=true;v->dirty_boundary_overflow=true;}
        if(scope==DOM_DAMAGE_MOTION_SIZE || scope==DOM_DAMAGE_GEOMETRY){v->motion_size_overflow=true;v->dirty_boundary_overflow=true;}
        return;
    }
    uint32_t index=node->view_slot-1;
    if(pseudo){
        /* The file button precedes its filename, and ::marker/::before precede ordinary children. */
        if(pseudo==CSS_PSEUDO_DETAILS_CONTENT){v->paint_dirty=true;v->dirty_boundary_overflow=true;view_damage_node(v,node);return;}
        index=(pseudo==CSS_PSEUDO_BEFORE || pseudo==CSS_PSEUDO_FILE_BUTTON || pseudo==CSS_PSEUDO_MARKER)?v->nodes[index].first:v->nodes[index].last;
        if(index==UINT32_MAX || v->nodes[index].pseudo!=pseudo || v->nodes[index].node!=node){
            if(scope==DOM_DAMAGE_PAINT_REBUILD)v->paint_dirty=true;
            v->dirty_boundary_overflow=true;
            return;
        }
        if(scope==DOM_DAMAGE_MOTION_SIZE || scope==DOM_DAMAGE_GEOMETRY){v->motion_size_overflow=true;v->dirty_boundary_overflow=true;}
        if(scope==DOM_DAMAGE_PAINT_REBUILD){v->paint_dirty=true;v->dirty_boundary_overflow=true;}
    }else if(scope==DOM_DAMAGE_PAINT_REBUILD){
        uint32_t b=view_dirty_boundary_for(v,index,true);
        if(b && view_record_dirty_boundary(v,b,VIEW_DIRTY_PAINT)){
            /* Contained inside a retained z_draw boundary: avoid global view_paint_clear. */
        }else{
            v->paint_dirty=true;
            v->dirty_boundary_overflow=true;
        }
    }else if(scope==DOM_DAMAGE_BG_GRADIENT){
        if(!view_hidden_by_opacity(v,index)){
            bool seen=false;
            for(unsigned k=0;k<v->bg_grad_count;++k)if(v->bg_grad_nodes[k]==index){seen=true;break;}
            if(!seen){
                if(v->bg_grad_count<8)v->bg_grad_nodes[v->bg_grad_count++]=index;
                else v->paint_dirty=true;
            }
        }
    }else if(scope==DOM_DAMAGE_BOX_SHADOW){
        if(!view_hidden_by_opacity(v,index)){
            bool seen=false;
            for(unsigned k=0;k<v->shadow_dirty_count;++k)if(v->shadow_dirty_nodes[k]==index){seen=true;break;}
            if(!seen){
                if(v->shadow_dirty_count<8)v->shadow_dirty_nodes[v->shadow_dirty_count++]=index;
                else v->paint_dirty=true;
            }
        }
    }else if(scope==DOM_DAMAGE_BG_DYNAMIC){
        if(!view_hidden_by_opacity(v,index)){
            bool seen=false;
            for(unsigned k=0;k<v->bg_check_count;++k)if(v->bg_check_nodes[k]==index){seen=true;break;}
            if(!seen){
                if(v->bg_check_count<8)v->bg_check_nodes[v->bg_check_count++]=index;
                else v->paint_dirty=true;
            }
        }
    }else if(scope==DOM_DAMAGE_MOTION_SIZE || scope==DOM_DAMAGE_GEOMETRY){
        bool seen=false;
        for(unsigned k=0;k<v->motion_size_count;++k)if(v->motion_size_nodes[k]==index){seen=true;break;}
        if(!seen){
            if(v->motion_size_count<16)v->motion_size_nodes[v->motion_size_count++]=index;
            else v->motion_size_overflow=true;
        }
        uint32_t b=view_dirty_boundary_for(v,index,false);
        if(b && view_record_dirty_boundary(v,b,VIEW_DIRTY_LAYOUT)){
            /* Contained inside an enclosing fixed-size layout boundary. */
        }else{
            v->dirty_boundary_overflow=true;
        }
    }
    if(!view_hidden_by_opacity(v,index)){
        const ViewNode *box=&v->nodes[index];
        /* An opaque color swap cannot affect overflowing descendant ink.
         * Keep the usual subtree walk for effects and non-box backgrounds. */
        if(scope==DOM_DAMAGE_OPAQUE_BACKGROUND && !pseudo && box->kind==VIEW_BLOCK &&
           view_is_flex(box) && box->has_bounds && !box->control && !box->transform &&
           !v->filters && !v->backdrop_painted && !view_svg(box)){
            if(!v->damage_all && view_has_retained_target(v))view_damage_visible_bounds(v,index,box->bounds);
        }else view_damage_box(v,index);
    }
    if(scope==DOM_DAMAGE_BACKGROUND && view_effects_intersect_damage(v))v->paint_dirty=true;
    if((scope==DOM_DAMAGE_TRANSFORM || scope==DOM_DAMAGE_MOTION_SIZE || scope==DOM_DAMAGE_GEOMETRY) && !v->damage_all)v->nodes[index].moved_damage=true;
}
void view_damage_scroll(AsterView *v,uint32_t i)
{
    if(!i || !view_clips(v,i,0) || !view_clips(v,i,1))view_damage_reason(v,"scroll");
    else add(v,view_client_rect(v,i,v->nodes[i].bounds));
}
static unsigned cluster_regions(const ViewRegions *in,AsterPixelRect out[VIEW_DAMAGE_LIMIT])
{
    unsigned n=in->count;
    for(unsigned i=0;i<n;++i)out[i]=in->rects[i];
    /* Never merge crossing thin strips merely because they overlap, and avoid
     * collapsing disjoint small blocks via an absolute pixel slack threshold.
     * Merge only when the bounding box adds zero waste or negligible relative
     * overhead between closely spaced large regions. */
    while(n>1){
        unsigned ba=0,bb=0;
        uint64_t best_ov=UINT64_MAX;
        bool found=false;
        for(unsigned i=0;i<n;++i){
            for(unsigned j=i+1;j<n;++j){
                uint64_t comb=area(combine(out[i],out[j]));
                uint64_t both=area(out[i])+area(out[j]);
                uint64_t ov=comb>both?comb-both:0;
                bool cheap=(ov==0u) || (ov<=4096u && ov*16u<=both);
                if(cheap && ov<best_ov){
                    best_ov=ov;ba=i;bb=j;found=true;
                }
            }
        }
        if(!found)break;
        out[ba]=combine(out[ba],out[bb]);
        out[bb]=out[--n];
    }
    return n;
}
bool aster_view_render_blocked(AsterView *v)
{
    if(!v || !v->document || (v->owner && v->owner->closed))return false;
    (void)css_document_resources_update(v->document);
    return css_document_resources_pending(v->document,true);
}
AsterStatus aster_view_render_changes(AsterView *v,AsterDrawTarget t,bool lost,AsterPixelRect *out)
{
    if(!out)return ASTER_INVALID;
    *out=(AsterPixelRect){0};
    if(!v || t.width!=v->pixel_width || t.height!=v->pixel_height)return ASTER_INVALID;
    if(v->owner->closed)return ASTER_CLOSED;
    if(v->busy)return ASTER_BUSY;
    bool gpu_direct=(v->graphics && v->graphics->backend==ASTER_GPU && !t.pixels &&
                     v->graphics->domain && v->graphics->domain->gpu_surface);
    if(!gpu_direct && (!t.pixels || t.stride_pixels<t.width)){view_damage_reason(v,"retry");return ASTER_INVALID;}
    AsterDrawTarget old=v->retained_target;
    if(lost || old.pixels!=t.pixels || old.width!=t.width || old.height!=t.height || old.stride_pixels!=t.stride_pixels){
        view_damage_reason(v,"target");v->damage_reason="target";
        v->awaiting_present=(AsterPixelRect){0};v->present_regions.count=0;
        if(v->ui)v->ui->presented=false;
    }
    /* A callback budget can split one rendering opportunity across pumps. */
    if(v->owner->rendering && !v->owner->pumping){*out=v->awaiting_present;v->render_reason="frame-pending";return ASTER_OK;}
    uint64_t render_start=aster_now_ns(v->owner);
    bool was_frame_ready=v->frame_ready;
    AsterStatus status=ASTER_OK;
    static int prof_env = -1;
    if (prof_env < 0) prof_env = getenv("ASTER_ACC2D_PROF") != NULL ? 1 : 0;
    bool prof_stderr = prof_env != 0;
    bool prof = prof_stderr;
#if ASTER_INSPECTOR_ENABLE
    AsterProfRecorder *prof_rec = ASTER_PROF_REC(v->owner);
    bool prof_record = prof_rec && prof_rec->active;
    if (prof_record) {
        prof = true;
        if (prof_rec->stderr_mirror) prof_stderr = true;
        memset(&prof_rec->current, 0, sizeof(prof_rec->current));
        prof_rec->in_frame = true;
        Aster2DStats a2 = aster_view_acc2d_stats(v);
        prof_rec->base_hw_fills = a2.hw_fills;
        prof_rec->base_hw_blits = a2.hw_blits;
        prof_rec->base_hw_scaled_blits = a2.hw_scaled_blits;
        prof_rec->base_hw_blurs = a2.hw_blurs;
        prof_rec->base_hw_mask_fills = a2.hw_mask_fills;
        prof_rec->base_cpu_fallbacks = a2.cpu_fallbacks;
        prof_rec->base_sync_hw = a2.sync_for_hw_calls;
        prof_rec->base_sync_cpu = a2.sync_for_cpu_calls;
    }
#endif
    uint64_t t0 = prof ? aster_now_ns(v->owner) : 0;
    if(!v->frame_ready || v->dirty || v->document->revision!=v->revision || css_document_style_needs_update(v->styles))
        status=aster_view_update(v);
    uint64_t t1 = prof ? aster_now_ns(v->owner) : 0;
    v->frame_ready=false;
    if(status!=ASTER_OK){
#if ASTER_INSPECTOR_ENABLE
        if (prof_record) prof_rec->in_frame = false;
#endif
        view_damage_reason(v,"retry");return status;
    }
    if(v->ui && (!was_frame_ready || v->owner->last_render_visual_due))view_ui_tick(v);
    AsterPixelRect ui_partial_clip={0};
    bool ui_partial=false;
    bool ui_moving=v->ui && v->ui->moving && (!was_frame_ready || v->owner->last_render_visual_due);
    if(v->ui && (v->ui->dirty || ui_moving)){
        if(!v->damage_all && !v->pending_regions.count && !v->damage.width &&
           view_ui_can_partial_paint(v,&ui_partial_clip)){
            ui_partial=true;
        }else{
            view_damage_reason(v,"overlay");
        }
    }
    Aster *a=v->owner;v->busy=true;++a->callback_depth;
    status=aster_graphics_target(v->graphics,t);

    if(status==ASTER_OK && !ui_partial)status=view_prepare_paint(v);
    uint64_t t2 = prof ? aster_now_ns(v->owner) : 0;
    if(!ui_partial){
        expand_effects(v);
        if(v->damage.width && v->ui)view_damage_reason(v,"overlay");
    }
    AsterPixelRect region=ui_partial?ui_partial_clip:(v->damage_all?(AsterPixelRect){0,0,t.width,t.height}:v->damage);
    unsigned reg_cnt = v->pending_regions.count;
    bool was_all = !ui_partial && v->damage_all;
    const char *was_reason = ui_partial ? "overlay-partial" : (v->damage_reason ? v->damage_reason : "-");
    AsterPixelRect clusters[VIEW_DAMAGE_LIMIT];
    unsigned nc = 0;
    if(status==ASTER_OK && region.width) {
        if(ui_partial && t.pixels){
            clusters[0]=ui_partial_clip;
            nc=1;
            status=aster_graphics_sync_target_cpu(v->graphics);
            if(status==ASTER_OK)status=view_ui_paint_partial(v,t,ui_partial_clip);
        }else{
            aster_acc2d_begin_frame(v->graphics);
            if(v->damage_all)status=view_render_region(v,(AsterPixelRect){0});
            else if(v->pending_regions.count>1){
                nc=cluster_regions(&v->pending_regions,clusters);
                for(unsigned i=0;i<nc && status==ASTER_OK;++i)
                    status=view_render_region(v,clusters[i]);
            }else if(v->pending_regions.count==1){
                clusters[0]=v->pending_regions.rects[0];
                nc=1;
                status=view_render_region(v,clusters[0]);
            }
            AsterStatus est = aster_acc2d_end_frame(v->graphics);
            if(status==ASTER_OK && est!=ASTER_OK)status=est;
            view_group_finish_frame(&v->compositor);
            if(status==ASTER_OK && v->ui && t.pixels){
                status=aster_graphics_sync_target_cpu(v->graphics);
                if(status==ASTER_OK)status=view_ui_paint(v,t);
            }
        }
    }
    uint64_t t3 = prof ? aster_now_ns(v->owner) : 0;
    if (prof_stderr && region.width) {
        fprintf(stderr, "[PROF:view] rect=%ux%u all=%d reason=%s nreg=%u clusters=%u | update=%.2fms prepare=%.2fms render=%.2fms\n",
                (unsigned)region.width, (unsigned)region.height, (int)was_all, was_reason, reg_cnt, nc,
                (t1-t0)/1e6, (t2-t1)/1e6, (t3-t2)/1e6);
    }
#if ASTER_INSPECTOR_ENABLE
    if (prof_record) {
        prof_rec->in_frame = false;
        if (status == ASTER_OK && (region.width || prof_rec->current.rebuilt || prof_rec->current.inc_attempted)) {
            AsterFrameProf *fp = &prof_rec->current;
            fp->frame_seq = ++prof_rec->next_seq;
            fp->timestamp_ns = t3;
            fp->total_ns = t3 >= t0 ? (t3 - t0) : 0;
            fp->rect = region;
            fp->region_count = reg_cnt;
            fp->cluster_count = nc;
            fp->damage_all = was_all;
            fp->ui_partial = ui_partial;
            aster_prof_copy_str(fp->damage_reason, sizeof(fp->damage_reason), was_reason);
            aster_prof_copy_str(fp->build_reason, sizeof(fp->build_reason), v->build_reason);
            aster_prof_copy_str(fp->render_reason, sizeof(fp->render_reason),
                                v->damage_all ? v->damage_reason : region.width ? "region" :
                                v->awaiting_present.width ? "present-retry" : "clean");
            fp->update_ns = t1 >= t0 ? (t1 - t0) : 0;
            fp->prepare_ns = t2 >= t1 ? (t2 - t1) : 0;
            fp->render_ns = t3 >= t2 ? (t3 - t2) : 0;
            Aster2DStats a2 = aster_view_acc2d_stats(v);
            fp->acc2d_hw_fills = a2.hw_fills - prof_rec->base_hw_fills;
            fp->acc2d_hw_blits = a2.hw_blits - prof_rec->base_hw_blits;
            fp->acc2d_hw_scaled_blits = a2.hw_scaled_blits - prof_rec->base_hw_scaled_blits;
            fp->acc2d_hw_blurs = a2.hw_blurs - prof_rec->base_hw_blurs;
            fp->acc2d_hw_mask_fills = a2.hw_mask_fills - prof_rec->base_hw_mask_fills;
            fp->acc2d_cpu_fallbacks = a2.cpu_fallbacks - prof_rec->base_cpu_fallbacks;
            fp->acc2d_sync_hw = a2.sync_for_hw_calls - prof_rec->base_sync_hw;
            fp->acc2d_sync_cpu = a2.sync_for_cpu_calls - prof_rec->base_sync_cpu;
            fp->heap_live_bytes = aster_memory_stats(v->owner).live_bytes;
            fp->hw_surface_live_bytes = a2.hw_surface_live_bytes;
            if (!fp->layer_live_bytes) fp->layer_live_bytes = view_layer_comp_bytes(&v->compositor);
            if (!fp->cache_live_bytes) fp->cache_live_bytes = v->compositor.aster_bytes;
            prof_rec->frames[prof_rec->head] = *fp;
            prof_rec->head = (prof_rec->head + 1u) % ASTER_PROF_RING_SIZE;
            if (prof_rec->count < ASTER_PROF_RING_SIZE) ++prof_rec->count;
            if (prof_rec->on_frame_committed) {
                prof_rec->on_frame_committed(prof_rec->on_frame_ctx, fp);
            }
        }
    }
#endif
    if(status==ASTER_OK){
        v->render_reason=v->damage_all?v->damage_reason:region.width?"region":v->awaiting_present.width?"present-retry":"clean";
        v->damage_reason=NULL;
        v->retained_target=t;
        v->awaiting_present=combine(v->awaiting_present,region);
        if(v->damage_all)insert_region(&v->present_regions,region);
        else for(unsigned i=0;i<nc;++i)insert_region(&v->present_regions,clusters[i]);
        v->presented_effects=v->effect_bounds;v->pending_regions.count=0;
        v->damage_all=false;v->damage=(AsterPixelRect){0};
        *out=v->awaiting_present;
        uint64_t render_end=aster_now_ns(a);
        uint64_t dirty_pixels=region.width?(uint64_t)region.width*region.height:0;
        aster_frame_record_render(a,render_end>=render_start?render_end-render_start:0,
            dirty_pixels>UINT32_MAX?UINT32_MAX:(uint32_t)dirty_pixels);
    }else view_damage_reason(v,"retry");
    v->busy=false;--a->callback_depth;
    if(a->closed){aster_close(a);return ASTER_CLOSED;}
    return status;
}
size_t aster_view_present_regions(const AsterView *v,const AsterPixelRect **out)
{
    if(out)*out=v?v->present_regions.rects:NULL;
    return v?v->present_regions.count:0;
}
void aster_view_presented(AsterView *v)
{
    if(v){
        v->awaiting_present=(AsterPixelRect){0};
        v->present_regions.count=0;
        if(v->styles)css_document_motion_present(v->styles,aster_render_now_ns(v->owner));
    }
}
