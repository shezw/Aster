/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_COVERAGE_H
#define ASTER_TEXT_COVERAGE_H
#include "aster/text.h"
/* Private raster result. Same glyph cache, positions and coverage as ordinary
 * text, one byte per pixel. Zero-alpha paints suppress spans; other colors do
 * not modulate coverage. NULL paints select all glyphs. Empty output has no
 * allocation. Source clip is in layout coordinates, before shadow offset. */
typedef struct {
    Aster *owner;
    uint8_t *pixels;
    uint32_t width,height;
    float x,y;
    bool clipped;
} TextCoverage;
AsterStatus text_coverage(AsterTextLayout *,const AsterTextPaint *,size_t,const AsterRect *,TextCoverage *);
AsterStatus text_scene_coverage(AsterGraphics *,AsterTextLayout *,const AsterTextPaint *,size_t,const AsterRect *,TextCoverage *);
void text_coverage_clear(TextCoverage *);
#endif
