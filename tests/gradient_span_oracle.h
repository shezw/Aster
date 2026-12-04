/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEST_GRADIENT_SPAN_ORACLE_H
#define ASTER_TEST_GRADIENT_SPAN_ORACLE_H
#include "gradient_area_oracle.h"
#include "background_sample.h"
static AsterStatus gradient_reference_span(const void *context,const AsterRasterSpan *span,uint32_t *out)
{
    const ViewBackgroundSample *s=context;
    CssGradientFootprint f={span->x,span->y,span->dx,span->dy,span->ex,span->ey,s->geometry.size[0],s->geometry.size[1]};
    for(unsigned i=0;i<span->count;++i){
        out[i]=css_gradient_sample_pixel(&s->gradient,&f);f.x+=span->dx;f.y+=span->dy;
    }
    return ASTER_OK;
}
#endif
