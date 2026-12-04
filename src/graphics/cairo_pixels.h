/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CAIRO_PIXELS_H
#define ASTER_CAIRO_PIXELS_H
#include "gfx_internal.h"
#include "../canvas/renderer.h"
AsterStatus aster_cairo_composite_tile(AsterGraphics *,const CanvasCompositeTile *);
AsterStatus aster_cairo_pattern_shader(AsterGraphics *,const CanvasPattern *,CanvasMatrix,uint8_t,bool,AsterDrawTarget,uint32_t,uint32_t);
#endif
