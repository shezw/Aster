/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Private continuation of path_hit.c: the same cap/join predicates consume
 * bounded dash runs. No renderer, allocations or color/opacity dependency. */
/* Hit testing consumes CSS doubles. Advance exact zero remainders in
 * Cairo's dash state machine, without Cairo image-surface quantization. */
typedef bool cairo_bool_t;
#define CAIRO_FIXED_ERROR_DOUBLE 0x1p-1074
#include <cairo_dash.inc>
typedef struct {
    Hit hit;
    const AsterStrokeDash *pattern;
    Point position,start,leading_direction,last_direction;
    cairo_stroker_dash_t dash;
    double period;
    bool open,leading_pending,at_start,has_segment;
} DashHit;
static bool dash_charge(DashHit *d)
{if(!*d->hit.remaining)return false;--*d->hit.remaining;return true;}
static void dash_close_run(DashHit *d)
{if(d->open){cap(&d->hit,d->hit.current,d->hit.last);d->open=false;}}
static void dash_dot(DashHit *d,Point direction)
{
    if(d->hit.style->cap==ASTER_CAP_BUTT)return;
    cap(&d->hit,d->position,direction);cap(&d->hit,d->position,mul(direction,-1));
}
static AsterStatus dash_next(DashHit *d,Point direction)
{
    while(d->dash.dash_remain==0){
        if(!dash_charge(d))return ASTER_LIMIT;
        if(d->dash.dash_on){
            if(d->dash.dashes[d->dash.dash_index]==0)dash_dot(d,direction);
            dash_close_run(d);
        }
        _cairo_stroker_dash_step(&d->dash,0);
    }
    return ASTER_OK;
}
static AsterStatus dash_begin(DashHit *d,Point point)
{
    d->position=d->start=point;d->open=d->leading_pending=d->has_segment=false;d->at_start=true;
    double offset=fmod(d->pattern->offset,d->period);if(offset<0)offset+=d->period;
    d->dash=(cairo_stroker_dash_t){.dashed=true,.dash_offset=offset,
        .dashes=d->pattern->lengths,.num_dashes=(unsigned)d->pattern->count};
    _cairo_stroker_dash_start(&d->dash);
    size_t skipped=d->dash.dash_index;
    if(d->dash.dash_on!=((skipped&1)==0))skipped+=d->dash.num_dashes;
    if(skipped>*d->hit.remaining)return ASTER_LIMIT;
    *d->hit.remaining-=skipped;
    return ASTER_OK;
}
static AsterStatus dash_segment(DashHit *d,Point end,bool smooth)
{
    Point delta=sub(end,d->position);double length=hypot(delta.x,delta.y);
    if(!length)return ASTER_OK;
    Point direction=mul(delta,1/length);d->last_direction=direction;d->has_segment=true;
    while(length>0){
        if(d->hit.stroke)return ASTER_OK;
        if(!dash_charge(d))return ASTER_LIMIT;
        AsterStatus status=dash_next(d,direction);if(status!=ASTER_OK)return status;
        double amount=fmin(length,d->dash.dash_remain);Point next=amount==length?end:add(d->position,mul(direction,amount));
        if(d->dash.dash_on){
            bool first=!d->open;
            if(first){d->hit.current=d->hit.start=d->position;d->hit.drawn=d->hit.direction=false;d->open=true;}
            segment(&d->hit,next,smooth,!first);
            if(first){
                if(d->at_start){d->leading_pending=true;d->leading_direction=direction;}
                else cap(&d->hit,d->hit.start,mul(direction,-1));
            }
        }
        d->position=next;d->at_start=false;length-=amount;d->dash.dash_remain-=amount;smooth=true;
    }
    return ASTER_OK;
}
static AsterStatus dash_finish(DashHit *d,bool closed)
{
    if(!d->has_segment)return ASTER_OK;
    if(closed&&d->open&&d->leading_pending&&d->dash.dash_remain>0){
        join(&d->hit,d->start,d->leading_direction,false);d->open=d->leading_pending=false;
    }else{
        dash_close_run(d);
        if(d->leading_pending)cap(&d->hit,d->start,mul(d->leading_direction,-1));
        d->leading_pending=false;
    }
    /* Ending in a gap does not start the next on-run at the endpoint. */
    d->has_segment=false;return ASTER_OK;
}
static AsterStatus dash_cubic(DashHit *d,Point a,Point b,Point c,Point end,unsigned depth,bool *first)
{
    if(d->hit.stroke)return ASTER_OK;
    if(!dash_charge(d))return ASTER_LIMIT;
    cairo_spline_knots_t left_curve={a,b,c,end},right_curve;
    double flat=_cairo_spline_error_squared(&left_curve);
    double polygon=hypot(b.x-a.x,b.y-a.y)+hypot(c.x-b.x,c.y-b.y)+hypot(end.x-c.x,end.y-c.y);
    double chord=hypot(end.x-a.x,end.y-a.y);
    if(flat<=d->hit.tolerance*d->hit.tolerance && polygon-chord<=d->hit.tolerance){
        AsterStatus status=dash_segment(d,end,!*first);*first=false;return status;
    }
    if(depth==24)return ASTER_LIMIT;
    _de_casteljau(&left_curve,&right_curve);
    AsterStatus status=dash_cubic(d,left_curve.a,left_curve.b,left_curve.c,left_curve.d,depth+1,first);
    return status==ASTER_OK?dash_cubic(d,right_curve.a,right_curve.b,right_curve.c,right_curve.d,depth+1,first):status;
}
static AsterStatus dash_hit(const AsterPathCommand *commands,size_t count,const AsterPathStyle *style,
    double x,double y,double tolerance,double period,size_t *remaining,bool *out)
{
    DashHit d={.hit={.query={x,y},.style=style,.radius=style->stroke_width/2,.tolerance=tolerance,.remaining=remaining},
        .pattern=style->dash,.period=period};
    bool closed=false;AsterStatus status=ASTER_OK;
    for(size_t i=0;i<count&&status==ASTER_OK&&!d.hit.stroke;++i){
        if(!dash_charge(&d))return ASTER_LIMIT;
        const AsterPathCommand *c=commands+i;Point p={c->p[0],c->p[1]};
        if(c->op==ASTER_MOVE){status=dash_finish(&d,false);if(status==ASTER_OK)status=dash_begin(&d,p);closed=false;}
        else if(c->op==ASTER_CLOSE){if(!closed){status=dash_segment(&d,d.start,false);if(status==ASTER_OK)status=dash_finish(&d,true);if(status==ASTER_OK)status=dash_begin(&d,d.start);}closed=true;}
        else if(c->op==ASTER_LINE){status=dash_segment(&d,p,false);closed=false;}
        else{bool first=true;status=dash_cubic(&d,d.position,p,(Point){c->p[2],c->p[3]},(Point){c->p[4],c->p[5]},0,&first);closed=false;}
    }
    if(status==ASTER_OK&&!d.hit.stroke)status=dash_finish(&d,false);
    if(status==ASTER_OK)*out=d.hit.stroke;return status;
}
