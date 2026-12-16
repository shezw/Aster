/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paragraph.h"
#include "control.h"
#include "grid.h"
#include "table.h"
#include "float_layout.h"
#include "scrollbar.h"
#include "../css/sparse_style.h"
#include <math.h>
static ViewMargin margin(double value) { return (ViewMargin){fmax(0,value),fmin(0,value)}; }
static ViewMargin combine(ViewMargin a,ViewMargin b) { return (ViewMargin){fmax(a.positive,b.positive),fmin(a.negative,b.negative)}; }
static double value(ViewMargin m) { return m.positive+m.negative; }
typedef struct {
    AsterView *view;
    uint32_t parent;
    ViewParagraphWork paragraph;
    ViewFloatSpace *floats;
    double origin_x,origin_y;
    double x,y,width,height,cursor;
    ViewMargin pending;
    uint32_t block_breaks;
    bool at_start,collapse_top,collapse_bottom,has_content;
} Flow;
static AsterStatus layout_box(AsterView *,uint32_t,double,double,const ViewOverride *,unsigned,ViewFloatSpace *,double,double);

static void line_space(void *context,float top,float height,float minimum,TextLineBox *out)
{
    Flow *f=context;
    double x=f->origin_x+f->x,y=f->origin_y+f->cursor+value(f->pending);
    ViewFloatBand b=view_float_band(f->floats,x,f->width,y+top,height,minimum);
    *out=(TextLineBox){(float)(b.top-y),(float)(b.left-x),(float)fmax(0,b.right-b.left)};
}
static void wrap(Flow *f)
{
    f->paragraph.line_space=f->floats->count?line_space:NULL;
    f->paragraph.space_context=f;
    f->paragraph.skip_indent=!f->at_start;
}

static AsterStatus float_box(Flow *f,uint32_t i,unsigned depth)
{
    AsterView *v=f->view;ViewNode *n=&v->nodes[i];
    double x=f->origin_x+f->x,y=f->origin_y+f->cursor+value(f->pending),used=0,line_height=0;
    if (f->paragraph.text.length) {
        ViewParagraph *prefix=NULL;wrap(f);
        AsterStatus status=view_paragraph_shape(v,&f->paragraph,f->parent,f->width,false,&prefix);
        if (status!=ASTER_OK) return status;
        if (prefix) {
            AsterTextMetrics m=aster_text_metrics(prefix->layout);
            if (m.lines) {
                AsterTextLine last=aster_text_lines(prefix->layout)[m.lines-1];
                y+=last.top;used=last.width;line_height=last.height;
            }
            view_paragraph_free(v,prefix);
        }
    }
    y=view_float_clear(f->floats,f->floats->count,n->style->values[CSS_CLEAR].keyword,y);
    if (f->floats->count) y=fmax(y,f->floats->items[f->floats->count-1].top);
    AsterStatus status=view_layout_box(v,i,f->width,f->height,NULL,depth+1);
    if (status!=ASTER_OK) return status;
    double width=n->box.margin[VIEW_LEFT]+view_box_border_width(&n->box)+n->box.margin[VIEW_RIGHT];
    double height=n->box.margin[VIEW_TOP]+view_box_border_height(&n->box)+n->box.margin[VIEW_BOTTOM];
    ViewFloatBand band=view_float_band(f->floats,x,f->width,y,height,width);
    if (used && band.top==y && used+width>band.right-band.left)
        band=view_float_band(f->floats,x,f->width,y+line_height,height,width);
    unsigned side=n->style->values[CSS_FLOAT].keyword;
    double left=side==1?band.left:band.right-width;
    n->positioning_parent=f->parent;n->x=left-f->origin_x+n->box.margin[VIEW_LEFT];
    n->y=band.top-f->origin_y+n->box.margin[VIEW_TOP];
    return view_float_add(v->owner,f->floats,(ViewFloat){left,left+width,band.top,band.top+height,side});
}

static bool isolated_flow(const ViewNode *n)
{
    const CssComputed *s=n->style;
    uint16_t ox=s->values[CSS_OVERFLOW_X].keyword,oy=s->values[CSS_OVERFLOW_Y].keyword;
    return view_contains_contents(n) || view_orders_items(n) || view_is_table(n) || view_replaced(n) || s->values[CSS_DISPLAY].keyword==6 ||
        (!n->pseudo && view_control_supported(n->node)) ||
        (ox!=0 && ox!=2) || (oy!=0 && oy!=2);
}

/* A BFC's border box avoids earlier floats. Percentage sizes and margins
 * still resolve against the full containing block; only auto width shrinks. */
