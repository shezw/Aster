/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_EASING_H
#define ASTER_CSS_EASING_H
#include "values.h"
typedef enum { CSS_EASE_LINEAR,CSS_EASE,CSS_EASE_IN,CSS_EASE_OUT,CSS_EASE_IN_OUT,
    CSS_EASE_BEZIER,CSS_EASE_STEPS } CssEasingKind;
typedef enum { CSS_STEP_END,CSS_STEP_START,CSS_STEP_JUMP_END,CSS_STEP_JUMP_START,
    CSS_STEP_JUMP_NONE,CSS_STEP_JUMP_BOTH } CssStepPosition;
typedef struct {
    CssEasingKind kind;
    CssStepPosition position;
    union { double bezier[4]; double steps; } data;
} CssEasing;
/* Easing level 1. The value owns no resources and sampling allocates nothing.
 * Keep before at a discontinuity distinct from simply subtracting an epsilon.
 * Finite progress outside [0,1] is valid, e.g. a chained overshooting easing. */
bool css_easing_parse(const CssSyntax *,CssRange,CssEasing *);
bool css_easing_compute(const CssSyntax *,CssRange,const CssNumericContext *,CssEasing *);
double css_easing_sample(const CssEasing *,double progress,bool before);
AsterStatus css_easing_serialize(Aster *,const CssEasing *,HtmlBuffer *);
#endif
