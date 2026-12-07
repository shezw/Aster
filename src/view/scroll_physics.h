/* Aster | A S T E R | 2026-12-07
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 * Compositor-only scroll physics: touch fling momentum, rubber-band overscroll
 * bounce, CSS scroll-snap resolution, scroll trailing springs, and scroll-driven
 * compositor motion. Zero layout/reflow during animation frames. */
#ifndef ASTER_VIEW_SCROLL_PHYSICS_H
#define ASTER_VIEW_SCROLL_PHYSICS_H
#include "view_internal.h"

typedef enum {
    VIEW_SCROLL_PHYS_IDLE = 0,
    VIEW_SCROLL_PHYS_FLING = 1,
    VIEW_SCROLL_PHYS_SPRING = 2
} ViewScrollPhysMode;

typedef struct {
    uint32_t node_index;
    double offset_x, offset_y;
    double vel_x, vel_y;
} ViewTrailItem;

typedef struct ViewScrollPhysics {
    ViewScrollPhysMode mode;
    uint64_t last_ns;
    double vel_x, vel_y;
    double overscroll_x, overscroll_y;
    double over_vel_x, over_vel_y;
    double pull_x, pull_y;
    double target_x, target_y;
    bool has_snap_target;
    bool gesture_end;
    uint64_t snap_due_ns;      /* Debounced wheel scroll-snap settle timestamp */
    uint8_t snap_axis_mask;    /* Bit 0 = X, Bit 1 = Y */
    double wheel_start_x, wheel_start_y;
    double wheel_vel_x, wheel_vel_y;
    double wheel_peak_vel_x, wheel_peak_vel_y;
    uint64_t wheel_last_ns;
    double prev_scroll_x, prev_scroll_y;
    bool trailing_init;
    ViewTrailItem *trails;
    size_t trail_count, trail_cap;
} ViewScrollPhysics;

/* Pure math helpers (also unit-tested directly). */
double view_scroll_rubber_band(double pull, double dim);
void view_scroll_spring_step(double *pos, double *vel, double target,
                             double stiffness, double damping, double dt_s);
void view_scroll_fling_step(double *pos, double *vel, double dt_ms);
double view_scroll_fling_project(double pos, double vel);

/* Lifecycle & state queries. */
void view_scroll_physics_free(AsterView *v, ViewScroll *s);
bool view_scroll_physics_active(const ViewScroll *s);
void view_scroll_visual_offset(const AsterView *v, uint32_t index, double *x, double *y);

/* Pan / wheel / frame hooks. */
bool view_scroll_allows_bounce(const AsterView *v, uint32_t index, unsigned axis);
AsterStatus view_scroll_overscroll_pull(AsterView *v, uint32_t index, unsigned axis, double delta);
AsterStatus view_scroll_pan_release(AsterView *v, uint32_t index, unsigned axis,
                                    double vel_x, double vel_y, bool *started_physics);
AsterStatus view_scroll_wheel_snap_arm(AsterView *v, uint32_t index, unsigned axis, double delta);
uint64_t view_scroll_physics_delay(const AsterView *v, const ViewScroll *s, uint64_t now);
AsterStatus view_scroll_physics_on_scroll(AsterView *v, uint32_t index, double new_x, double new_y);
AsterStatus view_scroll_physics_advance(AsterView *v);

/* Scroll-snap target resolver. */
bool view_scroll_snap_resolve(const AsterView *v, uint32_t index, unsigned axis,
                              double start_pos, double projected_pos, double *out_target);

/* Per-child compositor offsets for --aster-scroll-trailing and --aster-scroll-effect. */
bool view_scroll_trailing_offset(const AsterView *v, uint32_t node_index, double *dx, double *dy);
bool view_scroll_effect_eval(const AsterView *v, uint32_t node_index,
                             CssAffine *out_extra, double *out_opacity);

#endif
