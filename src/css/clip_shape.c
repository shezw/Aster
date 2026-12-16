/* Aster | CSS clip-path basic shapes & legacy clip rect | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "clip_shape.h"
#include "serialize.h"
#if SVG_ENABLE
#include "../svg/style.h"
#endif
#include <math.h>
#include <string.h>

static bool is_ident(const CssSyntax *s, uint32_t i, const char *word)
{
    return s->tokens[i].kind == CSS_IDENT && css_equal(s, s->tokens[i].text, word, true);
}

static bool parse_box_kw(const CssSyntax *s, uint32_t i, CssClipBox *out)
{
    if (s->tokens[i].kind != CSS_IDENT) return false;
    if (css_equal(s, s->tokens[i].text, "border-box", true) ||
        css_equal(s, s->tokens[i].text, "margin-box", true) ||
        css_equal(s, s->tokens[i].text, "stroke-box", true) ||
        css_equal(s, s->tokens[i].text, "view-box", true)) {
        if (out) *out = CSS_CLIP_BOX_BORDER;
        return true;
    }
    if (css_equal(s, s->tokens[i].text, "padding-box", true)) {
        if (out) *out = CSS_CLIP_BOX_PADDING;
        return true;
    }
    if (css_equal(s, s->tokens[i].text, "content-box", true) ||
        css_equal(s, s->tokens[i].text, "fill-box", true)) {
        if (out) *out = CSS_CLIP_BOX_CONTENT;
        return true;
    }
    return false;
}

static bool parse_coord(Aster *a, const CssSyntax *s, uint32_t *at, uint32_t end,
    bool allow_percent, bool nonnegative, const CssNumericContext *ctx, CssClipCoord *out)
{
    uint32_t i = css_space(s, *at, end);
    if (i >= end) return false;
    uint32_t stop = css_skip(s, i);
    if (stop > end) return false;
    CssNumericContext val_ctx = ctx ? *ctx : (CssNumericContext){
        .font_size = 16, .root_font_size = 16, .ex = 8, .ch = 8, .cap = 12, .ic = 16,
        .line_height = 20, .root_line_height = 20, .viewport_width = 800, .viewport_height = 480,
        .percent_basis = NAN
    };
    val_ctx.percent_basis = NAN;
    CssNumeric n = {0};
    if (!css_numeric(s, (CssRange){i, stop}, CSS_LENGTH_VALUE, allow_percent, &val_ctx, &n)) return false;
    if (!n.math && nonnegative && n.value < 0) return false;
    if (out) {
        *out = (CssClipCoord){0};
        if (n.percentage && !n.math) {
            out->pct = s->tokens[i].number / 100.0;
        } else if (!n.percentage) {
            out->px = n.value;
        } else if (a) {
            CssNumericExpression *e = NULL;
            AsterStatus st = css_numeric_compile(a, s, (CssRange){i, stop}, CSS_LENGTH_VALUE, allow_percent, &val_ctx, &e);
            if (st != ASTER_OK) return false;
            double px = 0, pct = 0;
            bool linear = false;
            if (css_numeric_affine(e, &px, &pct, &linear) == ASTER_OK && linear) {
                out->px = px;
                out->pct = pct;
                css_numeric_release(e);
            } else {
                out->expr = e;
            }
        }
    }
    *at = stop;
    return true;
}

static void coord_release(CssClipCoord *c)
{
    if (c && c->expr) { css_numeric_release(c->expr); c->expr = NULL; }
}

static bool coord_equal(const CssClipCoord *a, const CssClipCoord *b)
{
    if (a->is_auto != b->is_auto || a->radius_kw != b->radius_kw) return false;
    if ((a->expr != NULL) != (b->expr != NULL)) return false;
    if (a->expr) return css_numeric_equal(a->expr, b->expr);
    return a->px == b->px && a->pct == b->pct;
}

static uint64_t mix64(uint64_t h, uint64_t v)
{
    h ^= v;
    h *= UINT64_C(1099511628211);
    return h;
}

static uint64_t coord_hash(uint64_t h, const CssClipCoord *c)
{
    h = mix64(h, ((uint64_t)c->is_auto << 8) | c->radius_kw);
    if (c->expr) return mix64(h, css_numeric_hash(c->expr));
    uint64_t b1 = 0, b2 = 0;
    memcpy(&b1, &c->px, sizeof(b1));
    memcpy(&b2, &c->pct, sizeof(b2));
    return mix64(mix64(h, b1), b2);
}

static bool parse_pos_axis(Aster *a, const CssSyntax *s, uint32_t *at, uint32_t end,
    bool vertical, const CssNumericContext *ctx, CssClipCoord *out)
{
    uint32_t i = css_space(s, *at, end);
    if (i >= end) return false;
    if (is_ident(s, i, "center")) {
        if (out) *out = (CssClipCoord){.pct = 0.5};
        *at = i + 1;
        return true;
    }
    if (!vertical && is_ident(s, i, "left")) {
        if (out) *out = (CssClipCoord){.pct = 0.0};
        *at = i + 1;
        return true;
    }
    if (!vertical && is_ident(s, i, "right")) {
        if (out) *out = (CssClipCoord){.pct = 1.0};
        *at = i + 1;
        return true;
    }
    if (vertical && is_ident(s, i, "top")) {
        if (out) *out = (CssClipCoord){.pct = 0.0};
        *at = i + 1;
        return true;
    }
    if (vertical && is_ident(s, i, "bottom")) {
        if (out) *out = (CssClipCoord){.pct = 1.0};
        *at = i + 1;
        return true;
    }
    return parse_coord(a, s, at, end, true, false, ctx, out);
}

static bool parse_at_position(Aster *a, const CssSyntax *s, uint32_t *at, uint32_t end,
    const CssNumericContext *ctx, CssClipCoord center[2])
{
    uint32_t i = css_space(s, *at, end);
    if (i >= end) return false;
    CssClipCoord x = {.pct = 0.5}, y = {.pct = 0.5};
    /* Handle single or 2-value position including swapped top/bottom + left/right */
    if (is_ident(s, i, "top") || is_ident(s, i, "bottom")) {
        y = (CssClipCoord){.pct = is_ident(s, i, "top") ? 0.0 : 1.0};
        i = css_space(s, i + 1, end);
        if (i < end) {
            if (!parse_pos_axis(a, s, &i, end, false, ctx, center ? &x : NULL)) return false;
        }
        if (center) { center[0] = x; center[1] = y; }
        *at = i;
        return true;
    }
    if (!parse_pos_axis(a, s, &i, end, false, ctx, center ? &x : NULL)) return false;
    uint32_t next = css_space(s, i, end);
    if (next < end) {
        if (!parse_pos_axis(a, s, &next, end, true, ctx, center ? &y : NULL)) {
            if (center) coord_release(&x);
            return false;
        }
        i = next;
    }
    if (center) { center[0] = x; center[1] = y; }
    *at = i;
    return true;
}

