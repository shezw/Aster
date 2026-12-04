/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_CLIP_H
#define ASTER_CANVAS_CLIP_H
#include "path.h"
/* Immutable after publication. NULL means unbounded; empty is absorbing.
 * Device coordinates, independent of later pen transforms and path mutation. */
typedef struct CanvasClip {
    Aster *owner;
    struct CanvasClip *parent;
    AsterPathCommand *commands;
    size_t count,references,payload;
    uint64_t id;
    double left,top,right,bottom;
    AsterFillRule rule;
    unsigned depth;
    bool empty,rectangle;
} CanvasClip;
enum {CANVAS_CLIP_DEPTH=64};
typedef struct {const CanvasClip *region;uint32_t origin_x,origin_y;} CanvasClipView;
void canvas_clip_retain(CanvasClip *);
void canvas_clip_release(CanvasClip *);
/* Updates *current and serial only after successful construction. */
AsterStatus canvas_clip_intersect(CanvasClip **current,const CanvasPath *,AsterFillRule,
                                  uint32_t width,uint32_t height,uint64_t *serial);
AsterStatus canvas_clip_intersect_matrix(CanvasClip **,const CanvasPath *,CanvasMatrix,AsterFillRule,uint32_t,uint32_t,uint64_t *);
#endif
