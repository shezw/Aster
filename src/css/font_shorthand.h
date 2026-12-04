/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_FONT_SHORTHAND_H
#define ASTER_CSS_FONT_SHORTHAND_H
#include "computed.h"
#include "../canvas/font.h"
/* Font subset shared with Canvas: normal/italic/oblique, weight, size,
 * optional line-height and family list. Unsupported variants are rejected.
 * Canvas ignores parsed line-height, and rejects CSS-wide/var() syntax. */
AsterStatus css_canvas_font(Aster *,AsterStringView,const CssComputed *parent,const CssComputed *initial,const CssComputeEnvironment *,CssComputed **);
AsterStatus css_canvas_font_serialize(const CssComputed *,HtmlBuffer *);
/* Flushes style only when a connected element supplies relative units. The
 * returned immutable value owns its CSS data and survives view destruction. */
AsterStatus css_canvas_font_node(AsterNode *,AsterStringView,CanvasFont **);
#endif
