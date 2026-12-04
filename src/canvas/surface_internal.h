/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_SURFACE_INTERNAL_H
#define ASTER_CANVAS_SURFACE_INTERNAL_H
#include "surface.h"
/* Acquire exclusive pixels through COW before a renderer writes. The pointer
 * is borrowed only until the next surface operation. Zero-sized surfaces
 * return NULL. Commit exactly once after a successful draw; on a partial draw
 * failure reset the surface instead of exposing/replaying incomplete pixels. */
AsterStatus canvas_surface_draw_pixels(CanvasSurface *,uint32_t **);
void canvas_surface_did_draw(CanvasSurface *);
#endif
