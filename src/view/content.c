/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paragraph.h"
#include "prof_internal.h"
#include "control.h"
#include "document_style_internal.h"
#include "web_fonts.h"
#include "filter_layer.h"
#include "backdrop.h"
#include "background_paint.h"
#include "shadow.h"
#include "scrollbar.h"
#include "../css/transition.h"
#include "../graphics/gfx_internal.h"
#if SVG_ENABLE
#include "../svg/element.h"
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

uint32_t view_hidden_abs_container(const AsterView *v,AsterNode *node)
{
    while(node && (!node->view_slot || node->view_slot>v->count))node=node->parent;
    if(!node)return 0;
    for(uint32_t i=node->view_slot-1;i && i!=UINT32_MAX;i=v->nodes[i].parent){
        const ViewNode *n=&v->nodes[i];
        if(n->kind!=VIEW_BLOCK || !n->laid_out || !n->style || !view_out_of_flow(n))continue;
        if(n->style->values[CSS_OPACITY].data.number>0 || (n->style->animation_active&1))continue;
        if(n->sticky_slot || !n->box.height_definite || !(n->box.content_width>0))continue;
        if(dom_name_in(n->node,"html body"))continue;
        const CssComputed *s=n->style;
        bool fixed_w=(s->values[CSS_WIDTH].kind==CSS_COMPUTED_NUMBER || s->values[CSS_WIDTH].kind==CSS_COMPUTED_PERCENT) ||
            (!css_computed_keyword(s,CSS_LEFT,"auto") && !css_computed_keyword(s,CSS_RIGHT,"auto"));
        if(fixed_w)return i;
    }
    return 0;
}
static uint32_t hidden_abs_container(const AsterView *v,AsterNode *node)
{ return view_hidden_abs_container(v,node); }
static bool record_dirty_subtree(AsterView *v,uint32_t idx)
{
    AsterNode *node=v->nodes[idx].node;
    for(unsigned i=0;i<v->dirty_subtree_count;++i)if(v->dirty_subtrees[i]==node)return true;
    if(v->dirty_subtree_count>=8)return false;
    if(aster_node_retain(node)!=ASTER_OK)return false;
    v->dirty_subtrees[v->dirty_subtree_count++]=node;
    return true;
}
static bool ancestor_pending_in_patch(const AsterView *v,AsterNode *node)
{
    for(AsterNode *p=node;p;p=p->parent){
        for(unsigned i=0;i<v->tree_op_count;++i){
            if(v->tree_ops[i].inserted && v->tree_ops[i].child==p)return true;
        }
        for(unsigned i=0;i<v->dirty_boundary_count;++i){
            if((v->dirty_boundaries[i].flags & VIEW_DIRTY_TREE) && v->dirty_boundaries[i].node==p)return true;
        }
        if(p->view_slot)break;
    }
    return false;
}
/* An unclassified mutation leaves a revision gap. It cannot accidentally be
 * covered by a later character mutation before the consumer has flushed. */
void view_content_change(void *opaque,AsterNode *parent,bool attribute)
{
    AsterView *v=opaque;
#if SVG_ENABLE
    if(attribute && parent && parent->ns==ASTER_NS_SVG && !v->busy){
        view_svg_changed(v,parent);
        if(v->covered_revision+1==v->document->revision){
            v->attribute_change=true;v->covered_revision=v->document->revision;
        }
        return;
    }
#endif
    if (v->busy || !v->count || !parent || v->covered_revision+1!=v->document->revision) return;
    if (!parent->view_slot) {
        if (dom_tree_root(parent,false)!=v->document->root) {
            v->covered_revision=v->document->revision;
            return;
        }
        if (ancestor_pending_in_patch(v,parent)) {
            if (attribute) v->attribute_change=true;
            v->covered_revision=v->document->revision;
            return;
        }
        uint32_t h=hidden_abs_container(v,parent);
        if (h && record_dirty_subtree(v,h)) {
            if (attribute) v->attribute_change=true;
            v->covered_revision=v->document->revision;
        }
        return;
    }
    uint32_t slot=parent->view_slot;
    ViewNode *box=&v->nodes[slot-1];
    if (attribute) {
        v->attribute_change=true;
    } else if (!box->changed_next) {
        box->changed_next=v->changed_first ? v->changed_first : UINT32_MAX;
        v->changed_first=slot;
    }
    v->covered_revision=v->document->revision;
}
static bool aster_layout_boundary_ok(const AsterView *v,uint32_t i);

static bool subtree_oof_self_contained(const AsterView *v,uint32_t i)
{
    uint32_t end=v->nodes[i].subtree_end;
    for(uint32_t j=i+1;j<end;++j){
        const ViewNode *dn=&v->nodes[j];
        if(!view_out_of_flow(dn))continue;
        if(dn->style && dn->style->values[CSS_POSITION].keyword==CSS_POSITION_FIXED)return false;
        if(dn->positioning_parent<i || dn->positioning_parent>=end)return false;
    }
    return true;
}

uint32_t view_dirty_boundary_for(const AsterView *v,uint32_t idx,bool allow_self)
{
    if(!v || !v->count || idx>=v->count)return 0;
    uint32_t start=allow_self ? idx : v->nodes[idx].parent;
    for(uint32_t i=start;i && i!=UINT32_MAX;i=v->nodes[i].parent){
        const ViewNode *n=&v->nodes[i];
        if(!n->parent || n->parent==UINT32_MAX || n->kind!=VIEW_BLOCK || !n->laid_out || !n->style || !n->z_draw || n->stack_context!=i)
            continue;
        if(n->sticky_slot || !n->box.height_definite || !(n->box.content_width>0))continue;
        if(dom_name_in(n->node,"html body"))continue;
        if(view_has_filter(n) || view_has_backdrop(n) || view_has_mask(n->style))continue;
        if(view_layer_overlaps(&v->compositor,n->z_draw))continue;
        if(view_aster_layout_isolated(n->style) && subtree_oof_self_contained(v,i))return i;
        if(view_contains_contents(n) && subtree_oof_self_contained(v,i))return i;
        if(view_out_of_flow(n)){
            const CssComputed *s=n->style;
            bool fixed_w=(s->values[CSS_WIDTH].kind==CSS_COMPUTED_NUMBER || s->values[CSS_WIDTH].kind==CSS_COMPUTED_PERCENT) ||
                (!css_computed_keyword(s,CSS_LEFT,"auto") && !css_computed_keyword(s,CSS_RIGHT,"auto"));
            if(fixed_w && subtree_oof_self_contained(v,i))return i;
            continue;
        }
        if(n->subtree_end-i>256)continue;
        if(n->style->values[CSS_WIDTH].kind!=CSS_COMPUTED_NUMBER ||
           n->style->values[CSS_HEIGHT].kind!=CSS_COMPUTED_NUMBER ||
           !(view_orders_items(n) || css_computed_keyword(n->style,CSS_DISPLAY,"flow-root") ||
             (view_user_scrollable(v,i,0) && view_user_scrollable(v,i,1))))continue;
        bool anc_ok=true;
        for(uint32_t j=i;j;j=v->nodes[j].parent){
            const ViewNode *a=&v->nodes[j];
            if(a->kind!=VIEW_BLOCK || view_floats(v,j) || view_out_of_flow(a) ||
               (j!=i && (view_orders_items(a) || a->intrinsics_valid))){anc_ok=false;break;}
        }
        if(anc_ok && subtree_oof_self_contained(v,i))return i;
    }
    return 0;
}

bool view_record_dirty_boundary(AsterView *v,uint32_t boundary_idx,uint8_t flags)
{
    if(!v || !boundary_idx || boundary_idx>=v->count)return false;
    AsterNode *node=v->nodes[boundary_idx].node;
    if(!node)return false;
    for(unsigned i=0;i<v->dirty_boundary_count;++i){
        if(v->dirty_boundaries[i].node==node){
            v->dirty_boundaries[i].flags|=flags;
            return true;
        }
    }
    if(v->dirty_boundary_count>=16){
        v->dirty_boundary_overflow=true;
        return false;
    }
    if(aster_node_retain(node)!=ASTER_OK){
        v->dirty_boundary_overflow=true;
        return false;
    }
    v->dirty_boundaries[v->dirty_boundary_count].node=node;
    v->dirty_boundaries[v->dirty_boundary_count].flags=flags;
    ++v->dirty_boundary_count;
    return true;
}

#if SVG_ENABLE
static bool svg_subtree_has_reference(AsterNode *root)
{
    for(AsterNode *p=root;p;p=dom_subtree_next(p,root)){
        if(p->ns!=ASTER_NS_SVG || p->type!=ASTER_NODE_ELEMENT)continue;
        if(aster_node_attribute(p,"id",NULL).length || svg_definition(p))return true;
    }
    return false;
}
static bool dom_subtree_has_svg(AsterNode *root)
{
    for(AsterNode *p=root;p;p=dom_subtree_next(p,root)){
        if(p->type==ASTER_NODE_ELEMENT && p->ns==ASTER_NS_SVG)return true;
    }
    return false;
}
static bool other_view_svg_exists(const AsterView *v,const AsterNode *container)
{
    uint32_t lo=UINT32_MAX,hi=0;
    if(container && container->view_slot && container->view_slot<=v->count){
        lo=container->view_slot-1;
        hi=v->nodes[lo].subtree_end;
    }
    for(size_t i=1;i<v->count;++i){
        if(i>=lo && i<hi)continue;
        if(view_svg(&v->nodes[i]))return true;
    }
    return false;
}
static void damage_all_view_svgs(AsterView *v)
{
    v->svg_dirty=v->svg_dirty_all=true;
    for(size_t i=1;i<v->count;++i)if(view_svg(v->nodes+i))view_damage_box(v,(uint32_t)i);
}
#endif
void view_tree_change(void *opaque,AsterNode *parent,AsterNode *child,bool inserted,bool connected)
{
    AsterView *v=opaque;
    if(v->busy || !v->count)return;
#if SVG_ENABLE
    if(connected && parent && parent->ns==ASTER_NS_SVG){
        view_svg_changed(v,parent);
        if(child && svg_subtree_has_reference(child))damage_all_view_svgs(v);
        v->tree_op_overflow=true;
        return;
    }
    if(connected && v->has_svg && child && dom_subtree_has_svg(child) && other_view_svg_exists(v,parent)){
        damage_all_view_svgs(v);
    }
#endif
    if(v->covered_revision+1!=v->document->revision)return;
    if(!connected){
        v->covered_revision=v->document->revision;
        return;
    }
    if(v->tree_op_overflow || !parent){v->tree_op_overflow=true;return;}
    uint32_t hidden_h=hidden_abs_container(v,parent);
    if(hidden_h){
        if(record_dirty_subtree(v,hidden_h))v->covered_revision=v->document->revision;
        else v->tree_op_overflow=true;
        return;
    }
    if(!parent->view_slot || parent->view_slot>v->count || !child){
        if(parent && !parent->view_slot && ancestor_pending_in_patch(v,parent)){
            v->covered_revision=v->document->revision;
            return;
        }
        v->tree_op_overflow=true;
        return;
    }
    uint32_t p=parent->view_slot-1;
    /* Direct out-of-flow overlay removal (e.g. closing DishModal or Toast): unlink in O(child). */
    if(!inserted && child->type==ASTER_NODE_ELEMENT && child->view_slot && child->view_slot<=v->count){
        const ViewNode *cn=&v->nodes[child->view_slot-1];
        if(cn->parent==p && cn->style && view_out_of_flow(cn) &&
           (cn->z_draw || v->nodes[p].z_draw)){
            if(v->tree_op_count>=32){v->tree_op_overflow=true;return;}
            if(aster_node_retain(parent)!=ASTER_OK){v->tree_op_overflow=true;return;}
            if(aster_node_retain(child)!=ASTER_OK){aster_node_release(parent);v->tree_op_overflow=true;return;}
            v->tree_ops[v->tree_op_count].parent=parent;
            v->tree_ops[v->tree_op_count].child=child;
            v->tree_ops[v->tree_op_count].inserted=false;
            ++v->tree_op_count;
            v->covered_revision=v->document->revision;
            return;
        }
    }
    /* In-flow or nested DOM mutation inside a self-contained dirty boundary (e.g. card, topbar, modal). */
    uint32_t boundary=view_dirty_boundary_for(v,p,true);
    if(boundary){
        if(view_record_dirty_boundary(v,boundary,VIEW_DIRTY_TREE|VIEW_DIRTY_LAYOUT|VIEW_DIRTY_PAINT)){
            v->covered_revision=v->document->revision;
            return;
        }
        v->tree_op_overflow=true;
        return;
    }
    /* Direct out-of-flow overlay insertion under a top-level container (e.g. .kiosk-stage or body). */
    if(inserted && child->type==ASTER_NODE_ELEMENT && child->ns==ASTER_NS_HTML &&
       parent->ns==ASTER_NS_HTML && !dom_name_in(parent,"html")){
        if(v->tree_op_count>=32){v->tree_op_overflow=true;return;}
        if(aster_node_retain(parent)!=ASTER_OK){v->tree_op_overflow=true;return;}
        if(aster_node_retain(child)!=ASTER_OK){aster_node_release(parent);v->tree_op_overflow=true;return;}
        v->tree_ops[v->tree_op_count].parent=parent;
        v->tree_ops[v->tree_op_count].child=child;
        v->tree_ops[v->tree_op_count].inserted=true;
        ++v->tree_op_count;
        v->covered_revision=v->document->revision;
        return;
    }
    v->tree_op_overflow=true;
}
void view_range_change(void *opaque,AsterNode *n)
{
    AsterView *v=opaque;
    if(v->busy || !n->view_slot || v->covered_revision+1!=v->document->revision)return;
    view_damage_node(v,n);
    view_range_mark(v,n->view_slot-1);
    v->range_change=true;
    v->covered_revision=v->document->revision;
}
void view_control_value_change(void *opaque,AsterNode *n)
{
    AsterView *v=opaque;
    if(v->busy || !v->count || v->covered_revision+1!=v->document->revision)return;
    if(!n->view_slot){
        if(dom_tree_root(n,false)!=v->document->root || !hidden_abs_container(v,n))
            v->covered_revision=v->document->revision;
        return;
    }
    if(n->view_slot>v->count)return;
    uint32_t idx=n->view_slot-1;
    if(!v->nodes[idx].control)return;
    for(unsigned i=0;i<v->control_change_count;++i)if(v->control_change_nodes[i]==idx){
        v->covered_revision=v->document->revision;
        return;
    }
    if(v->control_change_count>=8)return;
    v->control_change_nodes[v->control_change_count++]=idx;
    v->covered_revision=v->document->revision;
}
void view_changes_clear(AsterView *v)
{
    uint32_t slot=v->changed_first;
    while (slot && slot!=UINT32_MAX) {
        ViewNode *box=&v->nodes[slot-1];
        slot=box->changed_next;
        box->changed_next=0;
    }
    v->changed_first=0;
    v->motion_size_count=0;
    v->bg_grad_count=0;
    v->shadow_dirty_count=0;
    v->bg_check_count=0;
    v->control_change_count=0;
    for(unsigned i=0;i<v->tree_op_count;++i){
        aster_node_release(v->tree_ops[i].parent);
        aster_node_release(v->tree_ops[i].child);
    }
    v->tree_op_count=0;
    for(unsigned i=0;i<v->dirty_subtree_count;++i)
        aster_node_release(v->dirty_subtrees[i]);
    v->dirty_subtree_count=0;
    for(unsigned i=0;i<v->dirty_boundary_count;++i)
        aster_node_release(v->dirty_boundaries[i].node);
    v->dirty_boundary_count=0;
    v->attribute_change=v->range_change=v->motion_size_overflow=v->tree_op_overflow=v->dirty_boundary_overflow=false;
}
static bool text_slot(AsterView *v,ViewNode *box)
{
    AsterNode *text=box->node->first;
    return text && text==box->node->last && text->type==ASTER_NODE_TEXT && text->data.length &&
        box->first!=UINT32_MAX && box->first==box->last &&
        v->nodes[box->first].kind==VIEW_TEXT && view_node_real(&v->nodes[box->first]) &&
        v->nodes[box->first].node->data.length;
}
static bool text_box_in_place_ok(const AsterView *v,const ViewNode *box)
{
    uint32_t vn=box->first;
    for(const AsterNode *ch=box->node->first;ch;ch=ch->next){
        if(ch->type==ASTER_NODE_COMMENT)continue;
        if(ch->type!=ASTER_NODE_TEXT)return false;
        if(vn==UINT32_MAX || v->nodes[vn].kind!=VIEW_TEXT || v->nodes[vn].node!=ch)return false;
        vn=v->nodes[vn].next;
    }
    return vn==UINT32_MAX;
}
bool view_text_style_stable(AsterView *v)
{
    if ((!v->changed_first && !v->range_change) || v->attribute_change || v->control_change_count || v->tree_op_count || v->tree_op_overflow || v->dirty_subtree_count || v->dirty || v->styles->dirty ||
        v->styles->animation_dirty || v->styles->revision<v->revision || v->styles->revision>v->document->revision ||
        v->covered_revision!=v->document->revision) return false;
    for (uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next)
        if (!text_slot(v,&v->nodes[slot-1])) return false;
    return true;
}
bool view_commit_text_style(AsterView *v)
{
    if(v->styles->motion_active || !view_text_style_stable(v))return false;
    v->styles->revision=v->document->revision;
    return true;
}
/* Equal visual advances, line boxes and bidi runs preserve the retained hit
 * fragments. Glyph IDs and UTF-8 offsets come from the replacement layout. */
