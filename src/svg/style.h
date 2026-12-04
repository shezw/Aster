/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_STYLE_H
#define ASTER_SVG_STYLE_H
#include "../css/computed_value.h"
#if SVG_ENABLE
struct SvgComputedStyle {
    Aster *owner;
    size_t references;
    CssComputedValue values[CSS_SVG_PROPERTY_COUNT];
};
struct SvgComputedPaint {
    Aster *owner;
    size_t references,length;
    CssComputedValue fallback;
    bool has_fallback;
    char url[];
};
const CssComputedValue *svg_style_value(const CssComputed *,CssProperty);
AsterStatus svg_style_compute(CssComputed *,const CssCascadeResult *,const CssComputed *,const CssNumericContext *);
bool svg_style_equal(const CssComputed *,const CssComputed *);
void svg_style_release(SvgComputedStyle *);
bool svg_paint_valid(const CssSyntax *,CssRange,bool reference_only);
AsterStatus svg_paint_compute(Aster *,const CssSyntax *,CssRange,bool reference_only,SvgComputedPaint **);
void svg_paint_release(SvgComputedPaint *);
AsterStatus svg_paint_serialize(const CssComputed *,CssProperty,const SvgComputedPaint *,HtmlBuffer *);
#endif
#endif
