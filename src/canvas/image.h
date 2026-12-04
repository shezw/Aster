/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_IMAGE_H
#define ASTER_CANVAS_IMAGE_H
#include "paint.h"
typedef struct {AsterRect source;AsterTransform matrix;bool visible;} CanvasImageMapping;
/* Normalize signs without mirroring, intersect source bounds, preserve the
 * corresponding destination proportions. No allocation or drawing. */
AsterStatus canvas_image_mapping(double width,double height,const CanvasImageRect *,CanvasMatrix,CanvasImageMapping *);
#endif
