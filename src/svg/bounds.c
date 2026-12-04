/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "geometry.h"
#include <math.h>
static void point(SvgBounds *b,double x,double y)
{
    if(!b->valid){*b=(SvgBounds){x,y,0,0,true};return;}
    double right=fmax(b->x+b->width,x),bottom=fmax(b->y+b->height,y);
    b->x=fmin(b->x,x);b->y=fmin(b->y,y);b->width=right-b->x;b->height=bottom-b->y;
}
/* Cairo's spline extremum calculation works in double throughout. Supply
 * SVG user coordinates directly at its input and output conversion points. */
typedef struct {double x,y;} cairo_point_t;
typedef int cairo_status_t;
typedef bool cairo_bool_t;
typedef cairo_status_t (*cairo_spline_add_point_func_t)(void *,const cairo_point_t *,const void *);
#define _cairo_fixed_to_double(x) (x)
#define _cairo_fixed_from_double(x) (x)
#define unlikely(x) (x)
#include "cairo_bounds.inc"

static cairo_status_t include_point(void *bounds,const cairo_point_t *p,const void *tangent)
{
    (void)tangent;
    point(bounds,p->x,p->y);
    return 0;
}
SvgBounds svg_geometry_bounds(const SvgGeometry *g)
{
    SvgBounds b={0};double x=0,y=0,mx=0,my=0;bool drawn=false;
    for(size_t i=0;i<g->count;++i){const AsterPathCommand *c=g->commands+i;
        if(c->op==ASTER_MOVE){x=mx=c->p[0];y=my=c->p[1];drawn=false;continue;}
        if(c->op==ASTER_CLOSE){if(drawn){point(&b,x,y);point(&b,mx,my);}x=mx;y=my;continue;}
        point(&b,x,y);drawn=true;
        if(c->op==ASTER_LINE){x=c->p[0];y=c->p[1];point(&b,x,y);continue;}
        const float *p=c->p;
        cairo_point_t control[]={{x,y},{p[0],p[1]},{p[2],p[3]},{p[4],p[5]}};
        _cairo_spline_bound(include_point,&b,control,control+1,control+2,control+3);
        x=p[4];y=p[5];
    }
    return b;
}
SvgBounds svg_geometry_object_bounds(const SvgGeometry *g)
{
    SvgBounds bounds=svg_geometry_bounds(g);
    if(bounds.valid)return bounds;
    /* Isolated moves do not enlarge drawn geometry. With no drawn segment,
     * the last current point supplies the otherwise empty path's location. */
    for(size_t i=0;i<g->count;++i)if(g->commands[i].op==ASTER_MOVE)bounds=(SvgBounds){g->commands[i].p[0],g->commands[i].p[1],0,0,true};
    return bounds;
}
