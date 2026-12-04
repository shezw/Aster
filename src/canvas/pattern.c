/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "pattern.h"
#include "../image/bitmap_internal.h"
#include "internal.h"
#include <math.h>
AsterStatus canvas_pattern_create(Aster *a,AsterBitmap *bitmap,double w,double h,unsigned repeat,CanvasPattern **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!a || !isfinite(w) || !isfinite(h) || w<=0 || h<=0 || repeat>3 || (bitmap && bitmap->owner!=a))return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    CanvasPattern *p=aster_allocate(a,sizeof(*p));if(!p)return ASTER_NOMEM;
    if(bitmap){AsterStatus status=aster_bitmap_retain(bitmap);if(status!=ASTER_OK){aster_free(a,p);return status;}}
    *p=(CanvasPattern){a,bitmap,1,w,h,CANVAS_MATRIX_IDENTITY,repeat};
    *out=p;return ASTER_OK;
}
void canvas_pattern_retain(CanvasPattern *p){if(p)++p->references;}
void canvas_pattern_release(CanvasPattern *p)
{if(p && !--p->references){aster_bitmap_release(p->bitmap);aster_free(p->owner,p);}}
AsterStatus canvas_pattern_transform(CanvasPattern *p,CanvasMatrix m)
{
    if(!p || !isfinite(m.a)||!isfinite(m.b)||!isfinite(m.c)||!isfinite(m.d)||!isfinite(m.e)||!isfinite(m.f))return ASTER_INVALID;
    if(p->owner->closed)return ASTER_CLOSED;p->transform=m;return ASTER_OK;
}
CanvasMatrix canvas_matrix_multiply(CanvasMatrix a,CanvasMatrix b)
{return (CanvasMatrix){a.a*b.a+a.c*b.b,a.b*b.a+a.d*b.b,a.a*b.c+a.c*b.d,a.b*b.c+a.d*b.d,a.a*b.e+a.c*b.f+a.e,a.b*b.e+a.d*b.f+a.f};}
