/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_INTERPOLATION_H
#define ASTER_CSS_INTERPOLATION_H
#include "computed.h"
/* Opacity and premultiplied color interpolation (sRGB for legacy colors,
 * Oklab when either endpoint is a modern color). Transform
 * interpolation uses the retained live transform abstraction separately. */
bool css_motion_interpolate(const CssComputedValue *,const CssComputedValue *,double,CssComputedValue *);
bool css_size_interpolable(const CssComputedValue *);
AsterStatus css_size_interpolate(Aster *,const CssComputedValue *,const CssComputedValue *,double,CssComputedValue *);
bool css_filter_interpolable(const CssComputedValue *,const CssComputedValue *);
AsterStatus css_filter_interpolate(Aster *,const CssComputedValue *,const CssComputedValue *,double,CssComputedValue *);
#endif
