/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paragraph.h"
#include "filter_layer.h"
#include "table.h"
#include <math.h>
uint32_t view_effect_parent(const AsterView *v,uint32_t i)
{ return view_viewport_fixed(v,i) ? UINT32_MAX : view_out_of_flow(&v->nodes[i]) ? v->nodes[i].positioning_parent : v->nodes[i].parent; }
void view_inline_shift(const AsterView *v,uint32_t i,uint32_t stop,double *x,double *y)
{
    *x=*y=0;
    for(;i!=stop && i!=UINT32_MAX;i=v->nodes[i].parent)if(v->nodes[i].kind==VIEW_INLINE) {
        *x+=v->nodes[i].relative_x;*y+=v->nodes[i].relative_y;
    }
}
static double relative(const CssComputed *s,CssProperty start,CssProperty end,double basis,bool reverse)
{
    double a=css_computed_length(s,start,basis,0),b=css_computed_length(s,end,basis,0);
    return !isnan(a) && (!reverse || isnan(b)) ? a : !isnan(b) ? -b : 0;
}
void view_coordinates(AsterView *v,uint32_t first,uint32_t end,bool root_global)
{
    for(uint32_t i=first;i<end;++i) {
        ViewNode *n=&v->nodes[i];if(!n->laid_out || !n->style)continue;
        const ViewNode *p=&v->nodes[n->positioning_parent];
        if(n->style->values[CSS_POSITION].keyword==1) {
            n->relative_x=relative(n->style,CSS_LEFT,CSS_RIGHT,p->box.content_width,p->style && p->style->values[CSS_DIRECTION].keyword==1);
            n->relative_y=relative(n->style,CSS_TOP,CSS_BOTTOM,p->box.height_definite ? p->box.content_height : NAN,false);
        }
    }
    for(uint32_t i=first;i<end;++i) {
        ViewNode *n=&v->nodes[i];if(!n->laid_out || (n->kind!=VIEW_BLOCK && n->kind!=VIEW_ATOMIC) || (i==first && root_global))continue;
        if(!n->coords_global){n->local_x=n->x;n->local_y=n->y;n->coords_global=true;}
        double x,y;view_inline_shift(v,n->parent,n->positioning_parent,&x,&y);
        n->x=n->local_x+v->nodes[n->positioning_parent].x+n->relative_x+x;
        n->y=n->local_y+v->nodes[n->positioning_parent].y+n->relative_y+y;
    }
    for(uint32_t i=first;i<end;++i)for(ViewParagraph *p=v->nodes[i].paragraphs;p;p=p->next) {
        if(!p->coords_global){p->local_x=p->x;p->local_y=p->y;p->coords_global=true;}
        p->x=p->local_x+v->nodes[i].x;p->y=p->local_y+v->nodes[i].y;
    }
}
static double number(const CssComputed *s,CssProperty property,double basis,double decor,double low,double high,double available)
{
    const CssComputedValue *v=&s->values[property];
    if(v->kind==CSS_COMPUTED_KEYWORD){
        if(v->keyword==1)return low;
        if(v->keyword==2)return high;
        if(v->keyword==3)return fmin(high,fmax(low,available));
        return NAN;
    }
    double value=css_computed_length(s,property,basis,0);
    return isnan(value) ? value : fmax(0,value-(s->values[CSS_BOX_SIZING].keyword==1 ? decor : 0));
}
static double constrained(const ViewNode *n,bool vertical,double basis,double decor,double size)
{
    double lo=number(n->style,vertical ? CSS_MIN_HEIGHT : CSS_MIN_WIDTH,basis,decor,n->min_content,n->max_content,size);
    double hi=number(n->style,vertical ? CSS_MAX_HEIGHT : CSS_MAX_WIDTH,basis,decor,n->min_content,n->max_content,size);
    return fmax(isnan(lo) ? 0 : lo,fmin(isnan(hi) ? INFINITY : hi,size));
}
static double decoration(const ViewBox *b,bool vertical)
{
    unsigned a=vertical ? VIEW_TOP : VIEW_LEFT,z=vertical ? VIEW_BOTTOM : VIEW_RIGHT;
    return b->padding[a]+b->padding[z]+b->border[a]+b->border[z];
}
static uint32_t containing(const AsterView *v,uint32_t i)
{
    bool fixed=view_fixed(&v->nodes[i]);
    for(uint32_t p=v->nodes[i].parent;p && p!=UINT32_MAX;p=v->nodes[p].parent)
        if(view_contains_contents(&v->nodes[p]) || view_has_transform(&v->nodes[p]) || (v->nodes[p].parent && (view_has_filter(&v->nodes[p]) || view_has_backdrop(&v->nodes[p]))) ||
           (!fixed && v->nodes[p].style && v->nodes[p].style->values[CSS_POSITION].keyword!=0))return p;
    return 0;
}
static AsterRect containing_rect(const AsterView *v,uint32_t i)
{
    const ViewNode *p=&v->nodes[i];
    if(!i)return (AsterRect){0,0,v->width,v->height};
    if(p->kind==VIEW_INLINE && p->fragment_first!=UINT32_MAX) {
        const ViewFragment *a=&v->fragments[p->fragment_first],*z=&v->fragments[p->fragment_last];
        bool rtl=css_computed_keyword(p->style,CSS_DIRECTION,"rtl");
        double left=(rtl ? z : a)->rect.x+p->box.border[VIEW_LEFT];
        double right=(rtl ? a : z)->rect.x+(rtl ? a : z)->rect.width-p->box.border[VIEW_RIGHT];
        return (AsterRect){left,a->rect.y+p->box.border[VIEW_TOP],fmax(0,right-left),
            fmax(0,z->rect.y+z->rect.height-a->rect.y-p->box.border[VIEW_TOP]-p->box.border[VIEW_BOTTOM])};
    }
    return (AsterRect){p->x+p->box.border[VIEW_LEFT],p->y+p->box.border[VIEW_TOP],
        p->box.content_width+p->box.padding[VIEW_LEFT]+p->box.padding[VIEW_RIGHT],
        p->box.content_height+p->box.padding[VIEW_TOP]+p->box.padding[VIEW_BOTTOM]};
}
/* Solve CSS 2.2's inset + margin + border-box size equation after sizing. Auto
 * margins participate only when both insets are definite; negative horizontal
 * space goes to the direction's end margin, while vertical margins split it. */
