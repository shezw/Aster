/* Aster | A S T E R | 2026-12-07
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "scroll_physics.h"
#include "../css/sparse_style.h"
#include <math.h>
#include <string.h>

/* Classic iOS UIScrollView deceleration rate per millisecond. */
static const double FLING_DECEL_PER_MS = 0.998;
static const double FLING_STOP_VEL_PX_S = 14.0;
static const double SPRING_BOUNCE_K = 280.0;
static const double SPRING_BOUNCE_C = 30.0;
static const double SPRING_SNAP_K = 220.0;
static const double SPRING_SNAP_C = 26.0;

double view_scroll_rubber_band(double pull, double dim)
{
    if (!isfinite(pull) || !isfinite(dim) || dim <= 0.0 || pull == 0.0) return 0.0;
    double d = fabs(pull);
    const double c = 0.55;
    double res = (d * c * dim) / (dim + c * d);
    double max_res = dim * 0.65;
    if (res > max_res) res = max_res;
    return pull < 0.0 ? -res : res;
}

void view_scroll_spring_step(double *pos, double *vel, double target,
                             double stiffness, double damping, double dt_s)
{
    if (!pos || !vel || !isfinite(dt_s) || dt_s <= 0.0) return;
    if (dt_s > 0.05) dt_s = 0.05;
    /* Sub-step at <= 4ms for unconditional stability even at 30Hz or stiff springs. */
    int steps = (int)ceil(dt_s / 0.004);
    if (steps < 1) steps = 1;
    if (steps > 16) steps = 16;
    double h = dt_s / (double)steps;
    double x = *pos, v = *vel;
    for (int s = 0; s < steps; ++s) {
        double a = -stiffness * (x - target) - damping * v;
        v += a * h;
        x += v * h;
    }
    *pos = x;
    *vel = v;
}

void view_scroll_fling_step(double *pos, double *vel, double dt_ms)
{
    if (!pos || !vel || !isfinite(dt_ms) || dt_ms <= 0.0) return;
    if (dt_ms > 50.0) dt_ms = 50.0;
    double v0 = *vel;
    double k = log(FLING_DECEL_PER_MS); /* negative */
    double decay = exp(k * dt_ms);
    double delta = v0 * (decay - 1.0) / (1000.0 * k);
    *pos += delta;
    *vel = v0 * decay;
}

double view_scroll_fling_project(double pos, double vel)
{
    double k = log(FLING_DECEL_PER_MS);
    return pos + vel / (-1000.0 * k);
}

static ViewScrollPhysics *ensure_physics(AsterView *v, ViewScroll *s)
{
    if (s->physics) return s->physics;
    ViewScrollPhysics *p = aster_allocate(v->owner, sizeof(*p));
    if (!p) return NULL;
    memset(p, 0, sizeof(*p));
    s->physics = p;
    return p;
}

void view_scroll_physics_free(AsterView *v, ViewScroll *s)
{
    if (!s || !s->physics) return;
    aster_free(v->owner, s->physics->trails);
    aster_free(v->owner, s->physics);
    s->physics = NULL;
}

bool view_scroll_physics_active(const ViewScroll *s)
{
    if (!s || !s->physics) return false;
    const ViewScrollPhysics *p = s->physics;
    if (p->mode != VIEW_SCROLL_PHYS_IDLE) return true;
    if (p->snap_due_ns != 0u) return true;
    if (fabs(p->overscroll_x) > 0.1 || fabs(p->overscroll_y) > 0.1) return true;
    for (size_t i = 0; i < p->trail_count; ++i) {
        if (fabs(p->trails[i].offset_x) > 0.1 || fabs(p->trails[i].offset_y) > 0.1 ||
            fabs(p->trails[i].vel_x) > 1.0 || fabs(p->trails[i].vel_y) > 1.0)
            return true;
    }
    return false;
}

void view_scroll_visual_offset(const AsterView *v, uint32_t index, double *x, double *y)
{
    view_scroll_offset(v, index, x, y);
    const ViewScroll *s = (index < v->count) ? v->nodes[index].scroll : NULL;
    if (s && s->physics) {
        *x += s->physics->overscroll_x;
        *y += s->physics->overscroll_y;
    }
}

bool view_scroll_allows_bounce(const AsterView *v, uint32_t index, unsigned axis)
{
    if (index >= v->count) return false;
    const CssComputed *style = view_scrollport_style(v, index);
    if (!style) return true;
    CssProperty prop = axis ? CSS_OVERSCROLL_BEHAVIOR_Y : CSS_OVERSCROLL_BEHAVIOR_X;
    return !css_computed_keyword(style, prop, "none");
}

