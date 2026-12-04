/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_GRAPHICS_RASTER_H
#define ASTER_GRAPHICS_RASTER_H
#include "aster/graphics.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Private procedural fill. A destination pixel center maps to (x,y) in the
 * path's local coordinates; (dx,dy) and (ex,ey) are the horizontal and vertical
 * pixel footprint vectors. Fill exactly count native premultiplied ARGB pixels.
 * Calls are synchronous and bounded to 256 pixels. Simple samplers allocate
 * nothing. A generated vector source may allocate in the instance budget and
 * render a distinct, already prepared offscreen scene. It must propagate any
 * error, never mutate/render an active scene, dispatch events or call JS.
 * Recursive scene cycles return BUSY; nesting is limited to four scenes.
 * On failure the outer render fails; partial target pixels are unspecified.
 * Coverage/opacity/clipping belong to the backend, not the sampler.
 * The source descriptor is copied; its context
 * is borrowed until the draw node is destroyed, reset or updated. */
typedef struct {double x,y,dx,dy,ex,ey;uint32_t count;} AsterRasterSpan;
typedef struct {
    const void *context;
    AsterStatus (*sample)(const void *,const AsterRasterSpan *,uint32_t *);
} AsterRasterSource;
AsterStatus aster_draw_raster(AsterGraphics *,AsterPath *,AsterFillRule,const AsterRasterSource *,AsterDrawNode **);
/* Notify the retained renderer even when only data behind context changed. */
AsterStatus aster_draw_raster_update(AsterDrawNode *,const AsterRasterSource *);
#ifdef __cplusplus
}
#endif
#endif