static bool parse_radius_arg(Aster *a, const CssSyntax *s, uint32_t *at, uint32_t end,
    const CssNumericContext *ctx, CssClipCoord *out)
{
    uint32_t i = css_space(s, *at, end);
    if (i >= end) return false;
    if (is_ident(s, i, "closest-side")) {
        if (out) *out = (CssClipCoord){.radius_kw = CSS_CLIP_RADIUS_CLOSEST_SIDE};
        *at = i + 1;
        return true;
    }
    if (is_ident(s, i, "farthest-side")) {
        if (out) *out = (CssClipCoord){.radius_kw = CSS_CLIP_RADIUS_FARTHEST_SIDE};
        *at = i + 1;
        return true;
    }
    return parse_coord(a, s, at, end, true, true, ctx, out);
}

static void expand_four(CssClipCoord vals[4], unsigned count)
{
    if (count == 1) vals[1] = vals[2] = vals[3] = vals[0];
    else if (count == 2) { vals[2] = vals[0]; vals[3] = vals[1]; }
    else if (count == 3) vals[3] = vals[1];
    for (unsigned k = count; k < 4; ++k) if (vals[k].expr) css_numeric_retain(vals[k].expr);
}

static bool parse_inset(Aster *a, const CssSyntax *s, uint32_t begin, uint32_t end,
    const CssNumericContext *ctx, CssClipShape *shape)
{
    uint32_t i = css_space(s, begin, end);
    CssClipCoord edges[4] = {0};
    unsigned count = 0;
    while (i < end && count < 4 && !is_ident(s, i, "round")) {
        if (!parse_coord(a, s, &i, end, true, false, ctx, shape ? &edges[count] : NULL)) {
            for (unsigned k = 0; k < count; ++k) coord_release(&edges[k]);
            return false;
        }
        ++count;
        i = css_space(s, i, end);
    }
    if (!count) return false;
    if (shape) {
        expand_four(edges, count);
        memcpy(shape->edges, edges, sizeof(edges));
    }
    if (i < end) {
        if (!is_ident(s, i, "round")) {
            if (shape) for (unsigned k = 0; k < 4; ++k) coord_release(&shape->edges[k]);
            return false;
        }
        i = css_space(s, i + 1, end);
        CssClipCoord rx[4] = {0}, ry[4] = {0};
        unsigned cx = 0, cy = 0;
        while (i < end && cx < 4 && !(s->tokens[i].kind == CSS_DELIM && css_equal(s, s->tokens[i].text, "/", false))) {
            if (!parse_coord(a, s, &i, end, true, true, ctx, shape ? &rx[cx] : NULL)) {
                for (unsigned k = 0; k < cx; ++k) coord_release(&rx[k]);
                if (shape) for (unsigned k = 0; k < 4; ++k) coord_release(&shape->edges[k]);
                return false;
            }
            ++cx;
            i = css_space(s, i, end);
        }
        if (!cx) {
            if (shape) for (unsigned k = 0; k < 4; ++k) coord_release(&shape->edges[k]);
            return false;
        }
        bool slash = i < end && s->tokens[i].kind == CSS_DELIM && css_equal(s, s->tokens[i].text, "/", false);
        if (slash) {
            i = css_space(s, i + 1, end);
            while (i < end && cy < 4) {
                if (!parse_coord(a, s, &i, end, true, true, ctx, shape ? &ry[cy] : NULL)) {
                    for (unsigned k = 0; k < cx; ++k) coord_release(&rx[k]);
                    for (unsigned k = 0; k < cy; ++k) coord_release(&ry[k]);
                    if (shape) for (unsigned k = 0; k < 4; ++k) coord_release(&shape->edges[k]);
                    return false;
                }
                ++cy;
                i = css_space(s, i, end);
            }
            if (!cy) {
                for (unsigned k = 0; k < cx; ++k) coord_release(&rx[k]);
                if (shape) for (unsigned k = 0; k < 4; ++k) coord_release(&shape->edges[k]);
                return false;
            }
        }
        if (i != end) {
            for (unsigned k = 0; k < cx; ++k) coord_release(&rx[k]);
            for (unsigned k = 0; k < cy; ++k) coord_release(&ry[k]);
            if (shape) for (unsigned k = 0; k < 4; ++k) coord_release(&shape->edges[k]);
            return false;
        }
        if (shape) {
            shape->has_round = true;
            expand_four(rx, cx);
            if (slash) expand_four(ry, cy);
            else {
                memcpy(ry, rx, sizeof(ry));
                for (unsigned k = 0; k < 4; ++k) if (ry[k].expr) css_numeric_retain(ry[k].expr);
            }
            for (unsigned k = 0; k < 4; ++k) {
                shape->radii[k][0] = rx[k];
                shape->radii[k][1] = ry[k];
            }
        }
    }
    return true;
}

