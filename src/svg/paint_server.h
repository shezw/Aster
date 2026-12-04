/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_PAINT_SERVER_H
#define ASTER_SVG_PAINT_SERVER_H
#include "reference.h"
#include "geometry.h"
#include "../css/document_style.h"
typedef struct {
    CssDocumentStyle *styles;
    SvgReferences *references;
    const CssComputed *root_style;
    double css_width,css_height,width,height;
} SvgPaintContext;
typedef struct {
    Aster *owner;
    AsterBrush brush;
    AsterGradientOptions options;
    AsterColorStop *stops;
    /* SVG's repeat/on-circle focal-point exception: the opposite half-plane
     * has the offset-weighted average, unlike Canvas's transparent area. */
    bool outside_average;
    AsterColor average;
    double outside_plane[3];
} SvgPaint;
/* Output borrows its own options and owns stops; draw_style copies both.
 * Release on every exit, including allocation or unsupported-feature errors. */
AsterStatus svg_paint_server(const SvgPaintContext *,const CssComputed *,CssProperty paint,CssProperty opacity,SvgBounds,SvgPaint *);
void svg_paint_server_destroy(SvgPaint *);
#endif
