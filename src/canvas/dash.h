/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_DASH_H
#define ASTER_CANVAS_DASH_H
#include "paint.h"
enum {CANVAS_DASH_LIMIT=4096};
struct CanvasDash {Aster *owner;size_t references,count;double lengths[];};
AsterStatus canvas_dash_create(Aster *,const double *,size_t,CanvasDash **);
void canvas_dash_retain(CanvasDash *);
void canvas_dash_release(CanvasDash *);
#endif
