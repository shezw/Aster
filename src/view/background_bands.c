/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_paint.h"
#include <math.h>

/* Compile opaque hard stops into closed subpaths. The graphics backend owns
 * edge coverage and clipping. Bound retained geometry independently of the
 * length of the CSS box. A NULL result leaves the gradient with its caller. */
enum { MAX_BANDS=512, MAX_INKS=3 };
typedef struct { double x,y,dx,dy,near,far; } BandAxis;

static void quad(AsterPathCommand *cmd,const BandAxis *a,double low,double high)
{
    double t[]={low,(low+high)*.5,high,high,low},s[]={a->near,a->near,a->near,a->far,a->far};
    for(unsigned i=0;i<5;i++)cmd[i]=(AsterPathCommand){i?ASTER_LINE:ASTER_MOVE,{
        (float)(a->x+t[i]*a->dx-s[i]*a->dy),(float)(a->y+t[i]*a->dy+s[i]*a->dx)}};
    cmd[5]=(AsterPathCommand){.op=ASTER_CLOSE};
}
static AsterStatus fill(AsterGraphics *graphics,AsterDrawNode *parent,const AsterPathCommand *commands,size_t count,AsterColor color)
{
    AsterPath *path;AsterDrawNode *node;AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    AsterStatus status=aster_path_create(graphics,&path);
    if(status==ASTER_OK)status=aster_path_set(path,commands,count);
    if(status==ASTER_OK)status=aster_draw_path(graphics,path,&style,&node);
    return status==ASTER_OK?aster_draw_append(parent,node):status;
}
static AsterColor ink(const CssGradientUsedStop *s)
{
    return (AsterColor){(uint8_t)lround(s->color[0]*255),(uint8_t)lround(s->color[1]*255),
                        (uint8_t)lround(s->color[2]*255),255};
}
static bool same(AsterColor a,AsterColor b){return a.r==b.r && a.g==b.g && a.b==b.b;}
AsterStatus view_background_bands(AsterGraphics *graphics,AsterPath *clip,const CssGradientUsed *g,
                                   AsterRect box,AsterDrawNode **out)
{
    *out=NULL;
    if(g->radial || g->solid || g->count<2 || g->count>MAX_BANDS || !(g->length>0))return ASTER_OK;
    AsterColor inks[MAX_INKS];unsigned colors=0;size_t intervals=0;
    const CssGradientUsedStop *stops=g->stops;size_t last=g->count-1;
    for(size_t i=0;i<=last;i++){
        if(stops[i].color[3]!=1)return ASTER_OK;
        AsterColor c=ink(stops+i);
        if(i && stops[i].position>stops[i-1].position){
            if(!same(c,ink(stops+i-1)))return ASTER_OK;
            ++intervals;
        }
        unsigned k=0;while(k<colors && !same(inks[k],c))k++;
        if(k==colors){if(colors==MAX_INKS)return ASTER_OK;inks[colors++]=c;}
    }
    if(colors<2)return ASTER_OK;
    double period=stops[last].position-stops[0].position;
    if(g->repeating && !(period>0))return ASTER_OK;
    double shift=0,cycles=1;
    if(g->repeating){
        shift=-ceil(stops[0].position/period)*period;
        cycles=ceil((g->length-(stops[0].position+shift))/period);
    }
    if(!(cycles>=1) || cycles*(double)intervals+2>MAX_BANDS)return ASTER_OK;
    size_t capacity=(size_t)cycles*intervals+2;
    AsterPathCommand local[48],*cmd=local;
    if(capacity>8 && !(cmd=aster_allocate(g->owner,capacity*6*sizeof(*cmd))))return ASTER_NOMEM;
    AsterStatus status=aster_draw_group(graphics,out);
    if(status==ASTER_OK)status=aster_draw_clip(*out,clip,ASTER_FILL_NONZERO);
    /* With a thin band between two distinct colors, put the band underneath
     * and let each neighboring path own its respective edge. */
    unsigned base=colors==3?1:0;
    double span=hypot(box.width,box.height)+2;
    BandAxis a={box.x+g->x,box.y+g->y,g->dx,g->dy,-2*span,2*span};
    quad(cmd,&a,-span,g->length+span);
    if(status==ASTER_OK)status=fill(graphics,*out,cmd,6,inks[base]);
    for(unsigned k=0;k<colors && status==ASTER_OK;k++){
        if(k==base)continue;
        size_t n=0;
        if(!g->repeating && stops[0].position>0 && same(inks[k],ink(stops))){
            quad(cmd+n,&a,-span,fmin(g->length,stops[0].position));n+=6;
        }
        for(size_t cycle=0;cycle<(size_t)cycles;cycle++){
            double offset=shift+cycle*period;
            for(size_t i=0;i<last;i++){
                double l=fmax(0,offset+stops[i].position),h=fmin(g->length,offset+stops[i+1].position);
                if(l<h && same(inks[k],ink(stops+i))){quad(cmd+n,&a,l,h);n+=6;}
            }
        }
        if(!g->repeating && stops[last].position<g->length && same(inks[k],ink(stops+last))){
            quad(cmd+n,&a,fmax(0,stops[last].position),g->length+span);n+=6;
        }
        if(n)status=fill(graphics,*out,cmd,n,inks[k]);
    }
    if(cmd!=local)aster_free(g->owner,cmd);
    return status;
}