static bool parse_circle_or_ellipse(Aster *a, const CssSyntax *s, uint32_t begin, uint32_t end,
    bool is_ellipse, const CssNumericContext *ctx, CssClipShape *shape)
{
    uint32_t i = css_space(s, begin, end);
    CssClipCoord r0 = {.radius_kw = CSS_CLIP_RADIUS_CLOSEST_SIDE};
    CssClipCoord r1 = {.radius_kw = CSS_CLIP_RADIUS_CLOSEST_SIDE};
    CssClipCoord center[2] = {{.pct = 0.5}, {.pct = 0.5}};
    if (i < end && !is_ident(s, i, "at")) {
        if (!parse_radius_arg(a, s, &i, end, ctx, shape ? &r0 : NULL)) return false;
        i = css_space(s, i, end);
        if (is_ellipse) {
            if (i >= end || is_ident(s, i, "at")) { coord_release(&r0); return false; }
            if (!parse_radius_arg(a, s, &i, end, ctx, shape ? &r1 : NULL)) { coord_release(&r0); return false; }
            i = css_space(s, i, end);
        }
    }
    if (i < end) {
        if (!is_ident(s, i, "at")) { coord_release(&r0); coord_release(&r1); return false; }
        i = css_space(s, i + 1, end);
        if (!parse_at_position(a, s, &i, end, ctx, shape ? center : NULL)) {
            coord_release(&r0); coord_release(&r1); return false;
        }
        i = css_space(s, i, end);
    }
    if (i != end) {
        coord_release(&r0); coord_release(&r1); coord_release(&center[0]); coord_release(&center[1]);
        return false;
    }
    if (shape) {
        shape->radius[0] = r0;
        shape->radius[1] = is_ellipse ? r1 : (CssClipCoord){0};
        shape->center[0] = center[0];
        shape->center[1] = center[1];
    }
    return true;
}

