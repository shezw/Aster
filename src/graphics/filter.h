/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_GRAPHICS_FILTER_H
#define ASTER_GRAPHICS_FILTER_H
#include "aster/aster.h"

typedef enum {
    ASTER_FILTER_BLUR, ASTER_FILTER_BRIGHTNESS, ASTER_FILTER_CONTRAST,
    ASTER_FILTER_GRAYSCALE, ASTER_FILTER_HUE_ROTATE, ASTER_FILTER_INVERT,
    ASTER_FILTER_OPACITY, ASTER_FILTER_SATURATE, ASTER_FILTER_SEPIA, ASTER_FILTER_DROP_SHADOW
} AsterFilterKind;
typedef struct {
    AsterFilterKind kind;
    double amount,offset_x,offset_y;
    float color[4];
    bool current_color;
} AsterFilterOp;

/* Tight native ARGB32, premultiplied sRGB. Input outside the tile is clear.
 * Include the returned halo on all sides when rendering a cropped region.
 * Only a positive blur requires one caller-owned, equally sized scratch tile. */
AsterStatus aster_filter_halo(const AsterFilterOp *,size_t,unsigned *);
bool aster_filter_op_matrix(AsterFilterOp op, float out[20]);
AsterStatus aster_filter_pixels(Aster *,const AsterFilterOp *,size_t,uint32_t *pixels,
    uint32_t *scratch,uint32_t width,uint32_t height);
typedef AsterStatus (*AsterFilterRead)(void *,double,double,uint32_t,uint32_t,uint32_t *);
/* An optional bounded backdrop samples a previous operation by reflection
 * for blur and transparent extension for a displaced shadow. */
typedef AsterStatus (*AsterFilterEdge)(void *context,AsterFilterRead previous,void *prefix,bool mirror,
    double x,double y,uint32_t w,uint32_t h,uint32_t *out);
/* Read and compose one output region. Drop-shadow samples a separate shifted
 * rectangle, so a large offset does not allocate the gap between the two. */
AsterStatus aster_filter_tile(Aster *,const AsterFilterOp *,size_t,AsterFilterRead,AsterFilterEdge,void *,
    double x,double y,uint32_t w,uint32_t h,uint32_t *out);
#endif
