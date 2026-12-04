/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "path_hit.h"
#include <math.h>
#include "../geometry/coverage.h"
typedef AsterCoveragePoint Point;
typedef struct {
    Point query,current,start,first,last;
    const AsterPathStyle *style;
    double radius,tolerance;
    int winding;
    size_t *remaining;
    bool boundary,stroke,drawn,direction,closed;
} Hit;
static Point add(Point a,Point b){return (Point){a.x+b.x,a.y+b.y};}
static Point sub(Point a,Point b){return (Point){a.x-b.x,a.y-b.y};}
static Point mul(Point a,double t){return (Point){a.x*t,a.y*t};}
static double dot(Point a,Point b){return a.x*b.x+a.y*b.y;}
static double cross(Point a,Point b){return a.x*b.y-a.y*b.x;}
static double square(Point a){return dot(a,a);}
static bool disc(Hit *h,Point p){return aster_stroke_disc_contains(p,h->query,h->radius);}
/* Cairo's winding and subdivision kernels share this coordinate adapter
 * with both renderer configurations. Paths remain in CSS double space. */
typedef Point cairo_point_t;
typedef struct {Point a,b,c,d;} cairo_spline_knots_t;
typedef struct {double x,y;int winding;bool on_edge;} cairo_in_fill_t;
#define TRUE true
#define _cairo_fixed_to_double(value) (value)
static void _lerp_half(const Point *a,const Point *b,Point *mid)
{*mid=add(*a,mul(sub(*b,*a),.5));}
static int edge_compare_for_y_against_x(const Point *a,const Point *b,double y,double x)
{
    long double l=((long double)y-a->y)*(b->x-a->x),r=((long double)x-a->x)*(b->y-a->y);
    return (l>r)-(l<r);
}
#include <cairo_geometry.inc>
static void fill_line(Hit *h,Point a,Point b)
{
    if(a.x==b.x && a.y==b.y)return;
    cairo_in_fill_t fill={h->query.x,h->query.y,h->winding,h->boundary};
    _cairo_in_fill_add_edge(&fill,&a,&b);
    h->boundary=fill.on_edge;h->winding=fill.winding;
}
static void join(Hit *h,Point p,Point next,bool smooth)
{
    if(h->stroke || !h->radius || !h->direction)return;
    if(smooth || h->style->join==ASTER_JOIN_ROUND){
        /* Only the outer sector belongs to a round join. A whole disk would
         * create unintended round caps around short flattened curve pieces. */
        Point q=sub(h->query,p);
        h->stroke=disc(h,p) && dot(q,h->last)>=0 && dot(q,next)<=0;return;
    }
    h->stroke=aster_stroke_join_contains(h->last,next,sub(h->query,p),h->radius,
        h->style->miter_limit?h->style->miter_limit:4,h->style->join==ASTER_JOIN_MITER);
}
static void segment(Hit *h,Point p,bool smooth,bool connect)
{
    fill_line(h,h->current,p);Point delta=sub(p,h->current);double length=hypot(delta.x,delta.y);
    if(length){
        Point direction=mul(delta,1/length);if(connect)join(h,h->current,direction,smooth);
        if(!h->stroke && h->radius)h->stroke=aster_stroke_segment_contains(h->current,p,h->query,h->radius);
        if(!h->direction)h->first=direction;
        h->last=direction;h->direction=true;
    }
    h->drawn=true;h->current=p;
}
static void cap(Hit *h,Point p,Point direction)
{
    if(h->stroke || !h->radius || h->style->cap==ASTER_CAP_BUTT)return;
    if(h->style->cap==ASTER_CAP_ROUND){h->stroke=disc(h,p);return;}
    h->stroke=aster_stroke_segment_contains(p,add(p,mul(direction,h->radius)),h->query,h->radius);
}
static void finish(Hit *h,bool closed)
{
    if(h->drawn){
        if(closed){segment(h,h->start,false,true);if(h->direction)join(h,h->start,h->first,false);}
        else{
            fill_line(h,h->current,h->start);
            if(h->direction){cap(h,h->start,mul(h->first,-1));cap(h,h->current,h->last);}
        }
        /* SVG zero-length subpaths use the cap shape even when closed. */
        if(!h->direction && h->radius && h->style->cap!=ASTER_CAP_BUTT){
            Point q=sub(h->query,h->start);
            h->stroke=h->stroke || (h->style->cap==ASTER_CAP_ROUND?disc(h,h->start):(fabs(q.x)<=h->radius && fabs(q.y)<=h->radius));
        }
    }
    h->drawn=h->direction=false;
}
static AsterStatus cubic(Hit *h,Point a,Point b,Point c,Point d,unsigned depth,bool *first)
{
    if(!*h->remaining)return ASTER_LIMIT;--*h->remaining;
    double left=fmin(fmin(a.x,b.x),fmin(c.x,d.x)),right=fmax(fmax(a.x,b.x),fmax(c.x,d.x));
    double top=fmin(fmin(a.y,b.y),fmin(c.y,d.y)),bottom=fmax(fmax(a.y,b.y),fmax(c.y,d.y));
    /* Outside the expanded convex hull no curve stroke can reach the query,
     * and replacing the curve with its chord preserves the winding number.
     * Exact endpoint tangents are handled outside this subdivision walker. */
    if(h->query.x<left-h->radius || h->query.x>right+h->radius ||
       h->query.y<top-h->radius || h->query.y>bottom+h->radius){
        fill_line(h,a,d);h->current=d;h->drawn=true;*first=false;return ASTER_OK;
    }
    cairo_spline_knots_t left_curve={a,b,c,d},right_curve;
    if(_cairo_spline_error_squared(&left_curve)<=h->tolerance*h->tolerance){segment(h,d,true,!*first);*first=false;return ASTER_OK;}
    if(depth==24)return ASTER_LIMIT;
    _de_casteljau(&left_curve,&right_curve);
    AsterStatus status=cubic(h,left_curve.a,left_curve.b,left_curve.c,left_curve.d,depth+1,first);
    return status==ASTER_OK?cubic(h,right_curve.a,right_curve.b,right_curve.c,right_curve.d,depth+1,first):status;
}
static Point tangent(Point a,Point b,Point c,Point d)
{
    Point delta=sub(b,a);if(!square(delta))delta=sub(c,a);if(!square(delta))delta=sub(d,a);
    double length=hypot(delta.x,delta.y);return length?mul(delta,1/length):delta;
}
static void section(Hit *h,Point p,Point direction)
{
    Point q=sub(h->query,p);
    if(h->radius && square(direction) && fabs(dot(q,direction))<=1e-10 && fabs(cross(direction,q))<=h->radius)h->stroke=true;
}
#include "path_dash.inc"
AsterStatus aster_path_geometry_hit_bounded(const AsterPathCommand *commands,size_t count,
    const AsterPathStyle *style,double x,double y,double tolerance,size_t *remaining,bool *fill,bool *stroke)
{
    if(fill)*fill=false;if(stroke)*stroke=false;
    if(!style || !remaining || !fill || !stroke || (count && !commands) || !isfinite(x) || !isfinite(y) ||
       !isfinite(tolerance) || tolerance<=0 || !isfinite(style->stroke_width) || style->stroke_width<0 ||
       !isfinite(style->miter_limit) || style->miter_limit<0 || (unsigned)style->rule>ASTER_FILL_EVENODD ||
       (unsigned)style->cap>ASTER_CAP_SQUARE || (unsigned)style->join>ASTER_JOIN_BEVEL)return ASTER_INVALID;
    if(count>65536)return ASTER_LIMIT;
    if(count && commands[0].op!=ASTER_MOVE)return ASTER_INVALID;
    if(style->dash){
        const AsterStrokeDash *d=style->dash;double period=0;
        if(!isfinite(d->offset)||(d->count&&!d->lengths))return ASTER_INVALID;
        if(d->count>4096)return ASTER_LIMIT;
        for(size_t i=0;i<d->count;++i){if(!isfinite(d->lengths[i])||d->lengths[i]<0)return ASTER_INVALID;period+=d->lengths[i];}
        if(d->count&1)period*=2;if(!isfinite(period))return ASTER_LIMIT;
        if(period>0&&style->stroke_width>0){
            AsterPathStyle solid=*style;solid.dash=NULL;solid.stroke_width=0;bool ignored;
            AsterStatus status=aster_path_geometry_hit_bounded(commands,count,&solid,x,y,tolerance,remaining,fill,&ignored);
            return status==ASTER_OK?dash_hit(commands,count,style,x,y,tolerance,period,remaining,stroke):status;
        }
    }
    if(*remaining<count)return ASTER_LIMIT;*remaining-=count;
    Hit h={.query={x,y},.style=style,.radius=style->stroke_width/2,.tolerance=tolerance,.remaining=remaining};
    for(size_t i=0;i<count;++i){const AsterPathCommand *command=commands+i;
        if((unsigned)command->op>ASTER_CLOSE)return ASTER_INVALID;
        unsigned coords=command->op==ASTER_CUBIC?6:command->op==ASTER_CLOSE?0:2;
        for(unsigned j=0;j<coords;++j)if(!isfinite(command->p[j]))return ASTER_INVALID;
        Point p={command->p[0],command->p[1]};
        if(command->op==ASTER_MOVE){finish(&h,false);h.current=h.start=p;h.closed=false;}
        else if(command->op==ASTER_LINE){segment(&h,p,false,true);h.closed=false;}
        else if(command->op==ASTER_CLOSE){if(!h.closed){h.drawn=true;finish(&h,true);}h.current=h.start;h.closed=true;}
        else{
            Point a=h.current,c={command->p[2],command->p[3]},d={command->p[4],command->p[5]};
            Point start=tangent(a,p,c,d),end=mul(tangent(d,c,p,a),-1);
            section(&h,a,start);section(&h,d,end);h.closed=false;
            if(square(start)){join(&h,a,start,false);if(!h.direction)h.first=start;h.last=start;h.direction=true;}
            bool first=true;AsterStatus status=cubic(&h,a,p,c,d,0,&first);if(status!=ASTER_OK)return status;
            if(square(end))h.last=end;
        }
    }
    finish(&h,false);*fill=h.boundary || (style->rule==ASTER_FILL_EVENODD?(h.winding%2)!=0:h.winding!=0);*stroke=h.stroke;
    return ASTER_OK;
}
AsterStatus aster_path_geometry_hit(const AsterPathCommand *commands,size_t count,
    const AsterPathStyle *style,double x,double y,double tolerance,bool *fill,bool *stroke)
{
    size_t remaining=1048576;
    return aster_path_geometry_hit_bounded(commands,count,style,x,y,tolerance,&remaining,fill,stroke);
}