static bool count_polygon(const CssSyntax *s, uint32_t begin, uint32_t end, bool *evenodd, size_t *out_count)
{
    uint32_t i = css_space(s, begin, end);
    if (i >= end) return false;
    bool eo = false;
    if (is_ident(s, i, "nonzero") || is_ident(s, i, "evenodd")) {
        eo = is_ident(s, i, "evenodd");
        i = css_space(s, i + 1, end);
        if (i >= end || s->tokens[i].kind != CSS_COMMA) return false;
        i = css_space(s, i + 1, end);
    }
    size_t count = 0;
    for (;;) {
        if (count >= 256) return false;
        if (!parse_coord(NULL, s, &i, end, true, false, NULL, NULL)) return false;
        if (!parse_coord(NULL, s, &i, end, true, false, NULL, NULL)) return false;
        ++count;
        i = css_space(s, i, end);
        if (i == end) break;
        if (s->tokens[i].kind != CSS_COMMA) return false;
        i = css_space(s, i + 1, end);
    }
    if (evenodd) *evenodd = eo;
    if (out_count) *out_count = count;
    return count > 0;
}

static bool parse_polygon_points(Aster *a, const CssSyntax *s, uint32_t begin, uint32_t end,
    const CssNumericContext *ctx, CssClipShape *shape)
{
    uint32_t i = css_space(s, begin, end);
    if (is_ident(s, i, "nonzero") || is_ident(s, i, "evenodd")) {
        shape->evenodd = is_ident(s, i, "evenodd");
        i = css_space(s, i + 1, end);
        ++i; /* comma */
    }
    size_t idx = 0;
    for (;;) {
        if (!parse_coord(a, s, &i, end, true, false, ctx, &shape->points[idx * 2]) ||
            !parse_coord(a, s, &i, end, true, false, ctx, &shape->points[idx * 2 + 1])) {
            for (size_t k = 0; k < (idx + 1) * 2; ++k) coord_release(&shape->points[k]);
            return false;
        }
        ++idx;
        i = css_space(s, i, end);
        if (i == end) break;
        ++i; /* comma */
    }
    shape->point_count = idx;
    return true;
}

static bool locate_shape_fn(const CssSyntax *s, CssRange r, uint32_t *fn_idx, CssClipBox *box_out)
{
    uint32_t i = css_space(s, r.begin, r.end);
    while (r.end > i && s->tokens[r.end - 1].kind == CSS_SPACE) --r.end;
    if (i >= r.end) return false;
    CssClipBox box = CSS_CLIP_BOX_BORDER;
    bool has_box = false;
    uint32_t fn = UINT32_MAX;
    while (i < r.end) {
        if (s->tokens[i].kind == CSS_FUNCTION) {
            if (fn != UINT32_MAX) return false;
            fn = i;
            i = css_space(s, css_skip(s, i), r.end);
        } else if (parse_box_kw(s, i, &box)) {
            if (has_box) return false;
            has_box = true;
            i = css_space(s, i + 1, r.end);
        } else {
            return false;
        }
    }
    if (fn == UINT32_MAX) return false;
    const CssToken *t = &s->tokens[fn];
    if (t->match > r.end) return false;
    if (!css_equal(s, t->text, "inset", true) &&
        !css_equal(s, t->text, "circle", true) &&
        !css_equal(s, t->text, "ellipse", true) &&
        !css_equal(s, t->text, "polygon", true)) return false;
    if (fn_idx) *fn_idx = fn;
    if (box_out) *box_out = box;
    return true;
}

