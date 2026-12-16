/* Aster | CSS sticky positioning | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include <math.h>

/* Constraints use untransformed layout coordinates. Scrolling only samples the
 * sticky boxes attached to this scrollport, in ancestor-before-child order. */
typedef struct {
    uint32_t port,box_parent,containing_parent;
    double start,end,minimum,maximum,shift,total;
} StickyAxis;
typedef struct ViewSticky { StickyAxis axis[2]; } ViewSticky;

static bool scrollport(const AsterView *v,uint32_t i,unsigned axis)
{
    const ViewNode *n=&v->nodes[i];
    return view_clips(v,i,axis) && (n->control ||
        (!css_computed_keyword(n->style,axis?CSS_OVERFLOW_Y:CSS_OVERFLOW_X,"visible") &&
         !css_computed_keyword(n->style,axis?CSS_OVERFLOW_Y:CSS_OVERFLOW_X,"clip")));
}
static uint32_t sticky_port(const AsterView *v,uint32_t i,unsigned axis)
{
    for(uint32_t p=view_effect_parent(v,i);p!=UINT32_MAX;p=view_effect_parent(v,p)){
        if(!p || scrollport(v,p,axis))return p;
        if(view_viewport_fixed(v,p))break;
    }
    return UINT32_MAX; /* Viewport space without the document scroll translation. */
}
static uint32_t sticky_parent(const AsterView *v,uint32_t i,uint32_t port,unsigned axis)
{
    for(;i!=port && i!=UINT32_MAX;i=view_effect_parent(v,i)){
        uint32_t slot=v->nodes[i].sticky_slot;
        if(slot && v->sticky[slot-1].axis[axis].port==port)return slot;
    }
    return 0;
}
static double coord(AsterRect r,unsigned axis){return axis?r.y:r.x;}
static double span(AsterRect r,unsigned axis){return axis?r.height:r.width;}
static AsterRect port_content(const AsterView *v,uint32_t port)
{
    if(port==UINT32_MAX || !port)return (AsterRect){0,0,v->width,v->height};
    const ViewNode *p=&v->nodes[port];
    return (AsterRect){p->x+p->box.border[VIEW_LEFT]+(double)p->box.scrollbar[VIEW_LEFT]+p->box.padding[VIEW_LEFT],
        p->y+p->box.border[VIEW_TOP]+(double)p->box.scrollbar[VIEW_TOP]+p->box.padding[VIEW_TOP],p->box.content_width,p->box.content_height};
}
bool view_sticky_inset(const AsterView *v,uint32_t i,CssProperty p,double *out)
{
    unsigned axis=p==CSS_TOP || p==CSS_BOTTOM;
    const ViewNode *n=&v->nodes[i];
    uint32_t port=v->sticky[n->sticky_slot-1].axis[axis].port;
    *out=css_computed_length(n->style,p,span(port_content(v,port),axis),0);
    return !isnan(*out);
}
static void constrain(AsterView *v,uint32_t i,unsigned axis,StickyAxis *a)
{
    const ViewNode *n=&v->nodes[i];
    uint32_t parent=n->positioning_parent;
    const ViewNode *cb=&v->nodes[parent];
    unsigned near=axis?VIEW_TOP:VIEW_LEFT,far=axis?VIEW_BOTTOM:VIEW_RIGHT;
    a->port=sticky_port(v,i,axis);
    a->box_parent=sticky_parent(v,view_effect_parent(v,i),a->port,axis);
    a->containing_parent=sticky_parent(v,parent,a->port,axis);
    AsterRect port=port_content(v,a->port);
    double size=span(n->bounds,axis),origin=coord(n->bounds,axis),available=span(port,axis);
    double start=css_computed_length(n->style,axis?CSS_TOP:CSS_LEFT,available,0);
    double end=css_computed_length(n->style,axis?CSS_BOTTOM:CSS_RIGHT,available,0);
    double left=isnan(start)?0:start,right=isnan(end)?0:end;
    if(available-left-right<size){
        if(!axis && cb->style && css_computed_keyword(cb->style,CSS_DIRECTION,"rtl"))left=available-right-size;
        else right=available-left-size;
    }
    a->start=isnan(start)?-INFINITY:coord(port,axis)+left-origin;
    a->end=isnan(end)?INFINITY:coord(port,axis)+available-right-origin-size;
    double cb_start=(axis?cb->y:cb->x)+cb->box.border[near]+(double)cb->box.scrollbar[near]+cb->box.padding[near];
    double cb_end=cb_start+(axis?cb->box.content_height:cb->box.content_width);
    if(parent==a->port || !parent){
        AsterRect area;
        if(view_scroll_area(v,parent,&area)){
            cb_start=coord(area,axis)+cb->box.padding[near];
            cb_end=coord(area,axis)+span(area,axis)-cb->box.padding[far];
        }
    }
    double gap_start=origin-cb_start,gap_end=cb_end-origin-size;
    double margin_start=n->box.margin[near],margin_end=n->box.margin[far];
    if(!axis && !view_orders_items(cb)){
        /* Layout balances a block's unused width in its end margin. Only
         * the specified margin constrains a horizontally sticky block. */
        if(!css_computed_keyword(n->style,CSS_MARGIN_LEFT,"auto"))margin_start=css_computed_length(n->style,CSS_MARGIN_LEFT,cb->box.content_width,0);
        if(!css_computed_keyword(n->style,CSS_MARGIN_RIGHT,"auto"))margin_end=css_computed_length(n->style,CSS_MARGIN_RIGHT,cb->box.content_width,0);
    }
    a->minimum=-fmax(0,gap_start-fmin(margin_start,gap_start-margin_start));
    a->maximum=fmax(0,gap_end-fmin(margin_end,gap_end-margin_end));
}
static void sample(const AsterView *v,StickyAxis *axis,unsigned dim,double scroll)
{
    double inherited=axis->box_parent?v->sticky[axis->box_parent-1].axis[dim].total:0;
    double cb=axis->containing_parent?v->sticky[axis->containing_parent-1].axis[dim].total:0;
    double start=scroll+axis->start-inherited,end=scroll+axis->end-inherited;
    double shift=0;
    if(start>0)shift=fmin(start,fmax(0,cb-inherited+axis->maximum));
    else if(end<0)shift=fmax(end,fmin(0,cb-inherited+axis->minimum));
    axis->shift=shift;axis->total=inherited+shift;
}
AsterStatus view_sticky_layout(AsterView *v)
{
    if(!v->has_sticky)return ASTER_OK;
    v->sticky_count=0;
    for(uint32_t i=1;i<v->count;++i){
        ViewNode *n=&v->nodes[i];n->sticky_slot=0;
        if(!n->has_bounds || n->kind==VIEW_TEXT || !n->style || !css_computed_keyword(n->style,CSS_POSITION,"sticky"))continue;
        if(v->sticky_count==v->sticky_capacity){
            size_t capacity=v->sticky_capacity?v->sticky_capacity*2:1;
            if(capacity<=v->sticky_count || capacity>SIZE_MAX/sizeof(ViewSticky))return ASTER_LIMIT;
            ViewSticky *items=aster_reallocate(v->owner,v->sticky,capacity*sizeof(*items));
            if(!items)return ASTER_NOMEM;
            v->sticky=items;v->sticky_capacity=capacity;
        }
        ViewSticky *s=&v->sticky[v->sticky_count];
        for(unsigned d=0;d<2;++d){
            StickyAxis *a=&s->axis[d];constrain(v,i,d,a);
            double x=0,y=0;if(a->port!=UINT32_MAX)view_scroll_offset(v,a->port,&x,&y);
            sample(v,a,d,d?y:x);
        }
        n->sticky_slot=(uint32_t)++v->sticky_count;
    }
    return ASTER_OK;
}
void view_sticky_scroll(AsterView *v,uint32_t port)
{
    if(!v->sticky_count)return;
    double x,y;view_scroll_offset(v,port,&x,&y);
    for(size_t i=0;i<v->sticky_count;++i){
        StickyAxis *a=v->sticky[i].axis;
        if(a[0].port==port)sample(v,&a[0],0,x);
        if(a[1].port==port)sample(v,&a[1],1,y);
    }
}
bool view_sticky_tracks(const AsterView *v,uint32_t i,uint32_t port)
{
    uint32_t slot=v->nodes[i].sticky_slot;
    return slot && (v->sticky[slot-1].axis[0].port==port || v->sticky[slot-1].axis[1].port==port);
}
void view_sticky_offset(const AsterView *v,uint32_t i,double *x,double *y)
{
    const StickyAxis *a=v->sticky[v->nodes[i].sticky_slot-1].axis;
    *x+=a[0].shift;*y+=a[1].shift;
}