static bool same_fragments(const ViewParagraph *a,const ViewParagraph *b)
{
    if (!b || a->count!=b->count || a->anchor_count!=b->anchor_count || a->empty || b->empty) return false;
    for (size_t i=0;i<a->count;++i) {
        ViewRunInfo *r=&a->runs[i],*s=&b->runs[i];
        if (r->node!=s->node || r->kind!=s->kind || r->ascent!=s->ascent || r->descent!=s->descent ||
            r->begin!=s->begin || r->end!=s->end) return false;
    }
    for (size_t i=0;i<a->anchor_count;++i)
        if (a->anchors[i].node!=b->anchors[i].node || a->anchors[i].offset!=b->anchors[i].offset) return false;
    AsterTextMetrics x=aster_text_metrics(a->layout),y=aster_text_metrics(b->layout);
    if (x.lines!=1 || y.lines!=1 || x.height!=y.height || x.glyphs!=y.glyphs) return false;
    const AsterTextLine *l=aster_text_lines(a->layout),*r=aster_text_lines(b->layout);
    if (l->x!=r->x || l->baseline!=r->baseline || l->width!=r->width || l->height!=r->height || l->top!=r->top) return false;
    const AsterGlyph *g=aster_text_glyphs(a->layout),*h=aster_text_glyphs(b->layout);
    for (size_t i=0;i<x.glyphs;++i)
        if (g[i].advance!=h[i].advance || g[i].bidi_level!=h[i].bidi_level || g[i].span!=h[i].span || g[i].cluster!=h[i].cluster) return false;
    return true;
}
/* A definite, unshrunk flex item keeps its allocation when both content
 * minima fit the old width. Intrinsic keywords require the normal solver. */
static bool fixed_inline_size(const AsterView *v,const ViewNode *box,double old_min)
{
    const CssComputed *s=box->style;
    const ViewNode *parent=&v->nodes[box->parent];
    if (!view_is_flex(parent) || !css_computed_keyword(parent->style,CSS_FLEX_DIRECTION,"row") ||
        !css_computed_keyword(s,CSS_FLEX_BASIS,"auto") ||
        s->values[CSS_WIDTH].kind!=CSS_COMPUTED_NUMBER ||
        !css_computed_keyword(s,CSS_MIN_WIDTH,"auto") || !css_computed_keyword(s,CSS_MAX_WIDTH,"none")) return false;
    return old_min<=box->box.content_width && box->min_content<=box->box.content_width &&
        s->values[CSS_WIDTH].data.number==box->box.content_width;
}
/* A single-direction text leaf has one hit fragment on this line. Its
 * horizontal advance may change inside the box without changing any sibling. */
static bool replace_fragment(AsterView *v,ViewNode *box,const ViewParagraph *old,const ViewParagraph *next)
{
    if (!next || box->first!=box->last || old->count!=1 || next->count!=1 ||
        old->anchor_count || next->anchor_count || next->runs[0].node!=box->first) return false;
    ViewNode *leaf=&v->nodes[box->first];
    if (leaf->kind!=VIEW_TEXT || leaf->fragment_first==UINT32_MAX || leaf->fragment_first!=leaf->fragment_last) return false;
    AsterTextMetrics a=aster_text_metrics(old->layout),b=aster_text_metrics(next->layout);
    if (a.lines!=1 || b.lines!=1 || !b.glyphs || a.height!=b.height) return false;
    const AsterTextLine *x=aster_text_lines(old->layout),*y=aster_text_lines(next->layout);
    if(x->baseline!=y->baseline || x->height!=y->height || x->top!=y->top || x->x<0 || y->x<0 ||
        x->x+x->width>box->box.content_width || y->x+y->width>box->box.content_width) return false;
    const AsterGlyph *glyphs=aster_text_glyphs(next->layout);
    double advance=0;
    for(size_t i=0;i<b.glyphs;++i) {
        if(glyphs[i].bidi_level!=glyphs[0].bidi_level || glyphs[i].font==UINT32_MAX || glyphs[i].advance<0) return false;
        advance+=glyphs[i].advance;
    }
    ViewFragment *fragment=&v->fragments[leaf->fragment_first];
    fragment->rect=(AsterRect){old->x+y->x,old->y+y->baseline-next->runs[0].ascent,
        advance,next->runs[0].ascent+next->runs[0].descent};
    fragment->group=glyphs[0].bidi_level;
    leaf->bounds=fragment->rect;
    return true;
}
static bool in_classic_auto_scroller(const AsterView *v,uint32_t index)
{
    if (!v || !v->owner || v->owner->config.scrollbar_mode!=ASTER_SCROLLBAR_CLASSIC) return false;
    for (uint32_t i=index;i && i!=UINT32_MAX;i=v->nodes[i].parent) {
        if (view_scrollbar_element_classic(v,i)) {
            const CssComputed *s=v->nodes[i].style;
            if (s->values[CSS_OVERFLOW_X].keyword==4 || s->values[CSS_OVERFLOW_Y].keyword==4) return true;
        }
    }
    return false;
}
static uint32_t reflow_boundary_for_slot(AsterView *v,uint32_t idx);
static AsterStatus update_paragraph(AsterView *v,uint32_t index,bool *stable)
{
    ViewNode *box=&v->nodes[index];
    ViewParagraph *old=box->paragraphs;
    if (!old || old->float_aware || old->next || !old->count) return ASTER_OK;
    double min_width=box->min_content,max_width=box->max_content;
    if (box->intrinsics_valid) {
        box->intrinsics_valid=false;
        AsterStatus status=view_intrinsics(v,index,0);
        if (status!=ASTER_OK) return status;
        if ((min_width!=box->min_content || max_width!=box->max_content) && !fixed_inline_size(v,box,min_width)) {
            if(v->owner->update_probe)++v->owner->update_probe->intrinsic_changes;
            return ASTER_OK;
        }
    }
    ViewParagraph *replacement=NULL;
    AsterStatus status=view_shape_inline_content(v,index,&replacement);
    if (status!=ASTER_OK) return status;
    if (same_fragments(old,replacement) || (!in_classic_auto_scroller(v,index) && replace_fragment(v,box,old,replacement))) {
        for(size_t i=0;i<old->anchor_count;++i)replacement->anchors[i].group=old->anchors[i].group;
        replacement->first_line=old->first_line;
        replacement->x=old->x;
        replacement->y=old->y;
        /* Paint-order items borrow the paragraph address. Exchange its
         * contents so they remain valid until the next paint rebuild. */
        view_damage_paragraph(v,old);
        view_damage_paragraph(v,replacement);
        bool refreshed=false;
        status=view_repaint_paragraph(v,old,replacement,&refreshed);
        if(status!=ASTER_OK){view_paragraph_free(v,replacement);return status;}
        ViewParagraph swap=*old; *old=*replacement; *replacement=swap;
        if(!refreshed && !v->paint_dirty){
            uint32_t iso_b=reflow_boundary_for_slot(v,index);
            if(iso_b!=UINT32_MAX && v->nodes[iso_b].z_draw && view_aster_layout_isolated(v->nodes[iso_b].style)){
                status=view_repaint_z_group(v,iso_b);
                if(status!=ASTER_OK){view_paragraph_free(v,replacement);return status;}
            }else{
                view_paint_clear(v);v->paint_dirty=true;
            }
        }
        ++v->local_paragraphs;
        *stable=true;
    }
    if(!*stable && v->owner->update_probe)++v->owner->update_probe->fragment_changes;
    view_paragraph_free(v,replacement);
    return ASTER_OK;
}
static bool aster_layout_boundary_ok(const AsterView *v,uint32_t i)
{
    const ViewNode *n=&v->nodes[i];
    if(!n->parent || n->kind!=VIEW_BLOCK || !n->laid_out || !view_aster_layout_isolated(n->style))
        return false;
    if(!(n->box.content_width>0) || !n->box.height_definite)
        return false;
    for(uint32_t j=i+1;j<n->subtree_end;++j)
        if(view_out_of_flow(&v->nodes[j]))return false;
    return true;
}
/* A definite independent formatting context has a known exterior allocation.
 * Retry ordinary document layout if its outer metrics or dependencies change. */
static uint32_t reflow_boundary(AsterView *v)
{
    uint32_t last=v->changed_first-1,first=last;
    for(uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next){
        if(slot-1<first)first=slot-1;
        if(slot-1>last)last=slot-1;
    }
    for(uint32_t i=first;i;i=v->nodes[i].parent){
        ViewNode *n=&v->nodes[i];
        if(n->subtree_end<=last || !n->parent || n->kind!=VIEW_BLOCK || !n->laid_out)continue;
        if(aster_layout_boundary_ok(v,i))return i;
        if(view_out_of_flow(n)){
            const CssComputed *s=n->style;
            bool fixed_w=(s->values[CSS_WIDTH].kind==CSS_COMPUTED_NUMBER || s->values[CSS_WIDTH].kind==CSS_COMPUTED_PERCENT) ||
                (!css_computed_keyword(s,CSS_LEFT,"auto") && !css_computed_keyword(s,CSS_RIGHT,"auto"));
            if(!fixed_w || !n->box.height_definite || !(n->box.content_width>0))continue;
            bool clean=true;
            for(uint32_t j=i+1;j<n->subtree_end;++j)if(view_out_of_flow(&v->nodes[j])){clean=false;break;}
            if(clean)return i;
            continue;
        }
        if(n->style->values[CSS_WIDTH].kind!=CSS_COMPUTED_NUMBER ||
           n->style->values[CSS_HEIGHT].kind!=CSS_COMPUTED_NUMBER ||
           !(view_orders_items(n) || css_computed_keyword(n->style,CSS_DISPLAY,"flow-root") ||
             (view_user_scrollable(v,i,0) && view_user_scrollable(v,i,1))))continue;
        bool anc_ok=true;
        for(uint32_t j=i;j;j=v->nodes[j].parent){
            ViewNode *a=&v->nodes[j];
            if(a->kind!=VIEW_BLOCK || view_floats(v,j) || view_out_of_flow(a) ||
               (j!=i && (view_orders_items(a) || a->intrinsics_valid))){anc_ok=false;break;}
        }
        if(!anc_ok)continue;
        bool desc_ok=true;
        for(uint32_t j=i+1;j<n->subtree_end;++j)if(view_out_of_flow(&v->nodes[j])){desc_ok=false;break;}
        if(desc_ok)return i;
    }
    return 0;
}
static AsterStatus reflow_boundary_box(AsterView *v,uint32_t i,bool *done)
{
    *done=false;
    ViewNode *n=&v->nodes[i],*parent=&v->nodes[n->parent];
    ViewBox exterior=n->box;ViewMargin before=n->before,after=n->after;
    double x=n->x,y=n->y;uint32_t pos_parent=n->positioning_parent;bool through=n->through;
    bool oof=view_out_of_flow(n);
    bool isolated=view_aster_layout_isolated(n->style);
    bool fixed_override=oof || isolated;
    view_damage_node(v,n->node);
    for(uint32_t j=i;j<n->subtree_end;++j){
        v->nodes[j].lc_valid=false;
        v->nodes[j].lc_inner_valid=false;
        v->nodes[j].intrinsics_valid=false;
    }
    AsterStatus status;
    if(fixed_override){
        double ext_w=view_box_outer_content_width(&exterior);
        double ext_h=exterior.height_definite?view_box_outer_content_height(&exterior):NAN;
        ViewOverride ov={.width=ext_w,.height=ext_h,
            .formatting_context=true,.height_definite=exterior.height_definite};
        status=view_layout_box(v,i,ext_w,ext_h,&ov,0);
    }else{
        status=view_layout_box(v,i,parent->box.content_width,
            parent->box.height_definite?parent->box.content_height:NAN,NULL,0);
    }
    if(status!=ASTER_OK)return status;
    if(fabs(view_box_border_width(&n->box)-view_box_border_width(&exterior))>1e-8 ||
       fabs(view_box_border_height(&n->box)-view_box_border_height(&exterior))>1e-8 ||
       (!oof && !isolated && !view_orders_items(parent) && (memcmp(&before,&n->before,sizeof(before)) || memcmp(&after,&n->after,sizeof(after)) || through!=n->through)))
        return ASTER_OK;
    if(memcmp(n->box.scrollbar,exterior.scrollbar,sizeof(exterior.scrollbar))!=0)v->paint_dirty=true;
    n->x=x;n->y=y;n->positioning_parent=pos_parent;n->coords_global=true;
    view_coordinates(v,i,n->subtree_end,true);
    *done=true;
    return ASTER_OK;
}
static AsterStatus refresh_geometry(AsterView *v)
{
    /* Fragment indices are shared by hit testing and scroll metrics. Refresh
     * them from retained geometry without reshaping unrelated paragraphs. */
    v->fragment_count=0;
    for(size_t j=0;j<v->count;++j){
        ViewNode *box=&v->nodes[j];box->fragment_first=box->fragment_last=UINT32_MAX;
        box->has_bounds=false;box->geometry_content=0;
    }
    return view_geometry(v);
}
static AsterStatus reflow_context(AsterView *v,uint32_t i,bool *done)
{
    AsterStatus status=reflow_boundary_box(v,i,done);
    if(status!=ASTER_OK || !*done)return status;
    *done=false;
    status=refresh_geometry(v);
    if(status==ASTER_OK){view_damage_node(v,v->nodes[i].node);++v->context_reflows;*done=true;}
    return status;
}
/* A single-line flex row stretched across a definite-width column keeps its
 * allocation when a label changes advance. Reuse the actual flex constraints
 * and reject the result if anything observable by the column changes. */
