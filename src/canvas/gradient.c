/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gradient.h"
#include "internal.h"
#include <float.h>
#include <math.h>
AsterStatus canvas_gradient_create(Aster *a,bool radial,const double *v,CanvasGradient **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!a || !v)return ASTER_INVALID;if(a->closed)return ASTER_CLOSED;
    unsigned count=radial?6:4;
    for(unsigned i=0;i<count;++i)if(!isfinite(v[i]))return ASTER_INVALID;
    if(radial && (v[2]<0 || v[5]<0))return ASTER_INVALID;
    CanvasGradient *g=aster_allocate(a,sizeof(*g));if(!g)return ASTER_NOMEM;
    *g=(CanvasGradient){.owner=a,.references=1,.radial=radial};memcpy(g->geometry,v,count*sizeof(*v));*out=g;return ASTER_OK;
}
void canvas_gradient_retain(CanvasGradient *g){if(g)++g->references;}
void canvas_gradient_release(CanvasGradient *g)
{if(g && !--g->references){aster_free(g->owner,g->stops);aster_free(g->owner,g);}}
AsterStatus canvas_gradient_stop(CanvasGradient *g,double offset,AsterColor color)
{
    if(!g || !isfinite(offset) || offset<0 || offset>1)return ASTER_INVALID;
    if(g->owner->closed)return ASTER_CLOSED;
    if(g->count==CANVAS_GRADIENT_STOPS)return ASTER_LIMIT;
    if(g->count==g->capacity){
        size_t capacity=g->capacity?g->capacity*2:4;
        CanvasGradientStop *stops=aster_reallocate(g->owner,g->stops,capacity*sizeof(*stops));if(!stops)return ASTER_NOMEM;
        g->stops=stops;g->capacity=capacity;
    }
    /* Insert after equal offsets: ordering creates a hard color transition. */
    size_t at=g->count;while(at && g->stops[at-1].offset>offset)--at;
    memmove(g->stops+at+1,g->stops+at,(g->count-at)*sizeof(*g->stops));
    g->stops[at]=(CanvasGradientStop){offset,color};++g->count;return ASTER_OK;
}
AsterStatus canvas_gradient_brush(const CanvasGradient *g,CanvasMatrix m,AsterBrush *brush,AsterGradientOptions *options,AsterColorStop **storage)
{
    *brush=(AsterBrush){0};*storage=NULL;
    const double *v=g->geometry;
    if(!g->count || (g->radial?(v[0]==v[3] && v[1]==v[4] && v[2]==v[5]):(v[0]==v[2] && v[1]==v[3])) ||
       m.a*m.d==m.b*m.c)return ASTER_OK;
    for(unsigned i=0;i<(g->radial?6u:4u);++i)if(fabs(v[i])>FLT_MAX)return ASTER_LIMIT;
    double values[]={m.a,m.b,m.c,m.d,m.e,m.f};
    for(unsigned i=0;i<6;++i)if(!isfinite(values[i]) || fabs(values[i])>FLT_MAX)return ASTER_LIMIT;
    size_t count=g->count>1?g->count:2;
    AsterColorStop *stops=aster_allocate(g->owner,count*sizeof(*stops));if(!stops)return ASTER_NOMEM;
    for(size_t i=0;i<g->count;++i)stops[i]=(AsterColorStop){(float)g->stops[i].offset,g->stops[i].color};
    if(g->count==1){stops[0].offset=0;stops[1]=(AsterColorStop){1,stops[0].color};}
    *options=(AsterGradientOptions){.transform={(float)m.a,(float)m.b,(float)m.c,(float)m.d,(float)m.e,(float)m.f},.has_transform=true};
    *brush=(AsterBrush){.kind=g->radial?ASTER_BRUSH_RADIAL:ASTER_BRUSH_LINEAR,
        .x1=(float)v[0],.y1=(float)v[1],.x2=(float)v[2],.y2=(float)v[3],.stops=stops,.stop_count=count,.gradient=options};
    if(g->radial){brush->x1=(float)v[3];brush->y1=(float)v[4];brush->x2=brush->y2=0;brush->radius=(float)v[5];
        options->has_focal=true;options->focal_x=(float)v[0];options->focal_y=(float)v[1];options->focal_radius=(float)v[2];}
    *storage=stops;return ASTER_OK;
}