static void scroll_limits(const AsterView *v, uint32_t index, unsigned axis, double *out_min, double *out_max)
{
    AsterRect port = view_padding_rect(&v->nodes[index]);
    AsterRect area;
    if (!view_scroll_area(v, index, &area)) {
        *out_min = 0.0;
        *out_max = 0.0;
        return;
    }
    double min_v = axis ? (area.y - port.y) : (area.x - port.x);
    double extent_v = axis ? area.height : area.width;
    double port_v = axis ? port.height : port.width;
    double max_v = min_v + fmax(0.0, extent_v - port_v);
    *out_min = min_v;
    *out_max = max_v;
}

static ViewScroll *ensure_scroll_record(AsterView *v, uint32_t index)
{
    ViewNode *n = &v->nodes[index];
    if (n->scroll) return n->scroll;
    ViewScroll *s = aster_allocate(v->owner, sizeof(*s));
    if (!s) return NULL;
    if (aster_node_retain(n->node) != ASTER_OK) {
        aster_free(v->owner, s);
        return NULL;
    }
    *s = (ViewScroll){ .node = n->node };
    s->next = v->scrolls;
    v->scrolls = s;
    n->scroll = s;
    return s;
}

AsterStatus view_scroll_overscroll_pull(AsterView *v, uint32_t index, unsigned axis, double delta)
{
    if (index >= v->count || !view_scroll_allows_bounce(v, index, axis)) return ASTER_OK;
    ViewScroll *s = ensure_scroll_record(v, index);
    if (!s) return ASTER_NOMEM;
    ViewScrollPhysics *p = ensure_physics(v, s);
    if (!p) return ASTER_NOMEM;
    p->mode = VIEW_SCROLL_PHYS_IDLE;
    p->vel_x = 0.0;
    p->vel_y = 0.0;
    p->over_vel_x = 0.0;
    p->over_vel_y = 0.0;
    AsterRect port = view_padding_rect(&v->nodes[index]);
    double dim = axis ? fmax(port.height, 120.0) : fmax(port.width, 120.0);
    if (axis) {
        p->pull_y += delta;
        p->overscroll_y = view_scroll_rubber_band(p->pull_y, dim);
    } else {
        p->pull_x += delta;
        p->overscroll_x = view_scroll_rubber_band(p->pull_x, dim);
    }
    return view_paint_scroll(v, index);
}

static unsigned snap_type_axis(const CssComputed *style, unsigned *out_strict)
{
    *out_strict = CSS_SNAP_STRICT_PROXIMITY;
    if (!style || !style->sparse) return CSS_SNAP_AXIS_NONE;
    const CssComputedValue *v = css_sparse_value(style, CSS_SCROLL_SNAP_TYPE);
    if (!v || v->kind != CSS_COMPUTED_KEYWORD || !v->modifier) return CSS_SNAP_AXIS_NONE;
    *out_strict = (v->modifier >> 4) & 0xFu;
    return v->modifier & 0xFu;
}

static unsigned snap_align_for_axis(const CssComputed *style, unsigned axis)
{
    if (!style || !style->sparse) return CSS_SNAP_ALIGN_NONE;
    const CssComputedValue *v = css_sparse_value(style, CSS_SCROLL_SNAP_ALIGN);
    if (!v || v->kind != CSS_COMPUTED_KEYWORD || !v->modifier) return CSS_SNAP_ALIGN_NONE;
    /* In horizontal-tb, block = Y (low nibble), inline = X (high nibble). */
    return axis ? (v->modifier & 0xFu) : ((v->modifier >> 4) & 0xFu);
}

static bool snap_stop_always(const CssComputed *style)
{
    if (!style || !style->sparse) return false;
    const CssComputedValue *v = css_sparse_value(style, CSS_SCROLL_SNAP_STOP);
    return v && v->kind == CSS_COMPUTED_KEYWORD && v->keyword == 1u; /* "always" */
}