static bool single_line_row(const AsterView *v,uint32_t i)
{
    for(uint32_t j=i;j<v->nodes[i].subtree_end;++j){
        const ViewNode *n=&v->nodes[j];
        if(n->kind==VIEW_TEXT)continue;
        if(n->kind!=VIEW_BLOCK || !n->laid_out || n->pseudo || n->scroll || n->transform ||
           view_out_of_flow(n))return false;
        if(j==i)continue;
        const ViewParagraph *p=n->paragraphs;
        if(n->parent!=i || !p || p->next || p->vertical || p->ellipsis || !p->layout ||
           aster_text_metrics(p->layout).lines!=1)return false;
    }
    return true;
}
static uint32_t text_flex_row(const AsterView *v,uint32_t paragraph)
{
    uint32_t i=v->nodes[paragraph].parent;
    if(!i || i>=v->count || v->control_change_count || v->has_sticky || v->has_windows ||
       v->overscan_ready || v->filters || v->backdrop_painted || v->styles->has_containers ||
       in_classic_auto_scroller(v,paragraph))return 0;
    const ViewNode *row=&v->nodes[i];
    if(!view_is_flex(row) || !row->parent || !row->lc_valid || !row->coords_global ||
       !row->box.height_definite || row->positioning_parent!=row->parent ||
       !css_computed_keyword(row->style,CSS_FLEX_DIRECTION,"row") ||
       !css_computed_keyword(row->style,CSS_FLEX_WRAP,"nowrap") ||
       !css_computed_keyword(row->style,CSS_WIDTH,"auto") ||
       row->style->values[CSS_HEIGHT].kind!=CSS_COMPUTED_NUMBER ||
       row->lc_ov_w!=row->box.content_width || row->lc_ov_h!=row->box.content_height)return 0;
    const ViewNode *column=&v->nodes[row->parent];
    if(!view_is_flex(column) || !column->parent || !column->intrinsics_valid ||
       !css_computed_keyword(column->style,CSS_FLEX_DIRECTION,"column") ||
       !css_computed_keyword(column->style,CSS_FLEX_WRAP,"nowrap") ||
       !css_computed_keyword(column->style,CSS_HEIGHT,"auto") ||
       column->style->values[CSS_WIDTH].kind!=CSS_COMPUTED_NUMBER ||
       !css_computed_keyword(column->style,CSS_FLEX_BASIS,"auto") ||
       column->box.content_width!=row->box.content_width ||
       column->min_content>column->box.content_width || column->scroll ||
       !view_is_flex(&v->nodes[column->parent]) ||
       !css_computed_keyword(v->nodes[column->parent].style,CSS_FLEX_DIRECTION,"row"))return 0;
    double width=css_computed_keyword(column->style,CSS_BOX_SIZING,"border-box")?
        view_box_border_width(&column->box):column->box.content_width;
    if(width!=column->style->values[CSS_WIDTH].data.number)return 0;
    return single_line_row(v,i)?i:0;
}
static AsterStatus reflow_text_rows(AsterView *v,const uint32_t *rows,unsigned count,bool *done)
{
    for(unsigned k=0;k<count;++k){
        uint32_t i=rows[k];
        ViewNode *row=&v->nodes[i],*column=&v->nodes[row->parent];
        ViewBox before=row->box;
        double x=row->x,y=row->y,lx=row->local_x,ly=row->local_y;
        double first=row->first_baseline,last=row->baseline;
        bool baseline=row->has_baseline;
        ViewOverride ov={.width=row->lc_ov_w,.height=row->lc_ov_h,.height_definite=true,
                         .formatting_context=true,.shrink_width=true};
        if(row->lc_ov_flags!=view_override_flags(&ov))return ASTER_OK;
        double width=row->lc_width,height=row->lc_height;
        view_damage_node(v,row->node);
        for(uint32_t j=i;j<row->subtree_end;++j)v->nodes[j].intrinsics_valid=false;
        column->intrinsics_valid=column->lc_valid=column->lc_inner_valid=false;
        view_layout_clear(v,i);
        AsterStatus status=view_intrinsics(v,row->parent,0);
        if(status!=ASTER_OK)return status;
        if(column->min_content>column->box.content_width)return ASTER_OK;
        status=view_layout_box(v,i,width,height,&ov,0);
        if(status!=ASTER_OK)return status;
        if(!single_line_row(v,i) || row->box.content_width!=before.content_width || row->box.content_height!=before.content_height ||
           view_box_border_width(&row->box)!=view_box_border_width(&before) ||
           view_box_border_height(&row->box)!=view_box_border_height(&before) ||
           row->has_baseline!=baseline || (baseline && (row->baseline!=last || row->first_baseline!=first)))
            return ASTER_OK;
        row->x=x;row->y=y;row->local_x=lx;row->local_y=ly;row->coords_global=true;
        view_coordinates(v,i,row->subtree_end,true);
    }
    AsterStatus status=refresh_geometry(v);
    if(status!=ASTER_OK)return status;
    for(unsigned k=0;k<count;++k)view_damage_node(v,v->nodes[rows[k]].node);
    if(v->owner->update_probe)v->owner->update_probe->local_flex_rows+=count;
    v->context_reflows+=count;
    *done=true;
    return ASTER_OK;
}
/* Local subtree reflow for CSS width/height transitions and animations whose
 * containing formatting context keeps the same exterior size and intrinsics. */
static uint32_t motion_boundary_for(AsterView *v,uint32_t idx)
{
    for(uint32_t i=v->nodes[idx].parent;i && i!=UINT32_MAX;i=v->nodes[i].parent){
        ViewNode *n=&v->nodes[i];
        if(n->kind!=VIEW_BLOCK || !n->laid_out || n->transform || !(n->box.content_width>0))continue;
        bool clean=true;
        for(uint32_t j=i+1;j<n->subtree_end;++j){
            if(view_out_of_flow(&v->nodes[j]) || view_svg(&v->nodes[j])){clean=false;break;}
        }
        if(!clean)continue;
        const CssComputed *s=n->style;
        if(view_out_of_flow(n)){
            bool fixed_w=(s->values[CSS_WIDTH].kind==CSS_COMPUTED_NUMBER || s->values[CSS_WIDTH].kind==CSS_COMPUTED_PERCENT) ||
                (!css_computed_keyword(s,CSS_LEFT,"auto") && !css_computed_keyword(s,CSS_RIGHT,"auto"));
            if(fixed_w)return i;
            continue;
        }
        /* Layout.1: explicit containment OR implicit definite-size formatting-context boundary. */
        if(n->parent && n->box.height_definite &&
           (view_aster_layout_isolated(s) || view_contains_contents(n) || view_orders_items(n) || css_computed_keyword(s,CSS_DISPLAY,"flow-root") ||
            (view_clips(v,i,0) && view_clips(v,i,1)))){
            return i;
        }
    }
    return 0;
}
static bool motion_boundary_box_only(const AsterView *v,uint32_t i)
{
    const ViewNode *root=&v->nodes[i];
    for(uint32_t j=i;j<root->subtree_end;++j){
        const ViewNode *n=&v->nodes[j];
        if(n->paragraphs || n->kind==VIEW_INLINE || n->kind==VIEW_TEXT)return false;
        if(n->laid_out){
            if((n->kind!=VIEW_BLOCK && n->kind!=VIEW_ATOMIC) ||
               n->fragment_first==UINT32_MAX || v->fragments[n->fragment_first].next!=UINT32_MAX)return false;
            if(n->parent!=UINT32_MAX && v->nodes[n->parent].kind==VIEW_INLINE)return false;
        }
    }
    return true;
}
static bool boundary_has_own_ink(const AsterView *v,uint32_t i)
{
    const ViewNode *n=&v->nodes[i];
    if(!n->style)return true;
    if(n->paragraphs || view_replaced(n) || n->control || view_shadow_present(n) || view_shadow_dynamic(n) ||
       view_background_images(n->style) || view_background_dynamic(n) ||
       view_paint_color(n->style,CSS_BACKGROUND_COLOR).a!=0 ||
       (n->style->values[CSS_OUTLINE_STYLE].keyword!=0 && view_outline_width(n)>0) ||
       view_user_scrollable(v,i,0) || view_user_scrollable(v,i,1))
        return true;
    for(unsigned s=0;s<4;++s)if(n->box.border[s]>0)return true;
    return false;
}
static void damage_motion_boundary(AsterView *v,uint32_t i)
{
    if(view_hidden_by_opacity(v,i))return;
    if(boundary_has_own_ink(v,i)){view_damage_box(v,i);return;}
    for(uint32_t c=v->nodes[i].first;c!=UINT32_MAX;c=v->nodes[c].next)
        view_damage_box(v,c);
}
AsterStatus view_motion_reflow(AsterView *v,bool *reflowed,uint32_t out_boundaries[16],unsigned *out_count)
{
    *reflowed=false;
    if(out_count)*out_count=0;
    bool rev_ok=(v->revision==v->document->revision) ||
        (v->attribute_change && !v->changed_first && !v->range_change && !v->control_change_count && !v->tree_op_count && !v->tree_op_overflow && !v->dirty_subtree_count &&
         v->covered_revision==v->document->revision && v->styles->revision==v->document->revision);
    if(!v->count || !v->motion_size_count || v->motion_size_overflow ||
       v->window_pending || v->image_layout_dirty || !rev_ok ||
       v->layout_width!=v->width || v->layout_height!=v->height ||
       v->layout_environment!=css_document_environment_revision(v->styles) ||
       v->styles->dirty || v->styles->animation_dirty)return ASTER_OK;
    uint32_t boundaries[16];bool b_had_intr[16];unsigned bcount=0;
    for(unsigned k=0;k<v->motion_size_count;++k){
        uint32_t idx=v->motion_size_nodes[k];
        if(!idx || idx>=v->count)return ASTER_OK;
        uint32_t b=motion_boundary_for(v,idx);
        if(!b)return ASTER_OK;
        bool absorbed=false;
        for(unsigned m=0;m<bcount;){
            if(boundaries[m]==b || (b>boundaries[m] && b<v->nodes[boundaries[m]].subtree_end)){
                absorbed=true;break;
            }
            if(boundaries[m]>b && boundaries[m]<v->nodes[b].subtree_end){
                boundaries[m]=boundaries[--bcount];
                continue;
            }
            ++m;
        }
        if(!absorbed)boundaries[bcount++]=b;
    }
    for(unsigned m=0;m<bcount;++m)b_had_intr[m]=v->nodes[boundaries[m]].intrinsics_valid;
    /* Invalidate layout cache ONLY on dirty subtrees and their ancestor chains up to boundaries. */
    for(unsigned k=0;k<v->motion_size_count;++k){
        uint32_t idx=v->motion_size_nodes[k];
        for(uint32_t j=idx;j<v->nodes[idx].subtree_end;++j){
            v->nodes[j].lc_valid=false;
            v->nodes[j].lc_inner_valid=false;
            v->nodes[j].intrinsics_valid=false;
        }
        for(uint32_t p=v->nodes[idx].parent;p && p!=UINT32_MAX;p=v->nodes[p].parent){
            v->nodes[p].lc_valid=false;
            v->nodes[p].lc_inner_valid=false;
            v->nodes[p].intrinsics_valid=false;
            bool is_b=false;
            for(unsigned m=0;m<bcount;++m)if(boundaries[m]==p){is_b=true;break;}
            if(is_b)break;
        }
    }
    struct AsterUpdateProbe *probe=v->owner->update_probe;
    uint64_t start=probe?aster_now_ns(v->owner):0;
    for(unsigned m=0;m<bcount;++m){
        uint32_t i=boundaries[m];
        ViewNode *n=&v->nodes[i];
        ViewBox exterior=n->box;ViewMargin before=n->before,after=n->after;
        double x=n->x,y=n->y;uint32_t pos_parent=n->positioning_parent;bool through=n->through;
        bool had_intr=b_had_intr[m];double old_min=n->min_content,old_max=n->max_content;
        damage_motion_boundary(v,i);
        if(had_intr && !view_out_of_flow(n)){
            AsterStatus ist=view_intrinsics(v,i,0);
            if(ist!=ASTER_OK){if(probe)probe->layout_ns+=aster_now_ns(v->owner)-start;return ist;}
            if(fabs(n->min_content-old_min)>1e-8 || fabs(n->max_content-old_max)>1e-8){
                if(probe)probe->layout_ns+=aster_now_ns(v->owner)-start;
                return ASTER_OK;
            }
        }
        double ext_w=view_box_outer_content_width(&exterior);
        double ext_h=exterior.height_definite?view_box_outer_content_height(&exterior):NAN;
        ViewOverride ov={.width=ext_w,.height=ext_h,
            .formatting_context=true,.height_definite=exterior.height_definite};
        AsterStatus status=view_layout_box(v,i,ext_w,ext_h,&ov,0);
        if(status!=ASTER_OK){if(probe)probe->layout_ns+=aster_now_ns(v->owner)-start;return status;}
        if(fabs(view_box_border_width(&n->box)-view_box_border_width(&exterior))>1e-8 ||
           fabs(view_box_border_height(&n->box)-view_box_border_height(&exterior))>1e-8 ||
           memcmp(n->box.scrollbar,exterior.scrollbar,sizeof(exterior.scrollbar))!=0 ||
           (!view_out_of_flow(n) && (memcmp(&before,&n->before,sizeof(before)) || memcmp(&after,&n->after,sizeof(after)) || through!=n->through))){
            if(probe)probe->layout_ns+=aster_now_ns(v->owner)-start;
            return ASTER_OK;
        }
        n->x=x;n->y=y;n->positioning_parent=pos_parent;n->coords_global=true;
        view_coordinates(v,i,n->subtree_end,true);
    }
    if(probe)probe->layout_ns+=aster_now_ns(v->owner)-start;
    bool local_geom=true;
    for(unsigned m=0;m<bcount;++m)if(!motion_boundary_box_only(v,boundaries[m])){local_geom=false;break;}
    AsterStatus status=ASTER_OK;
    if(local_geom){
        for(unsigned m=0;m<bcount;++m){
            uint32_t i=boundaries[m];
            for(uint32_t j=i;j<v->nodes[i].subtree_end;++j){
                ViewNode *box=&v->nodes[j];
                if(!box->laid_out)continue;
                AsterRect rect={box->x,box->y,view_box_border_width(&box->box),view_box_border_height(&box->box)};
                v->fragments[box->fragment_first].rect=rect;
                box->has_bounds=false;
                view_bounds_add(box,rect);
            }
        }
    }else{
        v->fragment_count=0;
        for(size_t j=0;j<v->count;++j){
            ViewNode *box=&v->nodes[j];box->fragment_first=box->fragment_last=UINT32_MAX;
            box->has_bounds=false;box->geometry_content=0;
        }
        status=view_geometry(v);
    }
    if(status==ASTER_OK){
        for(unsigned m=0;m<bcount;++m)damage_motion_boundary(v,boundaries[m]);
        if(out_boundaries && out_count){memcpy(out_boundaries,boundaries,bcount*sizeof(*boundaries));*out_count=bcount;}
        ++v->context_reflows;
        *reflowed=true;
    }
    return status;
}
static bool reflow_boundaries_visible(AsterView *v,uint32_t out_bounds[8],unsigned *out_count,
                                      AsterNode *hidden_reflow[8],unsigned *hidden_count);
