/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paragraph.h"
#include "control.h"
#include "grid.h"
#include "table.h"
#include "scrollbar.h"
#include <math.h>
static double size(const ViewNode *n,CssProperty property,bool minimum,double decoration,double basis)
{
    const CssComputedValue *v=&n->style->values[property];
    if (v->kind==CSS_COMPUTED_KEYWORD) {
        if (v->keyword==1) return n->min_content;
        if (v->keyword==2) return n->max_content;
        if (v->keyword==3) return minimum ? n->min_content : n->max_content;
        return NAN;
    }
    double result=css_computed_length(n->style,property,basis,0);
    return isnan(result) ? result : fmax(0,result-(n->style->values[CSS_BOX_SIZING].keyword==1 ? decoration : 0));
}
double view_intrinsic_outer_width(const ViewNode *n,ViewIntrinsicWidth measure)
{
    bool minimum=measure!=VIEW_MAX_CONTENT_WIDTH;
    double decoration=0,margin=0;
    const CssProperty padding[]={CSS_PADDING_LEFT,CSS_PADDING_RIGHT},border[]={CSS_BORDER_LEFT_WIDTH,CSS_BORDER_RIGHT_WIDTH},margins[]={CSS_MARGIN_LEFT,CSS_MARGIN_RIGHT};
    for (size_t i=0;i<2;++i) {
        decoration+=css_computed_length(n->style,padding[i],0,0)+css_computed_length(n->style,border[i],0,0);
        double m=css_computed_length(n->style,margins[i],0,0); if (!isnan(m)) margin+=m;
    }
    /* The containing block still depends on this contribution. Cyclic
     * preferred/max widths behave as auto/none except for replaced minima. */
    double basis=minimum && view_replaced(n)?0:NAN;
    double value=size(n,CSS_WIDTH,minimum,decoration,measure==VIEW_MINIMUM_WIDTH?NAN:basis);
    double low=size(n,CSS_MIN_WIDTH,minimum,decoration,0),high=size(n,CSS_MAX_WIDTH,minimum,decoration,basis);
    if (isnan(low)) low=0;
    if (isnan(value)) {
        value=minimum?n->min_content:n->max_content;
        if(measure==VIEW_MINIMUM_WIDTH)value=low;
    }
    if (isnan(high)) high=INFINITY;
    return fmax(0,fmax(low,fmin(high,value))+decoration+margin);
}
static AsterStatus finish(AsterView *v,ViewParagraphWork *work,uint32_t parent,bool minimum,double *width)
{
    ViewParagraph *p=NULL; AsterStatus status=view_paragraph_shape(v,work,parent,minimum ? 0 : NAN,false,&p);
    if (status==ASTER_OK && p) { double measured=aster_text_metrics(p->layout).width; if (measured>*width) *width=measured; }
    bool skip_indent=work->skip_indent || (p && !p->empty);
    view_paragraph_free(v,p); view_paragraph_clear(v,work); work->skip_indent=skip_indent; return status;
}
static AsterStatus finish_both(AsterView *v,ViewParagraphWork *work,uint32_t parent,double *min_width,double *max_width)
{
    double mn=0,mx=0; bool had_content=false;
    AsterStatus status=view_paragraph_intrinsics(v,work,parent,&mn,&mx,&had_content);
    if (status==ASTER_OK) {
        if (mn>*min_width) *min_width=mn;
        if (mx>*max_width) *max_width=mx;
    }
    bool skip_indent=work->skip_indent || had_content;
    view_paragraph_clear(v,work); work->skip_indent=skip_indent; return status;
}
static bool child_needs_intrinsics(const ViewNode *n)
{
    if (n->intrinsics_valid) return false;
    const CssComputed *s=n->style;
    if (!s) return true;
    if (view_replaced(n) || (!n->pseudo && (view_control_supported(n->node) || dom_name_in(n->node,"input select textarea"))))
        return true;
    if (s->values[CSS_WIDTH].kind!=CSS_COMPUTED_NUMBER) return true;
    const CssComputedValue *mn=&s->values[CSS_MIN_WIDTH],*mx=&s->values[CSS_MAX_WIDTH];
    if (mn->kind==CSS_COMPUTED_KEYWORD && mn->keyword>=1 && mn->keyword<=3) return true;
    if (mx->kind==CSS_COMPUTED_KEYWORD && mx->keyword>=1 && mx->keyword<=3) return true;
    return false;
}
static bool can_single_pass(const AsterView *v,uint32_t child,unsigned depth)
{
    if (depth>256) return false;
    for (uint32_t i=child;i!=UINT32_MAX;i=v->nodes[i].next) {
        const ViewNode *node=&v->nodes[i];
        if (view_out_of_flow(node)) continue;
        if (node->kind==VIEW_TEXT) continue;
        if (node->kind==VIEW_INLINE) {
            if (!(!node->pseudo && dom_is(node->node,"br")) && !can_single_pass(v,node->first,depth+1)) return false;
        } else {
            if (view_floats(v,i)) return false;
            if (node->kind!=VIEW_BLOCK) return false; /* Inline-block/atomic may have min!=max */
        }
    }
    return true;
}
static AsterStatus visit_both(AsterView *v,uint32_t child,uint32_t parent,ViewParagraphWork *work,double *min_width,double *max_width,unsigned depth)
{
    if (depth>256) return ASTER_LIMIT;
    for (uint32_t i=child;i!=UINT32_MAX;i=v->nodes[i].next) {
        ViewNode *node=&v->nodes[i]; AsterStatus status=ASTER_OK;
        if(view_out_of_flow(node))continue;
        if (node->kind==VIEW_TEXT) status=view_paragraph_text(v,work,i);
        else if (node->kind==VIEW_INLINE) {
            if ((!node->pseudo && dom_is(node->node,"br"))) status=view_paragraph_break(v,work,i);
            else {
                status=view_paragraph_edge(v,work,i,true,0);
                if (status==ASTER_OK) status=visit_both(v,node->first,parent,work,min_width,max_width,depth+1);
                if (status==ASTER_OK) status=view_paragraph_edge(v,work,i,false,0);
            }
        } else {
            if (child_needs_intrinsics(node)) {
                status=view_intrinsics(v,i,depth+1); if (status!=ASTER_OK) return status;
            }
            double low=view_intrinsic_outer_width(node,VIEW_MIN_CONTENT_WIDTH);
            double high=view_intrinsic_outer_width(node,VIEW_MAX_CONTENT_WIDTH);
            status=finish_both(v,work,parent,min_width,max_width);
            work->skip_indent=true;
            if (low>*min_width) *min_width=low;
            if (high>*max_width) *max_width=high;
        }
        if (status!=ASTER_OK) return status;
    }
    return ASTER_OK;
}
static AsterStatus visit(AsterView *v,uint32_t child,uint32_t parent,bool minimum,ViewParagraphWork *work,double *width,unsigned depth)
{
    if (depth>256) return ASTER_LIMIT;
    for (uint32_t i=child;i!=UINT32_MAX;i=v->nodes[i].next) {
        ViewNode *node=&v->nodes[i]; AsterStatus status=ASTER_OK;
        if(view_out_of_flow(node))continue;
        if (node->kind==VIEW_TEXT) status=view_paragraph_text(v,work,i);
        else if (node->kind==VIEW_INLINE) {
            if ((!node->pseudo && dom_is(node->node,"br"))) status=view_paragraph_break(v,work,i);
            else {
                status=view_paragraph_edge(v,work,i,true,0);
                if (status==ASTER_OK) status=visit(v,node->first,parent,minimum,work,width,depth+1);
                if (status==ASTER_OK) status=view_paragraph_edge(v,work,i,false,0);
            }
        } else {
            if (child_needs_intrinsics(node)) {
                status=view_intrinsics(v,i,depth+1); if (status!=ASTER_OK) return status;
            }
            double outer=view_intrinsic_outer_width(node,minimum?VIEW_MIN_CONTENT_WIDTH:VIEW_MAX_CONTENT_WIDTH);
            if (view_floats(v,i)) {
                if (minimum) *width=fmax(*width,outer);
                else {
                    if (node->style->values[CSS_CLEAR].keyword) status=finish(v,work,parent,false,width);
                    if (status==ASTER_OK)status=view_paragraph_object(v,work,i,(AsterTextObject){.advance=(float)outer});
                }
            } else if (node->kind==VIEW_BLOCK) {
                status=finish(v,work,parent,minimum,width);
                work->skip_indent=true;
                if (outer>*width) *width=outer;
            } else status=view_paragraph_object(v,work,i,(AsterTextObject){.advance=(float)outer});
        }
        if (status!=ASTER_OK) return status;
    }
    return ASTER_OK;
}
static AsterStatus compute_intrinsics(AsterView *v,uint32_t index,unsigned depth)
{
    ViewNode *node=&v->nodes[index];
    if((!node->pseudo && view_control_supported(node->node)))return view_control_intrinsics(v,node);
    if(view_replaced(node))return view_image_intrinsics(v,node);
    if (!node->pseudo && dom_name_in(node->node,"input select textarea") && !dom_file_input(node->node)) return ASTER_UNSUPPORTED;
    if(view_is_table(node))return view_table_intrinsics(v,index,depth+1);
    if(view_is_grid(node))return view_grid_intrinsics(v,index,depth);
    if (view_is_flex(node)) {
        uint16_t fdir=node->style->values[CSS_FLEX_DIRECTION].keyword;
        bool column=(fdir==2 || fdir==3);
        bool wrap=(node->style->values[CSS_FLEX_WRAP].keyword!=0); size_t count=0;
        double minimum=0,maximum=0,gap=css_computed_length(node->style,CSS_COLUMN_GAP,0,0); if (isnan(gap)) gap=0;
        for (uint32_t child=node->first;child!=UINT32_MAX;child=v->nodes[child].next) {
            if(view_out_of_flow(&v->nodes[child]))continue;
            if(child_needs_intrinsics(&v->nodes[child])){
                AsterStatus status=view_intrinsics(v,child,depth+1); if (status!=ASTER_OK) return status;
            }
            double low=view_intrinsic_outer_width(&v->nodes[child],VIEW_MIN_CONTENT_WIDTH);
            double high=view_intrinsic_outer_width(&v->nodes[child],VIEW_MAX_CONTENT_WIDTH);
            minimum=column || wrap ? fmax(minimum,low) : minimum+low;
            maximum=column ? fmax(maximum,high) : maximum+high; ++count;
        }
        if (!column && count) { maximum+=(count-1)*gap; if (!wrap) minimum+=(count-1)*gap; }
        node->min_content=minimum; node->max_content=fmax(minimum,maximum); node->intrinsics_valid=true;
        if (column && wrap) {
            /* CSS Flexbox 9.9.2: lay out columns with the largest item
             * contribution as available cross size, then sum their widths.
             * Seed the cache above so the measurement cannot recurse into
             * this container's intrinsic calculation. */
            double measured[2];
            for (unsigned pass=0;pass<2;++pass) {
                double width=pass ? node->max_content : node->min_content;
                ViewOverride override={.width=width,.height=NAN,.formatting_context=true,.shrink_width=true,.intrinsic_width=true};
                AsterStatus status=view_layout_box(v,index,width,NAN,&override,depth+1);
                if (status!=ASTER_OK) { node->intrinsics_valid=false; return status; }
                measured[pass]=node->box.content_width;
            }
            node->min_content=measured[0]; node->max_content=fmax(measured[0],measured[1]);
        }
        return ASTER_OK;
    }
    if (can_single_pass(v,node->first,depth+1)) {
        ViewParagraphWork work={0}; double mn=0,mx=0;
        AsterStatus status=visit_both(v,node->first,index,&work,&mn,&mx,depth+1);
        if (status==ASTER_OK) status=finish_both(v,&work,index,&mn,&mx);
        view_paragraph_clear(v,&work); if (status!=ASTER_OK) return status;
        node->min_content=mn; node->max_content=fmax(mn,mx);
    } else {
        for (unsigned pass=0;pass<2;++pass) {
            ViewParagraphWork work={0}; double width=0;
            AsterStatus status=visit(v,node->first,index,pass==0,&work,&width,depth+1);
            if (status==ASTER_OK) status=finish(v,&work,index,pass==0,&width);
            view_paragraph_clear(v,&work); if (status!=ASTER_OK) return status;
            if (pass==0) node->min_content=width; else node->max_content=fmax(node->min_content,width);
        }
    }
    if(!node->pseudo && dom_file_input(node->node)){
        /* Reserve filename space even while the picker is empty. Wider button
         * or filename text still participates in intrinsic measurement. */
        node->max_content=ceil(fmax(node->max_content,34*node->style->metrics.ch));
        const CssComputedValue *width=&node->style->values[CSS_WIDTH];
        if(width->kind==CSS_COMPUTED_PERCENT)node->min_content=0;
        else if(width->kind==CSS_COMPUTED_EXPRESSION || width->kind==CSS_COMPUTED_LENGTH_BLEND)node->min_content=fmax(0,css_computed_length(node->style,CSS_WIDTH,0,0));
        else node->min_content=node->max_content;
    }
    node->intrinsics_valid=true; return ASTER_OK;
}
AsterStatus view_intrinsics(AsterView *v,uint32_t index,unsigned depth)
{
    ViewNode *node=&v->nodes[index]; if (node->intrinsics_valid) return ASTER_OK;
    if (depth>256) return ASTER_LIMIT;
    AsterStatus status=compute_intrinsics(v,index,depth);
    if (status==ASTER_OK) {
        double gutter=view_scrollbar_classic_intrinsic_width(v,index);
        if (gutter>0.0) {
            node->min_content+=gutter;
            node->max_content+=gutter;
        }
    }
    return status;
}