bool view_scroll_snap_resolve(const AsterView *v, uint32_t index, unsigned axis,
                              double start_pos, double projected_pos, double *out_target)
{
    if (index >= v->count || !out_target) return false;
    const CssComputed *cstyle = view_scrollport_style(v, index);
    unsigned strict = CSS_SNAP_STRICT_PROXIMITY;
    unsigned stype = snap_type_axis(cstyle, &strict);
    if (stype == CSS_SNAP_AXIS_NONE) return false;
    bool match_axis = (stype == CSS_SNAP_AXIS_BOTH) ||
                      (axis == 0 && (stype == CSS_SNAP_AXIS_X || stype == CSS_SNAP_AXIS_INLINE)) ||
                      (axis == 1 && (stype == CSS_SNAP_AXIS_Y || stype == CSS_SNAP_AXIS_BLOCK));
    if (!match_axis) return false;

    double min_lim = 0.0, max_lim = 0.0;
    scroll_limits(v, index, axis, &min_lim, &max_lim);
    if (max_lim <= min_lim + 0.5) return false;

    AsterRect port = view_padding_rect(&v->nodes[index]);
    double pad[4] = {0};
    view_scroll_edges(cstyle, CSS_SCROLL_PADDING_TOP, port.width, port.height, pad);
    double port_start = axis ? (port.y + pad[VIEW_TOP]) : (port.x + pad[VIEW_LEFT]);
    double port_size = axis ? fmax(1.0, port.height - pad[VIEW_TOP] - pad[VIEW_BOTTOM])
                            : fmax(1.0, port.width - pad[VIEW_LEFT] - pad[VIEW_RIGHT]);

    double best = projected_pos;
    double best_dist = 1e30;
    bool found = false;

    /* Also track earliest scroll-snap-stop: always candidate strictly along travel direction. */
    double dir = projected_pos - start_pos;
    double stop_cand = 0.0;
    double stop_dist = 1e30;
    bool has_stop = false;

    uint32_t end = v->nodes[index].subtree_end;
    if (end > v->count) end = (uint32_t)v->count;
    for (uint32_t i = index + 1; i < end; ++i) {
        const ViewNode *cn = &v->nodes[i];
        if (!cn->style || !cn->has_bounds || cn->kind == VIEW_TEXT) continue;
        unsigned align = snap_align_for_axis(cn->style, axis);
        if (align == CSS_SNAP_ALIGN_NONE) continue;

        double m[4] = {0};
        view_scroll_edges(cn->style, CSS_SCROLL_MARGIN_TOP, port.width, port.height, m);
        double bw = view_box_border_width(&cn->box), bh = view_box_border_height(&cn->box);
        double c_start = axis ? (cn->y - m[VIEW_TOP]) : (cn->x - m[VIEW_LEFT]);
        double c_size = axis ? (bh + m[VIEW_TOP] + m[VIEW_BOTTOM])
                             : (bw + m[VIEW_LEFT] + m[VIEW_RIGHT]);

        double cand = 0.0;
        if (align == CSS_SNAP_ALIGN_START)
            cand = c_start - port_start;
        else if (align == CSS_SNAP_ALIGN_END)
            cand = (c_start + c_size) - (port_start + port_size);
        else /* CSS_SNAP_ALIGN_CENTER */
            cand = (c_start + 0.5 * c_size) - (port_start + 0.5 * port_size);

        if (cand < min_lim) cand = min_lim;
        if (cand > max_lim) cand = max_lim;

        double d = fabs(cand - projected_pos);
        if (d < best_dist) {
            best_dist = d;
            best = cand;
            found = true;
        }
        if (snap_stop_always(cn->style) && fabs(dir) > 2.0) {
            double step = cand - start_pos;
            if ((dir > 0.0 && step > 2.0 && cand < projected_pos) ||
                (dir < 0.0 && step < -2.0 && cand > projected_pos)) {
                double sd = fabs(step);
                if (sd < stop_dist) {
                    stop_dist = sd;
                    stop_cand = cand;
                    has_stop = true;
                }
            }
        }
    }

    if (!found) return false;
    if (has_stop) {
        *out_target = stop_cand;
        return true;
    }
    if (strict == CSS_SNAP_STRICT_PROXIMITY && best_dist > port_size * 0.30)
        return false;
    *out_target = best;
    return true;
}

AsterStatus view_scroll_pan_release(AsterView *v, uint32_t index, unsigned axis,
                                    double vel_x, double vel_y, bool *started_physics)
{
    *started_physics = false;
    if (index >= v->count) return ASTER_OK;
    ViewScroll *s = v->nodes[index].scroll;
    double cur_x = 0.0, cur_y = 0.0;
    view_scroll_offset(v, index, &cur_x, &cur_y);

    /* Case 1: Released while rubber-band overscrolled -> spring bounce-back. */
    if (s && s->physics && (fabs(s->physics->overscroll_x) > 0.25 || fabs(s->physics->overscroll_y) > 0.25)) {
        ViewScrollPhysics *p = s->physics;
        p->mode = VIEW_SCROLL_PHYS_SPRING;
        p->last_ns = aster_render_now_ns(v->owner);
        p->pull_x = 0.0;
        p->pull_y = 0.0;
        p->target_x = cur_x;
        p->target_y = cur_y;
        p->has_snap_target = false;
        p->vel_x = 0.0;
        p->vel_y = 0.0;
        p->gesture_end = true;
        *started_physics = true;
        if (v->owner->config.platform.wake) v->owner->config.platform.wake(v->owner->config.platform.context);
        return ASTER_OK;
    }

    /* Restrict velocity to active pan axis (natural touch scrolling). */
    if (axis == 0) vel_y = 0.0;
    else vel_x = 0.0;

    double speed = hypot(vel_x, vel_y);
    bool fling = speed >= 60.0;

    /* Check scroll-snap target for projected landing (or current resting point). */
    double proj_x = fling ? view_scroll_fling_project(cur_x, vel_x) : cur_x;
    double proj_y = fling ? view_scroll_fling_project(cur_y, vel_y) : cur_y;
    double snap_x = cur_x, snap_y = cur_y;
    bool has_snap_x = view_scroll_snap_resolve(v, index, 0, cur_x, proj_x, &snap_x);
    bool has_snap_y = view_scroll_snap_resolve(v, index, 1, cur_y, proj_y, &snap_y);
    bool need_snap = (has_snap_x && fabs(snap_x - cur_x) > 0.5) ||
                     (has_snap_y && fabs(snap_y - cur_y) > 0.5);

    if (!fling && !need_snap) return ASTER_OK;

    if (!s) s = ensure_scroll_record(v, index);
    if (!s) return ASTER_NOMEM;
    ViewScrollPhysics *p = ensure_physics(v, s);
    if (!p) return ASTER_NOMEM;

    p->last_ns = aster_render_now_ns(v->owner);
    p->gesture_end = true;
    if (has_snap_x || has_snap_y) {
        p->mode = VIEW_SCROLL_PHYS_SPRING;
        p->target_x = has_snap_x ? snap_x : cur_x;
        p->target_y = has_snap_y ? snap_y : cur_y;
        p->vel_x = fling ? vel_x : 0.0;
        p->vel_y = fling ? vel_y : 0.0;
        p->has_snap_target = true;
    } else {
        p->mode = VIEW_SCROLL_PHYS_FLING;
        p->vel_x = vel_x;
        p->vel_y = vel_y;
        p->has_snap_target = false;
    }
    *started_physics = true;
    if (v->owner->config.platform.wake) v->owner->config.platform.wake(v->owner->config.platform.context);
    return ASTER_OK;
}

