/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_TEXT_H
#define ASTER_CANVAS_TEXT_H
#include "paint.h"
typedef struct CanvasTextRequest {
    const char *text;
    size_t length;
    double x,y,max_width; /* A positive infinity means no condensation. */
    bool stroke,measure;
} CanvasTextRequest;
enum {
    CANVAS_TEXT_WIDTH,CANVAS_TEXT_INK_LEFT,CANVAS_TEXT_INK_RIGHT,
    CANVAS_TEXT_FONT_ASCENT,CANVAS_TEXT_FONT_DESCENT,
    CANVAS_TEXT_INK_ASCENT,CANVAS_TEXT_INK_DESCENT,
    CANVAS_TEXT_EM_ASCENT,CANVAS_TEXT_EM_DESCENT,
    CANVAS_TEXT_HANGING_BASELINE,CANVAS_TEXT_ALPHABETIC_BASELINE,CANVAS_TEXT_IDEOGRAPHIC_BASELINE,
    CANVAS_TEXT_METRIC_COUNT
};
typedef struct CanvasTextMetrics {double values[CANVAS_TEXT_METRIC_COUNT];} CanvasTextMetrics;
#endif