AsterStatus view_update_content(AsterView *v,uint64_t now,bool *handled)
{
    *handled=false;
    if (!v->count || v->tree_op_count || v->tree_op_overflow || v->dirty_subtree_count || (!v->changed_first && !v->attribute_change && !v->range_change && !v->control_change_count) ||
        v->covered_revision!=v->document->revision || v->layout_width!=v->width || v->layout_height!=v->height ||
        v->layout_geometry!=css_document_geometry_revision(v->styles) ||
        v->layout_environment!=css_document_environment_revision(v->styles) || v->styles->animation_dirty) return ASTER_OK;
    for (uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next)
        if (!text_slot(v,&v->nodes[slot-1])) return ASTER_OK;
    uint64_t fonts=view_web_fonts_revision(v->web_fonts);
    if (v->attribute_change || v->control_change_count || v->styles->dirty || v->styles->revision!=v->revision || v->dirty) {
        AsterStatus status=css_document_style_flush_at(v->styles,now);
        if (status!=ASTER_OK) return status;
        /* The regular preservation path refreshes anonymous styles, transforms
         * and paint order after an attribute or interaction style change. */
        if (v->layout_geometry!=css_document_geometry_revision(v->styles)) return ASTER_OK;
    }
    /* Scene caches may borrow old paragraph layouts until the next render.
     * Drop those uses before replacing any paragraph or retrying after OOM. */
    if(v->changed_first && v->paint_dirty)view_paint_clear(v);
    bool relayout=false;
    uint32_t text_rows[8];
    unsigned row_count=0;
    for (uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next) {
        ViewNode *box=&v->nodes[slot-1],*leaf=&v->nodes[box->first];
        AsterNode *text=box->node->first;
        if (text!=leaf->node) {
            AsterStatus status=aster_node_retain(text);
            if (status!=ASTER_OK) return status;
            leaf->node->view_slot=0;
            aster_node_release(leaf->node);
            leaf->node=text;
            text->view_slot=box->first+1;
        }
    }
    for (uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next) {
        uint32_t root=v->nodes[v->nodes[slot-1].first].positioning_parent;
        if (root>=v->count || !root) { relayout=true; row_count=0; break; }
        ViewNode *box=&v->nodes[root];
        if (box->paragraph_updated) continue;
        bool stable=false;
        struct AsterUpdateProbe *probe=v->owner->update_probe;
        uint64_t start=probe?aster_now_ns(v->owner):0;
        AsterStatus status=update_paragraph(v,root,&stable);
        if(probe)probe->layout_ns+=aster_now_ns(v->owner)-start;
        if (status!=ASTER_OK) return status;
        if(!stable){
            if(probe)++probe->unstable_paragraphs;
            relayout=true;
            uint32_t row=text_flex_row(v,root);
            if(!row){row_count=0;break;}
            unsigned k=0;
            while(k<row_count && text_rows[k]!=row)++k;
            if(k==row_count){
                if(row_count==sizeof(text_rows)/sizeof(*text_rows)){row_count=0;break;}
                text_rows[row_count++]=row;
            }
        }
        box->paragraph_updated=true;
    }
    for (uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next) {
        uint32_t root=v->nodes[v->nodes[slot-1].first].positioning_parent;
        if (root<v->count)v->nodes[root].paragraph_updated=false;
    }
    if (!relayout && v->control_change_count) {
        for (unsigned i=0;i<v->control_change_count;++i) {
            uint32_t idx=v->control_change_nodes[i];
            if (idx>=v->count || !v->nodes[idx].control) { relayout=true; break; }
            ViewNode *box=&v->nodes[idx];
            double old_baseline=box->baseline;
            bool old_has_baseline=box->has_baseline;
            ViewOverride ov={.width=box->box.content_width,.height=box->box.content_height,.height_definite=box->box.height_definite};
            view_control_free(v,box);
            AsterStatus status=view_control_layout(v,box,NAN,&ov);
            if (status!=ASTER_OK) return status;
            if (box->has_baseline!=old_has_baseline || box->baseline!=old_baseline) { relayout=true; break; }
            view_damage_box(v,idx);
            v->paint_dirty=true;
        }
    }
    if (fonts!=view_web_fonts_revision(v->web_fonts)) {
        css_document_style_invalidate(v->styles);
        return ASTER_OK;
    }
    if (relayout) {
        bool isolated_local=false;
        if(!row_count && !v->paint_dirty && !v->overscan_ready && !v->picker && !v->filters && !v->backdrop_painted &&
           !v->ui && !v->has_sticky && !v->has_windows && !v->document_highlight && !v->range_change &&
           !v->attribute_change){
            uint32_t iso_bounds[8]; unsigned iso_count=0;
            AsterNode *iso_hidden[8]; unsigned iso_hidden_count=0;
            if(reflow_boundaries_visible(v,iso_bounds,&iso_count,iso_hidden,&iso_hidden_count) &&
               iso_count>0 && iso_hidden_count==0){
                bool all_iso=true;
                for(unsigned k=0;k<iso_count;++k){
                    const ViewNode *bn=&v->nodes[iso_bounds[k]];
                    if(!bn->z_draw || !view_aster_layout_isolated(bn->style)){all_iso=false;break;}
                }
                if(all_iso){
                    struct AsterUpdateProbe *probe=v->owner->update_probe;
                    uint64_t start=probe?aster_now_ns(v->owner):0;
                    AsterStatus status=ASTER_OK;
                    bool all_done=true;
                    for(unsigned k=0;k<iso_count && status==ASTER_OK;++k){
                        bool bdone=false;
                        status=reflow_boundary_box(v,iso_bounds[k],&bdone);
                        if(!bdone){all_done=false;break;}
                    }
                    if(probe)probe->layout_ns+=aster_now_ns(v->owner)-start;
                    if(status!=ASTER_OK)return status;
                    if(fonts!=view_web_fonts_revision(v->web_fonts)){
                        css_document_style_invalidate(v->styles);
                        return ASTER_OK;
                    }
                    if(all_done){
                        if(v->fragment_count+256>v->count*4){
                            v->fragment_count=0;
                            for(size_t j=0;j<v->count;++j){
                                ViewNode *bx=&v->nodes[j];bx->fragment_first=bx->fragment_last=UINT32_MAX;
                                bx->has_bounds=false;bx->geometry_content=0;
                            }
                            status=view_geometry(v);
                        }else{
                            for(unsigned k=0;k<iso_count && status==ASTER_OK;++k){
                                uint32_t b=iso_bounds[k],end=v->nodes[b].subtree_end;
                                for(uint32_t j=b;j<end;++j){
                                    ViewNode *bx=&v->nodes[j];
                                    bx->fragment_first=bx->fragment_last=UINT32_MAX;
                                    bx->has_bounds=false;bx->geometry_content=0;
                                }
                                status=view_geometry_range(v,b,end);
                            }
                        }
                        if(status==ASTER_OK)status=view_paint_order(v);
                        if(status==ASTER_OK){
                            for(size_t pi=0;pi<v->paint_count;++pi){
                                ViewPaintItem *item=&v->paint_items[pi];
                                if(item->kind==VIEW_PAINT_GROUP){
                                    const ViewNode *gn=&v->nodes[item->node];
                                    item->visible=gn->z_draw!=NULL || (gn->style && (gn->style->values[CSS_OPACITY].data.number>0 || (gn->style->animation_active&1)));
                                }
                            }
                            if(v->has_ellipsis)status=view_ellipsis_prepare(v);
                        }
                        for(unsigned k=0;k<iso_count && status==ASTER_OK;++k){
                            view_damage_node(v,v->nodes[iso_bounds[k]].node);
                            status=view_repaint_z_group(v,iso_bounds[k]);
                        }
                        if(status!=ASTER_OK)return status;
                        v->scroll_layout_dirty=true;
                        view_hit_geometry_changed(v);
                        ++v->context_reflows;
                        isolated_local=true;
                    }
                }
            }
        }
        if(!isolated_local){
            view_paint_clear(v);v->paint_dirty=true;
            uint32_t boundary=row_count?0:reflow_boundary(v);
            bool done=false;
            struct AsterUpdateProbe *probe=v->owner->update_probe;
            uint64_t start=probe?aster_now_ns(v->owner):0;
            AsterStatus status=row_count?reflow_text_rows(v,text_rows,row_count,&done):
                boundary?reflow_context(v,boundary,&done):ASTER_OK;
            if(probe)probe->layout_ns+=aster_now_ns(v->owner)-start;
            if(status==ASTER_OK && !done){
                if(probe)++probe->content_full_layouts;
                view_damage_reason(v,"flow");
                v->fragment_count=0;
                for(size_t i=0;i<v->count;++i)v->nodes[i].intrinsics_valid=false;
                view_layout_clear(v,0);
                status=view_layout(v);
            }
#if SVG_ENABLE
            if(v->has_svg)v->svg_dirty=v->svg_dirty_all=true;
#endif
            if (status!=ASTER_OK) return status;
            if (fonts!=view_web_fonts_revision(v->web_fonts)) {
                css_document_style_invalidate(v->styles);
                return ASTER_OK;
            }
            v->dirty=true;
        }
    }
    v->styles->revision=v->revision=v->document->revision;
    if(v->attribute_change && !css_document_paint_fast_only(v->styles))v->paint_dirty=true;
    if(v->range_change && !v->paint_dirty){
        AsterStatus status=view_range_refresh(v);if(status!=ASTER_OK)return status;
    }
    if (!v->dirty && !v->attribute_change && !v->styles->motion_active) *handled=true;
    else v->dirty=true;
    return ASTER_OK;
}

static inline void remap_idx(uint32_t *idx,uint32_t pos,int32_t delta)
{
    if(*idx!=UINT32_MAX && *idx>=pos)*idx=(uint32_t)((int32_t)*idx+delta);
}

static bool overlay_parent_eligible(const AsterView *v,uint32_t p)
{
    if(!p || p>=v->count)return false;
    const ViewNode *n=&v->nodes[p];
    if(!view_node_real(n) || !n->laid_out || !n->style)
        return false;
    if(view_has_filter(n) || view_has_backdrop(n) || view_has_mask(n->style))return false;
    if(n->z_draw && view_layer_overlaps(&v->compositor,n->z_draw))return false;
    for(uint32_t anc=p;anc && anc!=UINT32_MAX;anc=v->nodes[anc].parent){
        if(view_user_scrollable(v,anc,0) || view_user_scrollable(v,anc,1))return false;
        if(anc!=p && view_clips(v,anc,0) && view_clips(v,anc,1))break;
    }
    return true;
}

static bool overlay_insert_subtree_ok(AsterView *v,AsterNode *root,uint32_t parent_idx)
{
    const CssComputed *rstyle=NULL;
    if(css_document_style_get(v->styles,root,&rstyle)!=ASTER_OK || !rstyle)return false;
    uint16_t rdisp=rstyle->values[CSS_DISPLAY].keyword;
    if(rdisp==0 || rdisp==9 || rdisp>=CSS_DISPLAY_TABLE)return false;
    uint16_t rpos=rstyle->values[CSS_POSITION].keyword;
    if(rpos!=CSS_POSITION_ABSOLUTE && rpos!=CSS_POSITION_FIXED)return false;
    if(rstyle->values[CSS_FILTER].kind!=CSS_COMPUTED_KEYWORD ||
#if BACKDROP_FILTER_ENABLE
       rstyle->values[CSS_BACKDROP_FILTER].kind!=CSS_COMPUTED_KEYWORD ||
#endif
       view_has_mask(rstyle))return false;
    bool will_z_wrap=!css_computed_keyword(rstyle,CSS_Z_INDEX,"auto") ||
        (rstyle->animation_active & (1u | CSS_MOTION_TRANSFORM_MASK))!=0 ||
        view_aster_z_wrap(rstyle);
    if(!will_z_wrap && !v->nodes[parent_idx].z_draw)return false;
    /* Verify no unsupported special elements inside the inserted overlay subtree. */
    unsigned count=0;
    for(AsterNode *node=root;node;){
        if(++count>256)return false;
        if(node->type==ASTER_NODE_ELEMENT){
            if(dom_shadow_root(node) || dom_name_in(node,"iframe video audio object embed details dialog input textarea select"))
                return false;
            if(node->ns==ASTER_NS_HTML){
                const CssComputed *style=NULL;
                if(css_document_style_get(v->styles,node,&style)!=ASTER_OK || !style)return false;
                if(style->values[CSS_FILTER].kind!=CSS_COMPUTED_KEYWORD ||
#if BACKDROP_FILTER_ENABLE
                   style->values[CSS_BACKDROP_FILTER].kind!=CSS_COMPUTED_KEYWORD ||
#endif
                   view_has_mask(style))return false;
                if(node!=root && style->values[CSS_POSITION].keyword==CSS_POSITION_FIXED)return false;
                if(style->values[CSS_POSITION].keyword==CSS_POSITION_STICKY)return false;
                if(css_document_window_state(node)>=0)return false;
            }
        }
        if(node->first && node->ns==ASTER_NS_HTML){node=node->first;continue;}
        while(node!=root && !node->next)node=node->parent;
        if(node==root)break;
        node=node->next;
    }
    return count>0;
}

static void remap_changed_and_motion(AsterView *v,uint32_t pos,int32_t delta)
{
    if(v->changed_first && v->changed_first!=UINT32_MAX && v->changed_first-1>=pos)
        v->changed_first=(uint32_t)((int32_t)v->changed_first+delta);
    for(size_t i=0;i<v->count;++i){
        uint32_t cn=v->nodes[i].changed_next;
        if(cn && cn!=UINT32_MAX && cn-1>=pos)
            v->nodes[i].changed_next=(uint32_t)((int32_t)cn+delta);
    }
    for(unsigned k=0;k<v->motion_size_count;++k){
        if(v->motion_size_nodes[k]>=pos)
            v->motion_size_nodes[k]=(uint32_t)((int32_t)v->motion_size_nodes[k]+delta);
    }
}

static AsterStatus abs_splice_nodes(AsterView *v,uint32_t pos,int32_t delta,uint32_t insert_parent)
{
    size_t old_count=v->count;
    if(delta>0 && (size_t)delta>SIZE_MAX-old_count)return ASTER_LIMIT;
    size_t new_count=(size_t)((int64_t)old_count+delta);
    AsterStatus reserve=view_reserve_nodes(v,new_count);
    if(reserve!=ASTER_OK)return reserve;
    if(delta>0){
        if(pos<old_count)memmove(&v->nodes[pos+(uint32_t)delta],&v->nodes[pos],(old_count-pos)*sizeof(*v->nodes));
        memset(&v->nodes[pos],0,(size_t)delta*sizeof(*v->nodes));
    }else if(delta<0){
        if(pos<old_count)memmove(&v->nodes[(uint32_t)((int32_t)pos+delta)],&v->nodes[pos],(old_count-pos)*sizeof(*v->nodes));
    }
    v->count=new_count;
    for(size_t i=0;i<new_count;++i){
        if(delta>0 && i>=pos && i<pos+(size_t)delta)continue;
        ViewNode *n=&v->nodes[i];
        remap_idx(&n->parent,pos,delta);
        remap_idx(&n->first,pos,delta);
        remap_idx(&n->last,pos,delta);
        remap_idx(&n->next,pos,delta);
        remap_idx(&n->positioning_parent,pos,delta);
        remap_idx(&n->paint_first,pos,delta);
        remap_idx(&n->paint_next,pos,delta);
        remap_idx(&n->paint_group,pos,delta);
        remap_idx(&n->stack_context,pos,delta);
        if(delta<0){
            if(n->subtree_end>=pos)n->subtree_end=(uint32_t)((int32_t)n->subtree_end+delta);
        }else{
            if(n->subtree_end>pos)n->subtree_end=(uint32_t)((int32_t)n->subtree_end+delta);
        }
        if(view_node_real(n) && n->node)n->node->view_slot=(uint32_t)(i+1);
        for(ViewParagraph *p=n->paragraphs;p;p=p->next){
            remap_idx(&p->parent,pos,delta);
            for(size_t r=0;r<p->count;++r)remap_idx(&p->runs[r].node,pos,delta);
            for(size_t a=0;a<p->anchor_count;++a)remap_idx(&p->anchors[a].node,pos,delta);
        }
    }
    if(delta>0){
        for(uint32_t a=insert_parent;a!=UINT32_MAX;a=v->nodes[a].parent){
            if(v->nodes[a].subtree_end==pos)v->nodes[a].subtree_end=(uint32_t)((int32_t)pos+delta);
        }
    }
    remap_changed_and_motion(v,pos,delta);
    view_paint_remap_nodes(v,pos,delta);
    return ASTER_OK;
}