AsterStatus view_scroll_wheel_snap_arm(AsterView *v, uint32_t index, unsigned axis, double delta)
{
    if (index >= v->count) return ASTER_OK;
    const CssComputed *cstyle = view_scrollport_style(v, index);
    unsigned strict = CSS_SNAP_STRICT_PROXIMITY;
    unsigned stype = snap_type_axis(cstyle, &strict);
    if (stype == CSS_SNAP_AXIS_NONE) return ASTER_OK;
    bool match = (stype == CSS_SNAP_AXIS_BOTH) ||
                 (axis == 0 && (stype == CSS_SNAP_AXIS_X || stype == CSS_SNAP_AXIS_INLINE)) ||
                 (axis == 1 && (stype == CSS_SNAP_AXIS_Y || stype == CSS_SNAP_AXIS_BLOCK));
    if (!match) return ASTER_OK;
    ViewScroll *s = ensure_scroll_record(v, index);
    if (!s) return ASTER_NOMEM;
    ViewScrollPhysics *p = ensure_physics(v, s);
    if (!p) return ASTER_NOMEM;
    uint64_t now = aster_render_now_ns(v->owner);
    /* Don't let tiny stray momentum ticks cancel an already-running snap spring. */
    if (p->mode == VIEW_SCROLL_PHYS_SPRING && p->has_snap_target && fabs(delta) < 3.0)
        return ASTER_OK;
    if (!p->snap_due_ns || !p->wheel_last_ns || now > p->wheel_last_ns + UINT64_C(220000000)) {
        p->wheel_start_x = s->x - (axis == 0 ? delta : 0.0);
        p->wheel_start_y = s->y - (axis == 1 ? delta : 0.0);
        p->wheel_vel_x = 0.0;
        p->wheel_vel_y = 0.0;
        p->wheel_peak_vel_x = 0.0;
        p->wheel_peak_vel_y = 0.0;
    }
    double dt_s = (p->wheel_last_ns && now > p->wheel_last_ns)
        ? fmax(0.008, fmin(0.12, (double)(now - p->wheel_last_ns) / 1e9))
        : 0.016;
    double inst_v = delta / dt_s;
    if (axis == 0) {
        p->wheel_vel_x = p->wheel_vel_x * 0.45 + inst_v * 0.55;
        if (fabs(inst_v) > fabs(p->wheel_peak_vel_x)) p->wheel_peak_vel_x = inst_v;
    } else {
        p->wheel_vel_y = p->wheel_vel_y * 0.45 + inst_v * 0.55;
        if (fabs(inst_v) > fabs(p->wheel_peak_vel_y)) p->wheel_peak_vel_y = inst_v;
    }
    p->wheel_last_ns = now;
    p->snap_due_ns = now + UINT64_C(90000000);
    p->snap_axis_mask |= (uint8_t)(1u << (axis ? 1u : 0u));
    if (v->owner->config.platform.wake) v->owner->config.platform.wake(v->owner->config.platform.context);
    return ASTER_OK;
}

