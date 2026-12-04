/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
AsterStatus aster_image_load_png(AsterGraphics *g,const char *resource,AsterImage **out)
{
    if(out)*out=NULL;
    if(!g || !resource || !out)return ASTER_INVALID;
    AsterBitmap *bitmap=NULL;AsterStatus status=aster_bitmap_load_png(g->owner,resource,&bitmap);
    if(status==ASTER_OK)status=aster_image_from_bitmap(g,bitmap,out);
    aster_bitmap_release(bitmap);return status;
}

AsterStatus aster_image_load(AsterGraphics *g,const char *resource,AsterImage **out)
{
    if(out)*out=NULL;
    if(!g || !resource || !out)return ASTER_INVALID;
    AsterBitmap *bitmap=NULL;AsterStatus status=aster_bitmap_load(g->owner,resource,&bitmap);
    if(status==ASTER_OK)status=aster_image_from_bitmap(g,bitmap,out);
    aster_bitmap_release(bitmap);return status;
}