static AsterStatus avoid_floats(Flow *f,uint32_t i,double *left,double *top,unsigned depth)
{
    ViewNode *n=&f->view->nodes[i];
    double x=f->origin_x+f->x,y=f->origin_y+*top;
    bool automatic=view_kw_is(n->style,CSS_WIDTH,0) && !view_replaced(n);
    double decoration=view_box_border_width(&n->box)-view_box_outer_content_width(&n->box);
    double ml=css_computed_length(n->style,CSS_MARGIN_LEFT,f->width,0),mr=css_computed_length(n->style,CSS_MARGIN_RIGHT,f->width,0);
    if (!isfinite(ml)) ml=0;
    if (!isfinite(mr)) mr=0;
    double min_width=css_computed_length(n->style,CSS_MIN_WIDTH,f->width,0);
    if (!isfinite(min_width))min_width=0;
    double needed=automatic?fmin(view_box_border_width(&n->box),min_width+decoration):view_box_border_width(&n->box);
    ViewFloatBand band=view_float_band(f->floats,x,f->width,y,view_box_border_height(&n->box),needed);
    if (band.left==x && band.right==x+f->width) {*top=band.top-f->origin_y;return ASTER_OK;}
    double lo=fmax(x+ml,band.left),hi=fmin(x+f->width-mr,band.right);
    bool rtl=f->view->nodes[f->parent].style->values[CSS_DIRECTION].keyword==1;
    if (automatic) {
        double width=fmin(view_box_outer_content_width(&n->box),fmax(0,hi-lo-decoration));
        ViewOverride size={.width=width,.height=NAN,.formatting_context=true};
        AsterStatus status=view_layout_box(f->view,i,f->width,f->height,&size,depth+1);
        if (status!=ASTER_OK)return status;
    }
    *left=(rtl?hi-view_box_border_width(&n->box):lo)-f->origin_x;
    *top=band.top-f->origin_y;
    return ASTER_OK;
}
static AsterStatus flush(Flow *flow)
{
    AsterView *v=flow->view; ViewParagraph *p=NULL;
    wrap(flow);
    AsterStatus status=view_paragraph_shape(v,&flow->paragraph,flow->parent,flow->width,true,&p);
    view_paragraph_clear(v,&flow->paragraph); if (status!=ASTER_OK || !p) return status;
    p->x=flow->x; p->y=flow->cursor+value(flow->pending);
    ViewNode *parent=&v->nodes[flow->parent];
    if (parent->paragraphs_tail) parent->paragraphs_tail->next=p; else parent->paragraphs=p;
    parent->paragraphs_tail=p;
    if (p->empty) return ASTER_OK;
    flow->pending=(ViewMargin){0};
    AsterTextMetrics metrics=aster_text_metrics(p->layout); const AsterTextLine *lines=aster_text_lines(p->layout);
    const AsterGlyph *glyphs=aster_text_glyphs(p->layout);
    for (size_t i=0;i<metrics.glyphs;++i) if (glyphs[i].font==UINT32_MAX) {
        ViewNode *object=&v->nodes[p->runs[glyphs[i].span].node];
        object->positioning_parent=flow->parent;
        object->x=p->x+glyphs[i].x+object->box.margin[VIEW_LEFT];
        object->y=p->y+glyphs[i].y-object->baseline;
    }
    if (metrics.lines) {
        if (!parent->has_baseline) parent->first_baseline=p->y+lines[0].baseline;
        parent->baseline=p->y+lines[metrics.lines-1].baseline; parent->has_baseline=true;
    }
    flow->cursor=p->y+metrics.height; flow->at_start=false; flow->has_content=true;
    return ASTER_OK;
}
static AsterStatus visit(Flow *flow,uint32_t first,unsigned depth,bool aligned)
{
    if (depth>256) return ASTER_LIMIT;
    AsterView *v=flow->view;
    for (uint32_t i=first;i!=UINT32_MAX;i=v->nodes[i].next) {
        ViewNode *node=&v->nodes[i]; AsterStatus status=ASTER_OK;
        if (view_out_of_flow(node)) {
            node->positioning_parent=flow->parent; node->x=flow->x+(v->nodes[flow->parent].style->values[CSS_DIRECTION].keyword==1 ? flow->width : 0); node->y=flow->cursor+value(flow->pending);
            if (flow->paragraph.count || flow->paragraph.anchor_count) {
                status=view_paragraph_anchor(v,&flow->paragraph,i,false); if(status!=ASTER_OK)return status;
            }
            continue;
        }
        if (view_floats(v,i)) {
            status=float_box(flow,i,depth);if(status!=ASTER_OK)return status;
            continue;
        }
        bool edge=aligned || view_line_aligned(node);
        if(edge)flow->paragraph.vertical=true;
        node->laid_out=true;
        if(node->kind==VIEW_INLINE || node->kind==VIEW_TEXT)node->positioning_parent=flow->parent;
        if (node->kind==VIEW_TEXT) status=view_paragraph_text(v,&flow->paragraph,i);
        else if (node->kind==VIEW_INLINE) {
            status=view_paragraph_anchor(v,&flow->paragraph,i,false); if (status!=ASTER_OK) return status;
            if ((!node->pseudo && dom_is(node->node,"br"))) status=view_paragraph_break(v,&flow->paragraph,i);
            else {
                uint32_t breaks=flow->block_breaks;
                status=view_paragraph_edge(v,&flow->paragraph,i,true,flow->width);
                if (status==ASTER_OK) status=visit(flow,node->first,depth+1,edge);
                if(edge)flow->paragraph.vertical=true;
                if (status==ASTER_OK && breaks!=flow->block_breaks) status=view_paragraph_anchor(v,&flow->paragraph,i,true);
                if (status==ASTER_OK) status=view_paragraph_edge(v,&flow->paragraph,i,false,flow->width);
            }
        } else if (node->kind==VIEW_ATOMIC) {
            status=view_layout_box(v,i,flow->width,flow->height,NULL,depth+1);
            if (status==ASTER_OK) {
                double height=view_box_border_height(&node->box)+node->box.margin[VIEW_TOP]+node->box.margin[VIEW_BOTTOM];
                AsterTextObject object={.advance=(float)(view_box_border_width(&node->box)+node->box.margin[VIEW_LEFT]+node->box.margin[VIEW_RIGHT]),
                    .ascent=(float)(node->baseline+node->box.margin[VIEW_TOP]),.descent=(float)(height-node->baseline-node->box.margin[VIEW_TOP])};
                status=view_paragraph_object(v,&flow->paragraph,i,object);
            }
        } else {
            ++flow->block_breaks;
            status=flush(flow); if (status!=ASTER_OK) return status;
            size_t prior=flow->floats->count;
            double guess_x=flow->origin_x+flow->x,guess_y=flow->origin_y+flow->cursor+value(flow->pending);
            status=layout_box(v,i,flow->width,flow->height,NULL,depth+1,flow->floats,guess_x,guess_y);
            if (status!=ASTER_OK) return status;
            ViewMargin adjoining=combine(flow->pending,node->before);
            bool collapse=flow->at_start && flow->collapse_top;
            double local_y=flow->cursor+(collapse?0:value(adjoining));
            double cleared=view_float_clear(flow->floats,prior,node->style->values[CSS_CLEAR].keyword,flow->origin_y+local_y)-flow->origin_y;
            bool clearance=cleared>local_y;
            if (clearance) {local_y=cleared;collapse=false;flow->at_start=false;}
            double local_x=flow->x+node->box.margin[VIEW_LEFT];
            bool isolated=prior && isolated_flow(node);
            if (isolated) {
                status=avoid_floats(flow,i,&local_x,&local_y,depth);
                if(status!=ASTER_OK)return status;
            }
            double dx=flow->origin_x+local_x-guess_x,dy=flow->origin_y+local_y-guess_y;
            if (prior && !isolated && (dx || dy)) {
                flow->floats->count=prior;
                status=layout_box(v,i,flow->width,flow->height,NULL,depth+1,flow->floats,guess_x+dx,guess_y+dy);
                if (status!=ASTER_OK)return status;
            } else if (dx || dy) {
                for(size_t f=prior;f<flow->floats->count;++f) {
                    ViewFloat *box=flow->floats->items+f;box->left+=dx;box->right+=dx;box->top+=dy;box->bottom+=dy;
                }
            }
            if (collapse) v->nodes[flow->parent].before=combine(v->nodes[flow->parent].before,adjoining);
            node->positioning_parent=flow->parent;node->x=local_x;node->y=local_y;
            if (node->through) {
                if(clearance)flow->cursor=fmax(flow->cursor,local_y);
                flow->pending=combine(adjoining,node->after);
            }
            else {
                flow->cursor=node->y+view_box_border_height(&node->box); flow->pending=node->after;
                if (node->has_baseline) {
                    ViewNode *parent=&v->nodes[flow->parent];
                    if (!parent->has_baseline) parent->first_baseline=node->y+node->first_baseline;
                    parent->baseline=node->y+node->baseline; parent->has_baseline=true;
                }
                flow->at_start=false; flow->has_content=true;
            }
        }
        if (status!=ASTER_OK) return status;
    }
    return ASTER_OK;
}
static bool intrinsic_property(const CssComputed *s,CssProperty p)
{ const CssComputedValue *v=&s->values[p]; return v->kind==CSS_COMPUTED_KEYWORD && v->keyword>=1 && v->keyword<=3; }
/* Rebuild one existing inline formatting context with exactly the same
 * whitespace, inline edges and anchors as normal layout. */
