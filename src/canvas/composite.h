/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_COMPOSITE_H
#define ASTER_CANVAS_COMPOSITE_H
#include "renderer.h"
#include "surface_internal.h"
bool canvas_composite_unbounded(CanvasCompositeOperation);
/* Optional source shader, after geometry coverage is rendered into the tile.
 * All coordinates are surface/device coordinates; storage has explicit stride. */
typedef AsterStatus (*CanvasTileFilter)(void *,uint32_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
/* Source scene has no Canvas clip; image/source-specific crops remain intact.
 * This helper commits pixels once; caller resets source scene and handles loss
 * if an error occurred after partial progress. Canvas owns at most two 128x32 RGBA tiles; vendor groups and destination snapshots are additional tile-local storage. */
AsterStatus canvas_composite_render(CanvasSurface *,const CanvasRendererOps *,void *,
    const CanvasClip *,CanvasCompositeOperation,CanvasTileFilter,void *);
#endif
