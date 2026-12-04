/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_PATTERN_H
#define ASTER_CANVAS_PATTERN_H
#include "paint.h"
#include "renderer.h"
#include "surface_internal.h"
enum {CANVAS_REPEAT_X=1,CANVAS_REPEAT_Y=2,CANVAS_PATTERN_TILE_WIDTH=128,CANVAS_PATTERN_TILE_HEIGHT=32};
struct CanvasPattern {
    Aster *owner;
    AsterBitmap *bitmap;
    size_t references;
    double width,height;
    CanvasMatrix transform;
    unsigned repeat;
};
/* A NULL bitmap is a transparent, nonzero-sized source. Both logical image
 * dimensions and immutable raster dimensions are retained (SVG may differ). */
AsterStatus canvas_pattern_create(Aster *,AsterBitmap *,double,double,unsigned,CanvasPattern **);
void canvas_pattern_retain(CanvasPattern *);
void canvas_pattern_release(CanvasPattern *);
AsterStatus canvas_pattern_transform(CanvasPattern *,CanvasMatrix);
CanvasMatrix canvas_matrix_multiply(CanvasMatrix,CanvasMatrix);
/* Caller flushes queued operations first. Failure discards the destination
 * through normal Canvas loss handling. Renderer scene resets on return. */
AsterStatus canvas_pattern_draw(const CanvasPattern *,CanvasMatrix,CanvasMatrix,
    const AsterPathCommand *,size_t,const AsterPathStyle *,bool,const CanvasClip *,
    CanvasSurface *,const CanvasRendererOps *,void *,uint8_t,bool,CanvasCompositeOperation);
#endif
