/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "float_layout.h"
#include <math.h>

double view_float_clear(const ViewFloatSpace *space,size_t count,unsigned sides,double y)
{
    if (sides) for (size_t i=0;i<count;++i)
        if (space->items[i].side&sides) y=fmax(y,space->items[i].bottom);
    return y;
}

/* Coordinates are shared by the descendants of one block formatting context.
 * A float is excluded through the bottom of its margin box. */
ViewFloatBand view_float_band(const ViewFloatSpace *space,double x,double width,double y,double height,double minimum)
{
    for (;;) {
        ViewFloatBand band={x,x+width,y};
        double next=INFINITY;
        for (size_t i=0;i<space->count;++i) {
            const ViewFloat *f=space->items+i;
            if (f->bottom<=y || f->top>=y+fmax(height,0.0001) || f->bottom<=f->top) continue;
            if (f->side==1) band.left=fmax(band.left,f->right);
            else band.right=fmin(band.right,f->left);
            next=fmin(next,f->bottom);
        }
        if (!isfinite(next) || band.right-band.left>=minimum || (band.left==x && band.right==x+width)) return band;
        y=next;
    }
}

AsterStatus view_float_add(Aster *a,ViewFloatSpace *space,ViewFloat item)
{
    if (space->count==space->capacity) {
        size_t next=space->capacity?space->capacity*2:4;
        if (next<space->capacity || next>SIZE_MAX/sizeof(item)) return ASTER_LIMIT;
        ViewFloat *items=aster_reallocate(a,space->items,next*sizeof(*items));
        if (!items) return ASTER_NOMEM;
        space->items=items;space->capacity=next;
    }
    space->items[space->count++]=item;
    return ASTER_OK;
}
