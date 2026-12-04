/* Aster | A S T E R | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_ASPECT_RATIO_H
#define ASTER_CSS_ASPECT_RATIO_H
#include "values.h"
/* A bare auto goes through the common keyword path. Keep both numbers so
 * declaration and computed CSSOM preserve 16 / 8 as written. */
typedef struct {
    double parts[2];
    CssRange source[2];
    bool automatic;
} CssAspectRatio;
bool css_aspect_ratio(const CssSyntax *,CssRange,const CssNumericContext *,CssAspectRatio *);
AsterStatus css_aspect_ratio_serialize(Aster *,const double parts[2],bool automatic,
    const CssSyntax *,const CssRange source[2],HtmlBuffer *);
#endif
