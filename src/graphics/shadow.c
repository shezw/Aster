/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include <math.h>
#include "shadow_mask.h"
AsterStatus aster_image_round_rect_shadow(AsterGraphics *g, float width, float height,
    float corner, float blur, float spread, AsterColor color, AsterImage **out, float *origin_x, float *origin_y)
{
    if (!g || !out || !isfinite(width) || !isfinite(height) || !isfinite(corner) || !isfinite(blur) ||
        !isfinite(spread) || width<0 || height<0 || corner<0 || blur<0 || blur>1024) return ASTER_INVALID;
    *out=NULL;
    float w=width+2*spread, h=height+2*spread;
    if (!isfinite(w) || !isfinite(h) || w>(float)(INT32_MAX/8) || h>(float)(INT32_MAX/8)) return ASTER_LIMIT;
    if (w<=0 || h<=0) {
        if (origin_x) *origin_x=0; if (origin_y) *origin_y=0;
        return aster_image_create(g,1,1,out);
    }
    double radius=fmax(0,fmin(corner+spread,fmin(w,h)*.5));
    AsterShadowShape shape={.width=w,.height=h};
    for(unsigned i=0;i<4;i++){shape.radius[i][0]=radius;shape.radius[i][1]=radius;}
    AsterShadowMask mask;
    AsterStatus result=aster_shadow_mask_create(g->owner,&shape,blur*.5,true,&mask);
    if(result!=ASTER_OK)return result;
    result=aster_shadow_image(g,&mask,0,0,(AsterRect){0,0,mask.full_width,mask.full_height},false,color,out,NULL,NULL);
    if(result==ASTER_OK){
        if(origin_x)*origin_x=-spread-mask.padding;
        if(origin_y)*origin_y=-spread-mask.padding;
    }
    aster_shadow_mask_clear(&mask);
    return result;
}
