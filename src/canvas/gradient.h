/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_GRADIENT_H
#define ASTER_CANVAS_GRADIENT_H
#include "paint.h"
typedef struct {double offset;AsterColor color;} CanvasGradientStop;
struct CanvasGradient {
    Aster *owner;
    size_t references,count,capacity;
    bool radial;
    double geometry[6]; /* linear x0,y0,x1,y1; radial x0,y0,r0,x1,y1,r1 */
    CanvasGradientStop *stops;
};
enum {CANVAS_GRADIENT_STOPS=4096};
/* Caller owns one reference; drawing states retain independently. No renderer
 * or DOM lifetime dependency. Same-owner contexts may share mutable stops. */
AsterStatus canvas_gradient_create(Aster *,bool,const double *,CanvasGradient **);
void canvas_gradient_retain(CanvasGradient *);
void canvas_gradient_release(CanvasGradient *);
AsterStatus canvas_gradient_stop(CanvasGradient *,double,AsterColor);
/* Temporary sorted snapshot. The renderer copies it synchronously at enqueue.
 * Gradient transform maps gradient coordinates into the path's local space. */
AsterStatus canvas_gradient_brush(const CanvasGradient *,CanvasMatrix,AsterBrush *,AsterGradientOptions *,AsterColorStop **);
#endif
