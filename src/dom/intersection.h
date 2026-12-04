/* Aster | Post-layout intersection geometry | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_INTERSECTION_H
#define ASTER_DOM_INTERSECTION_H
#include "aster/graphics.h"
typedef struct {
    double side[4]; /* top, right, bottom, left */
    unsigned percentages;
} DomIntersectionMargin;
typedef struct {
    AsterRect target,root,intersection;
    bool intersecting;
} DomIntersectionGeometry;
#endif