bool css_clip_path_valid(const CssSyntax *s, CssRange r)
{
    uint32_t i = css_space(s, r.begin, r.end);
    while (r.end > i && s->tokens[r.end - 1].kind == CSS_SPACE) --r.end;
    if (i >= r.end) return false;
    if (i + 1 == r.end && is_ident(s, i, "none")) return true;
#if SVG_ENABLE
    if (svg_paint_valid(s, r, true)) return true;
#endif
    uint32_t fn = UINT32_MAX;
    if (!locate_shape_fn(s, r, &fn, NULL)) return false;
    const CssToken *t = &s->tokens[fn];
    if (css_equal(s, t->text, "inset", true))
        return parse_inset(NULL, s, fn + 1, t->match, NULL, NULL);
    if (css_equal(s, t->text, "circle", true))
        return parse_circle_or_ellipse(NULL, s, fn + 1, t->match, false, NULL, NULL);
    if (css_equal(s, t->text, "ellipse", true))
        return parse_circle_or_ellipse(NULL, s, fn + 1, t->match, true, NULL, NULL);
    if (css_equal(s, t->text, "polygon", true))
        return count_polygon(s, fn + 1, t->match, NULL, NULL);
    return false;
}

static bool parse_rect_args(Aster *a, const CssSyntax *s, uint32_t begin, uint32_t end,
    const CssNumericContext *ctx, CssClipCoord edges[4])
{
    uint32_t i = css_space(s, begin, end);
    bool seen_comma = false, seen_space_only = false;
    for (unsigned side = 0; side < 4; ++side) {
        if (i >= end) goto fail;
        if (is_ident(s, i, "auto")) {
            if (edges) edges[side] = (CssClipCoord){.is_auto = true};
            i = css_space(s, i + 1, end);
        } else {
            if (!parse_coord(a, s, &i, end, false, false, ctx, edges ? &edges[side] : NULL)) goto fail;
            i = css_space(s, i, end);
        }
        if (side < 3) {
            if (i < end && s->tokens[i].kind == CSS_COMMA) {
                if (seen_space_only) goto fail;
                seen_comma = true;
                i = css_space(s, i + 1, end);
            } else {
                if (seen_comma) goto fail;
                seen_space_only = true;
            }
        }
    }
    if (i == end) return true;
fail:
    if (edges) for (unsigned k = 0; k < 4; ++k) coord_release(&edges[k]);
    return false;
}

bool css_clip_rect_valid(const CssSyntax *s, CssRange r)
{
    uint32_t i = css_space(s, r.begin, r.end);
    while (r.end > i && s->tokens[r.end - 1].kind == CSS_SPACE) --r.end;
    if (i >= r.end) return false;
    if (i + 1 == r.end && is_ident(s, i, "auto")) return true;
    const CssToken *t = &s->tokens[i];
    if (t->kind != CSS_FUNCTION || !css_equal(s, t->text, "rect", true) ||
        t->match > r.end || css_space(s, css_skip(s, i), r.end) != r.end) return false;
    return parse_rect_args(NULL, s, i + 1, t->match, NULL, NULL);
}