/* Move newly appended nodes [tail_start, v->count) into preorder slot `pos` (pos <= tail_start)
 * and remap all existing and newly inserted ViewNode indices. */
static AsterStatus splice_tail_to_pos(AsterView *v,uint32_t pos,uint32_t tail_start,uint32_t insert_parent)
{
    uint32_t m=(uint32_t)v->count-tail_start;
    if(!m)return ASTER_OK;
    if(pos==tail_start){
        for(uint32_t a=insert_parent;a!=UINT32_MAX;a=v->nodes[a].parent){
            if(v->nodes[a].subtree_end==pos)v->nodes[a].subtree_end=pos+m;
        }
        return ASTER_OK;
    }
    ViewNode *tmp=aster_allocate(v->owner,(size_t)m*sizeof(*tmp));
    if(!tmp)return ASTER_NOMEM;
    memcpy(tmp,&v->nodes[tail_start],(size_t)m*sizeof(*tmp));
    memmove(&v->nodes[pos+m],&v->nodes[pos],(size_t)(tail_start-pos)*sizeof(*v->nodes));
    memcpy(&v->nodes[pos],tmp,(size_t)m*sizeof(*tmp));
    aster_free(v->owner,tmp);
    int32_t delta=(int32_t)m;
    int32_t shift=(int32_t)pos-(int32_t)tail_start;
    for(size_t i=0;i<v->count;++i){
        ViewNode *n=&v->nodes[i];
        if(i>=pos && i<pos+m){
            if(n->parent!=UINT32_MAX && n->parent>=tail_start)n->parent=(uint32_t)((int32_t)n->parent+shift);
            if(n->positioning_parent!=UINT32_MAX && n->positioning_parent>=tail_start)n->positioning_parent=(uint32_t)((int32_t)n->positioning_parent+shift);
            if(n->first!=UINT32_MAX && n->first>=tail_start)n->first=(uint32_t)((int32_t)n->first+shift);
            if(n->last!=UINT32_MAX && n->last>=tail_start)n->last=(uint32_t)((int32_t)n->last+shift);
            if(n->next!=UINT32_MAX && n->next>=tail_start)n->next=(uint32_t)((int32_t)n->next+shift);
            if(n->paint_first!=UINT32_MAX && n->paint_first>=tail_start)n->paint_first=(uint32_t)((int32_t)n->paint_first+shift);
            if(n->paint_next!=UINT32_MAX && n->paint_next>=tail_start)n->paint_next=(uint32_t)((int32_t)n->paint_next+shift);
            n->subtree_end=(uint32_t)((int32_t)n->subtree_end+shift);
            if(view_node_real(n) && n->node)n->node->view_slot=(uint32_t)(i+1);
        }else{
            remap_idx(&n->parent,pos,delta);
            remap_idx(&n->first,pos,delta);
            remap_idx(&n->last,pos,delta);
            remap_idx(&n->next,pos,delta);
            remap_idx(&n->positioning_parent,pos,delta);
            remap_idx(&n->paint_first,pos,delta);
            remap_idx(&n->paint_next,pos,delta);
            remap_idx(&n->paint_group,pos,delta);
            remap_idx(&n->stack_context,pos,delta);
            if(n->subtree_end>pos)n->subtree_end=(uint32_t)((int32_t)n->subtree_end+delta);
            if(view_node_real(n) && n->node)n->node->view_slot=(uint32_t)(i+1);
            for(ViewParagraph *p=n->paragraphs;p;p=p->next){
                remap_idx(&p->parent,pos,delta);
                for(size_t r=0;r<p->count;++r)remap_idx(&p->runs[r].node,pos,delta);
                for(size_t a=0;a<p->anchor_count;++a)remap_idx(&p->anchors[a].node,pos,delta);
            }
        }
    }
    for(uint32_t a=insert_parent;a!=UINT32_MAX;a=v->nodes[a].parent){
        if(v->nodes[a].subtree_end==pos)v->nodes[a].subtree_end=pos+m;
    }
    remap_changed_and_motion(v,pos,delta);
    view_paint_remap_nodes(v,pos,delta);
    return ASTER_OK;
}

static void abs_unlink_child(AsterView *v,uint32_t p,uint32_t c)
{
    ViewNode *pn=&v->nodes[p];
    uint32_t prev=UINT32_MAX;
    for(uint32_t cur=pn->first;cur!=UINT32_MAX;cur=v->nodes[cur].next){
        if(cur==c){
            if(prev==UINT32_MAX)pn->first=v->nodes[c].next;
            else v->nodes[prev].next=v->nodes[c].next;
            if(pn->last==c)pn->last=prev;
            break;
        }
        prev=cur;
    }
    prev=UINT32_MAX;
    for(uint32_t cur=pn->paint_first;cur!=UINT32_MAX;cur=v->nodes[cur].paint_next){
        if(cur==c){
            if(prev==UINT32_MAX)pn->paint_first=v->nodes[c].paint_next;
            else v->nodes[prev].paint_next=v->nodes[c].paint_next;
            break;
        }
        prev=cur;
    }
}

static AsterStatus overlay_remove_node(AsterView *v,uint32_t p,uint32_t c,bool *was_z_unmounted)
{
    uint32_t c_end=v->nodes[c].subtree_end;
    uint32_t k=c_end-c;
    view_damage_box(v,c);
    *was_z_unmounted=view_unmount_z_group(v,c);
    view_paint_unlink_range(v,c,c_end);
    view_paint_colors_unlink_range(v,c,c_end);
    view_shadow_unlink_subtree(v,c,c_end);
    view_text_shadow_unlink_range(v,c,c_end);
    view_background_unlink_range(v,c,c_end);
#if SVG_ENABLE
    view_svg_remove_range(v,c,c_end);
#endif
    uint32_t *clink=&v->changed_first;
    while(*clink && *clink!=UINT32_MAX){
        uint32_t slot=*clink,idx=slot-1;
        if(idx>=c && idx<c_end){*clink=v->nodes[idx].changed_next;v->nodes[idx].changed_next=0;}
        else clink=&v->nodes[idx].changed_next;
    }
    abs_unlink_child(v,p,c);
    view_layout_clear(v,c);
    for(uint32_t i=c;i<c_end;++i){
        if(v->nodes[i].node->view_slot==i+1)v->nodes[i].node->view_slot=0;
        aster_node_release(v->nodes[i].node);
        css_computed_destroy(v->nodes[i].owned_style);
    }
    return abs_splice_nodes(v,c_end,-(int32_t)k,UINT32_MAX);
}

static AsterStatus overlay_insert_node(AsterView *v,uint32_t p,AsterNode *child,uint32_t *out_pos)
{
    *out_pos=UINT32_MAX;
    uint32_t next_sib=UINT32_MAX;
    for(AsterNode *s=child->next;s;s=s->next){
        if(s->view_slot && s->view_slot<=v->count && v->nodes[s->view_slot-1].parent==p){
            next_sib=s->view_slot-1;
            break;
        }
    }
    uint32_t pos=next_sib!=UINT32_MAX ? next_sib : v->nodes[p].subtree_end;
    uint32_t tail_start=(uint32_t)v->count;
    uint32_t saved_first=v->nodes[p].first,saved_last=v->nodes[p].last,saved_pfirst=v->nodes[p].paint_first;
    uint32_t saved_last_next=(saved_last!=UINT32_MAX)?v->nodes[saved_last].next:UINT32_MAX;
    uint32_t saved_last_pnext=(saved_last!=UINT32_MAX)?v->nodes[saved_last].paint_next:UINT32_MAX;
    uint32_t tail_root=UINT32_MAX;
    AsterStatus st=view_tree_build_node(v,child,p,&tail_root);
    if(st!=ASTER_OK)return st;
    if(tail_root==UINT32_MAX)return ASTER_OK;
    /* Restore p's child links before splicing so splice_tail_to_pos remaps old links cleanly. */
    v->nodes[p].first=saved_first;
    v->nodes[p].last=saved_last;
    v->nodes[p].paint_first=saved_pfirst;
    if(saved_last!=UINT32_MAX){
        v->nodes[saved_last].next=saved_last_next;
        v->nodes[saved_last].paint_next=saved_last_pnext;
    }
    uint32_t added=(uint32_t)v->count-tail_start;
    st=splice_tail_to_pos(v,pos,tail_start,p);
    if(st!=ASTER_OK)return st;
    if(next_sib!=UINT32_MAX)next_sib+=added;
    /* Link pos into p's first/last/next and paint_first/paint_next before next_sib. */
    ViewNode *pn=&v->nodes[p];
    if(next_sib==UINT32_MAX){
        if(pn->last==UINT32_MAX){pn->first=pos;pn->paint_first=pos;}
        else{v->nodes[pn->last].next=pos;v->nodes[pn->last].paint_next=pos;}
        pn->last=pos;
    }else{
        uint32_t prev=UINT32_MAX;
        for(uint32_t cur=pn->first;cur!=UINT32_MAX;cur=v->nodes[cur].next){
            if(cur==next_sib)break;
            prev=cur;
        }
        v->nodes[pos].next=next_sib;
        if(prev==UINT32_MAX)pn->first=pos;else v->nodes[prev].next=pos;
        prev=UINT32_MAX;
        for(uint32_t cur=pn->paint_first;cur!=UINT32_MAX;cur=v->nodes[cur].paint_next){
            if(cur==next_sib)break;
            prev=cur;
        }
        v->nodes[pos].paint_next=next_sib;
        if(prev==UINT32_MAX)pn->paint_first=pos;else v->nodes[prev].paint_next=pos;
    }
    uint32_t end=v->nodes[pos].subtree_end;
#if SVG_ENABLE
    bool inserted_svg=false;
    for(uint32_t j=pos;j<end;++j){
        if(view_svg(&v->nodes[j])){v->nodes[j].svg_dirty=true;v->svg_dirty=true;v->has_svg=true;inserted_svg=true;}
    }
    if(inserted_svg){
        for(size_t i=1;i<v->count;++i){
            if((i<pos || i>=end) && view_svg(&v->nodes[i])){damage_all_view_svgs(v);break;}
        }
    }
#endif
    /* Lay out overlay root AND any nested position:absolute descendants (e.g. .modal-close). */
    for(uint32_t j=pos;j<end;++j){
        if(!view_out_of_flow(&v->nodes[j]))continue;
        st=view_positioned_layout_node(v,j);
        if(st!=ASTER_OK)return st;
    }
    view_damage_box(v,pos);
    *out_pos=pos;
    return ASTER_OK;
}

static AsterStatus rebuild_dirty_boundary(AsterView *v,AsterNode *b_node,uint8_t flags,
                                          bool *done,bool *need_full_tr)
{
    *done=false;
    if(!b_node || !b_node->view_slot || b_node->view_slot>v->count)return ASTER_OK;
    if(dom_tree_root(b_node,true)!=v->document->root)return ASTER_OK;
    uint32_t b=b_node->view_slot-1;
    ViewNode *bn=&v->nodes[b];
    if((!v->paint_dirty && !bn->z_draw) || !bn->laid_out || !bn->style)return ASTER_OK;
    view_damage_box(v,b);
    if(!(flags & VIEW_DIRTY_TREE) && v->changed_first && v->changed_first!=UINT32_MAX){
        uint32_t end=bn->subtree_end;
        for(uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next){
            uint32_t idx=slot-1;
            if(idx<b || idx>=end)continue;
            ViewNode *box=&v->nodes[idx];
            if(box->first!=UINT32_MAX && box->first==box->last && v->nodes[box->first].kind==VIEW_TEXT){
                AsterNode *text=box->node ? box->node->first : NULL;
                if(text && text==box->node->last && text->type==ASTER_NODE_TEXT){
                    if(text!=v->nodes[box->first].node){
                        AsterStatus st=aster_node_retain(text);
                        if(st!=ASTER_OK)return st;
                        if(v->nodes[box->first].node->view_slot==box->first+1)v->nodes[box->first].node->view_slot=0;
                        aster_node_release(v->nodes[box->first].node);
                        v->nodes[box->first].node=text;
                        text->view_slot=box->first+1;
                    }
                    flags|=VIEW_DIRTY_LAYOUT;
                    continue;
                }
            }
            if(!text_slot(v,box) && !text_box_in_place_ok(v,box)){
                flags|=VIEW_DIRTY_TREE | VIEW_DIRTY_LAYOUT;
                break;
            }
            flags|=VIEW_DIRTY_LAYOUT;
        }
    }
    if(flags & VIEW_DIRTY_TREE){
        uint32_t old_end=bn->subtree_end;
        uint32_t old_children=old_end-(b+1);
        if(old_children){
            view_paint_unlink_range(v,b+1,old_end);
            view_paint_colors_unlink_range(v,b+1,old_end);
            view_shadow_unlink_subtree(v,b+1,old_end);
            view_text_shadow_unlink_range(v,b+1,old_end);
            view_background_unlink_range(v,b+1,old_end);
#if SVG_ENABLE
            view_svg_remove_range(v,b+1,old_end);
#endif
            uint32_t *clink=&v->changed_first;
            while(*clink && *clink!=UINT32_MAX){
                uint32_t slot=*clink,idx=slot-1;
                if(idx>=b+1 && idx<old_end){*clink=v->nodes[idx].changed_next;v->nodes[idx].changed_next=0;}
                else clink=&v->nodes[idx].changed_next;
            }
            for(uint32_t i=b+1;i<old_end;++i){
                view_layout_clear(v,i);
                if(v->nodes[i].node->view_slot==i+1)v->nodes[i].node->view_slot=0;
                aster_node_release(v->nodes[i].node);
                css_computed_destroy(v->nodes[i].owned_style);
            }
            v->nodes[b].first=v->nodes[b].last=v->nodes[b].paint_first=UINT32_MAX;
            v->nodes[b].subtree_end=b+1;
            AsterStatus st=abs_splice_nodes(v,old_end,-(int32_t)old_children,UINT32_MAX);
            if(st!=ASTER_OK)return st;
        }
        uint32_t tail_start=(uint32_t)v->count;
        AsterStatus st=view_tree_build_children(v,b);
        if(st!=ASTER_OK)return st;
        uint32_t nf=v->nodes[b].first,nl=v->nodes[b].last,npf=v->nodes[b].paint_first;
        uint32_t added=(uint32_t)v->count-tail_start;
        v->nodes[b].first=v->nodes[b].last=v->nodes[b].paint_first=UINT32_MAX;
        v->nodes[b].subtree_end=b+1;
        if(added){
            st=splice_tail_to_pos(v,b+1,tail_start,b);
            if(st!=ASTER_OK)return st;
            int32_t shift=(int32_t)(b+1)-(int32_t)tail_start;
            if(nf!=UINT32_MAX)v->nodes[b].first=(uint32_t)((int32_t)nf+shift);
            if(nl!=UINT32_MAX)v->nodes[b].last=(uint32_t)((int32_t)nl+shift);
            if(npf!=UINT32_MAX)v->nodes[b].paint_first=(uint32_t)((int32_t)npf+shift);
#if SVG_ENABLE
            uint32_t new_end=v->nodes[b].subtree_end;
            bool inserted_svg=false;
            for(uint32_t j=b+1;j<new_end;++j){
                if(view_svg(&v->nodes[j])){v->nodes[j].svg_dirty=true;v->svg_dirty=true;v->has_svg=true;inserted_svg=true;}
            }
            if(inserted_svg){
                for(size_t i=1;i<v->count;++i){
                    if((i<b+1 || i>=new_end) && view_svg(&v->nodes[i])){damage_all_view_svgs(v);break;}
                }
            }
#endif
        }
        *need_full_tr=true;
    }
    if(flags & (VIEW_DIRTY_TREE | VIEW_DIRTY_LAYOUT)){
        bool bdone=false;
        AsterStatus st=reflow_boundary_box(v,b,&bdone);
        if(st!=ASTER_OK)return st;
        if(!bdone)return ASTER_OK;
        uint32_t new_end=v->nodes[b].subtree_end;
        for(uint32_t j=b+1;j<new_end;++j){
            if(!view_out_of_flow(&v->nodes[j]))continue;
            st=view_positioned_layout_node(v,j);
            if(st!=ASTER_OK)return st;
        }
        ++v->context_reflows;
    }
    *done=true;
    return ASTER_OK;
}

