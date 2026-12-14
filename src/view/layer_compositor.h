/* Aster | Core Layer Compositor (Phase 1) | 2026-12-02
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_LAYER_COMPOSITOR_H
#define ASTER_VIEW_LAYER_COMPOSITOR_H
#include "aster/view.h"

typedef struct AsterView AsterView;
typedef struct ViewCompositor ViewCompositor;
typedef struct ViewLayerCompState ViewLayerCompState;

typedef enum {
    VIEW_LAYER_CONTENT = 0,        /* Tight-bbox backed surface (HW/CPU). */
    VIEW_LAYER_SOLID_COLOR = 1,    /* Zero-byte solid/translucent color quad. */
    VIEW_LAYER_DIRECT_TEXTURE = 2, /* Zero-copy existing AsterImage surface. */
    VIEW_LAYER_SCROLL_WINDOW = 3   /* Viewport-backed strip-shift scroll surface. */
} ViewLayerKind;

/* Forward-compatible 4x4 transform matrix (row-major); 2D populates affine terms. */
typedef struct {
    float m[16];
    bool is_2d;
} ViewLayerMatrix;

typedef struct {
    uint32_t layer_count;
    uint32_t solid_layers;
    uint32_t direct_layers;
    uint32_t scroll_window_layers;
    uint32_t scroll_window_hits;
    uint32_t scroll_window_strips;
    uint32_t policy_forced_layers;
    uint32_t policy_blocked_layers;
    uint32_t surface_hits;
    uint32_t surface_renders;
    uint32_t fast_base_snapshots;
    uint32_t occluded_skips;
    size_t live_bytes;
} ViewLayerCompTelemetry;

/* Attempt to render the requested region via the multi-layer compositor.
 * Sets *handled = true if the compositor rendered the frame; sets *handled = false
 * to fall back seamlessly to the single-target retained scene renderer. */
AsterStatus view_layer_comp_render(AsterView *v, AsterPixelRect region, bool *handled);

/* Called right before aster_graphics_clear_scene so persistent layer surfaces
 * survive scene rebuilds (preserving BaseLayer/Modal/Overlay textures). */
void view_layer_comp_scene_cleared(ViewCompositor *c);

/* Evict cached layer surfaces owned by a detached DOM node or its descendants. */
void view_layer_comp_detach_node(ViewCompositor *c, const AsterNode *root);

/* Free all compositor layer surfaces and state (view destroy / OOM / trim). */
void view_layer_comp_clear(ViewCompositor *c);
void view_layer_comp_trim(ViewCompositor *c);

/* Query live bytes & last-frame layer telemetry (for stats & unit tests). */
size_t view_layer_comp_bytes(const ViewCompositor *c);
ViewLayerCompTelemetry view_layer_comp_telemetry(const AsterView *v);

#if ASTER_INSPECTOR_ENABLE
typedef struct {
    ViewLayerKind kind;
    const AsterNode *owner;
    AsterPixelRect screen_rect;
    int32_t origin_x, origin_y;
    uint32_t surf_w, surf_h;
    size_t bytes;
    uint8_t opacity;
    uint8_t policy; /* CssAsterLayerPolicy */
    bool opaque;
    bool skip_occluded;
    bool is_base;
    bool surface_hit;
    bool hw_backed;
    uint64_t content_hash;
} ViewLayerSnap;

size_t view_layer_comp_snapshot(const AsterView *v, ViewLayerSnap *out, size_t capacity);
size_t view_layer_comp_budget(const ViewCompositor *c);
#endif

#endif