uint64_t view_scroll_physics_delay(const AsterView *v, const ViewScroll *s, uint64_t now)
{
    if (!v || !s || !s->physics) return UINT64_MAX;
    uint64_t frame_delay = aster_view_frame_delay_ns(v->owner);
    if (frame_delay == UINT64_MAX) return UINT64_MAX;
    const ViewScrollPhysics *p = s->physics;
    if (p->mode != VIEW_SCROLL_PHYS_IDLE ||
        fabs(p->overscroll_x) > 0.1 || fabs(p->overscroll_y) > 0.1)
        return frame_delay;
    for (size_t i = 0; i < p->trail_count; ++i) {
        if (fabs(p->trails[i].offset_x) > 0.1 || fabs(p->trails[i].offset_y) > 0.1 ||
            fabs(p->trails[i].vel_x) > 1.0 || fabs(p->trails[i].vel_y) > 1.0)
            return frame_delay;
    }
    if (p->snap_due_ns) {
        return now >= p->snap_due_ns ? 0u : (p->snap_due_ns - now);
    }
    return UINT64_MAX;
}

static void refresh_trails_impulse(AsterView *v, uint32_t container_idx, ViewScroll *s, double dx, double dy)
{
    const ViewNode *cn = &v->nodes[container_idx];
    if (!cn->style || !cn->style->aster.scroll_trailing) return;
    if (fabs(dx) < 1e-4 && fabs(dy) < 1e-4) return;
    ViewScrollPhysics *p = ensure_physics(v, s);
    if (!p) return;

    /* Collect up to 64 direct element children as trailing spring items. */
    uint32_t kids[64];
    size_t count = 0;
    for (uint32_t c = cn->first; c != UINT32_MAX && count < 64; c = v->nodes[c].next) {
        if (v->nodes[c].kind == VIEW_TEXT || !v->nodes[c].has_bounds) continue;
        kids[count++] = c;
    }
    if (!count) return;

    if (count > p->trail_cap) {
        ViewTrailItem *arr = aster_allocate(v->owner, count * sizeof(*arr));
        if (!arr) return;
        memset(arr, 0, count * sizeof(*arr));
        if (p->trails) {
            size_t copy = p->trail_count < count ? p->trail_count : count;
            memcpy(arr, p->trails, copy * sizeof(*arr));
            aster_free(v->owner, p->trails);
        }
        p->trails = arr;
        p->trail_cap = count;
    }
    if (p->trail_count != count) {
        for (size_t i = p->trail_count; i < count; ++i)
            p->trails[i] = (ViewTrailItem){ .node_index = kids[i] };
        p->trail_count = count;
    }

    double strength = cn->style->aster.scroll_trailing == 3 ? 0.55
                    : cn->style->aster.scroll_trailing == 2 ? 0.22 : 0.36;
    /* Leading edge depends on scroll direction so items behind the lead lag gracefully. */
    bool forward = (fabs(dy) >= fabs(dx)) ? (dy > 0.0) : (dx > 0.0);
    for (size_t i = 0; i < count; ++i) {
        p->trails[i].node_index = kids[i];
        size_t rank = forward ? i : (count - 1 - i);
        double lag = strength * fmin(1.8, 0.18 + 0.14 * (double)rank);
        p->trails[i].offset_x += dx * lag;
        p->trails[i].offset_y += dy * lag;
        /* Clamp max lag so fast jumps never overlap cards excessively. */
        if (p->trails[i].offset_x > 48.0) p->trails[i].offset_x = 48.0;
        if (p->trails[i].offset_x < -48.0) p->trails[i].offset_x = -48.0;
        if (p->trails[i].offset_y > 48.0) p->trails[i].offset_y = 48.0;
        if (p->trails[i].offset_y < -48.0) p->trails[i].offset_y = -48.0;
    }
    p->last_ns = aster_render_now_ns(v->owner);
    if (v->owner->config.platform.wake) v->owner->config.platform.wake(v->owner->config.platform.context);
}

AsterStatus view_scroll_physics_on_scroll(AsterView *v, uint32_t index, double new_x, double new_y)
{
    if (index >= v->count) return ASTER_OK;
    ViewScroll *s = v->nodes[index].scroll;
    if (!s) return ASTER_OK;
    if (!v->nodes[index].style || !v->nodes[index].style->aster.scroll_trailing) return ASTER_OK;
    ViewScrollPhysics *p = ensure_physics(v, s);
    if (!p) return ASTER_NOMEM;
    if (!p->trailing_init) {
        p->prev_scroll_x = new_x;
        p->prev_scroll_y = new_y;
        p->trailing_init = true;
        return ASTER_OK;
    }
    double dx = new_x - p->prev_scroll_x;
    double dy = new_y - p->prev_scroll_y;
    p->prev_scroll_x = new_x;
    p->prev_scroll_y = new_y;
    refresh_trails_impulse(v, index, s, dx, dy);
    return ASTER_OK;
}

static uint32_t find_scroll_index(const AsterView *v, const AsterNode *node)
{
    if (!node || node == v->document->root) return 0;
    for (uint32_t i = 1; i < v->count; ++i)
        if (view_node_real(&v->nodes[i]) && v->nodes[i].node == node) return i;
    return UINT32_MAX;
}