static void add_dirty_z(AsterNode *list[32],unsigned *count,AsterNode *node)
{
    if(!node)return;
    for(unsigned i=0;i<*count;++i)if(list[i]==node)return;
    if(*count<32)list[(*count)++]=node;
}

bool view_hidden_became_visible(const AsterView *v)
{
    if(!v || !v->has_hidden_layout_dirty)return false;
    for(size_t i=1;i<v->count;++i){
        const ViewNode *n=&v->nodes[i];
        if(!n->hidden_layout_dirty)continue;
        if(!n->style || n->style->values[CSS_OPACITY].data.number>0 || (n->style->animation_active&1))
            return true;
    }
    return false;
}

static AsterStatus defer_hidden_subtree(AsterView *v,AsterNode *h_node)
{
    if(!h_node || !h_node->view_slot || h_node->view_slot>v->count)return ASTER_OK;
    uint32_t h=h_node->view_slot-1;
    uint32_t old_end=v->nodes[h].subtree_end;
    uint32_t old_children=old_end-(h+1);
    if(old_children){
        view_paint_unlink_range(v,h+1,old_end);
        uint32_t *clink=&v->changed_first;
        while(*clink && *clink!=UINT32_MAX){
            uint32_t slot=*clink,idx=slot-1;
            if(idx>=h+1 && idx<old_end){*clink=v->nodes[idx].changed_next;v->nodes[idx].changed_next=0;}
            else clink=&v->nodes[idx].changed_next;
        }
        view_paint_colors_unlink_range(v,h+1,old_end);
        view_shadow_unlink_subtree(v,h+1,old_end);
        view_text_shadow_unlink_range(v,h+1,old_end);
        view_background_unlink_range(v,h+1,old_end);
#if SVG_ENABLE
        view_svg_remove_range(v,h+1,old_end);
#endif
        view_aster_cache_detach_range(v,h+1,old_end,false);
        if(v->nodes[h].z_draw)aster_draw_clear_children(v->nodes[h].z_draw);
        for(uint32_t i=h+1;i<old_end;++i){
            view_layout_clear(v,i);
            if(v->nodes[i].node->view_slot==i+1)v->nodes[i].node->view_slot=0;
            aster_node_release(v->nodes[i].node);
            css_computed_destroy(v->nodes[i].owned_style);
        }
        v->nodes[h].first=v->nodes[h].last=v->nodes[h].paint_first=UINT32_MAX;
        v->nodes[h].subtree_end=h+1;
        AsterStatus st=abs_splice_nodes(v,old_end,-(int32_t)old_children,UINT32_MAX);
        if(st!=ASTER_OK)return st;
    }
    v->nodes[h].hidden_tree_dirty=true;
    v->nodes[h].hidden_layout_dirty=true;
    v->has_hidden_layout_dirty=true;
    return ASTER_OK;
}

static uint32_t reflow_boundary_for_slot(AsterView *v,uint32_t idx)
{
    for(uint32_t i=idx;i;i=v->nodes[i].parent){
        ViewNode *n=&v->nodes[i];
        if(!n->parent || n->kind!=VIEW_BLOCK || !n->laid_out)continue;
        if(aster_layout_boundary_ok(v,i) && n->z_draw)return i;
        if(view_out_of_flow(n)){
            const CssComputed *s=n->style;
            bool fixed_w=(s->values[CSS_WIDTH].kind==CSS_COMPUTED_NUMBER || s->values[CSS_WIDTH].kind==CSS_COMPUTED_PERCENT) ||
                (!css_computed_keyword(s,CSS_LEFT,"auto") && !css_computed_keyword(s,CSS_RIGHT,"auto"));
            if(!fixed_w || !n->box.height_definite || !(n->box.content_width>0))continue;
            bool clean=true;
            for(uint32_t j=i+1;j<n->subtree_end;++j)if(view_out_of_flow(&v->nodes[j])){clean=false;break;}
            if(clean && n->z_draw)return i;
            continue;
        }
        if(n->style->values[CSS_WIDTH].kind!=CSS_COMPUTED_NUMBER ||
           n->style->values[CSS_HEIGHT].kind!=CSS_COMPUTED_NUMBER ||
           !(view_orders_items(n) || css_computed_keyword(n->style,CSS_DISPLAY,"flow-root") ||
             (view_user_scrollable(v,i,0) && view_user_scrollable(v,i,1))))continue;
        bool anc_ok=true;
        for(uint32_t j=i;j;j=v->nodes[j].parent){
            ViewNode *a=&v->nodes[j];
            if(a->kind!=VIEW_BLOCK || view_floats(v,j) || view_out_of_flow(a) ||
               (j!=i && (view_orders_items(a) || a->intrinsics_valid))){anc_ok=false;break;}
        }
        if(!anc_ok)continue;
        bool desc_ok=true;
        for(uint32_t j=i+1;j<n->subtree_end;++j)if(view_out_of_flow(&v->nodes[j])){desc_ok=false;break;}
        if(desc_ok && n->z_draw)return i;
    }
    return UINT32_MAX;
}

static bool reflow_boundaries_visible(AsterView *v,uint32_t out_bounds[8],unsigned *out_count,
                                      AsterNode *hidden_reflow[8],unsigned *hidden_count)
{
    *out_count=0;
    for(uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next){
        uint32_t idx=slot-1;
        uint32_t h=hidden_abs_container(v,v->nodes[idx].node);
        if(h){
            AsterNode *hn=v->nodes[h].node;
            bool seen=false;
            for(unsigned k=0;k<*hidden_count;++k)if(hidden_reflow[k]==hn){seen=true;break;}
            if(!seen && *hidden_count<8)hidden_reflow[(*hidden_count)++]=hn;
            continue;
        }
        uint32_t b=reflow_boundary_for_slot(v,idx);
        if(b==UINT32_MAX)return false;
        bool absorbed=false;
        for(unsigned k=0;k<*out_count;){
            if(out_bounds[k]==b || (b>out_bounds[k] && b<v->nodes[out_bounds[k]].subtree_end)){absorbed=true;break;}
            if(out_bounds[k]>b && out_bounds[k]<v->nodes[b].subtree_end){out_bounds[k]=out_bounds[--(*out_count)];continue;}
            ++k;
        }
        if(!absorbed){
            if(*out_count>=8)return false;
            out_bounds[(*out_count)++]=b;
        }
    }
    return true;
}

static bool node_inside_dirty_boundary(const AsterView *v,uint32_t idx,uint8_t min_flag)
{
    for(unsigned k=0;k<v->dirty_boundary_count;++k){
        if(!(v->dirty_boundaries[k].flags & min_flag))continue;
        AsterNode *bn=v->dirty_boundaries[k].node;
        if(!bn || !bn->view_slot || bn->view_slot>v->count)continue;
        uint32_t b=bn->view_slot-1;
        if(idx>=b && idx<v->nodes[b].subtree_end)return true;
    }
    return false;
}

static AsterStatus finish_local_paint(AsterView *v,
                                      AsterNode *dirty_z[32],unsigned dirty_z_count,
                                      AsterNode *mounted_overlays[32],unsigned mounted_count,
                                      AsterNode *geom_roots[32],unsigned geom_root_count,
                                      AsterNode *box_only_roots[16],unsigned box_only_count,
                                      bool need_full_tr,bool z_changed,
                                      AsterNode *z_key_groups[16],uint8_t z_key_phases[16],unsigned z_key_count,
                                      uint64_t *out_order_ns,uint64_t *out_repaint_ns,
                                      uint64_t *out_tr_ns,uint64_t *out_hit_ns,uint64_t *out_pm_ns)
{
    AsterStatus status=ASTER_OK;
    if(geom_root_count){
        if(v->fragment_count+256>v->count*4){
            v->fragment_count=0;
            for(size_t j=0;j<v->count;++j){
                ViewNode *box=&v->nodes[j];box->fragment_first=box->fragment_last=UINT32_MAX;
                box->has_bounds=false;box->geometry_content=0;
            }
            status=view_geometry(v);
            if(status!=ASTER_OK)return status;
        }else{
            for(unsigned g=0;g<geom_root_count;++g){
                if(!geom_roots[g]->view_slot || geom_roots[g]->view_slot>v->count)continue;
                uint32_t b=geom_roots[g]->view_slot-1;
                uint32_t end=v->nodes[b].subtree_end;
                for(uint32_t j=b;j<end;++j){
                    ViewNode *box=&v->nodes[j];
                    box->fragment_first=box->fragment_last=UINT32_MAX;
                    box->has_bounds=false;box->geometry_content=0;
                }
                status=view_geometry_range(v,b,end);
                if(status!=ASTER_OK)return status;
            }
        }
    }
    if(box_only_count){
        for(unsigned m=0;m<box_only_count;++m){
            if(!box_only_roots[m]->view_slot || box_only_roots[m]->view_slot>v->count)continue;
            uint32_t i=box_only_roots[m]->view_slot-1;
            for(uint32_t j=i;j<v->nodes[i].subtree_end;++j){
                ViewNode *box=&v->nodes[j];
                if(!box->laid_out || box->fragment_first==UINT32_MAX)continue;
                AsterRect rect={box->x,box->y,view_box_border_width(&box->box),view_box_border_height(&box->box)};
                v->fragments[box->fragment_first].rect=rect;
                box->has_bounds=false;
                view_bounds_add(box,rect);
            }
        }
    }
    if(v->has_owned_styles)for(size_t i=1;i<v->count && status==ASTER_OK;++i)if(v->nodes[i].owned_style){
        CssComputed *s=v->nodes[i].owned_style;const CssComputed *parent=v->nodes[v->nodes[i].parent].style;
        status=css_computed_make_writable(s);if(status!=ASTER_OK)break;
        CssComputedValue *values=css_computed_mutable_values(s);
        values[CSS_COLOR]=parent->values[CSS_COLOR];
        values[CSS_VISIBILITY]=parent->values[CSS_VISIBILITY];
        values[CSS_POINTER_EVENTS]=parent->values[CSS_POINTER_EVENTS];
        s->animation_active=parent->animation_active&s->animation_inherited;
        for(unsigned slot=3;slot<CSS_MOTION_WIDTH_SLOT;++slot)if(s->animation_currentcolor&(1u<<slot))values[css_motion_property(slot)]=values[CSS_COLOR];
    }
    if(status!=ASTER_OK)return status;
#if SVG_ENABLE
    bool svg_all_dirty=v->svg_dirty_all;
    if(v->svg_dirty){
        status=view_svg_update(v);
        if(status!=ASTER_OK)return status;
    }
#endif
    uint64_t t_tr=out_tr_ns?aster_now_ns(v->owner):0;
    status=view_transforms(v,!need_full_tr);
    if(out_tr_ns)*out_tr_ns=aster_now_ns(v->owner)-t_tr;
    if(status!=ASTER_OK)return status;
    for(unsigned k=0;k<dirty_z_count;++k){
        if(dirty_z[k]->view_slot)damage_motion_boundary(v,dirty_z[k]->view_slot-1);
    }
    for(unsigned k=0;k<mounted_count;++k){
        if(mounted_overlays[k]->view_slot)view_damage_box(v,mounted_overlays[k]->view_slot-1);
    }
    uint64_t t_ord=out_order_ns?aster_now_ns(v->owner):0;
    status=view_paint_order(v);
    if(out_order_ns)*out_order_ns=aster_now_ns(v->owner)-t_ord;
    if(status!=ASTER_OK)return status;
    for(size_t pi=0;pi<v->paint_count;++pi){
        ViewPaintItem *item=&v->paint_items[pi];
        if(item->kind==VIEW_PAINT_GROUP){
            const ViewNode *gn=&v->nodes[item->node];
            item->visible=gn->z_draw!=NULL || (gn->style && (gn->style->values[CSS_OPACITY].data.number>0 || (gn->style->animation_active&1)));
        }
    }
    uint64_t t_rep=out_repaint_ns?aster_now_ns(v->owner):0;
    if(v->has_ellipsis)status=view_ellipsis_prepare(v);
    if(!v->paint_dirty){
        for(unsigned k=0;k<dirty_z_count && status==ASTER_OK;++k){
            if(!dirty_z[k]->view_slot || dirty_z[k]->view_slot>v->count)continue;
            uint32_t p=dirty_z[k]->view_slot-1;
            if(v->nodes[p].z_draw)status=view_repaint_z_group(v,p);
            else v->paint_dirty=true;
        }
        for(unsigned k=0;k<mounted_count && status==ASTER_OK;++k){
            if(!mounted_overlays[k]->view_slot || mounted_overlays[k]->view_slot>v->count)continue;
            uint32_t idx=mounted_overlays[k]->view_slot-1;
            bool mounted=false;
            status=view_mount_z_group(v,idx,&mounted);
            if(status==ASTER_OK && !mounted)v->paint_dirty=true;
        }
#if SVG_ENABLE
        if(status==ASTER_OK && !v->paint_dirty && svg_all_dirty){
            if(!view_svg_repaint_in_place(v,&status))v->paint_dirty=true;
        }
#endif
    }
    if(out_repaint_ns)*out_repaint_ns=aster_now_ns(v->owner)-t_rep;
    if(status!=ASTER_OK)return status;
    if(z_changed && !v->paint_dirty){
        for(unsigned z=0;z<z_key_count;++z){
            if(!z_key_groups[z] || !z_key_groups[z]->view_slot)continue;
            uint32_t pg=z_key_groups[z]->view_slot-1;
            uint8_t ph=z_key_phases[z];
            unsigned zcnt=0;
            bool all_have_z=true;
            for(uint32_t pi=v->nodes[pg].paint_begin;pi<v->nodes[pg].paint_end;++pi){
                const ViewPaintItem *it=&v->paint_items[pi];
                if(it->phase!=ph)continue;
                if(it->kind!=VIEW_PAINT_GROUP || !v->nodes[it->node].z_draw){all_have_z=false;break;}
                ++zcnt;
            }
            if(all_have_z && zcnt>=2){
                if(!view_reorder_z_siblings(v,pg,ph))v->paint_dirty=true;
            }
        }
    }
    uint64_t t_hit=out_hit_ns?aster_now_ns(v->owner):0;
    v->scroll_layout_dirty=true;
    view_hit_geometry_changed(v);
    if(out_hit_ns)*out_hit_ns=aster_now_ns(v->owner)-t_hit;
    uint64_t t_pm=out_pm_ns?aster_now_ns(v->owner):0;
    if(!v->paint_dirty)status=view_paint_motion(v);
    if(out_pm_ns)*out_pm_ns=aster_now_ns(v->owner)-t_pm;
    if(status==ASTER_OK)status=view_background_resources_sync(v);
    return status;
}