AsterStatus css_clip_path_compute(Aster *a, const CssSyntax *s, CssRange r,
    const CssNumericContext *ctx, CssComputedValue *out)
{
    uint32_t i = css_space(s, r.begin, r.end);
    while (r.end > i && s->tokens[r.end - 1].kind == CSS_SPACE) --r.end;
    if (i < r.end && i + 1 == r.end && is_ident(s, i, "none")) {
        *out = (CssComputedValue){.kind = CSS_COMPUTED_KEYWORD, .keyword = 0};
        return ASTER_OK;
    }
#if SVG_ENABLE
    if (svg_paint_valid(s, r, true)) {
        SvgComputedPaint *paint = NULL;
        AsterStatus st = svg_paint_compute(a, s, r, true, &paint);
        if (st != ASTER_OK) return st;
        *out = paint ? (CssComputedValue){.kind = CSS_COMPUTED_PAINT, .data.paint = paint}
                     : (CssComputedValue){.kind = CSS_COMPUTED_KEYWORD, .keyword = 0};
        return ASTER_OK;
    }
#endif
    uint32_t fn = UINT32_MAX;
    CssClipBox box = CSS_CLIP_BOX_BORDER;
    if (!locate_shape_fn(s, r, &fn, &box)) return ASTER_INVALID;
    const CssToken *t = &s->tokens[fn];
    size_t pts = 0;
    CssClipShapeKind kind = CSS_CLIP_SHAPE_INSET;
    if (css_equal(s, t->text, "inset", true)) kind = CSS_CLIP_SHAPE_INSET;
    else if (css_equal(s, t->text, "circle", true)) kind = CSS_CLIP_SHAPE_CIRCLE;
    else if (css_equal(s, t->text, "ellipse", true)) kind = CSS_CLIP_SHAPE_ELLIPSE;
    else if (css_equal(s, t->text, "polygon", true)) {
        kind = CSS_CLIP_SHAPE_POLYGON;
        if (!count_polygon(s, fn + 1, t->match, NULL, &pts)) return ASTER_INVALID;
    } else return ASTER_INVALID;

    CssClipShape *shape = aster_allocate(a, sizeof(*shape) + pts * 2 * sizeof(CssClipCoord));
    if (!shape) return ASTER_NOMEM;
    memset(shape, 0, sizeof(*shape) + pts * 2 * sizeof(CssClipCoord));
    shape->owner = a;
    shape->references = 1;
    shape->kind = kind;
    shape->box = box;

    bool ok = false;
    if (kind == CSS_CLIP_SHAPE_INSET) ok = parse_inset(a, s, fn + 1, t->match, ctx, shape);
    else if (kind == CSS_CLIP_SHAPE_CIRCLE) ok = parse_circle_or_ellipse(a, s, fn + 1, t->match, false, ctx, shape);
    else if (kind == CSS_CLIP_SHAPE_ELLIPSE) ok = parse_circle_or_ellipse(a, s, fn + 1, t->match, true, ctx, shape);
    else ok = parse_polygon_points(a, s, fn + 1, t->match, ctx, shape);

    if (!ok) { aster_free(a, shape); return ASTER_INVALID; }
    *out = (CssComputedValue){.kind = CSS_COMPUTED_CLIP_SHAPE, .data.clip_shape = shape};
    return ASTER_OK;
}

AsterStatus css_clip_rect_compute(Aster *a, const CssSyntax *s, CssRange r,
    const CssNumericContext *ctx, CssComputedValue *out)
{
    uint32_t i = css_space(s, r.begin, r.end);
    while (r.end > i && s->tokens[r.end - 1].kind == CSS_SPACE) --r.end;
    if (i < r.end && i + 1 == r.end && is_ident(s, i, "auto")) {
        *out = (CssComputedValue){.kind = CSS_COMPUTED_KEYWORD, .keyword = 0};
        return ASTER_OK;
    }
    const CssToken *t = &s->tokens[i];
    if (t->kind != CSS_FUNCTION || !css_equal(s, t->text, "rect", true) || t->match > r.end)
        return ASTER_INVALID;
    CssClipShape *shape = aster_allocate(a, sizeof(*shape));
    if (!shape) return ASTER_NOMEM;
    memset(shape, 0, sizeof(*shape));
    shape->owner = a;
    shape->references = 1;
    shape->kind = CSS_CLIP_SHAPE_RECT;
    shape->box = CSS_CLIP_BOX_BORDER;
    if (!parse_rect_args(a, s, i + 1, t->match, ctx, shape->edges)) {
        aster_free(a, shape);
        return ASTER_INVALID;
    }
    *out = (CssComputedValue){.kind = CSS_COMPUTED_CLIP_SHAPE, .data.clip_shape = shape};
    return ASTER_OK;
}

