/* Aster | HTML image candidate selection | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_IMAGE_CANDIDATES_H
#define ASTER_DOM_IMAGE_CANDIDATES_H
#include "dom_internal.h"

typedef struct { AsterStringView url; double density; } DomImageCandidate;
AsterStatus dom_image_candidates(Aster *, AsterStringView set, AsterStringView fallback,
                                double source_size, double pixel_ratio, DomImageCandidate *);
#endif