AsterStatus view_scroll_physics_advance(AsterView *v)
{
    uint64_t now = aster_render_now_ns(v->owner);
    for (ViewScroll *s = v->scrolls, *next; s; s = next) {
        next = s->next;
        ViewScrollPhysics *p = s->physics;
        if (!p || !view_scroll_physics_active(s)) continue;
        uint32_t idx = find_scroll_index(v, s->node);
        if (idx == UINT32_MAX) {
            p->mode = VIEW_SCROLL_PHYS_IDLE;
            p->overscroll_x = p->overscroll_y = 0.0;
            continue;
        }
        if (p->mode == VIEW_SCROLL_PHYS_IDLE && p->snap_due_ns && now >= p->snap_due_ns) {
            p->snap_due_ns = 0;
            p->wheel_last_ns = 0;
            uint8_t mask = p->snap_axis_mask;
            p->snap_axis_mask = 0;
            AsterRect port = view_padding_rect(&v->nodes[idx]);
            double sx = s->x, sy = s->y;
            bool need = false;
            if (mask & 1u) {
                double travel = s->x - p->wheel_start_x;
                double v_eff = fabs(p->wheel_peak_vel_x) > fabs(p->wheel_vel_x) ? p->wheel_peak_vel_x : p->wheel_vel_x;
                double lead = fmax(-port.width * 0.60, fmin(port.width * 0.60, v_eff * 0.25));
                if (fabs(travel) > 14.0 && fabs(lead) < port.width * 0.40)
                    lead = (travel > 0.0 ? 1.0 : -1.0) * fmax(fabs(lead), port.width * 0.40);
                if (view_scroll_snap_resolve(v, idx, 0, p->wheel_start_x, s->x + lead, &sx) && fabs(sx - s->x) > 0.5)
                    need = true;
            }
            if (mask & 2u) {
                double travel = s->y - p->wheel_start_y;
                double v_eff = fabs(p->wheel_peak_vel_y) > fabs(p->wheel_vel_y) ? p->wheel_peak_vel_y : p->wheel_vel_y;
                double lead = fmax(-port.height * 0.60, fmin(port.height * 0.60, v_eff * 0.25));
                if (fabs(travel) > 14.0 && fabs(lead) < port.height * 0.40)
                    lead = (travel > 0.0 ? 1.0 : -1.0) * fmax(fabs(lead), port.height * 0.40);
                if (view_scroll_snap_resolve(v, idx, 1, p->wheel_start_y, s->y + lead, &sy) && fabs(sy - s->y) > 0.5)
                    need = true;
            }
            p->wheel_vel_x = p->wheel_vel_y = 0.0;
            p->wheel_peak_vel_x = p->wheel_peak_vel_y = 0.0;
            if (need) {
                p->mode = VIEW_SCROLL_PHYS_SPRING;
                p->target_x = sx;
                p->target_y = sy;
                p->vel_x = p->vel_y = 0.0;
                p->has_snap_target = true;
                p->gesture_end = true;
                p->last_ns = now;
            }
        }
        double dt_s = (p->last_ns && now > p->last_ns) ? (double)(now - p->last_ns) / 1e9 : 0.016;
        if (dt_s > 0.05) dt_s = 0.05;
        if (dt_s < 0.001) dt_s = 0.001;
        p->last_ns = now;
        double dt_ms = dt_s * 1000.0;

        double min_x = 0.0, max_x = 0.0, min_y = 0.0, max_y = 0.0;
        scroll_limits(v, idx, 0, &min_x, &max_x);
        scroll_limits(v, idx, 1, &min_y, &max_y);

        bool visual_changed = false;
        bool logical_changed = false;
        double nx = s->x, ny = s->y;

        if (p->mode == VIEW_SCROLL_PHYS_FLING) {
            view_scroll_fling_step(&nx, &p->vel_x, dt_ms);
            view_scroll_fling_step(&ny, &p->vel_y, dt_ms);

            /* Check boundary impact -> transition to rubber-band bounce. */
            bool hit_bound = false;
            if (nx < min_x) {
                nx = min_x;
                if (view_scroll_allows_bounce(v, idx, 0) && fabs(p->vel_x) > 40.0) {
                    p->over_vel_x = p->vel_x * 0.28;
                    hit_bound = true;
                }
                p->vel_x = 0.0;
            } else if (nx > max_x) {
                nx = max_x;
                if (view_scroll_allows_bounce(v, idx, 0) && fabs(p->vel_x) > 40.0) {
                    p->over_vel_x = p->vel_x * 0.28;
                    hit_bound = true;
                }
                p->vel_x = 0.0;
            }
            if (ny < min_y) {
                ny = min_y;
                if (view_scroll_allows_bounce(v, idx, 1) && fabs(p->vel_y) > 40.0) {
                    p->over_vel_y = p->vel_y * 0.28;
                    hit_bound = true;
                }
                p->vel_y = 0.0;
            } else if (ny > max_y) {
                ny = max_y;
                if (view_scroll_allows_bounce(v, idx, 1) && fabs(p->vel_y) > 40.0) {
                    p->over_vel_y = p->vel_y * 0.28;
                    hit_bound = true;
                }
                p->vel_y = 0.0;
            }

            if (nx != s->x || ny != s->y) logical_changed = true;
            if (hit_bound) {
                p->mode = VIEW_SCROLL_PHYS_SPRING;
                p->target_x = nx;
                p->target_y = ny;
                p->has_snap_target = false;
                visual_changed = true;
            } else if (hypot(p->vel_x, p->vel_y) < FLING_STOP_VEL_PX_S) {
                p->vel_x = 0.0;
                p->vel_y = 0.0;
                p->mode = VIEW_SCROLL_PHYS_IDLE;
            }
        } else if (p->mode == VIEW_SCROLL_PHYS_SPRING) {
            if (p->has_snap_target) {
                view_scroll_spring_step(&nx, &p->vel_x, p->target_x, SPRING_SNAP_K, SPRING_SNAP_C, dt_s);
                view_scroll_spring_step(&ny, &p->vel_y, p->target_y, SPRING_SNAP_K, SPRING_SNAP_C, dt_s);
                if (nx < min_x) nx = min_x;
                if (nx > max_x) nx = max_x;
                if (ny < min_y) ny = min_y;
                if (ny > max_y) ny = max_y;
                if (fabs(nx - p->target_x) < 0.25 && fabs(p->vel_x) < 4.0 &&
                    fabs(ny - p->target_y) < 0.25 && fabs(p->vel_y) < 4.0) {
                    nx = p->target_x;
                    ny = p->target_y;
                    p->vel_x = p->vel_y = 0.0;
                    p->has_snap_target = false;
                    p->mode = VIEW_SCROLL_PHYS_IDLE;
                }
                if (nx != s->x || ny != s->y) logical_changed = true;
            } else {
                /* Rubber-band bounce-back on overscroll_x / overscroll_y. */
                view_scroll_spring_step(&p->overscroll_x, &p->over_vel_x, 0.0, SPRING_BOUNCE_K, SPRING_BOUNCE_C, dt_s);
                view_scroll_spring_step(&p->overscroll_y, &p->over_vel_y, 0.0, SPRING_BOUNCE_K, SPRING_BOUNCE_C, dt_s);
                visual_changed = true;
                if (fabs(p->overscroll_x) < 0.2 && fabs(p->over_vel_x) < 3.0 &&
                    fabs(p->overscroll_y) < 0.2 && fabs(p->over_vel_y) < 3.0) {
                    p->overscroll_x = p->overscroll_y = 0.0;
                    p->over_vel_x = p->over_vel_y = 0.0;
                    p->mode = VIEW_SCROLL_PHYS_IDLE;
                }
            }
        }

        /* Integrate --aster-scroll-trailing per-child springs. */
        bool trail_moved = false;
        if (p->trail_count && v->nodes[idx].style && v->nodes[idx].style->aster.scroll_trailing) {
            double k = v->nodes[idx].style->aster.trailing_stiffness > 0.0f
                ? (double)v->nodes[idx].style->aster.trailing_stiffness : 180.0;
            double c = v->nodes[idx].style->aster.trailing_damping > 0.0f
                ? (double)v->nodes[idx].style->aster.trailing_damping : 22.0;
            for (size_t i = 0; i < p->trail_count; ++i) {
                ViewTrailItem *ti = &p->trails[i];
                if (fabs(ti->offset_x) < 0.1 && fabs(ti->offset_y) < 0.1 &&
                    fabs(ti->vel_x) < 1.0 && fabs(ti->vel_y) < 1.0) {
                    ti->offset_x = ti->offset_y = ti->vel_x = ti->vel_y = 0.0;
                    continue;
                }
                view_scroll_spring_step(&ti->offset_x, &ti->vel_x, 0.0, k, c, dt_s);
                view_scroll_spring_step(&ti->offset_y, &ti->vel_y, 0.0, k, c, dt_s);
                if (fabs(ti->offset_x) < 0.15 && fabs(ti->vel_x) < 2.0) { ti->offset_x = 0.0; ti->vel_x = 0.0; }
                if (fabs(ti->offset_y) < 0.15 && fabs(ti->vel_y) < 2.0) { ti->offset_y = 0.0; ti->vel_y = 0.0; }
                trail_moved = true;
            }
        }

        bool settled = (p->mode == VIEW_SCROLL_PHYS_IDLE &&
                        fabs(p->overscroll_x) < 0.1 && fabs(p->overscroll_y) < 0.1);
        if (logical_changed) {
            double old_x = s->x, old_y = s->y;
            s->x = nx;
            s->y = ny;
            view_node_assign(&s->anchor, NULL);
            AsterStatus st = view_scroll_queue(v, s->node, true, settled && p->gesture_end);
            if (st != ASTER_OK) return st;
            if (settled && p->gesture_end) p->gesture_end = false;
            if (v->nodes[idx].style && v->nodes[idx].style->aster.scroll_trailing) {
                p->prev_scroll_x = nx;
                p->prev_scroll_y = ny;
                p->trailing_init = true;
                refresh_trails_impulse(v, idx, s, nx - old_x, ny - old_y);
            }
            view_window_scrolled(v, idx);
            st = view_paint_scroll(v, idx);
            if (st != ASTER_OK) return st;
        } else if (visual_changed || trail_moved) {
            if (settled && p->gesture_end) {
                p->gesture_end = false;
                AsterStatus st = view_scroll_queue(v, s->node, false, true);
                if (st != ASTER_OK) return st;
            }
            AsterStatus st = view_paint_scroll(v, idx);
            if (st != ASTER_OK) return st;
        } else if (settled && p->gesture_end) {
            p->gesture_end = false;
            AsterStatus st = view_scroll_queue(v, s->node, false, true);
            if (st != ASTER_OK) return st;
        }
    }
    return ASTER_OK;
}