void css_clip_shape_retain(CssClipShape *shape)
{
    if (shape) ++shape->references;
}

void css_clip_shape_release(CssClipShape *shape)
{
    if (!shape || --shape->references) return;
    for (unsigned k = 0; k < 4; ++k) {
        coord_release(&shape->edges[k]);
        coord_release(&shape->radii[k][0]);
        coord_release(&shape->radii[k][1]);
    }
    coord_release(&shape->radius[0]);
    coord_release(&shape->radius[1]);
    coord_release(&shape->center[0]);
    coord_release(&shape->center[1]);
    for (size_t k = 0; k < shape->point_count * 2; ++k) coord_release(&shape->points[k]);
    aster_free(shape->owner, shape);
}

bool css_clip_shape_equal(const CssClipShape *a, const CssClipShape *b)
{
    if (a == b) return true;
    if (!a || !b || a->kind != b->kind || a->box != b->box ||
        a->evenodd != b->evenodd || a->has_round != b->has_round ||
        a->point_count != b->point_count) return false;
    if (a->kind == CSS_CLIP_SHAPE_INSET || a->kind == CSS_CLIP_SHAPE_RECT) {
        for (unsigned k = 0; k < 4; ++k) {
            if (!coord_equal(&a->edges[k], &b->edges[k])) return false;
            if (a->has_round && (!coord_equal(&a->radii[k][0], &b->radii[k][0]) ||
                                 !coord_equal(&a->radii[k][1], &b->radii[k][1]))) return false;
        }
        return true;
    }
    if (a->kind == CSS_CLIP_SHAPE_CIRCLE || a->kind == CSS_CLIP_SHAPE_ELLIPSE) {
        return coord_equal(&a->radius[0], &b->radius[0]) &&
               coord_equal(&a->radius[1], &b->radius[1]) &&
               coord_equal(&a->center[0], &b->center[0]) &&
               coord_equal(&a->center[1], &b->center[1]);
    }
    for (size_t k = 0; k < a->point_count * 2; ++k)
        if (!coord_equal(&a->points[k], &b->points[k])) return false;
    return true;
}

uint64_t css_clip_shape_hash(const CssClipShape *s)
{
    if (!s) return 0;
    uint64_t h = UINT64_C(14695981039346656037);
    h = mix64(h, ((uint64_t)s->kind << 16) | ((uint64_t)s->box << 8) | ((uint64_t)s->evenodd << 1) | s->has_round);
    if (s->kind == CSS_CLIP_SHAPE_INSET || s->kind == CSS_CLIP_SHAPE_RECT) {
        for (unsigned k = 0; k < 4; ++k) {
            h = coord_hash(h, &s->edges[k]);
            if (s->has_round) { h = coord_hash(h, &s->radii[k][0]); h = coord_hash(h, &s->radii[k][1]); }
        }
    } else if (s->kind == CSS_CLIP_SHAPE_CIRCLE || s->kind == CSS_CLIP_SHAPE_ELLIPSE) {
        h = coord_hash(coord_hash(h, &s->radius[0]), &s->radius[1]);
        h = coord_hash(coord_hash(h, &s->center[0]), &s->center[1]);
    } else {
        for (size_t k = 0; k < s->point_count * 2; ++k) h = coord_hash(h, &s->points[k]);
    }
    return h;
}

static AsterStatus put_str(Aster *a, HtmlBuffer *out, const char *s)
{
    return html_buffer_append(a, out, s, strlen(s)) ? ASTER_OK : ASTER_NOMEM;
}

