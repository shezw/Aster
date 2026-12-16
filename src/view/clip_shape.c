/* Aster | HTML clip-path & legacy clip geometry, paint & hit-testing | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../css/clip_shape.h"
#include "../css/sparse_style.h"
#include <math.h>
#include <string.h>

static const CssClipShape *node_clip_path_shape(const ViewNode *n)
{
    if (!n || n->kind == VIEW_TEXT || !n->style || !n->style->sparse) return NULL;
    const CssComputedValue *v = css_sparse_value(n->style, CSS_CLIP_PATH);
    return v && v->kind == CSS_COMPUTED_CLIP_SHAPE ? v->data.clip_shape : NULL;
}

static const CssClipShape *node_clip_rect_shape(const ViewNode *n)
{
    if (!n || n->kind == VIEW_TEXT || !n->style || !n->style->sparse) return NULL;
    if (!view_out_of_flow(n)) return NULL;
    const CssComputedValue *v = css_sparse_value(n->style, CSS_CLIP);
    return v && v->kind == CSS_COMPUTED_CLIP_SHAPE ? v->data.clip_shape : NULL;
}

bool view_has_clip_path(const ViewNode *n)
{
    return node_clip_path_shape(n) != NULL;
}

bool view_has_clip_rect(const ViewNode *n)
{
    return node_clip_rect_shape(n) != NULL;
}

bool view_has_clip_shape(const ViewNode *n)
{
    return node_clip_path_shape(n) != NULL || node_clip_rect_shape(n) != NULL;
}

static AsterRect clip_ref_box(const ViewNode *n, CssClipBox box)
{
    if (box == CSS_CLIP_BOX_PADDING) return view_padding_rect(n);
    if (box == CSS_CLIP_BOX_CONTENT) {
        return (AsterRect){
            n->x + n->box.border[VIEW_LEFT] + (double)n->box.scrollbar[VIEW_LEFT] + n->box.padding[VIEW_LEFT],
            n->y + n->box.border[VIEW_TOP] + (double)n->box.scrollbar[VIEW_TOP] + n->box.padding[VIEW_TOP],
            n->box.content_width,
            n->box.content_height
        };
    }
    return (AsterRect){n->x, n->y, view_box_border_width(&n->box), view_box_border_height(&n->box)};
}

static void clamp_radii(double w, double h, double radii[4][2])
{
    for (unsigned k = 0; k < 4; ++k) {
        if (!isfinite(radii[k][0]) || radii[k][0] < 0) radii[k][0] = 0;
        if (!isfinite(radii[k][1]) || radii[k][1] < 0) radii[k][1] = 0;
    }
    double f = 1.0;
    double top = radii[0][0] + radii[1][0];
    double bot = radii[3][0] + radii[2][0];
    double lft = radii[0][1] + radii[3][1];
    double rgt = radii[1][1] + radii[2][1];
    if (top > 0 && w / top < f) f = w / top;
    if (bot > 0 && w / bot < f) f = w / bot;
    if (lft > 0 && h / lft < f) f = h / lft;
    if (rgt > 0 && h / rgt < f) f = h / rgt;
    if (f < 1.0) {
        for (unsigned k = 0; k < 4; ++k) { radii[k][0] *= f; radii[k][1] *= f; }
    }
}

static bool resolve_inset_or_rect(const ViewNode *n, const CssClipShape *s,
    AsterRect *out_rect, double out_radii[4][2], bool *has_radii)
{
    AsterRect ref = clip_ref_box(n, s->box);
    memset(out_radii, 0, sizeof(double) * 8);
    *has_radii = false;
    double x0, y0, x1, y1;
    if (s->kind == CSS_CLIP_SHAPE_RECT) {
        y0 = s->edges[0].is_auto ? ref.y : ref.y + s->edges[0].px;
        x1 = s->edges[1].is_auto ? ref.x + ref.width : ref.x + s->edges[1].px;
        y1 = s->edges[2].is_auto ? ref.y + ref.height : ref.y + s->edges[2].px;
        x0 = s->edges[3].is_auto ? ref.x : ref.x + s->edges[3].px;
    } else {
        double t = css_clip_coord_eval(&s->edges[0], ref.height);
        double r = css_clip_coord_eval(&s->edges[1], ref.width);
        double b = css_clip_coord_eval(&s->edges[2], ref.height);
        double l = css_clip_coord_eval(&s->edges[3], ref.width);
        x0 = ref.x + l;
        x1 = ref.x + ref.width - r;
        y0 = ref.y + t;
        y1 = ref.y + ref.height - b;
    }
    if (!isfinite(x0) || !isfinite(y0) || !isfinite(x1) || !isfinite(y1) || x1 <= x0 || y1 <= y0) {
        *out_rect = (AsterRect){ref.x, ref.y, 0, 0};
        return false;
    }
    *out_rect = (AsterRect){x0, y0, x1 - x0, y1 - y0};
    if (s->kind == CSS_CLIP_SHAPE_INSET && s->has_round) {
        for (unsigned k = 0; k < 4; ++k) {
            out_radii[k][0] = css_clip_coord_eval(&s->radii[k][0], out_rect->width);
            out_radii[k][1] = css_clip_coord_eval(&s->radii[k][1], out_rect->height);
            if (out_radii[k][0] > 0 && out_radii[k][1] > 0) *has_radii = true;
        }
        clamp_radii(out_rect->width, out_rect->height, out_radii);
    }
    return true;
}

static bool resolve_circle_or_ellipse(const ViewNode *n, const CssClipShape *s,
    double *cx_out, double *cy_out, double *rx_out, double *ry_out)
{
    AsterRect ref = clip_ref_box(n, s->box);
    double cx = ref.x + css_clip_coord_eval(&s->center[0], ref.width);
    double cy = ref.y + css_clip_coord_eval(&s->center[1], ref.height);
    double d_left = fabs(cx - ref.x);
    double d_right = fabs(ref.x + ref.width - cx);
    double d_top = fabs(cy - ref.y);
    double d_bottom = fabs(ref.y + ref.height - cy);
    double rx = 0, ry = 0;
    if (s->kind == CSS_CLIP_SHAPE_CIRCLE) {
        if (s->radius[0].radius_kw == CSS_CLIP_RADIUS_CLOSEST_SIDE)
            rx = fmin(fmin(d_left, d_right), fmin(d_top, d_bottom));
        else if (s->radius[0].radius_kw == CSS_CLIP_RADIUS_FARTHEST_SIDE)
            rx = fmax(fmax(d_left, d_right), fmax(d_top, d_bottom));
        else {
            double diag = sqrt(ref.width * ref.width + ref.height * ref.height) / sqrt(2.0);
            rx = css_clip_coord_eval(&s->radius[0], diag);
        }
        ry = rx;
    } else {
        if (s->radius[0].radius_kw == CSS_CLIP_RADIUS_CLOSEST_SIDE) rx = fmin(d_left, d_right);
        else if (s->radius[0].radius_kw == CSS_CLIP_RADIUS_FARTHEST_SIDE) rx = fmax(d_left, d_right);
        else rx = css_clip_coord_eval(&s->radius[0], ref.width);

        if (s->radius[1].radius_kw == CSS_CLIP_RADIUS_CLOSEST_SIDE) ry = fmin(d_top, d_bottom);
        else if (s->radius[1].radius_kw == CSS_CLIP_RADIUS_FARTHEST_SIDE) ry = fmax(d_top, d_bottom);
        else ry = css_clip_coord_eval(&s->radius[1], ref.height);
    }
    *cx_out = cx; *cy_out = cy; *rx_out = rx; *ry_out = ry;
    return isfinite(cx) && isfinite(cy) && isfinite(rx) && isfinite(ry) && rx > 0 && ry > 0;
}

static bool point_in_rounded_rect(AsterRect r, const double radii[4][2], double x, double y)
{
    if (r.width <= 0 || r.height <= 0 || x < r.x || y < r.y || x >= r.x + r.width || y >= r.y + r.height)
        return false;
    for (unsigned i = 0; i < 4; ++i) {
        double rx = radii[i][0], ry = radii[i][1];
        if (rx <= 0 || ry <= 0) continue;
        bool right = (i == 1 || i == 2), bottom = (i >= 2);
        double cx = right ? r.x + r.width - rx : r.x + rx;
        double cy = bottom ? r.y + r.height - ry : r.y + ry;
        if ((right ? x > cx : x < cx) && (bottom ? y > cy : y < cy)) {
            double dx = (x - cx) / rx, dy = (y - cy) / ry;
            if (dx * dx + dy * dy > 1.0) return false;
        }
    }
    return true;
}

static bool point_in_polygon(const ViewNode *n, const CssClipShape *s, double x, double y)
{
    if (s->point_count < 3) return false;
    AsterRect ref = clip_ref_box(n, s->box);
    if (s->evenodd) {
        bool inside = false;
        for (size_t i = 0, j = s->point_count - 1; i < s->point_count; j = i++) {
            double xi = ref.x + css_clip_coord_eval(&s->points[i * 2], ref.width);
            double yi = ref.y + css_clip_coord_eval(&s->points[i * 2 + 1], ref.height);
            double xj = ref.x + css_clip_coord_eval(&s->points[j * 2], ref.width);
            double yj = ref.y + css_clip_coord_eval(&s->points[j * 2 + 1], ref.height);
            if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi))
                inside = !inside;
        }
        return inside;
    }
    int winding = 0;
    for (size_t i = 0; i < s->point_count; ++i) {
        size_t next = (i + 1) % s->point_count;
        double xi = ref.x + css_clip_coord_eval(&s->points[i * 2], ref.width);
        double yi = ref.y + css_clip_coord_eval(&s->points[i * 2 + 1], ref.height);
        double xn = ref.x + css_clip_coord_eval(&s->points[next * 2], ref.width);
        double yn = ref.y + css_clip_coord_eval(&s->points[next * 2 + 1], ref.height);
        if (yi <= y) {
            if (yn > y && ((xn - xi) * (y - yi) - (x - xi) * (yn - yi)) > 0) ++winding;
        } else {
            if (yn <= y && ((xn - xi) * (y - yi) - (x - xi) * (yn - yi)) < 0) --winding;
        }
    }
    return winding != 0;
}

static bool shape_contains(const ViewNode *n, const CssClipShape *s, double x, double y)
{
    if (s->kind == CSS_CLIP_SHAPE_INSET || s->kind == CSS_CLIP_SHAPE_RECT) {
        AsterRect rect;
        double radii[4][2];
        bool has_radii = false;
        if (!resolve_inset_or_rect(n, s, &rect, radii, &has_radii)) return false;
        return point_in_rounded_rect(rect, (const double (*)[2])radii, x, y);
    }
    if (s->kind == CSS_CLIP_SHAPE_CIRCLE || s->kind == CSS_CLIP_SHAPE_ELLIPSE) {
        double cx, cy, rx, ry;
        if (!resolve_circle_or_ellipse(n, s, &cx, &cy, &rx, &ry)) return false;
        double dx = (x - cx) / rx, dy = (y - cy) / ry;
        return dx * dx + dy * dy <= 1.0;
    }
    return point_in_polygon(n, s, x, y);
}

bool view_clip_path_empty(const ViewNode *n)
{
    const CssClipShape *s = node_clip_path_shape(n);
    if (!s) return false;
    if (s->kind == CSS_CLIP_SHAPE_INSET || s->kind == CSS_CLIP_SHAPE_RECT) {
        AsterRect rect;
        double radii[4][2];
        bool has_radii = false;
        return !resolve_inset_or_rect(n, s, &rect, radii, &has_radii);
    }
    if (s->kind == CSS_CLIP_SHAPE_CIRCLE || s->kind == CSS_CLIP_SHAPE_ELLIPSE) {
        double cx, cy, rx, ry;
        return !resolve_circle_or_ellipse(n, s, &cx, &cy, &rx, &ry);
    }
    return s->point_count < 3;
}

bool view_clip_path_contains(const AsterView *v, uint32_t index, double local_x, double local_y)
{
    const ViewNode *n = &v->nodes[index];
    const CssClipShape *cp = node_clip_path_shape(n);
    return !cp || shape_contains(n, cp, local_x, local_y);
}

bool view_clip_rect_contains(const AsterView *v, uint32_t index, double local_x, double local_y)
{
    const ViewNode *n = &v->nodes[index];
    const CssClipShape *cr = node_clip_rect_shape(n);
    return !cr || shape_contains(n, cr, local_x, local_y);
}

bool view_clip_shape_contains(const AsterView *v, uint32_t index, double local_x, double local_y)
{
    return view_clip_path_contains(v, index, local_x, local_y) &&
           view_clip_rect_contains(v, index, local_x, local_y);
}

static AsterStatus apply_one_shape(AsterView *v, const ViewNode *n, const CssClipShape *s,
    AsterDrawNode *parent, AsterDrawNode **out)
{
    AsterDrawNode *group = NULL;
    AsterStatus status = aster_draw_group(v->graphics, &group);
    if (status != ASTER_OK) return status;
    status = aster_draw_append(parent, group);
    if (status != ASTER_OK) return status;

    AsterPath *p = NULL;
    AsterFillRule rule = ASTER_FILL_NONZERO;
    bool empty = false;
    AsterPathCommand stack_cmds[12];
    AsterPathCommand *cmds = stack_cmds;
    size_t count = 0;

    if (s->kind == CSS_CLIP_SHAPE_INSET || s->kind == CSS_CLIP_SHAPE_RECT) {
        AsterRect rect;
        double radii[4][2];
        bool has_radii = false;
        if (!resolve_inset_or_rect(n, s, &rect, radii, &has_radii)) {
            empty = true;
        } else if (has_radii) {
            count = view_round_rect(stack_cmds, rect.x, rect.y, rect.width, rect.height, radii);
        } else {
            stack_cmds[0] = (AsterPathCommand){ASTER_MOVE, {(float)rect.x, (float)rect.y}};
            stack_cmds[1] = (AsterPathCommand){ASTER_LINE, {(float)(rect.x + rect.width), (float)rect.y}};
            stack_cmds[2] = (AsterPathCommand){ASTER_LINE, {(float)(rect.x + rect.width), (float)(rect.y + rect.height)}};
            stack_cmds[3] = (AsterPathCommand){ASTER_LINE, {(float)rect.x, (float)(rect.y + rect.height)}};
            stack_cmds[4] = (AsterPathCommand){ASTER_CLOSE, {0}};
            count = 5;
        }
    } else if (s->kind == CSS_CLIP_SHAPE_CIRCLE || s->kind == CSS_CLIP_SHAPE_ELLIPSE) {
        double cx, cy, rx, ry;
        if (!resolve_circle_or_ellipse(n, s, &cx, &cy, &rx, &ry)) {
            empty = true;
        } else {
            double radii[4][2] = {{rx, ry}, {rx, ry}, {rx, ry}, {rx, ry}};
            count = view_round_rect(stack_cmds, cx - rx, cy - ry, rx * 2.0, ry * 2.0, radii);
        }
    } else {
        if (s->point_count < 3) {
            empty = true;
        } else {
            rule = s->evenodd ? ASTER_FILL_EVENODD : ASTER_FILL_NONZERO;
            size_t need = s->point_count + 1;
            if (need > 12) {
                cmds = aster_allocate(v->owner, need * sizeof(*cmds));
                if (!cmds) return ASTER_NOMEM;
            }
            AsterRect ref = clip_ref_box(n, s->box);
            for (size_t k = 0; k < s->point_count; ++k) {
                float px = (float)(ref.x + css_clip_coord_eval(&s->points[k * 2], ref.width));
                float py = (float)(ref.y + css_clip_coord_eval(&s->points[k * 2 + 1], ref.height));
                cmds[k] = (AsterPathCommand){k == 0 ? ASTER_MOVE : ASTER_LINE, {px, py}};
            }
            cmds[s->point_count] = (AsterPathCommand){ASTER_CLOSE, {0}};
            count = need;
        }
    }

    if (empty) {
        status = aster_draw_opacity(group, 0);
        *out = group;
        return status;
    }

    status = aster_path_create(v->graphics, &p);
    if (status == ASTER_OK) status = aster_path_set(p, cmds, count);
    if (cmds != stack_cmds) aster_free(v->owner, cmds);
    if (status == ASTER_OK) status = aster_draw_clip(group, p, rule);
    if (status == ASTER_OK) *out = group;
    return status;
}

AsterStatus view_clip_shape_apply(AsterView *v, uint32_t index, AsterDrawNode *parent, AsterDrawNode **out)
{
    const ViewNode *n = &v->nodes[index];
    AsterDrawNode *cur = parent;
    AsterStatus status = ASTER_OK;
    const CssClipShape *cp = node_clip_path_shape(n);
    if (cp) status = apply_one_shape(v, n, cp, cur, &cur);
    const CssClipShape *cr = node_clip_rect_shape(n);
    if (status == ASTER_OK && cr) status = apply_one_shape(v, n, cr, cur, &cur);
    if (status == ASTER_OK) *out = cur;
    return status;
}
