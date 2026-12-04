/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "image.h"
#include <float.h>
#include <math.h>
AsterStatus canvas_image_mapping(double width,double height,const CanvasImageRect *r,CanvasMatrix m,CanvasImageMapping *out)
{
    if(!r || !out || width<0 || height<0 || !isfinite(width) || !isfinite(height))return ASTER_INVALID;
    *out=(CanvasImageMapping){0};double sx=r->sx,sy=r->sy,sw=r->sw,sh=r->sh,dx=r->dx,dy=r->dy,dw=r->dw,dh=r->dh;
    double values[]={sx,sy,sw,sh,dx,dy,dw,dh};
    for(unsigned i=0;i<8;++i)if(!isfinite(values[i]))return ASTER_OK;
    if(!width || !height || !sw || !sh || !dw || !dh)return ASTER_OK;
    if(sw<0){sx+=sw;sw=-sw;}if(sh<0){sy+=sh;sh=-sh;}
    if(dw<0){dx+=dw;dw=-dw;}if(dh<0){dy+=dh;dh=-dh;}
    double x=fmax(0,sx),y=fmax(0,sy),right=fmin(width,sx+sw),bottom=fmin(height,sy+sh);
    if(x>=right || y>=bottom)return ASTER_OK;
    double a=dw/sw,d=dh/sh,e=dx-sx*a,f=dy-sy*d;
    double mapped[]={m.a*a,m.b*a,m.c*d,m.d*d,m.a*e+m.c*f+m.e,m.b*e+m.d*f+m.f};
    for(unsigned i=0;i<6;++i)if(!isfinite(mapped[i]) || fabs(mapped[i])>FLT_MAX)return ASTER_LIMIT;
    if(right>FLT_MAX || bottom>FLT_MAX)return ASTER_LIMIT;
    if(mapped[0]*mapped[3]==mapped[1]*mapped[2])return ASTER_OK;
    out->source=(AsterRect){(float)x,(float)y,(float)(right-x),(float)(bottom-y)};
    out->matrix=(AsterTransform){(float)mapped[0],(float)mapped[1],(float)mapped[2],(float)mapped[3],(float)mapped[4],(float)mapped[5]};
    out->visible=out->source.width>0 && out->source.height>0;return ASTER_OK;
}
