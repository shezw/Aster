/* Aster | CSS clip-path basic shapes & legacy clip rect | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_CLIP_SHAPE_H
#define ASTER_CSS_CLIP_SHAPE_H
#include "computed.h"

typedef enum {
    CSS_CLIP_SHAPE_INSET,
    CSS_CLIP_SHAPE_CIRCLE,
    CSS_CLIP_SHAPE_ELLIPSE,
    CSS_CLIP_SHAPE_POLYGON,
    CSS_CLIP_SHAPE_RECT
} CssClipShapeKind;

typedef enum {
    CSS_CLIP_BOX_BORDER = 0,
    CSS_CLIP_BOX_PADDING = 1,
    CSS_CLIP_BOX_CONTENT = 2
} CssClipBox;

enum {
    CSS_CLIP_RADIUS_LENGTH = 0,
    CSS_CLIP_RADIUS_CLOSEST_SIDE = 1,
    CSS_CLIP_RADIUS_FARTHEST_SIDE = 2
};

typedef struct {
    double px;
    double pct;
    CssNumericExpression *expr;
    bool is_auto;
    uint8_t radius_kw;
} CssClipCoord;

struct CssClipShape {
    Aster *owner;
    size_t references;
    CssClipShapeKind kind;
    CssClipBox box;
    bool evenodd;
    bool has_round;
    CssClipCoord edges[4];     /* INSET / RECT: top, right, bottom, left */
    CssClipCoord radii[4][2];  /* INSET round: [tl,tr,br,bl][rx,ry] */
    CssClipCoord radius[2];    /* CIRCLE (radius[0]) / ELLIPSE (rx, ry) */
    CssClipCoord center[2];    /* CIRCLE / ELLIPSE: cx, cy */
    size_t point_count;        /* POLYGON vertex count */
    CssClipCoord points[];     /* 2 * point_count: x0, y0, x1, y1, ... */
};

bool css_clip_path_valid(const CssSyntax *s, CssRange r);
bool css_clip_rect_valid(const CssSyntax *s, CssRange r);
AsterStatus css_clip_path_compute(Aster *a, const CssSyntax *s, CssRange r,
    const CssNumericContext *ctx, CssComputedValue *out);
AsterStatus css_clip_rect_compute(Aster *a, const CssSyntax *s, CssRange r,
    const CssNumericContext *ctx, CssComputedValue *out);
void css_clip_shape_retain(CssClipShape *shape);
void css_clip_shape_release(CssClipShape *shape);
bool css_clip_shape_equal(const CssClipShape *a, const CssClipShape *b);
uint64_t css_clip_shape_hash(const CssClipShape *shape);
AsterStatus css_clip_shape_serialize(Aster *a, const CssClipShape *shape, HtmlBuffer *out);
double css_clip_coord_eval(const CssClipCoord *c, double basis);
#endif
