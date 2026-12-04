/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_LENGTH_H
#define ASTER_SVG_LENGTH_H
#include "element.h"
#include "../css/computed.h"
CssNumericContext svg_length_context(const CssComputed *,const CssComputed *root,double viewport_width,double viewport_height);
AsterStatus svg_attribute_length(Aster *,const AsterNode *,const char *,const CssNumericContext *,double basis,double fallback,double *);
/* Intrinsic SVG attribute dimensions are independent of an overriding CSS
 * width:auto. Missing/percentage attributes produce NAN; viewBox gives ratio. */
AsterStatus svg_intrinsic_size(Aster *,const AsterNode *,const CssNumericContext *,double *,double *,double *);
#endif