static double axis(ViewNode *n,bool vertical,double basis,double percent_width,double size,double start,double end,double anchor,bool rtl)
{
    unsigned a=vertical ? VIEW_TOP : VIEW_LEFT,b=vertical ? VIEW_BOTTOM : VIEW_RIGHT;
    double ma=css_computed_length(n->style,(CssProperty)(CSS_MARGIN_TOP+a),percent_width,0);
    double mb=css_computed_length(n->style,(CssProperty)(CSS_MARGIN_TOP+b),percent_width,0);
    bool aa=isnan(ma),ab=isnan(mb);if(aa)ma=0;if(ab)mb=0;
    if(isnan(start) && isnan(end)) {if(!vertical && rtl)end=basis-anchor;else start=anchor;}
    if(isnan(start))start=basis-end-size-ma-mb;
    else if(!isnan(end)) {
        double space=basis-start-end-size-ma-mb;
        if(aa && ab) {
            if(vertical || space>=0)ma=mb=space/2;
            else if(rtl)ma=space;else mb=space;
        } else if(aa)ma=space;
        else if(ab)mb=space;
        else if(!vertical && rtl)start+=space;
    }
    n->box.margin[a]=ma;n->box.margin[b]=mb;return start+ma;
}
static double aligned(const CssComputed *s,CssProperty p,double space,bool reverse,bool physical_reverse)
{
    if(space<0 && s->values[p].modifier==1)return physical_reverse ? space : 0;
    if(css_computed_keyword(s,p,"center") || css_computed_keyword(s,p,"space-around") || css_computed_keyword(s,p,"space-evenly"))return space/2;
    if(css_computed_keyword(s,p,"flex-end"))return reverse ? 0 : space;
    if(css_computed_keyword(s,p,"end"))return physical_reverse ? 0 : space;
    if(css_computed_keyword(s,p,"left"))return 0;
    if(css_computed_keyword(s,p,"right"))return space;
    if(css_computed_keyword(s,p,"start"))return physical_reverse ? space : 0;
    return reverse ? space : 0;
}
static void flex_anchor(AsterView *v,uint32_t index,double *x,double *y)
{
    ViewNode *n=&v->nodes[index],*p=&v->nodes[n->parent];const CssComputed *s=p->style;
    bool col=css_computed_keyword(s,CSS_FLEX_DIRECTION,"column") || css_computed_keyword(s,CSS_FLEX_DIRECTION,"column-reverse");
    bool rev=css_computed_keyword(s,CSS_FLEX_DIRECTION,"row-reverse") || css_computed_keyword(s,CSS_FLEX_DIRECTION,"column-reverse");
    bool rtl=css_computed_keyword(s,CSS_DIRECTION,"rtl"),wrap=css_computed_keyword(s,CSS_FLEX_WRAP,"wrap-reverse");
    double w=view_box_border_width(&n->box)+n->box.margin[VIEW_LEFT]+n->box.margin[VIEW_RIGHT];
    double h=view_box_border_height(&n->box)+n->box.margin[VIEW_TOP]+n->box.margin[VIEW_BOTTOM];
    CssProperty cross=css_computed_keyword(n->style,CSS_ALIGN_SELF,"auto") ? CSS_ALIGN_ITEMS : CSS_ALIGN_SELF;
    const CssComputed *cs=cross==CSS_ALIGN_ITEMS ? s : n->style;
    *x=p->x+p->box.border[VIEW_LEFT]+p->box.padding[VIEW_LEFT]+aligned(col ? cs : s,col ? cross : CSS_JUSTIFY_CONTENT,p->box.content_width-w,col ? rtl^wrap : rtl^rev,rtl);
    *y=p->y+p->box.border[VIEW_TOP]+p->box.padding[VIEW_TOP]+aligned(col ? s : cs,col ? CSS_JUSTIFY_CONTENT : cross,p->box.content_height-h,col ? rev : wrap,false);
}
AsterStatus view_positioned_layout_node(AsterView *v,uint32_t i)
{
    ViewNode *n=&v->nodes[i];if(!view_out_of_flow(n))return ASTER_OK;
    if(!n->parent && dom_fullscreen(n->node)){
        n->positioning_parent=0;
        n->box=(ViewBox){.content_width=v->width,.content_height=v->height,.height_definite=true};
        n->x=0;n->y=0;
        n->relative_x=0;n->relative_y=0;
        n->laid_out=true;
        if(n->first!=UINT32_MAX){
            ViewOverride ov={.width=v->width,.height=v->height,.height_definite=true,.formatting_context=true};
            uint32_t next=n->paint_next;
            AsterStatus st=view_layout_box(v,i,v->width,v->height,&ov,0);
            n->paint_next=next;
            if(st!=ASTER_OK)return st;
            n->x=0;n->y=0;
            n->relative_x=0;n->relative_y=0;
            n->laid_out=true;
        }
        view_coordinates(v,i,n->subtree_end,true);
        return view_geometry_range(v,i,n->subtree_end);
    }
    uint32_t flow=n->positioning_parent,cb=containing(v,i);AsterRect r=containing_rect(v,cb);
    bool rtl=v->nodes[cb ? cb : 1].style && v->nodes[cb ? cb : 1].style->values[CSS_DIRECTION].keyword==1;
    double ix,iy;view_inline_shift(v,n->parent,flow,&ix,&iy);
    double sx=n->x+v->nodes[flow].x+ix,sy=n->y+v->nodes[flow].y+iy;
    double left=css_computed_length(n->style,CSS_LEFT,r.width,0),right=css_computed_length(n->style,CSS_RIGHT,r.width,0);
    double top=css_computed_length(n->style,CSS_TOP,r.height,0),bottom=css_computed_length(n->style,CSS_BOTTOM,r.height,0);
    const CssComputedValue *wv=&n->style->values[CSS_WIDTH],*mnw=&n->style->values[CSS_MIN_WIDTH],*mxw=&n->style->values[CSS_MAX_WIDTH],
        *mnh=&n->style->values[CSS_MIN_HEIGHT],*mxh=&n->style->values[CSS_MAX_HEIGHT];
    bool need_intrinsics=view_is_table(n) || view_replaced(n) ||
        (wv->kind==CSS_COMPUTED_KEYWORD && ((wv->keyword==0 && (isnan(left) || isnan(right))) || (wv->keyword>=1 && wv->keyword<=3))) ||
        (mnw->kind==CSS_COMPUTED_KEYWORD && mnw->keyword>=1 && mnw->keyword<=3) ||
        (mxw->kind==CSS_COMPUTED_KEYWORD && mxw->keyword>=1 && mxw->keyword<=3) ||
        (mnh->kind==CSS_COMPUTED_KEYWORD && mnh->keyword>=1 && mnh->keyword<=3) ||
        (mxh->kind==CSS_COMPUTED_KEYWORD && mxh->keyword>=1 && mxh->keyword<=3);
    AsterStatus status=need_intrinsics ? view_intrinsics(v,i,0) : ASTER_OK;
    if(status!=ASTER_OK)return status;
    ViewBox b;status=view_box_width(n->style,r.width,r.height,n->min_content,n->max_content,true,rtl,&b);if(status!=ASTER_OK)return status;
    double dx=decoration(&b,false),dy=decoration(&b,true);
    double available=r.width-(isnan(left) ? 0 : left)-(isnan(right) ? 0 : right)-dx-b.margin[VIEW_LEFT]-b.margin[VIEW_RIGHT];
    if(isnan(left) && isnan(right) && !view_is_flex(&v->nodes[n->parent]))
        available-=rtl ? r.x+r.width-sx : sx-r.x;
    double w=number(n->style,CSS_WIDTH,r.width,dx,n->min_content,n->max_content,available);
    if(isnan(w) && view_preferred_ratio(n->style,0,NULL)>0 && isfinite(css_computed_length(n->style,CSS_HEIGHT,r.height,0)))
        w=b.content_width;
    if(isnan(w))w=(!isnan(left) && !isnan(right)) ? fmax(0,available) : fmin(n->max_content,fmax(n->min_content,available));
    w=constrained(n,false,r.width,dx,w);
    double h=NAN;
    if(css_computed_keyword(n->style,CSS_HEIGHT,"auto") && !isnan(top) && !isnan(bottom))
        h=constrained(n,true,r.height,dy,fmax(0,r.height-top-bottom-dy-b.margin[VIEW_TOP]-b.margin[VIEW_BOTTOM]));
    if(view_replaced(n)){w=NAN;h=NAN;} /* Replaced auto sizes do not stretch between opposing insets. */
    ViewOverride override={.width=w,.height=h,.height_definite=true,.formatting_context=true,.shrink_width=true};
    uint32_t next=n->paint_next;
    status=view_layout_box(v,i,r.width,r.height,&override,0);if(status!=ASTER_OK)return status;
    n->paint_next=next;
    if(view_is_flex(&v->nodes[n->parent])) {
        flex_anchor(v,i,&sx,&sy);
        /* Flex static positions are already the physical start edge. */
        if(isnan(left) && isnan(right))left=sx-r.x;
    }
    n->positioning_parent=cb;
    n->x=r.x+axis(n,false,r.width,r.width,view_box_border_width(&n->box),left,right,sx-r.x,rtl);
    n->y=r.y+axis(n,true,r.height,r.width,view_box_border_height(&n->box),top,bottom,sy-r.y,false);
    view_coordinates(v,i,n->subtree_end,true);
    return view_geometry_range(v,i,n->subtree_end);
}
AsterStatus view_positioned_layout(AsterView *v)
{
    for(uint32_t i=1;i<v->count;++i) {
        if(!view_out_of_flow(&v->nodes[i]))continue;
        AsterStatus status=view_positioned_layout_node(v,i);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}

bool view_position_value(const AsterView *v,uint32_t i,CssProperty p,double *out)
{
    if(p<CSS_TOP || p>CSS_LEFT)return false;
    const ViewNode *n=&v->nodes[i];
    if(n->sticky_slot)return view_sticky_inset(v,i,p,out);
    if(css_computed_keyword(n->style,CSS_POSITION,"relative")) {
        /* Both explicit sides retain their resolved lengths in CSSOM even
         * when only the start side controls where the box is placed. */
        const ViewBox *parent=&v->nodes[n->positioning_parent].box;
        double basis=p==CSS_LEFT || p==CSS_RIGHT ? parent->content_width :
            parent->height_definite ? parent->content_height : NAN;
        double length=css_computed_length(n->style,p,basis,0);
        if(!isnan(length)){*out=length;return true;}
        *out=p==CSS_TOP ? n->relative_y : p==CSS_BOTTOM ? -n->relative_y : p==CSS_LEFT ? n->relative_x : -n->relative_x;
        return true;
    }
    if(!view_out_of_flow(n))return false;
    AsterRect r=containing_rect(v,n->positioning_parent);
    *out=p==CSS_TOP ? n->y-r.y-n->box.margin[VIEW_TOP] :
        p==CSS_LEFT ? n->x-r.x-n->box.margin[VIEW_LEFT] :
        p==CSS_RIGHT ? r.x+r.width-n->x-view_box_border_width(&n->box)-n->box.margin[VIEW_RIGHT] :
        r.y+r.height-n->y-view_box_border_height(&n->box)-n->box.margin[VIEW_BOTTOM];
    return true;
}
