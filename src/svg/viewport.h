/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_VIEWPORT_H
#define ASTER_SVG_VIEWPORT_H
#include "shape.h"
#include "../css/document_style.h"
/* Resolve geometry even when the viewport disables painting. Degenerate
 * viewBox falls back to viewport units; a positive viewBox retains its units
 * when the embedding viewport is zero-sized. */
AsterStatus svg_viewport_resolve(AsterNode *,double,double,SvgViewport *,SvgMatrix *,bool *paintable);
/* Resolve user-unit percentage bases through ancestor SVG viewports, including
 * unrendered definitions. Optional host dimensions override CSS auto sizes. */
AsterStatus svg_ancestor_viewport(const SvgGeometryContext *,CssDocumentStyle *,AsterNode *,SvgViewportVisitor,void *,SvgViewport *);
#endif