AsterStatus view_shape_inline_content(AsterView *v,uint32_t index,ViewParagraph **out)
{
    ViewNode *box=&v->nodes[index];
    *out=NULL;
    for(uint32_t i=index+1;i<box->subtree_end;++i) {
        ViewNode *child=&v->nodes[i];
        if ((child->kind!=VIEW_TEXT && child->kind!=VIEW_INLINE) ||
            view_out_of_flow(child) || view_floats(v,i)) return ASTER_OK;
    }
    Flow flow={.view=v,.parent=index,.width=box->box.content_width};
    AsterStatus status=visit(&flow,box->first,0,false);
    if(status==ASTER_OK)status=view_paragraph_shape(v,&flow.paragraph,index,flow.width,true,out);
    view_paragraph_clear(v,&flow.paragraph);
    return status;
}
AsterStatus view_layout_box(AsterView *v,uint32_t index,double width,double height,const ViewOverride *override,unsigned depth)
{
    return layout_box(v,index,width,height,override,depth,NULL,0,0);
}
static inline uint8_t encode_ov_flags(const ViewOverride *ov)
{
    if(!ov)return 0;
    return (uint8_t)(1u | (ov->formatting_context?2u:0u) | (ov->height_definite?4u:0u) |
                     (ov->shrink_width?8u:0u) | (ov->measure_height?16u:0u) | (ov->intrinsic_width?32u:0u));
}
static inline bool same_constraint_dbl(double a,double b) { return (isnan(a)&&isnan(b)) || a==b; }
static inline bool pct_or_expr_len(const CssComputed *s,CssProperty p)
{
    CssComputedKind k=s->values[p].kind;
    return k==CSS_COMPUTED_PERCENT || k==CSS_COMPUTED_EXPRESSION || k==CSS_COMPUTED_LENGTH_BLEND;
}
typedef struct {
    double w,h;
    bool valid,hdef,fc;
} ViewInnerCache;
typedef struct ViewClassicDefer {
    uint32_t index;
    unsigned depth;
    double width,height;
    bool has_override;
    ViewOverride override;
} ViewClassicDefer;
typedef struct ViewClassicMemo {
    uint32_t index;
    uint8_t ov_flags;
    bool through,has_baseline;
    double base_w,height,ov_w,ov_h;
    double padding[4],border[4];
    ViewBox box;
    ViewMargin before,after;
    double baseline,first_baseline;
} ViewClassicMemo;
static AsterStatus resolve_base_box(AsterView *v,uint32_t index,double width,double height,const ViewOverride *override,
    bool shrink,ViewBox *out)
{
    const ViewNode *node=&v->nodes[index];
    const CssComputed *style=node->style;
    bool rtl=node->parent && node->parent!=UINT32_MAX && v->nodes[node->parent].style && v->nodes[node->parent].style->values[CSS_DIRECTION].keyword==1;
    AsterStatus status=view_box_width(style,width,height,node->min_content,node->max_content,shrink,rtl,out);
    if (status!=ASTER_OK) return status;
    if (override && !isnan(override->width)) {
        out->content_width=override->width;
        if(style->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO)view_box_height(style,height,0,out);
    }
    if (override && override->measure_height) { out->content_height=0; out->height_definite=false; }
    if (override && !isnan(override->height)) { out->content_height=override->height; out->height_definite=override->height_definite; }
    return ASTER_OK;
}
static bool classic_self_contained(const AsterView *v,uint32_t index,const ViewOverride *override,bool float_free)
{
    if (!float_free || v->classic_spec_depth==0 || v->owner->config.scrollbar_mode!=ASTER_SCROLLBAR_CLASSIC)
        return false;
    if (override && (override->measure_height || override->intrinsic_width))
        return false;
    const ViewNode *node=&v->nodes[index];
    if (!node->style || (node->kind!=VIEW_BLOCK && node->kind!=VIEW_ATOMIC))
        return false;
    if (view_floats(v,index) || view_out_of_flow(node) || view_replaced(node) || view_is_table(node))
        return false;
    if (!node->pseudo && (view_control_supported(node->node) || dom_file_input(node->node) ||
                          dom_is(node->node,"button") || dom_name_in(node->node,"input select textarea")))
        return false;
    if (node->kind==VIEW_ATOMIC && view_orders_items(node))
        return false;
    const CssComputed *style=node->style;
    uint16_t ox=style->values[CSS_OVERFLOW_X].keyword;
    uint16_t oy=style->values[CSS_OVERFLOW_Y].keyword;
    /* Both axes must clip and establish an independent BFC (hidden=1, scroll=3, auto=4). */
    if (ox==0 || ox==2 || oy==0 || oy==2)
        return false;
    if (node->parent && node->parent!=UINT32_MAX) {
        const ViewNode *parent=&v->nodes[node->parent];
        if (view_orders_items(parent)) {
            if (parent->kind==VIEW_ATOMIC) return false;
            if (parent->style && parent->style->values[CSS_ALIGN_ITEMS].keyword==9) return false;
            if (style->values[CSS_ALIGN_SELF].keyword==10) return false;
        }
    }
    return true;
}
static AsterStatus classic_defer_push(AsterView *v,uint32_t index,double width,double height,
    const ViewOverride *override,unsigned depth)
{
    ViewNode *node=&v->nodes[index];
    ViewClassicDefer entry={
        .index=index,.depth=depth,.width=width,.height=height,
        .has_override=override!=NULL,.override=override ? *override : (ViewOverride){0}
    };
    if (node->classic_deferred && node->classic_defer_slot<v->classic_defer_count &&
        v->classic_defers[node->classic_defer_slot].index==index) {
        v->classic_defers[node->classic_defer_slot]=entry;
        return ASTER_OK;
    }
    if (v->classic_defer_count==v->classic_defer_capacity) {
        size_t cap=v->classic_defer_capacity ? v->classic_defer_capacity*2 : 16;
        ViewClassicDefer *next=aster_allocate(v->owner,cap*sizeof(*next));
        if (!next) return ASTER_NOMEM;
        if (v->classic_defers) {
            memcpy(next,v->classic_defers,v->classic_defer_count*sizeof(*next));
            aster_free(v->owner,v->classic_defers);
        }
        v->classic_defers=next;
        v->classic_defer_capacity=cap;
    }
    node->classic_deferred=true;
    node->classic_defer_slot=(uint32_t)v->classic_defer_count;
    v->classic_defers[v->classic_defer_count++]=entry;
    return ASTER_OK;
}
static void classic_defer_rollback(AsterView *v,size_t mark)
{
    while (v->classic_defer_count>mark) {
        uint32_t idx=v->classic_defers[--v->classic_defer_count].index;
        if (idx<v->count) v->nodes[idx].classic_deferred=false;
    }
}
static AsterStatus classic_defer_flush(AsterView *v,size_t mark)
{
    size_t end=v->classic_defer_count;
    AsterStatus status=ASTER_OK;
    for (size_t k=mark;k<end;++k) {
        ViewClassicDefer e=v->classic_defers[k];
        if (e.index>=v->count) continue;
        ViewNode *n=&v->nodes[e.index];
        if (!n->classic_deferred) continue;
        n->classic_deferred=false;
        double saved_x=n->x,saved_y=n->y;
        uint32_t saved_pp=n->positioning_parent,saved_pnext=n->paint_next;
        double saved_margin[4];
        memcpy(saved_margin,n->box.margin,sizeof(saved_margin));
        n->lc_valid=false;
        n->lc_inner_valid=false;
        status=layout_box(v,e.index,e.width,e.height,e.has_override ? &e.override : NULL,e.depth,NULL,0,0);
        if (status!=ASTER_OK) break;
        n=&v->nodes[e.index];
        n->x=saved_x;
        n->y=saved_y;
        n->positioning_parent=saved_pp;
        n->paint_next=saved_pnext;
        memcpy(n->box.margin,saved_margin,sizeof(saved_margin));
        n->coords_global=false;
    }
    classic_defer_rollback(v,mark);
    return status;
}
static const ViewClassicMemo *classic_memo_find(const AsterView *v,uint32_t index,uint8_t ov_f,
    const ViewBox *base,double height,double ov_w,double ov_h)
{
    for (size_t i=v->classic_memo_count;i>0;--i) {
        const ViewClassicMemo *m=&v->classic_memos[i-1];
        if (m->index!=index || m->ov_flags!=ov_f) continue;
        if (!same_constraint_dbl(m->base_w,base->content_width) ||
            !same_constraint_dbl(m->height,height) ||
            !same_constraint_dbl(m->ov_w,ov_w) ||
            !same_constraint_dbl(m->ov_h,ov_h))
            continue;
        if (memcmp(m->padding,base->padding,sizeof(m->padding))!=0 ||
            memcmp(m->border,base->border,sizeof(m->border))!=0)
            continue;
        return m;
    }
    return NULL;
}
static void classic_memo_store(AsterView *v,uint32_t index,uint8_t ov_f,
    const ViewBox *base,double height,double ov_w,double ov_h)
{
    if (v->classic_memo_count>=1024) return;
    if (classic_memo_find(v,index,ov_f,base,height,ov_w,ov_h)) return;
    if (v->classic_memo_count==v->classic_memo_capacity) {
        size_t cap=v->classic_memo_capacity ? v->classic_memo_capacity*2 : 32;
        if (cap>1024) cap=1024;
        ViewClassicMemo *next=aster_allocate(v->owner,cap*sizeof(*next));
        if (!next) return;
        if (v->classic_memos) {
            memcpy(next,v->classic_memos,v->classic_memo_count*sizeof(*next));
            aster_free(v->owner,v->classic_memos);
        }
        v->classic_memos=next;
        v->classic_memo_capacity=cap;
    }
    const ViewNode *n=&v->nodes[index];
    ViewClassicMemo m={
        .index=index,.ov_flags=ov_f,
        .through=n->through,.has_baseline=n->has_baseline,
        .base_w=base->content_width,.height=height,.ov_w=ov_w,.ov_h=ov_h,
        .box=n->box,.before=n->before,.after=n->after,
        .baseline=n->baseline,.first_baseline=n->first_baseline
    };
    memcpy(m.padding,base->padding,sizeof(m.padding));
    memcpy(m.border,base->border,sizeof(m.border));
    v->classic_memos[v->classic_memo_count++]=m;
}
static AsterStatus try_classic_speculative(AsterView *v,uint32_t index,double width,double height,
    const ViewOverride *override,unsigned depth,uint8_t ov_f,double ov_w,double ov_h,bool float_free,bool *handled)
{
    *handled=false;
    if (!classic_self_contained(v,index,override,float_free)) return ASTER_OK;
    ViewNode *node=&v->nodes[index];
    const CssComputed *style=node->style;
    bool atomic=node->kind==VIEW_ATOMIC;
    bool shrink=atomic || (override && override->shrink_width);
    bool width_auto=view_kw_is(style,CSS_WIDTH,0);
    bool ratio_minimum=width_auto && node->first!=UINT32_MAX && style->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO &&
        view_kw_is(style,CSS_MIN_WIDTH,0) && isfinite(css_computed_length(style,CSS_HEIGHT,height,0));
    bool need_intrinsics=ratio_minimum ||
        intrinsic_property(style,CSS_WIDTH) || intrinsic_property(style,CSS_MIN_WIDTH) || intrinsic_property(style,CSS_MAX_WIDTH) ||
        (shrink && width_auto && (!override || isnan(override->width)));
    if (need_intrinsics && !node->intrinsics_valid) return ASTER_OK;
    ViewBox base;
    if (resolve_base_box(v,index,width,height,override,shrink,&base)!=ASTER_OK) return ASTER_OK;
    if (base.height_definite && view_box_border_height(&base)>0.0) {
        node->box=base;
        node->laid_out=true;
        node->lc_valid=false;
        node->lc_inner_valid=false;
        node->coords_global=false;
        node->before=margin(base.margin[VIEW_TOP]);
        node->after=margin(base.margin[VIEW_BOTTOM]);
        node->through=false;
        node->has_baseline=false;
        node->baseline=atomic ? view_box_border_height(&base)+base.margin[VIEW_BOTTOM] : NAN;
        AsterStatus status=classic_defer_push(v,index,width,height,override,depth);
        if (status!=ASTER_OK) return status;
        *handled=true;
        return ASTER_OK;
    }
    if (!base.height_definite) {
        const ViewClassicMemo *m=classic_memo_find(v,index,ov_f,&base,height,ov_w,ov_h);
        if (m) {
            node->box=m->box;
            memcpy(node->box.margin,base.margin,sizeof(base.margin));
            node->laid_out=true;
            node->lc_valid=false;
            node->lc_inner_valid=false;
            node->coords_global=false;
            node->through=m->through;
            node->before=m->through ? combine(margin(base.margin[VIEW_TOP]),margin(base.margin[VIEW_BOTTOM]))
                                    : margin(base.margin[VIEW_TOP]);
            node->after=margin(base.margin[VIEW_BOTTOM]);
            node->has_baseline=m->has_baseline;
            node->baseline=m->baseline;
            node->first_baseline=m->first_baseline;
            AsterStatus status=classic_defer_push(v,index,width,height,override,depth);
            if (status!=ASTER_OK) return status;
            *handled=true;
            return ASTER_OK;
        }
    }
    return ASTER_OK;
}
static bool try_inner_layout_cache(AsterView *v,uint32_t index,double width,double height,const ViewOverride *override,uint8_t ov_f)
{
    ViewNode *node=&v->nodes[index];
    if (!node->lc_valid || !node->lc_inner_valid || node->lc_ov_flags!=ov_f || !node->style) return false;
    if (view_floats(v,index) || view_out_of_flow(node) || view_replaced(node) || view_is_table(node)) return false;
    if (!node->pseudo && (view_control_supported(node->node) || dom_file_input(node->node))) return false;
    const CssComputed *style=node->style;
    bool atomic=node->kind==VIEW_ATOMIC,button=(!node->pseudo && dom_is(node->node,"button"));
    bool shrink=atomic || button || (override && override->shrink_width);
    bool width_auto=view_kw_is(style,CSS_WIDTH,0);
    bool ratio_minimum=width_auto && node->first!=UINT32_MAX && style->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO &&
        view_kw_is(style,CSS_MIN_WIDTH,0) && isfinite(css_computed_length(style,CSS_HEIGHT,height,0));
    bool need_intrinsics=ratio_minimum ||
        intrinsic_property(style,CSS_WIDTH) || intrinsic_property(style,CSS_MIN_WIDTH) || intrinsic_property(style,CSS_MAX_WIDTH) ||
        (shrink && width_auto && (!override || isnan(override->width)));
    if (need_intrinsics && !node->intrinsics_valid) return false;
    ViewBox probe;
    if (resolve_base_box(v,index,width,height,override,shrink,&probe)!=ASTER_OK) return false;
    if (probe.height_definite!=node->lc_inner_hdef || !same_constraint_dbl(probe.content_width,node->lc_inner_w))
        return false;
    bool height_ok=probe.height_definite
        ? same_constraint_dbl(probe.content_height,node->lc_inner_h)
        : (same_constraint_dbl(height,node->lc_height) ||
           (!pct_or_expr_len(style,CSS_HEIGHT) &&
            !pct_or_expr_len(style,CSS_MIN_HEIGHT) &&
            !pct_or_expr_len(style,CSS_MAX_HEIGHT) &&
            style->values[CSS_ASPECT_RATIO].kind!=CSS_COMPUTED_RATIO));
    if (!height_ok) return false;
    if (memcmp(probe.padding,node->box.padding,sizeof(probe.padding))!=0 ||
        memcmp(probe.border,node->box.border,sizeof(probe.border))!=0)
        return false;
    if (!node->lc_inner_fc &&
        (probe.margin[VIEW_TOP]!=node->box.margin[VIEW_TOP] || probe.margin[VIEW_BOTTOM]!=node->box.margin[VIEW_BOTTOM]))
        return false;
    memcpy(node->box.margin,probe.margin,sizeof(probe.margin));
    if (node->lc_inner_fc) {
        node->before=margin(probe.margin[VIEW_TOP]);
        node->after=margin(probe.margin[VIEW_BOTTOM]);
    }
    node->coords_global=false;
    return true;
}
static double local_relative(const CssComputed *s,CssProperty start,CssProperty end,double basis,bool reverse)
{
    double a=css_computed_length(s,start,basis,0),b=css_computed_length(s,end,basis,0);
    return !isnan(a) && (!reverse || isnan(b)) ? a : !isnan(b) ? -b : 0.0;
}
static bool local_reversed(const ViewNode *n,unsigned axis)
{
    bool flex=view_is_flex(n);
    bool column=flex && (n->style->values[CSS_FLEX_DIRECTION].keyword==2 || n->style->values[CSS_FLEX_DIRECTION].keyword==3);
    bool wrap=flex && n->style->values[CSS_FLEX_WRAP].keyword==2;
    if (axis) return column ? n->style->values[CSS_FLEX_DIRECTION].keyword==3 : wrap;
    bool rtl=n->style->values[CSS_DIRECTION].keyword==1;
    return rtl!=(column ? wrap : (flex && n->style->values[CSS_FLEX_DIRECTION].keyword==1));
}
static bool local_node_clips(const ViewNode *c,unsigned axis)
{
    if (!c->style || c->kind==VIEW_INLINE || c->kind==VIEW_TEXT) return false;
    return c->control!=NULL || view_contains_paint(c) || c->style->values[axis?CSS_OVERFLOW_Y:CSS_OVERFLOW_X].keyword!=0;
}
typedef struct {
    double min_x,max_x,min_y,max_y;
    double pad_l,pad_r,pad_t,pad_b;
    bool rev_x,rev_y,port_x,port_y;
} LocalOverflow;
static void local_include_rect(LocalOverflow *o,AsterRect r,bool add_padding,bool clip_x,double cx0,double cx1,bool clip_y,double cy0,double cy1)
{
    if (add_padding) {
        if (o->port_x) {
            if (o->rev_x) { r.x-=o->pad_l; r.width+=o->pad_l; }
            else r.width+=o->pad_r;
        }
        if (o->port_y) {
            if (o->rev_y) { r.y-=o->pad_t; r.height+=o->pad_t; }
            else r.height+=o->pad_b;
        }
    }
    double x0=r.x,x1=r.x+r.width,y0=r.y,y1=r.y+r.height;
    if (clip_x) { x0=fmax(cx0,fmin(cx1,x0)); x1=fmax(cx0,fmin(cx1,x1)); }
    if (clip_y) { y0=fmax(cy0,fmin(cy1,y0)); y1=fmax(cy0,fmin(cy1,y1)); }
    if (x0<o->min_x) o->min_x=x0;
    if (x1>o->max_x) o->max_x=x1;
    if (y0<o->min_y) o->min_y=y0;
    if (y1>o->max_y) o->max_y=y1;
}
static void local_include_paragraphs(const ViewNode *cur,double off_x,double off_y,bool is_root,
    bool clip_x,double cx0,double cx1,bool clip_y,double cy0,double cy1,LocalOverflow *o)
{
    for (const ViewParagraph *p=cur->paragraphs;p;p=p->next) {
        if (p->empty || !p->layout) continue;
        double px=off_x+(p->coords_global ? p->local_x : p->x);
        double py=off_y+(p->coords_global ? p->local_y : p->y);
        AsterTextMetrics m=aster_text_metrics(p->layout);
        const AsterTextLine *lines=aster_text_lines(p->layout);
        for (size_t l=0;l<m.lines;++l) {
            local_include_rect(o,(AsterRect){px+lines[l].x,py+lines[l].top,lines[l].width,lines[l].height},
                is_root,clip_x,cx0,cx1,clip_y,cy0,cy1);
        }
    }
}
static CssAffine local_node_transform(const ViewNode *cn,double bx,double by,double bw,double bh)
{
    bool content=css_computed_keyword(cn->style,CSS_TRANSFORM_BOX,"content-box") || css_computed_keyword(cn->style,CSS_TRANSFORM_BOX,"fill-box");
    AsterRect ref=content
        ? (AsterRect){bx+cn->box.border[VIEW_LEFT]+cn->box.padding[VIEW_LEFT],by+cn->box.border[VIEW_TOP]+cn->box.padding[VIEW_TOP],cn->box.content_width,cn->box.content_height}
        : (AsterRect){bx,by,bw,bh};
    double origin[3];
    css_transform_origin(cn->style->values[CSS_TRANSFORM_ORIGIN].data.transform,ref.width,ref.height,origin);
    CssAffine m=css_transform_matrix(cn->style->values[CSS_TRANSFORM].data.transform,ref.width,ref.height);
    CssAffine scale=css_transform_matrix(cn->style->values[CSS_SCALE].data.transform,ref.width,ref.height);
    CssAffine rotate=css_transform_matrix(cn->style->values[CSS_ROTATE].data.transform,ref.width,ref.height);
    CssAffine translate=css_transform_matrix(cn->style->values[CSS_TRANSLATE].data.transform,ref.width,ref.height);
    m=css_affine_multiply(scale,m);
    m=css_affine_multiply(rotate,m);
    m=css_affine_multiply(translate,m);
    double ox=ref.x+origin[0],oy=ref.y+origin[1];
    m.e+=ox-m.a*ox-m.c*oy;m.f+=oy-m.b*ox-m.d*oy;
    return m;
}
static void local_walk_children(const AsterView *v,uint32_t root_idx,uint32_t parent_idx,double off_x,double off_y,
    bool clip_x,double cx0,double cx1,bool clip_y,double cy0,double cy1,unsigned depth,LocalOverflow *o)
{
    if (depth>128) return;
    const ViewNode *root=&v->nodes[root_idx];
    const ViewNode *parent=&v->nodes[parent_idx];
    bool direct=(parent_idx==root_idx);
    for (uint32_t c=parent->first;c!=UINT32_MAX;c=v->nodes[c].next) {
        const ViewNode *cn=&v->nodes[c];
        if (!cn->laid_out || !cn->style || cn->kind==VIEW_TEXT || view_out_of_flow(cn)) continue;
        double rx=0.0,ry=0.0;
        if (cn->style->values[CSS_POSITION].keyword==1) {
            const ViewNode *p=&v->nodes[cn->positioning_parent];
            rx=local_relative(cn->style,CSS_LEFT,CSS_RIGHT,p->box.content_width,p->style && p->style->values[CSS_DIRECTION].keyword==1);
            ry=local_relative(cn->style,CSS_TOP,CSS_BOTTOM,p->box.height_definite ? p->box.content_height : NAN,false);
        }
        if (cn->kind==VIEW_INLINE) {
            local_walk_children(v,root_idx,c,off_x+rx,off_y+ry,clip_x,cx0,cx1,clip_y,cy0,cy1,depth+1,o);
            continue;
        }
        double bx=off_x+(cn->coords_global ? cn->local_x : cn->x)+rx;
        double by=off_y+(cn->coords_global ? cn->local_y : cn->y)+ry;
        double bw=view_box_border_width(&cn->box),bh=view_box_border_height(&cn->box);
        AsterRect border={bx,by,bw,bh};
        bool has_tf=view_has_transform(cn);
        CssAffine tm=CSS_AFFINE_IDENTITY;
        AsterRect visual=border;
        if (has_tf) {
            tm=local_node_transform(cn,bx,by,bw,bh);
            visual=view_matrix_rect(tm,border);
            AsterRect inflow={bx-rx,by-ry,bw,bh};
            if (bw>0.0 && bh>0.0) {
                local_include_rect(o,inflow,false,clip_x,cx0,cx1,clip_y,cy0,cy1);
                local_include_rect(o,visual,false,clip_x,cx0,cx1,clip_y,cy0,cy1);
            }
        } else if (bw>0.0 && bh>0.0) {
            local_include_rect(o,border,false,clip_x,cx0,cx1,clip_y,cy0,cy1);
        }
        if (direct && cn->positioning_parent==root_idx) {
            double m[4];
            memcpy(m,cn->box.margin,sizeof(m));
            if (!view_orders_items(root)) {
                for (unsigned side=VIEW_RIGHT;side<=VIEW_LEFT;side+=2) {
                    m[side]=css_computed_keyword(cn->style,(CssProperty)(CSS_MARGIN_TOP+side),"auto") ? 0.0 :
                        css_computed_length(cn->style,(CssProperty)(CSS_MARGIN_TOP+side),root->box.content_width,0);
                    if (isnan(m[side])) m[side]=0.0;
                }
            }
            double mx=has_tf ? (bx-rx) : bx, my=has_tf ? (by-ry) : by;
            AsterRect mbox={mx-m[VIEW_LEFT],my-m[VIEW_TOP],
                fmax(0.0,bw+m[VIEW_LEFT]+m[VIEW_RIGHT]),fmax(0.0,bh+m[VIEW_TOP]+m[VIEW_BOTTOM])};
            if (view_orders_items(root)) local_include_rect(o,mbox,false,clip_x,cx0,cx1,clip_y,cy0,cy1);
            if (o->port_x || o->port_y) {
                local_include_rect(o,mbox,true,clip_x,cx0,cx1,clip_y,cy0,cy1);
                if (has_tf) local_include_rect(o,visual,true,clip_x,cx0,cx1,clip_y,cy0,cy1);
            }
        }
        bool ccx=local_node_clips(cn,0),ccy=local_node_clips(cn,1);
        if (ccx && ccy) continue;
        double child_x=has_tf ? visual.x : bx;
        double child_y=has_tf ? visual.y : by;
        bool ncx=clip_x || ccx,ncy=clip_y || ccy;
        double ncx0=clip_x ? (ccx ? fmax(cx0,visual.x) : cx0) : visual.x;
        double ncx1=clip_x ? (ccx ? fmin(cx1,visual.x+visual.width) : cx1) : visual.x+visual.width;
        double ncy0=clip_y ? (ccy ? fmax(cy0,visual.y) : cy0) : visual.y;
        double ncy1=clip_y ? (ccy ? fmin(cy1,visual.y+visual.height) : cy1) : visual.y+visual.height;
        local_include_paragraphs(cn,child_x,child_y,false,ncx,ncx0,ncx1,ncy,ncy0,ncy1,o);
        local_walk_children(v,root_idx,c,child_x,child_y,ncx,ncx0,ncx1,ncy,ncy0,ncy1,depth+1,o);
    }
}
static void measure_local_overflow(const AsterView *v,uint32_t index,bool *over_x,bool *over_y)
{
    const ViewNode *node=&v->nodes[index];
    double px=node->box.border[VIEW_LEFT]+(double)node->box.scrollbar[VIEW_LEFT];
    double py=node->box.border[VIEW_TOP]+(double)node->box.scrollbar[VIEW_TOP];
    double pw=node->box.content_width+node->box.padding[VIEW_LEFT]+node->box.padding[VIEW_RIGHT];
    double ph=node->box.content_height+node->box.padding[VIEW_TOP]+node->box.padding[VIEW_BOTTOM];
    uint16_t ox=node->style->values[CSS_OVERFLOW_X].keyword;
    uint16_t oy=node->style->values[CSS_OVERFLOW_Y].keyword;
    LocalOverflow o={
        .min_x=px,.max_x=px+pw,.min_y=py,.max_y=py+ph,
        .pad_l=node->box.padding[VIEW_LEFT],.pad_r=node->box.padding[VIEW_RIGHT],
        .pad_t=node->box.padding[VIEW_TOP],.pad_b=node->box.padding[VIEW_BOTTOM],
        .rev_x=local_reversed(node,0),.rev_y=local_reversed(node,1),
        .port_x=(ox!=0 && ox!=2),.port_y=(oy!=0 && oy!=2)
    };
    local_include_paragraphs(node,0.0,0.0,true,false,0,0,false,0,0,&o);
    local_walk_children(v,index,index,0.0,0.0,false,0,0,false,0,0,0,&o);
    double ext_x=o.rev_x ? (px+pw-o.min_x) : (o.max_x-px);
    double ext_y=o.rev_y ? (py+ph-o.min_y) : (o.max_y-py);
    *over_x=ext_x>pw+1e-3;
    *over_y=ext_y>ph+1e-3;
}
static void apply_classic_gutters(ViewBox *box,const ViewBox *base,bool has_v,bool both_v,bool has_h,
    unsigned bar_w,unsigned v_end,unsigned v_start)
{
    *box=*base;
    double want_end=has_v ? (double)bar_w : 0.0;
    double want_start=(has_v && both_v) ? (double)bar_w : 0.0;
    double want_x=want_end+want_start;
    double avail_w=base->content_width;
    if (want_x>avail_w) {
        if (want_end>0.0 && want_start>0.0) {
            want_end=avail_w*0.5;
            want_start=avail_w-want_end;
        } else if (want_end>0.0) {
            want_end=avail_w;
        } else {
            want_start=avail_w;
        }
    }
    box->scrollbar[v_end]=(float)want_end;
    box->scrollbar[v_start]=(float)want_start;
    box->content_width=fmax(0.0,avail_w-(double)box->scrollbar[VIEW_LEFT]-(double)box->scrollbar[VIEW_RIGHT]);
    if (has_h) {
        if (base->height_definite) {
            double alloc_b=fmin(base->content_height,(double)bar_w);
            box->scrollbar[VIEW_BOTTOM]=(float)alloc_b;
            box->content_height=fmax(0.0,base->content_height-(double)box->scrollbar[VIEW_BOTTOM]);
        } else {
            box->scrollbar[VIEW_BOTTOM]=(float)bar_w;
        }
    }
}
static AsterStatus layout_box_inner(AsterView *v,uint32_t index,double width,double height,const ViewOverride *override,unsigned depth,
    ViewFloatSpace *inherited,double origin_x,double origin_y,bool *cacheable)
{
    ViewNode *node=&v->nodes[index]; const CssComputed *style=node->style;
    bool file_input=!node->pseudo && dom_file_input(node->node);
    bool atomic=node->kind==VIEW_ATOMIC,flex=view_is_flex(node),button=(!node->pseudo && dom_is(node->node,"button"));
    bool floating=view_floats(v,index);
    AsterStatus status=ASTER_OK;
    if(view_is_table(node))return view_table_layout(v,index,width,depth+1);
    if(view_is_grid(node)){
        status=view_grid_layout(v,index,height,override,depth+1);
        if(atomic)node->baseline=node->has_baseline?node->first_baseline:view_box_border_height(&node->box);
        return status;
    }
    if (flex) {
        status=view_flex_layout(v,index,height,override && !isnan(override->height),override && override->measure_height,
            override && override->intrinsic_width,depth+1);
        if (atomic && node->has_baseline) node->baseline=node->first_baseline;
        if (atomic && !node->has_baseline) node->baseline=view_box_border_height(&node->box)+node->box.margin[VIEW_BOTTOM];
        return status;
    }
    uint16_t ox=style->values[CSS_OVERFLOW_X].keyword,oy=style->values[CSS_OVERFLOW_Y].keyword;
    bool formatting_context=view_contains_contents(node) || floating || style->values[CSS_DISPLAY].keyword==6 || view_out_of_flow(node) || atomic || button || (override && override->formatting_context) || (ox!=0 && ox!=2) || (oy!=0 && oy!=2);
    bool root=node->parent==0;
    ViewFloatSpace local={0};
    bool independent=formatting_context || !inherited;
    Flow flow={.view=v,.parent=index,.floats=independent?&local:inherited,
        .origin_x=independent?0:origin_x,.origin_y=independent?0:origin_y,.width=node->box.content_width,.height=node->box.height_definite ? node->box.content_height : NAN,
        .x=node->box.border[VIEW_LEFT]+(double)node->box.scrollbar[VIEW_LEFT]+node->box.padding[VIEW_LEFT],
        .y=node->box.border[VIEW_TOP]+(double)node->box.scrollbar[VIEW_TOP]+node->box.padding[VIEW_TOP],.at_start=true};
    flow.cursor=flow.y;
    flow.collapse_top=!formatting_context && !root && flow.y==0;
    double minimum=css_computed_length(style,CSS_MIN_HEIGHT,height,0);
    flow.collapse_bottom=!formatting_context && !root && !node->box.height_definite && (isnan(minimum) || minimum==0) &&
        node->box.border[VIEW_BOTTOM]==0 && node->box.padding[VIEW_BOTTOM]==0 && node->box.scrollbar[VIEW_BOTTOM]==0;
    status=visit(&flow,node->first,depth+1,false);
    if (status==ASTER_OK) status=flush(&flow);
    view_paragraph_clear(v,&flow.paragraph);
    if(local.count || (!independent && inherited && inherited->count))*cacheable=false;
    double float_bottom=view_float_clear(&local,local.count,3,0);
    aster_free(v->owner,local.items);
    if (status!=ASTER_OK) return status;
    if (flow.collapse_bottom) node->after=combine(node->after,flow.pending); else flow.cursor+=value(flow.pending);
    if(local.count)flow.cursor=fmax(flow.cursor,float_bottom);
    if (override && override->measure_height) node->box.content_height=fmax(0,flow.cursor-flow.y);
    else if (!override || isnan(override->height)) view_box_height(style,height,fmax(0,flow.cursor-flow.y),&node->box);
    /* Button flow contents form an independent formatting context and are
     * vertically centered when a definite/minimum height leaves spare space. */
    if (button) {
        double shift=fmax(0,(node->box.content_height-(flow.cursor-flow.y))/2);
        for (ViewParagraph *p=node->paragraphs;p;p=p->next) p->y+=shift;
        for (uint32_t i=index+1;i<node->subtree_end;++i)
            if (v->nodes[i].positioning_parent==index) v->nodes[i].y+=shift;
        if (node->has_baseline) { node->baseline+=shift; node->first_baseline+=shift; }
    }
    node->through=!button && !atomic && !root && !flow.has_content && view_box_border_height(&node->box)==0;
    /* An empty box is placed as if its bottom border were nonzero. Its bottom
     * margin still joins the next sibling's collapse, but not its own position. */
    if (node->through) node->before=combine(node->before,flow.pending);
    if (atomic && (isnan(node->baseline) || (!file_input && style->values[CSS_OVERFLOW_Y].keyword!=0))) node->baseline=view_box_border_height(&node->box)+node->box.margin[VIEW_BOTTOM];
    return ASTER_OK;
}
static AsterStatus layout_box_compute(AsterView *v,uint32_t index,double width,double height,const ViewOverride *override,unsigned depth,
    ViewFloatSpace *inherited,double origin_x,double origin_y,bool *cacheable,ViewInnerCache *inner_cache,
    ViewBox *memo_base_out,bool *memo_ok_out)
{
    ViewNode *node=&v->nodes[index]; const CssComputed *style=node->style;
    bool control=(!node->pseudo && view_control_supported(node->node)),image=view_replaced(node);
    bool file_input=!node->pseudo && dom_file_input(node->node);
    bool atomic=node->kind==VIEW_ATOMIC,button=(!node->pseudo && dom_is(node->node,"button"));
    if (!control && !image && !file_input && !node->pseudo && dom_name_in(node->node,"input select textarea")) return ASTER_UNSUPPORTED;
    node->laid_out=true;
    AsterStatus status=ASTER_OK;
    bool floating=view_floats(v,index);
    if(floating)*cacheable=false;
    bool shrink=view_is_table(node) || image || floating || view_out_of_flow(node) || atomic || button || control || file_input || (override && override->shrink_width);
    bool width_auto=view_kw_is(style,CSS_WIDTH,0);
    bool ratio_minimum=width_auto && node->first!=UINT32_MAX && style->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO &&
        view_kw_is(style,CSS_MIN_WIDTH,0) && isfinite(css_computed_length(style,CSS_HEIGHT,height,0));
    bool need_intrinsics=view_is_table(node) || ratio_minimum ||
        intrinsic_property(style,CSS_WIDTH) || intrinsic_property(style,CSS_MIN_WIDTH) || intrinsic_property(style,CSS_MAX_WIDTH) ||
        (shrink && width_auto && (!override || isnan(override->width)));
    if (need_intrinsics) status=view_intrinsics(v,index,depth);
    if (status!=ASTER_OK) return status;
    status=resolve_base_box(v,index,width,height,override,shrink,&node->box); if (status!=ASTER_OK) return status;
    node->before=margin(node->box.margin[VIEW_TOP]); node->after=margin(node->box.margin[VIEW_BOTTOM]); node->baseline=NAN;
    if(image){
        bool normal_block=node->kind==VIEW_BLOCK && !floating && !view_out_of_flow(node) &&
            !(override && override->formatting_context);
        return view_image_layout(v,node,width,height,override,normal_block);
    }
    if(control)return view_control_layout(v,node,height,override);
    bool classic_mode=v->owner->config.scrollbar_mode==ASTER_SCROLLBAR_CLASSIC;
    uint16_t ox=style->values[CSS_OVERFLOW_X].keyword,oy=style->values[CSS_OVERFLOW_Y].keyword;
    if (classic_mode && inner_cache && !floating && !view_out_of_flow(node) && !view_is_table(node) && !file_input) {
        bool fc=view_is_flex(node) || view_is_grid(node) || view_contains_contents(node) ||
            style->values[CSS_DISPLAY].keyword==6 || atomic || button ||
            (override && override->formatting_context) || (ox!=0 && ox!=2) || (oy!=0 && oy!=2) || node->parent==0;
        *inner_cache=(ViewInnerCache){.w=node->box.content_width,.h=node->box.content_height,
            .valid=true,.hdef=node->box.height_definite,.fc=fc};
    }
    if (classic_mode && memo_base_out && memo_ok_out && !node->box.height_definite &&
        classic_self_contained(v,index,override,(!inherited || inherited->count==0))) {
        *memo_base_out=node->box;
        *memo_ok_out=true;
    }
    if (!view_scrollbar_element_classic(v,index)) {
        return layout_box_inner(v,index,width,height,override,depth,inherited,origin_x,origin_y,cacheable);
    }
    unsigned bar_w=view_scrollbar_width(v,index);
    const CssComputedValue *gv=style->sparse ? css_sparse_value(style,CSS_SCROLLBAR_GUTTER) : NULL;
    bool gutter_stable=gv && gv->kind==CSS_COMPUTED_KEYWORD && gv->keyword==1;
    bool gutter_both=gutter_stable && gv->modifier==1;
    bool y_gutter_fixed=bar_w>0 && (oy==3 || (gutter_stable && (oy==1 || oy==4)));
    bool x_gutter_fixed=bar_w>0 && ox==3;
    bool y_auto=bar_w>0 && oy==4;
    bool x_auto=bar_w>0 && ox==4;
    bool classic_active=y_gutter_fixed || x_gutter_fixed || y_auto || x_auto;
    if (!classic_active) {
        return layout_box_inner(v,index,width,height,override,depth,inherited,origin_x,origin_y,cacheable);
    }
    bool self_rtl=style->values[CSS_DIRECTION].keyword==1;
    unsigned v_end=self_rtl ? VIEW_LEFT : VIEW_RIGHT;
    unsigned v_start=self_rtl ? VIEW_RIGHT : VIEW_LEFT;
    ViewBox base_box=node->box;
    bool has_v=y_gutter_fixed,has_h=x_gutter_fixed;
    bool probe_pass=override && (override->measure_height || override->intrinsic_width);
    size_t defer_mark=v->classic_defer_count;
    for (unsigned pass=0;pass<3;++pass) {
        if (pass>0) {
            classic_defer_rollback(v,defer_mark);
            view_layout_clear_self(v,index);
            node->laid_out=true;
            node->needs_clear=true;
            node->before=margin(base_box.margin[VIEW_TOP]);
            node->after=margin(base_box.margin[VIEW_BOTTOM]);
            node->baseline=NAN;
        }
        apply_classic_gutters(&node->box,&base_box,has_v,gutter_both,has_h,bar_w,v_end,v_start);
        bool speculative=!probe_pass && ((y_auto && !has_v) || (x_auto && !has_h));
        if (speculative) ++v->classic_spec_depth;
        status=layout_box_inner(v,index,width,height,override,depth,inherited,origin_x,origin_y,cacheable);
        if (speculative) --v->classic_spec_depth;
        if (status!=ASTER_OK) {
            classic_defer_rollback(v,defer_mark);
            if (v->classic_spec_depth==0) v->classic_memo_count=0;
            return status;
        }
        if (probe_pass) break;
        bool need_v=has_v,need_h=has_h;
        if ((y_auto && !has_v) || (x_auto && !has_h)) {
            bool ov_x=false,ov_y=false;
            measure_local_overflow(v,index,&ov_x,&ov_y);
            if (y_auto && ov_y) need_v=true;
            if (x_auto && ov_x) need_h=true;
        }
        if (need_v==has_v && need_h==has_h) break;
        has_v=need_v;
        has_h=need_h;
    }
    if (v->classic_spec_depth==0) {
        v->classic_memo_count=0;
        if (v->classic_defer_count>defer_mark) {
            status=classic_defer_flush(v,defer_mark);
            if (status!=ASTER_OK) return status;
        }
    }
    return ASTER_OK;
}
static AsterStatus layout_box(AsterView *v,uint32_t index,double width,double height,const ViewOverride *override,unsigned depth,
    ViewFloatSpace *inherited,double origin_x,double origin_y)
{
    if (depth>256) return ASTER_LIMIT;
    ViewNode *node=&v->nodes[index];
    bool float_free=(!inherited || inherited->count==0);
    uint8_t ov_f=encode_ov_flags(override);
    double ov_w=override?override->width:NAN, ov_h=override?override->height:NAN;
    if (node->lc_valid && float_free && node->lc_ov_flags==ov_f &&
        same_constraint_dbl(node->lc_width,width) && same_constraint_dbl(node->lc_height,height) &&
        same_constraint_dbl(node->lc_ov_w,ov_w) && same_constraint_dbl(node->lc_ov_h,ov_h)) {
        /* Caller will assign fresh local x/y on this node; keep descendants' cached coords intact. */
        node->coords_global=false;
        return ASTER_OK;
    }
    bool classic_mode=v->owner->config.scrollbar_mode==ASTER_SCROLLBAR_CLASSIC;
    if (classic_mode && float_free && try_inner_layout_cache(v,index,width,height,override,ov_f)) {
        return ASTER_OK;
    }
    if (classic_mode && v->classic_spec_depth>0) {
        bool handled=false;
        AsterStatus spec_status=try_classic_speculative(v,index,width,height,override,depth,ov_f,ov_w,ov_h,float_free,&handled);
        if (spec_status!=ASTER_OK) return spec_status;
        if (handled) return ASTER_OK;
    }
    ++v->boxes_laid_out;
    if (node->needs_clear) view_layout_clear_self(v,index);
    node->needs_clear=true;
    node->lc_valid=false;
    node->lc_inner_valid=false;
    node->classic_deferred=false;
    node->coords_global=false;
    bool cacheable=float_free;
    size_t entry_defer=v->classic_defer_count;
    ViewInnerCache inner_cache={0};
    ViewBox memo_base={0};
    bool memo_ok=false;
    AsterStatus status=layout_box_compute(v,index,width,height,override,depth,inherited,origin_x,origin_y,
        &cacheable,&inner_cache,&memo_base,&memo_ok);
    bool has_deferred=v->classic_defer_count>entry_defer;
    if (status==ASTER_OK && cacheable) {
        if (!has_deferred) {
            node->lc_width=width; node->lc_height=height;
            node->lc_ov_w=ov_w; node->lc_ov_h=ov_h;
            node->lc_ov_flags=ov_f;
            node->lc_valid=true;
            if (inner_cache.valid) {
                node->lc_inner_w=inner_cache.w;
                node->lc_inner_h=inner_cache.h;
                node->lc_inner_hdef=inner_cache.hdef;
                node->lc_inner_fc=inner_cache.fc;
                node->lc_inner_valid=true;
            }
        }
        if (memo_ok && v->classic_spec_depth>0)
            classic_memo_store(v,index,ov_f,&memo_base,height,ov_w,ov_h);
    }
    return status;
}
static AsterStatus layout_document(AsterView *v)
{
    v->nodes[0].box=(ViewBox){.content_width=v->width,.content_height=v->height,.height_definite=true};
    double cursor=0; ViewMargin pending={0};
    for (uint32_t i=v->nodes[0].first;i!=UINT32_MAX;i=v->nodes[i].next) {
        if(view_out_of_flow(&v->nodes[i])){v->nodes[i].positioning_parent=0;continue;}
        AsterStatus status=view_layout_box(v,i,v->width,v->height,NULL,0); if (status!=ASTER_OK) return status;
        ViewNode *node=&v->nodes[i]; node->positioning_parent=0; node->x=node->box.margin[VIEW_LEFT]; node->y=cursor+value(combine(pending,node->before));
        cursor=node->y+view_box_border_height(&node->box); pending=node->after;
    }
    view_coordinates(v,1,(uint32_t)v->count,false);
    AsterStatus status=view_geometry(v);
    return status==ASTER_OK ? view_positioned_layout(v) : status;
}
AsterStatus view_layout(AsterView *v)
{
    struct AsterUpdateProbe *probe=v->owner->update_probe;
    uint64_t start=probe?aster_now_ns(v->owner):0;
    AsterStatus status=layout_document(v);
    if(probe)probe->layout_ns+=aster_now_ns(v->owner)-start;
    return status;
}
