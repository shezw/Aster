/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEST_GRADIENT_AREA_ORACLE_H
#define ASTER_TEST_GRADIENT_AREA_ORACLE_H
#include "../src/css/gradient.h"
uint32_t css_gradient_sample(const CssGradientUsed *,double,double);
uint32_t css_gradient_sample_pixel(const CssGradientUsed *,const CssGradientFootprint *);
#endif
