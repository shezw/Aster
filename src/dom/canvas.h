/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_CANVAS_H
#define ASTER_DOM_CANVAS_H
#include "dom_internal.h"
#include "../canvas/paint.h"
uint32_t dom_canvas_dimension(const AsterNode *,bool height);
AsterStatus dom_canvas_context(AsterNode *,CanvasPaint **);
AsterStatus dom_canvas_context_options(AsterNode *,CanvasContextOptions,CanvasPaint **);
void dom_canvas_attribute(AsterNode *,AsterNamespace,const char *);
void dom_canvas_changed(AsterNode *);
#endif
