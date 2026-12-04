/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dash.h"
#include "internal.h"
#include <math.h>
#include <string.h>
AsterStatus canvas_dash_create(Aster *a,const double *lengths,size_t count,CanvasDash **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!a || (count&&!lengths))return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    if(count>CANVAS_DASH_LIMIT || ((count&1)&&count>CANVAS_DASH_LIMIT/2))return ASTER_LIMIT;
    for(size_t i=0;i<count;++i)if(!isfinite(lengths[i]) || lengths[i]<0)return ASTER_INVALID;
    if(!count)return ASTER_OK;size_t normalized=count*(1+(count&1));
    CanvasDash *d=aster_allocate(a,sizeof(*d)+normalized*sizeof(*lengths));if(!d)return ASTER_NOMEM;
    *d=(CanvasDash){a,1,normalized};memcpy(d->lengths,lengths,count*sizeof(*lengths));
    if(count&1)memcpy(d->lengths+count,lengths,count*sizeof(*lengths));*out=d;return ASTER_OK;
}
void canvas_dash_retain(CanvasDash *d){if(d)++d->references;}
void canvas_dash_release(CanvasDash *d){if(d&&!--d->references)aster_free(d->owner,d);}
