/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "flex.h"
#include "control.h"
#include "grid.h"
#include "table.h"
#include "paragraph.h"
#include "scrollbar.h"
#include <math.h>
typedef struct { size_t first,count; double cross,baseline[2],baseline_size[2],offset; } FlexLine;
typedef struct {
    AsterView *view; uint32_t node;
    bool column,reverse,wrap,wrap_reverse,rtl,main_reverse,cross_reverse,main_definite;
    unsigned start,end,cross_start,cross_end;
    double main,cross,main_basis,cross_basis,gap,cross_gap,containing_height;
} Flex;
static double finite_or(double value,double fallback) { return isnan(value) ? fallback : value; }
static double decoration(const ViewBox *box,bool vertical)
{ unsigned a=vertical ? VIEW_TOP : VIEW_LEFT,b=vertical ? VIEW_BOTTOM : VIEW_RIGHT; return box->padding[a]+box->padding[b]+box->border[a]+box->border[b]; }
static double dimension(const ViewNode *node,CssProperty property,double basis,double decor,double minimum,double maximum,double available,bool clamp)
{
    const CssComputedValue *v=&node->style->values[property];
    if (v->kind==CSS_COMPUTED_KEYWORD) {
        uint16_t kw=v->keyword,off=(property==CSS_FLEX_BASIS)?1:0;
        if (kw==1+off) return minimum;
        if (kw==2+off) return maximum;
        if (kw==3+off) return fmin(maximum,fmax(minimum,available));
        return NAN;
    }
    double value=css_computed_length(node->style,property,basis,0);
    if (isnan(value)) return value;
    if (node->style->values[CSS_BOX_SIZING].keyword==1) value-=decor;
    return clamp ? fmax(0,value) : value;
}
/* Ordinals match CSS_ALIGN_ITEMS: 0=normal,1=stretch,2=start,3=end,4=center,5=flex-start,6=flex-end,7=self-start,8=self-end,9=baseline. */
static inline uint16_t align_item_kw(const Flex *f,const ViewNode *node)
{
    uint16_t self=node->style->values[CSS_ALIGN_SELF].keyword;
    return self ? (uint16_t)(self-1) : f->view->nodes[f->node].style->values[CSS_ALIGN_ITEMS].keyword;
}
static inline bool stretch(const Flex *f,const ViewNode *node)
{ uint16_t kw=align_item_kw(f,node); return kw==0 || kw==1; }
static double clamp_cross_decor(const Flex *f,const ViewNode *node,double decor,double size)
{
    double minimum=dimension(node,f->column ? CSS_MIN_WIDTH : CSS_MIN_HEIGHT,f->cross_basis,decor,
        f->column ? node->min_content : node->box.content_height,f->column ? node->max_content : node->box.content_height,f->cross,true);
    double maximum=dimension(node,f->column ? CSS_MAX_WIDTH : CSS_MAX_HEIGHT,f->cross_basis,decor,
        f->column ? node->min_content : node->box.content_height,f->column ? node->max_content : node->box.content_height,f->cross,true);
    return fmax(0,fmax(finite_or(minimum,0),fmin(finite_or(maximum,INFINITY),size)));
}
static double clamp_cross(const Flex *f,const ViewNode *node,double size)
{
    return clamp_cross_decor(f,node,decoration(&node->box,!f->column),size);
}
static inline bool is_intrinsic_kw(const CssComputed *s,CssProperty p)
{
    const CssComputedValue *v=&s->values[p];
    if (v->kind!=CSS_COMPUTED_KEYWORD) return false;
    uint16_t off=(p==CSS_FLEX_BASIS)?1:0;
    return v->keyword>=1+off && v->keyword<=3+off;
}
static bool has_percent_length(const CssComputedValue *v)
{
    return v->kind==CSS_COMPUTED_PERCENT || v->kind==CSS_COMPUTED_EXPRESSION || v->kind==CSS_COMPUTED_LENGTH_BLEND;
}
static bool subtree_depends_on_definite_height(const AsterView *v,uint32_t root)
{
    const ViewNode *r=&v->nodes[root];
    if(r->style->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO)return true;
    if(!r->pseudo && dom_is(r->node,"button"))return true;
    if(view_is_grid(r) || view_is_table(r))return true;
    for(uint32_t i=root+1;i<r->subtree_end;++i){
        const ViewNode *n=&v->nodes[i];
        if(!n->style)continue;
        if(has_percent_length(&n->style->values[CSS_HEIGHT]) ||
           has_percent_length(&n->style->values[CSS_MIN_HEIGHT]) ||
           has_percent_length(&n->style->values[CSS_MAX_HEIGHT]) ||
           has_percent_length(&n->style->values[CSS_FLEX_BASIS]) ||
           has_percent_length(&n->style->values[CSS_TOP]) ||
           has_percent_length(&n->style->values[CSS_BOTTOM]) ||
           n->style->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO ||
           view_is_grid(n) || view_is_table(n))
            return true;
    }
    return false;
}
static bool node_uses_containing_height(const ViewNode *n)
{
    const CssComputed *s=n->style;
    return has_percent_length(&s->values[CSS_HEIGHT]) ||
        has_percent_length(&s->values[CSS_MIN_HEIGHT]) ||
        has_percent_length(&s->values[CSS_MAX_HEIGHT]) ||
        s->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO;
}
static bool item_needs_intrinsics(const Flex *f,const ViewNode *node,const ViewNode *container)
{
    if (node->intrinsics_valid) return false;
    const CssComputed *s=node->style;
    if (view_replaced(node) || (!node->pseudo && (view_control_supported(node->node) || dom_name_in(node->node,"input select textarea"))))
        return true;
    if (is_intrinsic_kw(s,CSS_WIDTH) || is_intrinsic_kw(s,CSS_MIN_WIDTH) || is_intrinsic_kw(s,CSS_MAX_WIDTH))
        return true;
    if (s->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO && !isfinite(css_computed_length(s,CSS_WIDTH,container->box.content_width,0)))
        return true;
    bool width_definite=isfinite(css_computed_length(s,CSS_WIDTH,container->box.content_width,0));
    if (f->column) {
        if (width_definite) return false;
        bool auto_ml=view_kw_is(s,CSS_MARGIN_LEFT,0);
        bool auto_mr=view_kw_is(s,CSS_MARGIN_RIGHT,0);
        if (!f->wrap && stretch(f,node) && !auto_ml && !auto_mr) return false;
        return true;
    }
    if (!width_definite) return true;
    CssProperty basis=view_kw_is(s,CSS_FLEX_BASIS,0) ? CSS_WIDTH : CSS_FLEX_BASIS;
    if (!isfinite(css_computed_length(s,basis,f->main_basis,0))) return true;
    uint16_t ox=s->values[CSS_OVERFLOW_X].keyword;
    bool non_scrollable=(ox==0 || ox==2);
    if (s->aster.isolation==ASTER_ISOLATION_STRICT) return false;
    if (non_scrollable && !isfinite(css_computed_length(s,CSS_MIN_WIDTH,f->main_basis,0))) return true;
    return false;
}
static AsterStatus prepare(Flex *f,ViewFlexItem *item,unsigned depth)
{
    AsterView *v=f->view; ViewNode *node=&v->nodes[item->node],*container=&v->nodes[f->node];
    AsterStatus status=ASTER_OK;
    if (item_needs_intrinsics(f,node,container)) {
        status=view_intrinsics(v,item->node,depth+1); if (status!=ASTER_OK) return status;
    }
    ViewBox box;
    status=view_box_width(node->style,container->box.content_width,container->box.height_definite ? container->box.content_height : NAN,
        node->min_content,node->max_content,true,f->rtl,&box); if (status!=ASTER_OK) return status;
    for (unsigned side=0;side<4;++side) {
        item->margin[side]=box.margin[side];
        item->auto_margin[side]=view_kw_is(node->style,(CssProperty)(CSS_MARGIN_TOP+side),0);
    }
    item->decoration[0]=decoration(&box,f->column); item->decoration[1]=decoration(&box,!f->column);
    double content_min=node->min_content,content_max=node->max_content;
    CssProperty size=f->column ? CSS_HEIGHT : CSS_WIDTH,min=f->column ? CSS_MIN_HEIGHT : CSS_MIN_WIDTH,max=f->column ? CSS_MAX_HEIGHT : CSS_MAX_WIDTH;
    CssProperty basis=view_kw_is(node->style,CSS_FLEX_BASIS,0) ? size : CSS_FLEX_BASIS;
    item->basis_definite=isfinite(css_computed_length(node->style,basis,f->main_basis,0));
    if (f->column) {
        double width=box.content_width;
        if (!f->wrap && stretch(f,node) && view_kw_is(node->style,CSS_WIDTH,0) &&
            !item->auto_margin[f->cross_start] && !item->auto_margin[f->cross_end])
            width=clamp_cross_decor(f,node,item->decoration[1],f->cross-item->decoration[1]-item->margin[f->cross_start]-item->margin[f->cross_end]);
        item->measured_width=width;
        uint16_t oy=node->style->values[CSS_OVERFLOW_Y].keyword;
        bool non_scrollable=(oy==0 || oy==2);
        bool min_definite=isfinite(css_computed_length(node->style,min,f->main_basis,0)) && !is_intrinsic_kw(node->style,min);
        bool need_measure=!item->basis_definite || is_intrinsic_kw(node->style,basis) ||
            is_intrinsic_kw(node->style,max) || is_intrinsic_kw(node->style,min) ||
            (non_scrollable && !min_definite);
        if (need_measure) {
            ViewOverride override={.width=width,.height=NAN,.formatting_context=true,.shrink_width=true,.measure_height=true};
            status=view_layout_box(v,item->node,container->box.content_width,NAN,&override,depth+1); if (status!=ASTER_OK) return status;
            content_min=content_max=view_box_outer_content_height(&node->box);
            item->measured_height=content_min;
            item->measured_layout=true;
        } else {
            content_min=content_max=0;
            item->measured_layout=false;
        }
    }
    double available=f->main-item->decoration[0]-item->margin[f->start]-item->margin[f->end];
    item->base=dimension(node,basis,f->main_basis,item->decoration[0],content_min,content_max,available,false);
    if (isnan(item->base)) {
        item->base=content_max;
        if(!view_replaced(node) && basis==size && node->style->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO){
            bool border_box;double ratio=view_preferred_ratio(node->style,0,&border_box);
            double cross=dimension(node,f->column?CSS_WIDTH:CSS_HEIGHT,f->cross_basis,item->decoration[1],NAN,NAN,NAN,false);
            if(ratio>0 && isfinite(cross))
                item->base=view_ratio_size(clamp_cross(f,node,cross),ratio,!f->column,
                    item->decoration[f->column?1:0],item->decoration[f->column?0:1],border_box);
        }
    }
    item->minimum=dimension(node,min,f->main_basis,item->decoration[0],content_min,content_max,available,true);
    item->maximum=finite_or(dimension(node,max,f->main_basis,item->decoration[0],content_min,content_max,available,true),INFINITY);
    if (isnan(item->minimum)) {
        uint16_t ov=node->style->values[f->column ? CSS_OVERFLOW_Y : CSS_OVERFLOW_X].keyword;
        bool non_scrollable=(ov==0 || ov==2);
        item->minimum=non_scrollable ? content_min : 0;
        double specified=css_computed_length(node->style,size,f->main_basis,0);
        if (non_scrollable && isfinite(specified)) {
            if (node->style->values[CSS_BOX_SIZING].keyword==1) specified-=item->decoration[0];
            item->minimum=fmin(item->minimum,fmax(0,specified));
        }
        item->minimum=fmin(item->minimum,item->maximum);
    }
    item->hypothetical=fmax(0,fmax(item->minimum,fmin(item->maximum,item->base)));
    item->grow=node->style->values[CSS_FLEX_GROW].data.number; item->shrink=node->style->values[CSS_FLEX_SHRINK].data.number;
    item->order=node->style->values[CSS_ORDER].data.number;
    return ASTER_OK;
}
static bool greater(const ViewFlexItem *a,const ViewFlexItem *b)
{
    return a->order!=b->order ? a->order>b->order : a->node>b->node;
}
static void sift(ViewFlexItem *items,size_t count,size_t root)
{
    while (root<count/2) {
        size_t child=root*2+1;
        if (child+1<count && greater(&items[child+1],&items[child])) ++child;
        if (!greater(&items[child],&items[root])) break;
        ViewFlexItem swap=items[root]; items[root]=items[child]; items[child]=swap; root=child;
    }
}
static void order_items(ViewFlexItem *items,size_t count)
{
    /* libc qsort may allocate outside the owner's budget. Heap sort needs no
     * scratch allocation or recursion; the DOM index breaks equal-order ties. */
    for (size_t i=count/2;i;--i) sift(items,count,i-1);
    for (size_t end=count;end>1;--end) {
        ViewFlexItem swap=items[0]; items[0]=items[end-1]; items[end-1]=swap;
        sift(items,end-1,0);
    }
}
static double outer(const Flex *f,const ViewFlexItem *item,double main)
{ return main+item->decoration[0]+item->margin[f->start]+item->margin[f->end]; }
static AsterStatus layout_item(Flex *f,ViewFlexItem *item,double cross,bool cross_fixed,unsigned depth)
{
    ViewNode *container=&f->view->nodes[f->node];
    ViewOverride override={.width=f->column ? cross : item->target,.height=f->column ? item->target : cross,
        .formatting_context=true,.shrink_width=true,.height_definite=f->column ? f->main_definite || item->basis_definite : cross_fixed};
    return view_layout_box(f->view,item->node,container->box.content_width,container->box.height_definite ? container->box.content_height : NAN,&override,depth+1);
}
static const CssComputed *align_style(const Flex *f,const ViewNode *node,CssProperty *property)
{
    *property=node->style->values[CSS_ALIGN_SELF].keyword==0 ? CSS_ALIGN_ITEMS : CSS_ALIGN_SELF;
    return *property==CSS_ALIGN_ITEMS ? f->view->nodes[f->node].style : node->style;
}
/* Offset from flex-start; start/end refer to the logical, non-reversed axis. */
static double offset(const CssComputed *style,CssProperty property,double space,bool reversed,bool physical_reversed,bool horizontal)
{
    if (space<0 && style->values[property].modifier==1) return reversed ? space : 0;
    uint16_t kw=style->values[property].keyword;
    if (property==CSS_JUSTIFY_CONTENT) {
        if (kw==5) return space*.5;
        if (kw==4) return space;
        if (kw==2) return reversed ? 0 : space;
        if (kw==1) return reversed ? space : 0;
        if (horizontal && kw==6) return physical_reversed ? space : 0;
        if (horizontal && kw==7) return physical_reversed ? 0 : space;
        return 0;
    }
    if (property==CSS_ALIGN_CONTENT) {
        if (kw==5) return space*.5;
        if (kw==4) return space;
        if (kw==2) return reversed ? 0 : space;
        if (kw==1) return reversed ? space : 0;
        return 0;
    }
    if (property==CSS_ALIGN_SELF) kw=kw ? (uint16_t)(kw-1) : 0;
    if (kw==4) return space*.5;
    if (kw==6) return space;
    if (kw==3) return reversed ? 0 : space;
    if (kw==2) return reversed ? space : 0;
    return 0;
}
static void distribution(const CssComputed *style,CssProperty property,double space,size_t count,bool reversed,bool physical_reversed,bool horizontal,double *first,double *between)
{
    *first=offset(style,property,space,reversed,physical_reversed,horizontal); *between=0;
    uint16_t kw=style->values[property].keyword;
    uint16_t sb=(property==CSS_JUSTIFY_CONTENT)?8:6;
    if (kw==sb) { *first=0; if (space>0 && count>1) *between=space/(count-1); }
    else if (kw==sb+1) { *first=fmax(0,space)*.5; if (space>0 && count) { *between=space/count; *first=*between*.5; } }
    else if (kw==sb+2) { *first=fmax(0,space)*.5; if (space>0) *first=*between=space/(count+1); }
}
static double baseline(const ViewNode *node,bool last)
{ return node->has_baseline ? (last ? node->baseline : node->first_baseline) : view_box_border_height(&node->box); }
static bool strip_card_defer_ok(const Flex *f,const ViewNode *container,const ViewNode *node)
{
    if(!container->style || !node->style || node->kind!=VIEW_BLOCK)return false;
    uint8_t sc=container->style->aster.container;
    if(!((sc==ASTER_CONTAINER_STRIP_X && !f->column) || (sc==ASTER_CONTAINER_STRIP_Y && f->column)))return false;
    if(node->style->aster.item!=ASTER_ITEM_CARD || node->style->aster.isolation!=ASTER_ISOLATION_STRICT)return false;
    if(node->control || view_replaced(node) || view_svg(node))return false;
    if(align_item_kw(f,node)==9)return false;
    if(node->style->values[CSS_WIDTH].kind!=CSS_COMPUTED_NUMBER ||
       node->style->values[CSS_HEIGHT].kind!=CSS_COMPUTED_NUMBER)return false;
    if(f->view->window_query && view_ancestor(node->node,f->view->window_query))return false;
    return true;
}
static double strip_main_translate(const Flex *f,const ViewNode *container)
{
    const CssComputed *s=container->style;
    double w=view_box_border_width(&container->box),h=view_box_border_height(&container->box);
    CssAffine m=css_transform_matrix(s->values[CSS_TRANSFORM].data.transform,w,h);
    CssAffine t=css_transform_matrix(s->values[CSS_TRANSLATE].data.transform,w,h);
    m=css_affine_multiply(t,m);
    return f->column ? m.f : m.e;
}
static AsterStatus measure_lines(Flex *f,ViewFlexItem *items,FlexLine *lines,size_t count,unsigned depth)
{
    ViewNode *container=&f->view->nodes[f->node];
    bool strip_defer=container->style && !f->wrap && !f->reverse && !f->main_reverse && count==1 &&
        ((container->style->aster.container==ASTER_CONTAINER_STRIP_X && !f->column) ||
         (container->style->aster.container==ASTER_CONTAINER_STRIP_Y && f->column));
    double strip_tx=strip_defer ? strip_main_translate(f,container) : 0.0;
    double strip_ov=strip_defer ? (((container->style->aster.overscan_mode==ASTER_OVERSCAN_PX && container->style->aster.overscan>0) ? container->style->aster.overscan : 260.0)+320.0) : 0.0;
    double strip_vp=strip_defer ? (f->column ? f->view->height : f->view->width) : 0.0;
    for (size_t l=0;l<count;++l) {
        FlexLine *line=&lines[l]; double above[2]={0},below[2]={0};
        view_flex_resolve(items+line->first,line->count,f->main,f->gap,f->start,f->end);
        double run_main=0.0;
        for (size_t i=line->first;i<line->first+line->count;++i) {
            ViewFlexItem *item=&items[i]; ViewNode *node=&f->view->nodes[item->node];
            double item_outer=outer(f,item,item->target);
            bool next_definite=f->main_definite || item->basis_definite;
            bool reuse_prepared=f->column && item->measured_layout &&
                !view_scrollbar_element_classic(f->view,item->node) &&
                fabs(item->target-item->measured_height)<=1e-8 &&
                (!container->box.height_definite || !node_uses_containing_height(node)) &&
                (!next_definite || !subtree_depends_on_definite_height(f->view,item->node));
            bool offscreen_card=false;
            if(strip_defer && !reuse_prepared && strip_card_defer_ok(f,container,node)){
                double c0=run_main+strip_tx,c1=c0+item_outer;
                if(c1<-strip_ov || c0>strip_vp+strip_ov)offscreen_card=true;
            }
            if (reuse_prepared) {
                if (node->box.content_height!=item->target || node->box.height_definite!=next_definite)
                    node->lc_valid=false;
                node->box.content_height=item->target;
                node->box.height_definite=next_definite;
            } else if (offscreen_card) {
                bool rtl=container->style && container->style->values[CSS_DIRECTION].keyword==1;
                AsterStatus st=view_box_width(node->style,container->box.content_width,
                    container->box.height_definite ? container->box.content_height : NAN,0,0,true,rtl,&node->box);
                if(st!=ASTER_OK)return st;
                if(f->column){
                    node->box.content_height=item->target;
                    node->box.height_definite=true;
                }else{
                    node->box.content_width=item->target;
                    view_box_height(node->style,container->box.height_definite ? container->box.content_height : NAN,0,&node->box);
                    node->box.height_definite=true;
                }
                node->laid_out=true;
                node->deferred_card_layout=true;
                f->view->has_deferred_card_layout=true;
            } else {
                AsterStatus status=layout_item(f,item,f->column ? item->measured_width : NAN,false,depth);
                if (status!=ASTER_OK) return status;
            }
            run_main+=item_outer+f->gap;
            item->cross=f->column ? view_box_outer_content_width(&node->box) : view_box_outer_content_height(&node->box);
            double outer_cross=item->cross+item->decoration[1]+item->margin[f->cross_start]+item->margin[f->cross_end];
            if (!f->column && align_item_kw(f,node)==9 && !item->auto_margin[f->cross_start] && !item->auto_margin[f->cross_end]) {
                CssProperty property; const CssComputed *s=align_style(f,node,&property);
                unsigned group=s->values[property].modifier==4;
                double b=baseline(node,group)+item->margin[VIEW_TOP];
                above[group]=fmax(above[group],b); below[group]=fmax(below[group],outer_cross-b);
            } else line->cross=fmax(line->cross,outer_cross);
        }
        for (unsigned group=0;group<2;++group) {
            line->baseline[group]=above[group]; line->baseline_size[group]=above[group]+below[group];
            line->cross=fmax(line->cross,line->baseline_size[group]);
        }
    }
    return ASTER_OK;
}
static AsterStatus position(Flex *f,ViewFlexItem *items,FlexLine *lines,size_t count,unsigned depth)
{
    ViewNode *container=&f->view->nodes[f->node];
    double cross_sum=count ? f->cross_gap*(count-1) : 0;
    for (size_t l=0;l<count;++l) cross_sum+=lines[l].cross;
    double extra=f->cross-cross_sum;
    if (!f->wrap && count) { lines[0].cross=f->cross; extra=0; }
    else if (extra>0 && count && (container->style->values[CSS_ALIGN_CONTENT].keyword==0 || container->style->values[CSS_ALIGN_CONTENT].keyword==9)) {
        for (size_t l=0;l<count;++l) lines[l].cross+=extra/count;
        extra=0;
    }
    double cross_cursor,cross_space; distribution(container->style,CSS_ALIGN_CONTENT,extra,count,f->wrap_reverse,f->cross_reverse,f->column,&cross_cursor,&cross_space);
    double x0=container->box.padding[VIEW_LEFT]+container->box.border[VIEW_LEFT]+(double)container->box.scrollbar[VIEW_LEFT];
    double y0=container->box.padding[VIEW_TOP]+container->box.border[VIEW_TOP]+(double)container->box.scrollbar[VIEW_TOP];
    for (size_t l=0;l<count;++l) {
        FlexLine *line=&lines[l]; line->offset=cross_cursor;
        double remaining=f->main-(line->count ? (line->count-1)*f->gap : 0); size_t automatic=0;
        for (size_t i=line->first;i<line->first+line->count;++i) {
            remaining-=outer(f,&items[i],items[i].target); automatic+=items[i].auto_margin[f->start]+items[i].auto_margin[f->end];
        }
        if (remaining>0 && automatic) {
            for (size_t i=line->first;i<line->first+line->count;++i) {
                if (items[i].auto_margin[f->start]) items[i].margin[f->start]=remaining/automatic;
                if (items[i].auto_margin[f->end]) items[i].margin[f->end]=remaining/automatic;
            }
            remaining=0;
        }
        double cursor,spacing; distribution(container->style,CSS_JUSTIFY_CONTENT,remaining,line->count,f->reverse,f->main_reverse,!f->column,&cursor,&spacing);
        for (size_t i=line->first;i<line->first+line->count;++i) {
            ViewFlexItem *item=&items[i]; ViewNode *node=&f->view->nodes[item->node];
            bool auto_cross=item->auto_margin[f->cross_start] || item->auto_margin[f->cross_end];
            if (!auto_cross && stretch(f,node) && view_kw_is(node->style,f->column ? CSS_WIDTH : CSS_HEIGHT,0)) {
                double stretched=clamp_cross(f,node,line->cross-item->decoration[1]-item->margin[f->cross_start]-item->margin[f->cross_end]);
                bool same_size=fabs(stretched-item->cross)<=1e-8;
                bool need_layout=!same_size || (!f->column && !node->box.height_definite && subtree_depends_on_definite_height(f->view,item->node));
                item->cross=stretched;
                if (need_layout) {
                    AsterStatus status=layout_item(f,item,item->cross,true,depth); if (status!=ASTER_OK) return status;
                } else if (!f->column) {
                    if (!node->box.height_definite) node->lc_valid=false;
                    node->box.height_definite=true;
                }
            }
            double cross_free=line->cross-item->cross-item->decoration[1]-item->margin[f->cross_start]-item->margin[f->cross_end];
            double cross_offset=0;
            if (auto_cross) {
                if (cross_free>0) {
                    unsigned margins=item->auto_margin[f->cross_start]+item->auto_margin[f->cross_end];
                    if (item->auto_margin[f->cross_start]) item->margin[f->cross_start]=cross_free/margins;
                    if (item->auto_margin[f->cross_end]) item->margin[f->cross_end]=cross_free/margins;
                } else {
                    unsigned logical_end=f->column ? (f->rtl ? VIEW_LEFT : VIEW_RIGHT) : VIEW_BOTTOM;
                    item->margin[logical_end]+=cross_free;
                }
            } else {
                CssProperty property; const CssComputed *s=align_style(f,node,&property);
                cross_offset=offset(s,property,cross_free,f->wrap_reverse,f->cross_reverse,f->column);
                uint16_t akw=align_item_kw(f,node);
                if (akw==7 || akw==8) {
                    bool invert=f->wrap_reverse ^ (f->column && ((node->style->values[CSS_DIRECTION].keyword==1)!=f->rtl));
                    cross_offset=((akw==8)!=invert) ? cross_free : 0;
                }
                if (!f->column && akw==9) {
                    unsigned group=s->values[property].modifier==4;
                    /* Keep the two baseline groups separate. Flex line
                     * start/end reverse with wrap-reverse; baseline geometry
                     * remains measured from the physical top of the box. */
                    double top=line->baseline[group]-baseline(node,group);
                    if (group!=f->cross_reverse) top+=line->cross-line->baseline_size[group];
                    cross_offset=f->cross_reverse ? line->cross-top-item->cross-item->decoration[1]-item->margin[VIEW_BOTTOM] : top-item->margin[VIEW_TOP];
                }
            }
            cursor+=item->margin[f->start]; double main=cursor,cross=line->offset+cross_offset+item->margin[f->cross_start];
            if (f->main_reverse) main=f->main-main-item->target-item->decoration[0];
            if (f->cross_reverse) cross=f->cross-cross-item->cross-item->decoration[1];
            node->x=x0+(f->column ? cross : main); node->y=y0+(f->column ? main : cross); node->positioning_parent=f->node;
            for (unsigned side=0;side<4;++side) node->box.margin[side]=item->margin[side];
            cursor+=item->target+item->decoration[0]+item->margin[f->end]+f->gap+spacing;
        }
        cross_cursor+=line->cross+f->cross_gap+cross_space;
    }
    if (count) {
        FlexLine *first=&lines[0],*last=&lines[count-1]; size_t first_index=first->first,last_index=last->first+last->count-1;
        for (size_t i=first->first;i<first->first+first->count;++i) if (align_item_kw(f,&f->view->nodes[items[i].node])==9) { first_index=i; break; }
        ViewNode *a=&f->view->nodes[items[first_index].node],*b=&f->view->nodes[items[last_index].node];
        container->first_baseline=a->y+baseline(a,false); container->baseline=b->y+baseline(b,true); container->has_baseline=true;
    }
    return ASTER_OK;
}
AsterStatus view_flex_layout(AsterView *v,uint32_t index,double containing_height,bool fixed_height,bool measure_height,bool intrinsic_width,unsigned depth)
{
    if (depth>256) return ASTER_LIMIT;
    ViewNode *node=&v->nodes[index]; const CssComputed *s=node->style; Flex f={.view=v,.node=index,.containing_height=containing_height};
    uint16_t fdir=s->values[CSS_FLEX_DIRECTION].keyword,fwrap=s->values[CSS_FLEX_WRAP].keyword;
    f.column=(fdir==2 || fdir==3);
    f.reverse=(fdir==1 || fdir==3);
    f.rtl=(s->values[CSS_DIRECTION].keyword==1); f.wrap=(fwrap!=0); f.wrap_reverse=(fwrap==2);
    f.main_reverse=f.reverse ^ (!f.column && f.rtl); f.cross_reverse=f.wrap_reverse ^ (f.column && f.rtl);
    f.start=f.column ? (f.main_reverse ? VIEW_BOTTOM : VIEW_TOP) : (f.main_reverse ? VIEW_RIGHT : VIEW_LEFT);
    f.end=f.column ? (f.main_reverse ? VIEW_TOP : VIEW_BOTTOM) : (f.main_reverse ? VIEW_LEFT : VIEW_RIGHT);
    f.cross_start=f.column ? (f.cross_reverse ? VIEW_RIGHT : VIEW_LEFT) : (f.cross_reverse ? VIEW_BOTTOM : VIEW_TOP);
    f.cross_end=f.column ? (f.cross_reverse ? VIEW_LEFT : VIEW_RIGHT) : (f.cross_reverse ? VIEW_TOP : VIEW_BOTTOM);
    f.main_definite=!f.column || node->box.height_definite;
    f.main_basis=f.column ? (f.main_definite ? node->box.content_height : NAN) : node->box.content_width;
    f.cross_basis=f.column ? node->box.content_width : (node->box.height_definite ? node->box.content_height : NAN);
    f.main=f.column ? (fixed_height || node->box.height_definite ? node->box.content_height : INFINITY) : node->box.content_width;
    f.cross=f.column ? node->box.content_width : node->box.content_height;
    f.gap=finite_or(css_computed_length(s,f.column ? CSS_ROW_GAP : CSS_COLUMN_GAP,f.main_basis,0),0);
    f.cross_gap=finite_or(css_computed_length(s,f.column ? CSS_COLUMN_GAP : CSS_ROW_GAP,f.cross_basis,0),0);
    size_t count=0; for (uint32_t i=node->first;i!=UINT32_MAX;i=v->nodes[i].next) {
        if(view_out_of_flow(&v->nodes[i])) {v->nodes[i].positioning_parent=index;continue;} ++count;
    }
    if (!count) { if (!fixed_height && !measure_height) view_box_height(s,containing_height,0,&node->box); return ASTER_OK; }
    if (count>SIZE_MAX/sizeof(ViewFlexItem) || count>SIZE_MAX/sizeof(FlexLine)) return ASTER_LIMIT;
    ViewFlexItem stack_items[16]; FlexLine stack_lines[16];
    ViewFlexItem *items=(count<=16) ? stack_items : aster_allocate(v->owner,count*sizeof(*items));
    FlexLine *lines=(count<=16) ? stack_lines : aster_allocate(v->owner,count*sizeof(*lines));
    AsterStatus status=ASTER_OK; if (!items || !lines) { status=ASTER_NOMEM; goto done; }
    memset(items,0,count*sizeof(*items)); memset(lines,0,count*sizeof(*lines)); size_t at=0;
    double content=0;
    for (uint32_t i=node->first;i!=UINT32_MAX;i=v->nodes[i].next) {
        if(view_out_of_flow(&v->nodes[i]))continue;
        ViewFlexItem *item=&items[at++]; item->node=i; status=prepare(&f,item,depth+1); if (status!=ASTER_OK) goto done;
        content+=outer(&f,item,item->hypothetical);
    }
    order_items(items,count);
    if (f.column && !fixed_height && !node->box.height_definite) {
        if (measure_height) node->box.content_height=content+(count-1)*f.gap;
        else view_box_height(s,containing_height,content+(count-1)*f.gap,&node->box);
        f.main=node->box.content_height;
    }
    size_t line_count=1; double used=0;
    for (size_t i=0;i<count;++i) {
        double size=outer(&f,&items[i],items[i].hypothetical); FlexLine *line=&lines[line_count-1];
        if (f.wrap && line->count && used+f.gap+size>f.main+1e-9) { line=&lines[line_count++]; line->first=i; used=0; }
        if (line->count) used+=f.gap; used+=size; ++line->count;
    }
    status=measure_lines(&f,items,lines,line_count,depth+1); if (status!=ASTER_OK) goto done;
    if (f.column && intrinsic_width) {
        double cross=(line_count-1)*f.cross_gap; for (size_t i=0;i<line_count;++i) cross+=lines[i].cross;
        node->box.content_width=f.cross=cross;
    }
    if (!f.column && !fixed_height) {
        double height=(line_count-1)*f.cross_gap; for (size_t i=0;i<line_count;++i) height+=lines[i].cross;
        if (measure_height) node->box.content_height=height; else view_box_height(s,containing_height,height,&node->box);
        f.cross=node->box.content_height;
    }
    status=position(&f,items,lines,line_count,depth+1);
    node->paint_first=items[0].node;
    for (size_t i=0;i<count;++i) v->nodes[items[i].node].paint_next=i+1<count ? items[i+1].node : UINT32_MAX;
    uint32_t tail=items[count-1].node;
    for(uint32_t i=node->first;i!=UINT32_MAX;i=v->nodes[i].next)if(view_out_of_flow(&v->nodes[i])) {
        v->nodes[tail].paint_next=i;tail=i;
    }
    v->nodes[tail].paint_next=UINT32_MAX;
 done:
    if (items!=stack_items) aster_free(v->owner,items);
    if (lines!=stack_lines) aster_free(v->owner,lines);
    return status;
}
