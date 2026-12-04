/*
 * Aster | A S T E R
 * Playground/Cairo/src/blur.h | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#ifndef ASTER_CAIRO_BLUR_H
#define ASTER_CAIRO_BLUR_H
#include <stdint.h>
/* ThorVG 1.1.2 sigma=6, quality=50 selects two radius-5 boxes per axis.
 * This is an Aster CPU filter, not a Cairo API. Premultiplied ARGB in/out. */
void play_blur(uint32_t *pixels, uint32_t *scratch, int width, int height);
#endif
