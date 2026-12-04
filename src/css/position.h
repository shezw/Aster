/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_POSITION_H
#define ASTER_CSS_POSITION_H
#include "length_blend.h"
typedef struct {CssLengthValue offset[2];bool end[2];} CssPosition;
typedef struct CssComputedPosition {
    Aster *owner;
    size_t references;
    CssPosition value;
} CssComputedPosition;
/* CSS <position>, including three/four-value edge offsets. NULL output is
 * allocation-free validation. Basis is the positioning area minus object size;
 * radial centers use an object size of zero. */
AsterStatus css_position_parse(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssPosition *);
/* CSS Values <position> omits the three-component background-position extension. */
AsterStatus css_object_position_parse(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssPosition *);
uint64_t css_position_hash(uint64_t,const CssPosition *);
bool css_position_equal(const CssPosition *,const CssPosition *);
void css_position_clear(CssPosition *);
double css_position_resolve(const CssPosition *,unsigned axis,double basis);
AsterStatus css_position_serialize(Aster *,const CssPosition *,HtmlBuffer *);
AsterStatus css_position_specified(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
#endif
