/* Aster | Portable simulated display | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "meditation.h"
#include <stdlib.h>

AsterStatus aster_meditation_resize(AsterDrawTarget *target,uint32_t w,uint32_t h)
{
    if(!target || !w || !h)return ASTER_INVALID;
    if(target->pixels && target->width==w && target->height==h)return ASTER_OK;
    if(w>SIZE_MAX/sizeof(uint32_t)/h)return ASTER_LIMIT;
    uint32_t *pixels=calloc((size_t)w*h,sizeof(*pixels));
    if(!pixels)return ASTER_NOMEM;
    free(target->pixels);*target=(AsterDrawTarget){pixels,w,h,w};
    return ASTER_OK;
}
void aster_meditation_close(AsterDrawTarget *target)
{
    if(target){free(target->pixels);*target=(AsterDrawTarget){0};}
}