AsterStatus view_apply_dirty_boundaries(AsterView *v,bool *handled)
{
    *handled=false;
    bool scroll_only_damage=v && v->damage_all && v->damage_reason && !strcmp(v->damage_reason,"scroll");
    if(!v || !v->count || !v->dirty_boundary_count || v->dirty_boundary_overflow ||
       v->tree_op_count || v->tree_op_overflow || v->dirty_subtree_count ||
       v->range_change || v->motion_size_overflow || !view_has_retained_target(v) ||
       (v->damage_all && !scroll_only_damage) || (v->paint_dirty && !scroll_only_damage) ||
       v->overscan_ready || v->picker ||
       v->filters || v->backdrop_painted || v->ui || v->has_sticky || v->has_windows ||
       v->window_pending || v->image_layout_dirty || v->document_highlight ||
       v->layout_width!=v->width || v->layout_height!=v->height ||
       v->layout_environment!=css_document_environment_revision(v->styles) ||
       v->styles->defaults_dirty || v->styles->web_effects || v->styles->animation_dirty)
        return ASTER_OK;
#if SVG_ENABLE
    if(v->svg_dirty && v->svg_dirty_all)return ASTER_OK;
#endif
    if(v->revision!=v->document->revision && v->covered_revision!=v->document->revision)
        return ASTER_OK;

    /* If any non-topology geometry change occurred inside a dirty boundary, upgrade to TREE rebuild. */
    bool non_topo=v->styles->non_topo_geometry_revision!=v->layout_non_topo_geometry;

    /* Deduplicate ancestor/descendant dirty boundaries. */
    AsterNode *b_nodes[16]; uint8_t b_flags[16]; unsigned b_cnt=0;
    for(unsigned i=0;i<v->dirty_boundary_count;++i){
        AsterNode *bn=v->dirty_boundaries[i].node;
        uint8_t fl=v->dirty_boundaries[i].flags;
        if(non_topo && (fl & VIEW_DIRTY_LAYOUT))fl|=VIEW_DIRTY_TREE;
        if(!bn || !bn->view_slot || bn->view_slot>v->count)return ASTER_OK;
        if(dom_tree_root(bn,true)!=v->document->root)return ASTER_OK;
        uint32_t b=bn->view_slot-1;
        if(!v->paint_dirty && !v->nodes[b].z_draw)return ASTER_OK;
        bool absorbed=false;
        for(unsigned k=0;k<b_cnt;){
            uint32_t eb=b_nodes[k]->view_slot-1;
            if(eb==b || (b>eb && b<v->nodes[eb].subtree_end)){b_flags[k]|=fl;absorbed=true;break;}
            if(eb>b && eb<v->nodes[b].subtree_end){fl|=b_flags[k];b_nodes[k]=b_nodes[--b_cnt];b_flags[k]=b_flags[b_cnt];continue;}
            ++k;
        }
        if(!absorbed){b_nodes[b_cnt]=bn;b_flags[b_cnt]=fl;++b_cnt;}
    }

    if(v->paint_dirty)view_paint_clear(v);
    AsterNode *dirty_z[32]; unsigned dirty_z_count=0;
    AsterNode *geom_roots[32]; unsigned geom_root_count=0;
    bool need_full_tr=false;
    for(unsigned i=0;i<b_cnt;++i){
        bool bdone=false;
        AsterStatus st=rebuild_dirty_boundary(v,b_nodes[i],b_flags[i],&bdone,&need_full_tr);
        if(st!=ASTER_OK)return st;
        if(!bdone){v->paint_dirty=true;return ASTER_OK;}
        add_dirty_z(dirty_z,&dirty_z_count,b_nodes[i]);
        if((b_flags[i] & (VIEW_DIRTY_TREE | VIEW_DIRTY_LAYOUT)) && geom_root_count<32)
            geom_roots[geom_root_count++]=b_nodes[i];
    }

    bool z_changed=css_document_paint_z_changed(v->styles);
    css_document_paint_fast_reset(v->styles);
    if(v->paint_dirty)view_paint_clear(v);
    AsterNode *z_groups[16]; uint8_t z_phases[16]; unsigned z_key_count=0;
    if(z_changed){
        for(size_t pi=0;pi<v->paint_count;++pi){
            const ViewPaintItem *it=&v->paint_items[pi];
            if(it->kind!=VIEW_PAINT_GROUP || !v->nodes[it->node].z_draw)continue;
            AsterNode *gn=v->nodes[it->group].node;
            bool seen=false;
            for(unsigned z=0;z<z_key_count;++z)if(z_groups[z]==gn && z_phases[z]==it->phase){seen=true;break;}
            if(!seen && z_key_count<16){z_groups[z_key_count]=gn;z_phases[z_key_count]=it->phase;++z_key_count;}
        }
    }
    AsterStatus st=finish_local_paint(v,dirty_z,dirty_z_count,NULL,0,geom_roots,geom_root_count,NULL,0,
                                      need_full_tr,z_changed,z_groups,z_phases,z_key_count,
                                      NULL,NULL,NULL,NULL,NULL);
    if(st!=ASTER_OK)return st;
    v->revision=v->document->revision;
    v->layout_geometry=css_document_geometry_revision(v->styles);
    v->layout_existing_geometry=v->styles->existing_geometry_revision;
    v->layout_non_topo_geometry=v->styles->non_topo_geometry_revision;
    v->dirty=false;
    *handled=true;
    return ASTER_OK;
}

static bool node_is_being_removed(const AsterView *v,const bool op_is_remove[32],uint32_t idx)
{
    for(unsigned i=0;i<v->tree_op_count;++i){
        if(!op_is_remove[i])continue;
        AsterNode *child=v->tree_ops[i].child;
        if(!child || !child->view_slot || child->view_slot>v->count)continue;
        uint32_t c=child->view_slot-1;
        if(idx>=c && idx<v->nodes[c].subtree_end)return true;
    }
    return false;
}