static AsterStatus serialize_coord(Aster *a, const CssClipCoord *c, HtmlBuffer *out)
{
    if (c->is_auto) return put_str(a, out, "auto");
    if (c->radius_kw == CSS_CLIP_RADIUS_CLOSEST_SIDE) return put_str(a, out, "closest-side");
    if (c->radius_kw == CSS_CLIP_RADIUS_FARTHEST_SIDE) return put_str(a, out, "farthest-side");
    if (c->expr) return css_numeric_serialize_length(c->expr, out);
    if (c->pct != 0 && c->px != 0) {
        AsterStatus st = put_str(a, out, "calc(");
        if (st == ASTER_OK) st = css_serialize_number(a, c->pct * 100.0, out);
        if (st == ASTER_OK) st = put_str(a, out, "% + ");
        if (st == ASTER_OK) st = css_serialize_number(a, c->px, out);
        if (st == ASTER_OK) st = put_str(a, out, "px)");
        return st;
    }
    if (c->pct != 0) {
        AsterStatus st = css_serialize_number(a, c->pct * 100.0, out);
        return st == ASTER_OK ? put_str(a, out, "%") : st;
    }
    AsterStatus st = css_serialize_number(a, c->px, out);
    return st == ASTER_OK ? put_str(a, out, "px") : st;
}

AsterStatus css_clip_shape_serialize(Aster *a, const CssClipShape *s, HtmlBuffer *out)
{
    AsterStatus st = ASTER_OK;
    if (s->kind == CSS_CLIP_SHAPE_RECT) {
        st = put_str(a, out, "rect(");
        for (unsigned k = 0; k < 4 && st == ASTER_OK; ++k) {
            if (k) st = put_str(a, out, ", ");
            if (st == ASTER_OK) st = serialize_coord(a, &s->edges[k], out);
        }
        return st == ASTER_OK ? put_str(a, out, ")") : st;
    }
    if (s->kind == CSS_CLIP_SHAPE_INSET) {
        st = put_str(a, out, "inset(");
        for (unsigned k = 0; k < 4 && st == ASTER_OK; ++k) {
            if (k) st = put_str(a, out, " ");
            if (st == ASTER_OK) st = serialize_coord(a, &s->edges[k], out);
        }
        if (st == ASTER_OK && s->has_round) {
            st = put_str(a, out, " round ");
            for (unsigned k = 0; k < 4 && st == ASTER_OK; ++k) {
                if (k) st = put_str(a, out, " ");
                if (st == ASTER_OK) st = serialize_coord(a, &s->radii[k][0], out);
            }
        }
        return st == ASTER_OK ? put_str(a, out, ")") : st;
    }
    if (s->kind == CSS_CLIP_SHAPE_CIRCLE || s->kind == CSS_CLIP_SHAPE_ELLIPSE) {
        st = put_str(a, out, s->kind == CSS_CLIP_SHAPE_CIRCLE ? "circle(" : "ellipse(");
        if (st == ASTER_OK) st = serialize_coord(a, &s->radius[0], out);
        if (st == ASTER_OK && s->kind == CSS_CLIP_SHAPE_ELLIPSE) {
            st = put_str(a, out, " ");
            if (st == ASTER_OK) st = serialize_coord(a, &s->radius[1], out);
        }
        if (st == ASTER_OK) st = put_str(a, out, " at ");
        if (st == ASTER_OK) st = serialize_coord(a, &s->center[0], out);
        if (st == ASTER_OK) st = put_str(a, out, " ");
        if (st == ASTER_OK) st = serialize_coord(a, &s->center[1], out);
        return st == ASTER_OK ? put_str(a, out, ")") : st;
    }
    st = put_str(a, out, s->evenodd ? "polygon(evenodd, " : "polygon(");
    for (size_t k = 0; k < s->point_count && st == ASTER_OK; ++k) {
        if (k) st = put_str(a, out, ", ");
        if (st == ASTER_OK) st = serialize_coord(a, &s->points[k * 2], out);
        if (st == ASTER_OK) st = put_str(a, out, " ");
        if (st == ASTER_OK) st = serialize_coord(a, &s->points[k * 2 + 1], out);
    }
    return st == ASTER_OK ? put_str(a, out, ")") : st;
}

double css_clip_coord_eval(const CssClipCoord *c, double basis)
{
    if (!c) return 0.0;
    if (c->expr) {
        double v = css_numeric_evaluate(c->expr, basis);
        return isfinite(v) ? v : 0.0;
    }
    return c->px + c->pct * basis;
}