bool view_scroll_trailing_offset(const AsterView *v, uint32_t node_index, double *dx, double *dy)
{
    *dx = 0.0;
    *dy = 0.0;
    if (node_index >= v->count) return false;
    uint32_t parent = v->nodes[node_index].parent;
    if (parent == UINT32_MAX || parent >= v->count) return false;
    const ViewScroll *s = v->nodes[parent].scroll;
    if (!s || !s->physics || !s->physics->trail_count) return false;
    const ViewScrollPhysics *p = s->physics;
    for (size_t i = 0; i < p->trail_count; ++i) {
        if (p->trails[i].node_index == node_index) {
            *dx = p->trails[i].offset_x;
            *dy = p->trails[i].offset_y;
            return fabs(*dx) > 0.05 || fabs(*dy) > 0.05;
        }
    }
    return false;
}

bool view_scroll_effect_eval(const AsterView *v, uint32_t node_index,
                             CssAffine *out_extra, double *out_opacity)
{
    *out_extra = CSS_AFFINE_IDENTITY;
    *out_opacity = 1.0;
    if (node_index >= v->count) return false;
    const ViewNode *n = &v->nodes[node_index];
    if (!n->style || !n->style->aster.scroll_effect) return false;

    /* Find nearest scrollable ancestor (or root viewport 0). */
    uint32_t sc = 0;
    for (uint32_t p = n->parent; p != UINT32_MAX; p = v->nodes[p].parent) {
        if (view_user_scrollable(v, p, 1) || view_user_scrollable(v, p, 0)) {
            sc = p;
            break;
        }
        if (p == 0) break;
    }
    double sx = 0.0, sy = 0.0;
    view_scroll_visual_offset(v, sc, &sx, &sy);
    AsterRect port = view_padding_rect(&v->nodes[sc]);
    double bw = view_box_border_width(&n->box), bh = view_box_border_height(&n->box);
    double cx = n->x + 0.5 * bw, cy = n->y + 0.5 * bh;

    double factor = (double)n->style->aster.scroll_effect_factor;
    switch ((CssAsterScrollEffect)n->style->aster.scroll_effect) {
    case ASTER_SCROLL_EFFECT_PARALLAX: {
        double rel = (n->y - sy) - port.y;
        double shift = rel * factor;
        *out_extra = (CssAffine){ 1.0, 0.0, 0.0, 1.0, 0.0, shift };
        return true;
    }
    case ASTER_SCROLL_EFFECT_FADE_IN: {
        double vis_top = (n->y - sy) - port.y;
        double span = fmax(1.0, port.height * 0.65);
        double p = fmax(0.0, fmin(1.0, (port.height - vis_top) / span));
        double ease = 1.0 - (1.0 - p) * (1.0 - p);
        *out_opacity = fmax(0.05, fmin(1.0, 0.1 + 0.9 * ease * factor));
        return true;
    }
    case ASTER_SCROLL_EFFECT_SCALE_IN: {
        double vis_top = (n->y - sy) - port.y;
        double span = fmax(1.0, port.height * 0.65);
        double p = fmax(0.0, fmin(1.0, (port.height - vis_top) / span));
        double ease = 1.0 - (1.0 - p) * (1.0 - p);
        double s = factor + (1.0 - factor) * ease;
        *out_extra = (CssAffine){ s, 0.0, 0.0, s, cx * (1.0 - s), cy * (1.0 - s) };
        return true;
    }
    case ASTER_SCROLL_EFFECT_SHRINK: {
        double span = fmax(1.0, bh * 1.5);
        double p = fmax(0.0, fmin(1.0, sy / span));
        double s = 1.0 - (1.0 - factor) * p;
        *out_extra = (CssAffine){ s, 0.0, 0.0, s, cx * (1.0 - s), n->y * (1.0 - s) };
        return true;
    }
    default:
        return false;
    }
}