AsterStatus view_apply_tree_ops(AsterView *v,uint64_t now,bool *handled)
{
    *handled=false;
    int bail=0;
    bool has_tree=v->tree_op_count>0;
    bool has_sub=v->dirty_subtree_count>0;
    bool has_bnd=v->dirty_boundary_count>0;
    bool has_text=v->changed_first!=0;
    if((!has_tree && !has_sub && !has_bnd && !has_text) || v->tree_op_overflow || v->dirty_boundary_overflow ||
       v->range_change || v->motion_size_overflow || !v->count || v->covered_revision!=v->document->revision){
        bail=1;goto out_bail;
    }
    bool entry_paint_dirty=v->paint_dirty;
    bool scroll_only_damage=v->damage_all && v->damage_reason && !strcmp(v->damage_reason,"scroll");
    if(!view_has_retained_target(v) || (v->damage_all && !scroll_only_damage) || v->overscan_ready ||
       v->picker || v->filters || v->backdrop_painted || v->ui || v->has_sticky || v->has_windows ||
       v->window_pending || v->image_layout_dirty || v->document_highlight){bail=2;goto out_bail;}
    if(v->layout_width!=v->width || v->layout_height!=v->height ||
       v->layout_environment!=css_document_environment_revision(v->styles) ||
       (v->layout_non_topo_geometry!=v->styles->non_topo_geometry_revision && !has_bnd && !has_sub) ||
       v->styles->animation_dirty){bail=3;goto out_bail;}
    if((has_tree || has_sub || has_bnd) && (v->styles->inv_has_has || v->styles->relational_attributes)){bail=3;goto out_bail;}

    /* Pre-check tree_op parents and visible changed text boxes before flushing styles. */
    for(unsigned i=0;i<v->tree_op_count;++i){
        AsterNode *parent=v->tree_ops[i].parent;
        if(!parent || !parent->view_slot || !overlay_parent_eligible(v,parent->view_slot-1)){bail=4;goto out_bail;}
    }
    if(has_text){
        for(uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next){
            ViewNode *box=&v->nodes[slot-1];
            if(!box->node || dom_tree_root(box->node,true)!=v->document->root)continue;
            if(hidden_abs_container(v,box->node))continue;
            if(node_inside_dirty_boundary(v,slot-1,VIEW_DIRTY_TREE))continue;
            if(!text_slot(v,box) && !text_box_in_place_ok(v,box)){
                uint32_t b=view_dirty_boundary_for(v,slot-1,true);
                if(b && view_record_dirty_boundary(v,b,VIEW_DIRTY_TREE|VIEW_DIRTY_LAYOUT|VIEW_DIRTY_PAINT))continue;
                bail=4;goto out_bail;
            }
        }
    }

    uint64_t before_existing_geom=v->layout_existing_geometry;
    uint64_t before_non_topo=v->layout_non_topo_geometry;
    uint64_t before_fonts=view_web_fonts_revision(v->web_fonts);
    static int pprof_ip_env=-1;
    if(pprof_ip_env<0)pprof_ip_env=getenv("ASTER_ACC2D_PROF")!=NULL?1:0;
    bool pprof_rec=ASTER_PROF_CUR(v->owner)!=NULL;
    bool pprof_ip=(pprof_ip_env!=0) || pprof_rec;
    uint64_t pt0=pprof_ip?aster_now_ns(v->owner):0;
    AsterStatus status=view_web_fonts_sync(v->web_fonts);
    if(status==ASTER_OK)status=css_document_style_flush_at(v->styles,now);
    uint64_t pt_style=pprof_ip?(aster_now_ns(v->owner)-pt0):0;
    if(status!=ASTER_OK)return status;
    if(view_web_fonts_revision(v->web_fonts)!=before_fonts){
        css_document_style_invalidate(v->styles);
        bail=5;goto out_bail;
    }
    if(view_hidden_became_visible(v)){
        v->window_pending=true;v->paint_dirty=true;v->covered_revision=0;
        bail=6;goto out_bail;
    }
    bool still_scroll_only=scroll_only_damage && v->damage_reason && !strcmp(v->damage_reason,"scroll");
    if(v->dirty_boundary_overflow || (!entry_paint_dirty && v->paint_dirty) || v->motion_size_overflow ||
       (v->damage_all && !still_scroll_only) ||
       v->styles->defaults_dirty || v->styles->web_effects || v->styles->animation_dirty){
        bail=6;goto out_bail;
    }
    bool non_topo_changed=v->styles->non_topo_geometry_revision!=before_non_topo;
    if(non_topo_changed && v->dirty_boundary_count==0 && v->dirty_subtree_count==0){bail=6;goto out_bail;}
    if(v->styles->existing_geometry_revision!=before_existing_geom &&
       !v->motion_size_count && !v->dirty_boundary_count && !v->dirty_subtree_count){bail=6;goto out_bail;}
    if(!v->styles->existing_paint_fast_only &&
       !v->dirty_boundary_count && !v->tree_op_count && !v->dirty_subtree_count){bail=6;goto out_bail;}
#if SVG_ENABLE
    if(v->svg_dirty && v->svg_dirty_all){bail=6;goto out_bail;}
#endif

    /* Validate every net tree op before mutating v->nodes[]. */
    bool op_is_remove[32]={0}, op_is_insert[32]={0};
    for(unsigned i=0;i<v->tree_op_count;++i){
        AsterNode *parent=v->tree_ops[i].parent, *child=v->tree_ops[i].child;
        bool later_same=false;
        for(unsigned k=i+1;k<v->tree_op_count;++k)if(v->tree_ops[k].child==child){later_same=true;break;}
        if(later_same)continue;
        if(!parent->view_slot || !overlay_parent_eligible(v,parent->view_slot-1)){bail=7;goto out_bail;}
        uint32_t p=parent->view_slot-1;
        bool in_view=child->view_slot!=0 && child->view_slot<=v->count && v->nodes[child->view_slot-1].node==child;
        bool in_dom=child->parent==parent;
        if(in_view && !in_dom){
            uint32_t c=child->view_slot-1;
            if(v->nodes[c].parent!=p || !v->nodes[c].style || !view_out_of_flow(&v->nodes[c]) ||
               (!v->nodes[c].z_draw && !v->nodes[p].z_draw)){bail=8;goto out_bail;}
            op_is_remove[i]=true;
        }else if(!in_view && in_dom){
            if(!overlay_insert_subtree_ok(v,child,p)){bail=9;goto out_bail;}
            op_is_insert[i]=true;
        }
    }

    /* Verify every dirty hidden subtree is STILL an opacity:0 fixed-size out-of-flow container
     * (skipping any that live inside an overlay being removed in Step 5). */
    AsterNode *d_subs[16]; unsigned d_sub_cnt=0;
    for(unsigned i=0;i<v->dirty_subtree_count;++i){
        AsterNode *hn=v->dirty_subtrees[i];
        if(!hn || !hn->view_slot || hn->view_slot>v->count){bail=6;goto out_bail;}
        if(node_is_being_removed(v,op_is_remove,hn->view_slot-1))continue;
        if(dom_tree_root(hn,true)!=v->document->root || hidden_abs_container(v,hn)!=hn->view_slot-1){
            bail=6;goto out_bail;
        }
        if(d_sub_cnt<16)d_subs[d_sub_cnt++]=hn;
        else{bail=6;goto out_bail;}
    }

    /* Deduplicate dirty boundaries and upgrade LAYOUT->TREE if non-topo geometry changed.
     * Skip boundaries that belong to an overlay subtree being removed in Step 5 so
     * rebuild_dirty_boundary never queries styles on a detached DOM subtree. */
    AsterNode *b_nodes[16]; uint8_t b_flags[16]; unsigned b_cnt=0;
    for(unsigned i=0;i<v->dirty_boundary_count;++i){
        AsterNode *bn=v->dirty_boundaries[i].node;
        uint8_t fl=v->dirty_boundaries[i].flags;
        if(non_topo_changed && (fl & VIEW_DIRTY_LAYOUT))fl|=VIEW_DIRTY_TREE;
        if(!bn || !bn->view_slot || bn->view_slot>v->count){bail=10;goto out_bail;}
        uint32_t b=bn->view_slot-1;
        if(node_is_being_removed(v,op_is_remove,b))continue;
        if(dom_tree_root(bn,true)!=v->document->root){bail=10;goto out_bail;}
        if(!v->paint_dirty && !v->nodes[b].z_draw){bail=10;goto out_bail;}
        bool absorbed=false;
        for(unsigned k=0;k<b_cnt;){
            uint32_t eb=b_nodes[k]->view_slot-1;
            if(eb==b || (b>eb && b<v->nodes[eb].subtree_end)){b_flags[k]|=fl;absorbed=true;break;}
            if(eb>b && eb<v->nodes[b].subtree_end){fl|=b_flags[k];b_nodes[k]=b_nodes[--b_cnt];b_flags[k]=b_flags[b_cnt];continue;}
            ++k;
        }
        if(!absorbed){b_nodes[b_cnt]=bn;b_flags[b_cnt]=fl;++b_cnt;}
    }

    /* Partition text & motion changes into visible boundaries vs dirty boundaries vs hidden containers. */
    AsterNode *hidden_reflow[8]; unsigned hidden_reflow_count=0;
    uint32_t text_bounds[8]; unsigned text_bcount=0;
    if(has_text){
        for(uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next){
            uint32_t idx=slot-1;
            if(node_is_being_removed(v,op_is_remove,idx))continue;
            if(!v->nodes[idx].node || dom_tree_root(v->nodes[idx].node,true)!=v->document->root){bail=10;goto out_bail;}
            if(node_inside_dirty_boundary(v,idx,VIEW_DIRTY_TREE|VIEW_DIRTY_LAYOUT))continue;
            uint32_t h=hidden_abs_container(v,v->nodes[idx].node);
            if(h){
                AsterNode *hn=v->nodes[h].node;
                bool seen=false;
                for(unsigned k=0;k<hidden_reflow_count;++k)if(hidden_reflow[k]==hn){seen=true;break;}
                if(!seen && hidden_reflow_count<8)hidden_reflow[hidden_reflow_count++]=hn;
                continue;
            }
            uint32_t b=reflow_boundary_for_slot(v,idx);
            if(b==UINT32_MAX)b=view_dirty_boundary_for(v,idx,true);
            if(!b || b==UINT32_MAX){bail=10;goto out_bail;}
            bool absorbed=false;
            for(unsigned k=0;k<text_bcount;){
                if(text_bounds[k]==b || (b>text_bounds[k] && b<v->nodes[text_bounds[k]].subtree_end)){absorbed=true;break;}
                if(text_bounds[k]>b && text_bounds[k]<v->nodes[b].subtree_end){text_bounds[k]=text_bounds[--text_bcount];continue;}
                ++k;
            }
            if(!absorbed){
                if(text_bcount>=8){bail=10;goto out_bail;}
                text_bounds[text_bcount++]=b;
            }
        }
    }

    uint32_t m_bounds[16]; bool m_had_intr[16]; unsigned m_bcount=0;
    for(unsigned k=0;k<v->motion_size_count;++k){
        uint32_t idx=v->motion_size_nodes[k];
        if(!idx || idx>=v->count){bail=11;goto out_bail;}
        if(node_is_being_removed(v,op_is_remove,idx))continue;
        if(!v->nodes[idx].node || dom_tree_root(v->nodes[idx].node,true)!=v->document->root){bail=11;goto out_bail;}
        if(node_inside_dirty_boundary(v,idx,VIEW_DIRTY_TREE|VIEW_DIRTY_LAYOUT))continue;
        uint32_t h=hidden_abs_container(v,v->nodes[idx].node);
        if(h){
            AsterNode *hn=v->nodes[h].node;
            bool seen=false;
            for(unsigned z=0;z<hidden_reflow_count;++z)if(hidden_reflow[z]==hn){seen=true;break;}
            if(!seen && hidden_reflow_count<8)hidden_reflow[hidden_reflow_count++]=hn;
            continue;
        }
        uint32_t b=motion_boundary_for(v,idx);
        if(!b || !v->nodes[b].z_draw){bail=11;goto out_bail;}
        bool inside_tb=false;
        for(unsigned tb=0;tb<text_bcount;++tb){
            if(b>=text_bounds[tb] && b<v->nodes[text_bounds[tb]].subtree_end){inside_tb=true;break;}
            if(text_bounds[tb]>b && text_bounds[tb]<v->nodes[b].subtree_end){bail=11;goto out_bail;}
        }
        if(inside_tb)continue;
        bool absorbed=false;
        for(unsigned m=0;m<m_bcount;){
            if(m_bounds[m]==b || (b>m_bounds[m] && b<v->nodes[m_bounds[m]].subtree_end)){absorbed=true;break;}
            if(m_bounds[m]>b && m_bounds[m]<v->nodes[b].subtree_end){m_bounds[m]=m_bounds[--m_bcount];continue;}
            ++m;
        }
        if(!absorbed)m_bounds[m_bcount++]=b;
    }

    bool z_changed=css_document_paint_z_changed(v->styles);
    css_document_paint_fast_reset(v->styles);
    if(v->paint_dirty)view_paint_clear(v);

    AsterNode *z_groups[16]; uint8_t z_phases[16]; unsigned z_key_count=0;
    if(z_changed){
        for(size_t pi=0;pi<v->paint_count;++pi){
            const ViewPaintItem *it=&v->paint_items[pi];
            if(it->kind!=VIEW_PAINT_GROUP || !v->nodes[it->node].z_draw)continue;
            AsterNode *gn=v->nodes[it->group].node;
            bool seen=false;
            for(unsigned z=0;z<z_key_count;++z)if(z_groups[z]==gn && z_phases[z]==it->phase){seen=true;break;}
            if(!seen && z_key_count<16){z_groups[z_key_count]=gn;z_phases[z_key_count]=it->phase;++z_key_count;}
        }
    }

    if(v->paint_dirty)view_paint_clear(v);
    AsterNode *dirty_z[32]; unsigned dirty_z_count=0;
    AsterNode *mounted_overlays[32]; unsigned mounted_count=0;
    AsterNode *geom_roots[32]; unsigned geom_root_count=0;
    AsterNode *box_only_roots[16]; unsigned box_only_count=0;
    bool need_full_tr=false;

    /* 1) Localized visible text boundary reflow (before splicing). */
    uint64_t pt1=pprof_ip?aster_now_ns(v->owner):0;
    for(unsigned tb=0;tb<text_bcount;++tb){
        uint32_t text_boundary=text_bounds[tb];
        for(uint32_t slot=v->changed_first;slot && slot!=UINT32_MAX;slot=v->nodes[slot-1].changed_next){
            uint32_t idx=slot-1;
            if(idx<text_boundary || idx>=v->nodes[text_boundary].subtree_end)continue;
            if(node_is_being_removed(v,op_is_remove,idx))continue;
            ViewNode *box=&v->nodes[idx];
            if(box->first!=UINT32_MAX && box->first==box->last && v->nodes[box->first].kind==VIEW_TEXT){
                AsterNode *text=box->node->first;
                if(text && text==box->node->last && text->type==ASTER_NODE_TEXT && text!=v->nodes[box->first].node){
                    status=aster_node_retain(text);
                    if(status!=ASTER_OK)return status;
                    v->nodes[box->first].node->view_slot=0;
                    aster_node_release(v->nodes[box->first].node);
                    v->nodes[box->first].node=text;
                    text->view_slot=box->first+1;
                }
            }
        }
        bool done=false;
        status=reflow_boundary_box(v,text_boundary,&done);
        if(status!=ASTER_OK)return status;
        if(!done){v->paint_dirty=true;bail=12;goto out_bail;}
        add_dirty_z(dirty_z,&dirty_z_count,v->nodes[text_boundary].node);
        if(geom_root_count<32)geom_roots[geom_root_count++]=v->nodes[text_boundary].node;
        ++v->context_reflows;
    }

    /* 2) Localized visible motion-size boundary reflow (before splicing). */
    if(m_bcount){
        for(unsigned m=0;m<m_bcount;++m)m_had_intr[m]=v->nodes[m_bounds[m]].intrinsics_valid;
        for(unsigned k=0;k<v->motion_size_count;++k){
            uint32_t idx=v->motion_size_nodes[k];
            if(node_is_being_removed(v,op_is_remove,idx))continue;
            if(node_inside_dirty_boundary(v,idx,VIEW_DIRTY_TREE|VIEW_DIRTY_LAYOUT))continue;
            if(hidden_abs_container(v,v->nodes[idx].node))continue;
            bool in_tb=false;
            for(unsigned tb=0;tb<text_bcount;++tb)
                if(idx>=text_bounds[tb] && idx<v->nodes[text_bounds[tb]].subtree_end){in_tb=true;break;}
            if(in_tb)continue;
            for(uint32_t j=idx;j<v->nodes[idx].subtree_end;++j){
                v->nodes[j].lc_valid=false;v->nodes[j].lc_inner_valid=false;v->nodes[j].intrinsics_valid=false;
            }
            for(uint32_t p=v->nodes[idx].parent;p && p!=UINT32_MAX;p=v->nodes[p].parent){
                v->nodes[p].lc_valid=false;v->nodes[p].lc_inner_valid=false;v->nodes[p].intrinsics_valid=false;
                bool is_b=false;
                for(unsigned m=0;m<m_bcount;++m)if(m_bounds[m]==p){is_b=true;break;}
                if(is_b)break;
            }
        }
        for(unsigned m=0;m<m_bcount;++m){
            uint32_t i=m_bounds[m];
            ViewNode *n=&v->nodes[i];
            ViewBox exterior=n->box;ViewMargin before=n->before,after=n->after;
            double x=n->x,y=n->y;uint32_t pos_parent=n->positioning_parent;bool through=n->through;
            double old_min=n->min_content,old_max=n->max_content;
            damage_motion_boundary(v,i);
            if(m_had_intr[m] && !view_out_of_flow(n)){
                status=view_intrinsics(v,i,0);
                if(status!=ASTER_OK)return status;
                if(fabs(n->min_content-old_min)>1e-8 || fabs(n->max_content-old_max)>1e-8){v->paint_dirty=true;bail=13;goto out_bail;}
            }
            double ext_w=view_box_outer_content_width(&exterior);
            double ext_h=exterior.height_definite?view_box_outer_content_height(&exterior):NAN;
            ViewOverride ov={.width=ext_w,.height=ext_h,
                .formatting_context=true,.height_definite=exterior.height_definite};
            status=view_layout_box(v,i,ext_w,ext_h,&ov,0);
            if(status!=ASTER_OK)return status;
            if(fabs(view_box_border_width(&n->box)-view_box_border_width(&exterior))>1e-8 ||
               fabs(view_box_border_height(&n->box)-view_box_border_height(&exterior))>1e-8 ||
               memcmp(n->box.scrollbar,exterior.scrollbar,sizeof(exterior.scrollbar))!=0 ||
               (!view_out_of_flow(n) && (memcmp(&before,&n->before,sizeof(before)) || memcmp(&after,&n->after,sizeof(after)) || through!=n->through))){
                v->paint_dirty=true;bail=14;goto out_bail;
            }
            n->x=x;n->y=y;n->positioning_parent=pos_parent;n->coords_global=true;
            view_coordinates(v,i,n->subtree_end,true);
            add_dirty_z(dirty_z,&dirty_z_count,n->node);
            if(!motion_boundary_box_only(v,i)){if(geom_root_count<32)geom_roots[geom_root_count++]=n->node;}
            else if(box_only_count<16)box_only_roots[box_only_count++]=n->node;
            ++v->context_reflows;
        }
    }

    /* 3) Hidden opacity:0 fixed-size containers: defer layout until visible or queried! */
    for(unsigned i=0;i<d_sub_cnt;++i){
        status=defer_hidden_subtree(v,d_subs[i]);
        if(status!=ASTER_OK)return status;
    }
    for(unsigned i=0;i<hidden_reflow_count;++i){
        AsterNode *hn=hidden_reflow[i];
        if(!hn || !hn->view_slot || hn->view_slot>v->count)continue;
        v->nodes[hn->view_slot-1].hidden_layout_dirty=true;
        v->has_hidden_layout_dirty=true;
    }

    /* 4) Localized dirty-boundary subtree rebuild / reflow / repaint (e.g. card, topbar, modal). */
    for(unsigned i=0;i<b_cnt;++i){
        bool bdone=false;
        status=rebuild_dirty_boundary(v,b_nodes[i],b_flags[i],&bdone,&need_full_tr);
        if(status!=ASTER_OK)return status;
        if(!bdone){v->paint_dirty=true;bail=15;goto out_bail;}
        add_dirty_z(dirty_z,&dirty_z_count,b_nodes[i]);
        if((b_flags[i] & (VIEW_DIRTY_TREE | VIEW_DIRTY_LAYOUT)) && geom_root_count<32)
            geom_roots[geom_root_count++]=b_nodes[i];
    }

    /* 5) Direct out-of-flow overlay removals and insertions (e.g. DishModal, Toast). */
    for(unsigned i=0;i<v->tree_op_count;++i){
        if(!op_is_remove[i] && !op_is_insert[i])continue;
        AsterNode *parent=v->tree_ops[i].parent, *child=v->tree_ops[i].child;
        if(!parent->view_slot || parent->view_slot>v->count){v->paint_dirty=true;bail=16;goto out_bail;}
        uint32_t p=parent->view_slot-1;
        if(op_is_remove[i]){
            if(!child->view_slot || child->view_slot>v->count){v->paint_dirty=true;bail=16;goto out_bail;}
            uint32_t c=child->view_slot-1;
            bool z_unmounted=false;
            status=overlay_remove_node(v,p,c,&z_unmounted);
            if(status!=ASTER_OK)return status;
            if(!z_unmounted)add_dirty_z(dirty_z,&dirty_z_count,parent);
        }else{
            uint32_t inserted_pos=UINT32_MAX;
            status=overlay_insert_node(v,p,child,&inserted_pos);
            if(status!=ASTER_OK)return status;
            need_full_tr=true;
            if(inserted_pos!=UINT32_MAX){
                const ViewNode *cn=&v->nodes[inserted_pos];
                bool will_z_wrap=(cn->style && !css_computed_keyword(cn->style,CSS_Z_INDEX,"auto")) ||
                    (cn->style && (cn->style->animation_active & (1u | CSS_MOTION_TRANSFORM_MASK))) ||
                    (cn->style && view_aster_z_wrap(cn->style));
                if(will_z_wrap){
                    if(mounted_count<32)mounted_overlays[mounted_count++]=child;
                    else v->paint_dirty=true;
                }else{
                    add_dirty_z(dirty_z,&dirty_z_count,parent);
                }
            }
        }
    }

    uint64_t pt_reflow=pprof_ip?(aster_now_ns(v->owner)-pt1):0;
    uint64_t pt_order=0,pt_repaint=0,pt_tr=0,pt_hit=0,pt_pm=0;
    status=finish_local_paint(v,dirty_z,dirty_z_count,mounted_overlays,mounted_count,
                              geom_roots,geom_root_count,box_only_roots,box_only_count,
                              need_full_tr,z_changed,z_groups,z_phases,z_key_count,
                              pprof_ip?&pt_order:NULL,pprof_ip?&pt_repaint:NULL,
                              pprof_ip?&pt_tr:NULL,pprof_ip?&pt_hit:NULL,pprof_ip?&pt_pm:NULL);
    if(status==ASTER_OK){
        if(pprof_ip_env)fprintf(stderr,"    [inc_patch_detail] style=%.2fms reflow=%.2fms order=%.2fms repaint=%.2fms tr=%.2fms hit=%.2fms pm=%.2fms dz=%u mnt=%u bnd=%u\n",
            pt_style/1e6,pt_reflow/1e6,pt_order/1e6,pt_repaint/1e6,pt_tr/1e6,pt_hit/1e6,pt_pm/1e6,dirty_z_count,mounted_count,b_cnt);
#if ASTER_INSPECTOR_ENABLE
        if(pprof_rec){
            AsterFrameProf *fp=ASTER_PROF_CUR(v->owner);
            fp->inc_style_ns+=pt_style;
            fp->inc_reflow_ns+=pt_reflow;
            fp->inc_order_ns+=pt_order;
            fp->inc_repaint_ns+=pt_repaint;
            fp->inc_transform_ns+=pt_tr;
            fp->inc_hit_ns+=pt_hit;
            fp->inc_pm_ns+=pt_pm;
            fp->inc_dirty_z=dirty_z_count;
            fp->inc_mounted=mounted_count;
        }
#endif
        v->revision=v->document->revision;
        v->layout_geometry=css_document_geometry_revision(v->styles);
        v->layout_existing_geometry=v->styles->existing_geometry_revision;
        v->layout_non_topo_geometry=v->styles->non_topo_geometry_revision;
        v->dirty=false;
        *handled=true;
    }
    return status;
out_bail:
#if ASTER_INSPECTOR_ENABLE
    {
        AsterFrameProf *fp=ASTER_PROF_CUR(v->owner);
        if(fp)fp->inc_bail=bail;
    }
#endif
    if(getenv("ASTER_ACC2D_PROF"))
        fprintf(stderr,"    [abs_bail=%d epf=%d eg=%llu/%llu nt=%llu ov=%d bov=%d pd=%d ms=%u sub=%u bnd=%u]\n",
                bail,(int)v->styles->existing_paint_fast_only,
                (unsigned long long)v->layout_existing_geometry,
                (unsigned long long)v->styles->existing_geometry_revision,
                (unsigned long long)v->styles->non_topo_geometry_revision,
                (int)v->tree_op_overflow,(int)v->dirty_boundary_overflow,(int)v->paint_dirty,
                v->motion_size_count,v->dirty_subtree_count,v->dirty_boundary_count);
    return ASTER_OK;
}
