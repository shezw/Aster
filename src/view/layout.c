/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paragraph.h"
#include "control.h"
#include "grid.h"
#include "table.h"
#include "float_layout.h"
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
    double decoration=view_box_border_width(&n->box)-n->box.content_width;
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
        double width=fmin(n->box.content_width,fmax(0,hi-lo-decoration));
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
static AsterStatus layout_box_compute(AsterView *v,uint32_t index,double width,double height,const ViewOverride *override,unsigned depth,
    ViewFloatSpace *inherited,double origin_x,double origin_y,bool *cacheable)
{
    ViewNode *node=&v->nodes[index]; const CssComputed *style=node->style;
    bool control=(!node->pseudo && view_control_supported(node->node)),image=view_replaced(node);
    bool file_input=!node->pseudo && dom_file_input(node->node);
    bool atomic=node->kind==VIEW_ATOMIC,flex=view_is_flex(node),button=(!node->pseudo && dom_is(node->node,"button"));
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
    bool rtl=node->parent && node->parent!=UINT32_MAX && v->nodes[node->parent].style && v->nodes[node->parent].style->values[CSS_DIRECTION].keyword==1;
    status=view_box_width(style,width,height,node->min_content,node->max_content,shrink,rtl,&node->box); if (status!=ASTER_OK) return status;
    if (override && !isnan(override->width)) {
        node->box.content_width=override->width;
        if(style->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO)view_box_height(style,height,0,&node->box);
    }
    if (override && override->measure_height) { node->box.content_height=0; node->box.height_definite=false; }
    if (override && !isnan(override->height)) { node->box.content_height=override->height; node->box.height_definite=override->height_definite; }
    node->before=margin(node->box.margin[VIEW_TOP]); node->after=margin(node->box.margin[VIEW_BOTTOM]); node->baseline=NAN;
    if(image){
        bool normal_block=node->kind==VIEW_BLOCK && !floating && !view_out_of_flow(node) &&
            !(override && override->formatting_context);
        return view_image_layout(v,node,width,height,override,normal_block);
    }
    if(control)return view_control_layout(v,node,height,override);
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
        .x=node->box.border[VIEW_LEFT]+node->box.padding[VIEW_LEFT],.y=node->box.border[VIEW_TOP]+node->box.padding[VIEW_TOP],.at_start=true};
    flow.cursor=flow.y;
    flow.collapse_top=!formatting_context && !root && flow.y==0;
    double minimum=css_computed_length(style,CSS_MIN_HEIGHT,height,0);
    flow.collapse_bottom=!formatting_context && !root && !node->box.height_definite && (isnan(minimum) || minimum==0) &&
        node->box.border[VIEW_BOTTOM]==0 && node->box.padding[VIEW_BOTTOM]==0;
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
    ++v->boxes_laid_out;
    if (node->needs_clear) view_layout_clear_self(v,index);
    node->needs_clear=true;
    node->lc_valid=false;
    node->coords_global=false;
    bool cacheable=float_free;
    AsterStatus status=layout_box_compute(v,index,width,height,override,depth,inherited,origin_x,origin_y,&cacheable);
    if (status==ASTER_OK && cacheable) {
        node->lc_width=width; node->lc_height=height;
        node->lc_ov_w=ov_w; node->lc_ov_h=ov_h;
        node->lc_ov_flags=ov_f;
        node->lc_valid=true;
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
