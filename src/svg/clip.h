/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_CLIP_H
#define ASTER_SVG_CLIP_H
#include "shape.h"
#include "reference.h"
#include "../css/document_style.h"
typedef struct {SvgGeometryContext geometry;CssDocumentStyle *styles;SvgReferences *references;AsterGraphics *graphics;
    SvgViewportVisitor viewport;void *viewport_context;} SvgClipContext;
/* NULL means no valid reference. A valid empty region has a non-NULL handle
 * and clips everything. Returned handles live in the graphics resource pool. */
AsterStatus svg_clip_resolve(const SvgClipContext *,const CssComputed *,SvgViewport,SvgBounds,AsterClip **);
#endif
