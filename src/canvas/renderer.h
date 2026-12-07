/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_RENDERER_H
#define ASTER_CANVAS_RENDERER_H
#include "aster/graphics.h"
#include "clip.h"

/* Installed by the selected graphics domain. The Canvas/DOM/script libraries
 * call this table; they never link a renderer or a vendor directly. Submitted
 * data is copied/retained until reset. A failed render can leave partial pixels. */
typedef struct CanvasCompositeTile {
    AsterDrawTarget src,dst;
    const uint32_t *mask; /* Same stride as src. */
    AsterRect clip;       /* Tile-local rectangular clip, possibly fractional. */
    CanvasCompositeOperation op;
    bool opaque;
} CanvasCompositeTile;
typedef AsterStatus (*CanvasPatternShader)(void *,const CanvasPattern *,CanvasMatrix,uint8_t,bool,
                                          AsterDrawTarget,uint32_t,uint32_t);
typedef struct CanvasFastRect {
    int16_t x0,y0,x1,y1;
    uint32_t argb;
} CanvasFastRect;
typedef struct CanvasRendererOps {
    AsterStatus (*create)(Aster *,void **);
    void (*destroy)(void *);
    void (*reset)(void *);
    AsterStatus (*path)(void *,const AsterPathCommand *,size_t,
                       const AsterPathStyle *,AsterTransform,uint8_t,CanvasClipView);
    AsterStatus (*image)(void *,AsterBitmap *,AsterRect,AsterTransform,uint8_t,bool,CanvasClipView);
    AsterStatus (*render)(void *,uint32_t *,uint32_t,uint32_t);
    AsterStatus (*vector)(void *,void *,double,double,AsterRect,AsterTransform,uint8_t,CanvasClipView);
    AsterStatus (*render_region)(void *,uint32_t *,uint32_t,uint32_t,uint32_t,uint32_t);
    bool (*bounds)(void *,double[4]); /* Conservative source ink in device space; false if empty. */
    AsterStatus (*composite)(void *,const CanvasCompositeTile *);
    CanvasPatternShader (*pattern_shader)(void *,const CanvasPattern *,CanvasMatrix,bool);
    AsterStatus (*fill_rects)(void *,uint32_t *,uint32_t,uint32_t,const CanvasFastRect *,size_t);
} CanvasRendererOps;
typedef AsterStatus (*CanvasVectorPainter)(void *,AsterGraphics *,AsterDrawNode *,double,double);
/* Optional image-format module installs a stateless provider in the drawing
 * domain. Canvas/script itself never links that module. */
void aster_canvas_vector_provider(AsterGraphics *,CanvasVectorPainter);
#endif
