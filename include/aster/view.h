/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_H
#define ASTER_VIEW_H
#include "document.h"
#include "graphics.h"
#include "input.h"
#include "text.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct AsterView AsterView;
typedef enum { ASTER_FONT_NORMAL,ASTER_FONT_ITALIC,ASTER_FONT_OBLIQUE } AsterFontStyle;
typedef enum {
    ASTER_IME_PURPOSE_NONE = 0,
    ASTER_IME_PURPOSE_TEXT,
    ASTER_IME_PURPOSE_SEARCH,
    ASTER_IME_PURPOSE_URL,
    ASTER_IME_PURPOSE_EMAIL,
    ASTER_IME_PURPOSE_TEL,
    ASTER_IME_PURPOSE_NUMERIC,
    ASTER_IME_PURPOSE_DECIMAL,
    ASTER_IME_PURPOSE_PASSWORD,
    ASTER_IME_PURPOSE_MULTILINE
} AsterImePurpose;
typedef struct {
    bool active;              /* Writable text control or modal prompt accepts text/IME input. */
    bool composing;           /* Active IME preedit session is open. */
    AsterImePurpose purpose;  /* Input-mode hint for OS or embedded soft keyboards. */
    AsterRect caret;          /* Caret rect in viewport CSS pixels (valid when active). */
    AsterRect control;        /* Control bounding box in viewport CSS pixels (valid when active). */
} AsterImeState;
typedef void (*AsterImeCallback)(void *context,AsterView *view,const AsterImeState *state);
typedef enum {
    ASTER_FOCUS_DIR_UP = 0,
    ASTER_FOCUS_DIR_DOWN,
    ASTER_FOCUS_DIR_LEFT,
    ASTER_FOCUS_DIR_RIGHT,
    ASTER_FOCUS_DIR_NEXT, /* Sequential forward (Tab / rotary clockwise). */
    ASTER_FOCUS_DIR_PREV  /* Sequential backward (Shift+Tab / rotary counter-clockwise). */
} AsterFocusDirection;
typedef enum {
    ASTER_NAV_DEFAULT = 0, /* Standard Web keyboard focus (Tab only). */
    ASTER_NAV_SPATIAL = 1  /* D-Pad / remote arrow keys perform 2D spatial focus navigation. */
} AsterNavigationMode;
typedef struct {
    const char *path,*family;
    bool generic;
    double weight,angle; /* Zero weight selects 400. */
    AsterFontStyle style;
} AsterViewFont;
typedef struct {
    const char *family;
    bool generic;
    double weight,angle; /* Zero weight selects 400. */
    AsterFontStyle style;
} AsterViewFontBinding;
typedef struct {
    AsterBackend backend;
    uint32_t width,height;
    size_t glyph_cache_bytes;
    const AsterViewFont *fonts;
    size_t font_count;
    size_t font_download_bytes; /* Zero: 2 MiB/file; also capped by network response_bytes. One font download at a time. */
    /* Owner-thread wait loop for synchronous JS dialogs. Render using
     * aster_view_modal_frame; do not pump ordinary application tasks here.
     * A missing wait callback selects cancel/dismiss. */
    AsterStatus (*wait_dialog)(void *,AsterView *);
    void *dialog_context;
    /* Extra vertical pixels of scroll content to prepare on each side. Zero disables reuse. */
    uint16_t scroll_overscan_pixels;
    /* Retained layer pixel budget. AUTO uses physical display area; zero disables layers. */
    size_t compositor_cache_bytes;
    /* Platform-measured backing pixels per CSS pixel; zero inherits platform. */
    double device_pixel_ratio;
    /* Independent idle decoded-image and raster resource cache. Zero inherits compositor capacity. */
    size_t raster_resource_bytes;
    /* Shared FreeType font stream page cache tier (DEFAULT = medium, low on MCU_OPTIMIZE). */
    AsterFontCacheTier font_cache_tier;
    /* Clear root canvas to transparent (0,0,0,0) instead of opaque white for overlay views. */
    bool transparent_background;
    /* Optional host IME state-change notification (deduplicated). Called when
     * text-entry focus, input purpose, composition state, or caret geometry changes. */
    AsterImeCallback ime_changed;
    void *ime_context;
    /* Focus navigation mode (default Web Tab-only, or D-Pad 2D spatial navigation). */
    AsterNavigationMode navigation_mode;
    /* Optional host-supplied font registrar invoked during aster_view_create
     * (after config->fonts and before built-in fallback). Host decides whether
     * to attach OS system fonts, flash/ROM fonts, or leave NULL. */
    AsterStatus (*register_host_fonts)(void *context,AsterView *view);
    void *host_fonts_context;
} AsterViewConfig;
typedef struct {
    size_t live_bytes,peak_bytes;
    uint64_t rasterized_pixels,supplied_pixels,evictions,group_captures,group_reuses;
    size_t layer_bytes,resource_bytes;
    uint64_t layer_captures,layer_reuses,layer_raster_pixels,layer_repair_pixels;
} AsterCompositorStats;
AsterCompositorStats aster_view_compositor_stats(const AsterView *);
typedef struct {
    AsterRect offset; /* First border-box position relative to offset_parent; union size. */
    AsterRect client; /* Border inset x/y and padding-box width/height. */
    AsterNode *offset_parent; /* Borrowed; NULL for root/body/absent boxes. */
} AsterBoxMetrics;
typedef struct { double x,y,width,height; } AsterScrollMetrics;
/* NULL element selects the viewport. Values are CSS pixels; offsets are
 * clamped to reachable overflow. Reads/setters flush pending layout. Position-only updates do not rasterize. */
AsterStatus aster_view_scroll_metrics(AsterView *,AsterNode *,AsterScrollMetrics *);
AsterStatus aster_view_scroll_to(AsterView *,AsterNode *,double x,double y);
typedef enum { ASTER_SCROLL_AUTO,ASTER_SCROLL_INSTANT,ASTER_SCROLL_SMOOTH } AsterScrollBehavior;
AsterStatus aster_view_scroll(AsterView *,AsterNode *,double x,double y,AsterScrollBehavior);
/* Borrowed document root or quirks body; may be NULL. */
AsterStatus aster_view_scrolling_element(AsterView *,AsterNode **);
/* Hit testing uses current layout, clipping and paint order. Returned nodes are
 * borrowed. The visitor returns false to stop; callbacks cannot reenter layout. */
typedef bool (*AsterHitVisitor)(void *,AsterNode *);
AsterStatus aster_view_hit_test(AsterView *,double x,double y,AsterNode **);
AsterStatus aster_view_hit_nodes(AsterView *,double x,double y,AsterHitVisitor,void *);
/* NULL clears explicit focus. Input posted to the instance routes automatically
 * through its view before the optional host input observer. */
AsterStatus aster_view_focus(AsterView *,AsterNode *,bool prevent_scroll);
/* Move focus spatially (UP/DOWN/LEFT/RIGHT) or sequentially (NEXT/PREV).
 * Forces :focus-visible and scrolls the newly focused control into view.
 * If moved is non-NULL, reports whether focus moved to a target element. */
AsterStatus aster_view_focus_move(AsterView *,AsterFocusDirection direction,bool *moved);
void aster_view_set_navigation_mode(AsterView *,AsterNavigationMode mode);
AsterNavigationMode aster_view_navigation_mode(const AsterView *);
#define ASTER_VIEW_CACHE_AUTO SIZE_MAX
#define ASTER_VIEW_CACHE_UNLIMITED (SIZE_MAX-1)
void aster_view_config_init(AsterViewConfig *);
/* auto, unlimited, or a supported square-surface side in pixels. */
AsterStatus aster_view_config_cache_tier(AsterViewConfig *,const char *tier);
/* default, none, low, medium, or high shared FreeType stream cache tier. */
AsterStatus aster_view_config_font_cache_tier(AsterViewConfig *,const char *tier);
/* One view per instance/document. Owns its graphics and text resources; fonts
 * are local resources and config strings are borrowed only during creation.
 * Document/instance destruction also destroys its view. */
/* Share a host window's graphics, text, and accelerator domain with an auxiliary
 * Aster instance (e.g. sibling browser tabs or overlay views). The source view
 * must outlive every member sharing its presentation domain. */
AsterStatus aster_view_share_presentation(Aster *member,AsterView *source);
AsterStatus aster_view_create(AsterDocument *,const AsterViewConfig *,AsterView **);
/* Register a host-supplied font stream on a view (typically from
 * AsterViewConfig.register_host_fonts) and bind it to one or more CSS families.
 * Unconditionally takes ownership of stream->close (called on error or teardown). */
AsterStatus aster_view_add_font_stream(AsterView *view,const AsterFontStream *stream,
                                       const AsterFontOptions *options,
                                       const AsterViewFontBinding *bindings,
                                       size_t binding_count);
/* Optional native shortcut action. Called after an uncancelled host keydown
 * and outside IME composition, before built-in editing/scrolling. Set handled
 * to consume the key's default action. Use NULL to detach. */
typedef AsterStatus (*AsterViewKeyDefault)(void *,const AsterInput *,bool *handled);
void aster_view_set_key_default(AsterView *,AsterViewKeyDefault,void *context);
AsterStatus aster_view_destroy(AsterView *);
AsterStatus aster_view_resize(AsterView *,uint32_t width,uint32_t height);
/* Atomically update logical viewport and output density (also on display moves).
 * The backing extent on each axis is round(logical size * ratio). */
AsterStatus aster_view_set_display(AsterView *,uint32_t width,uint32_t height,double device_pixel_ratio);
/* Coalesce mutations until update, paint or a synchronous geometry read.
 * A failed update stays dirty and can be retried. */
AsterStatus aster_view_update(AsterView *);
AsterStatus aster_view_render(AsterView *,AsterDrawTarget);
/* The persistent target retains previous pixels. Pass lost=true after surface
 * loss. Output is the union still awaiting presentation; zero width means no
 * submission. Acknowledge only after the host accepts the pixels. */
AsterStatus aster_view_render_changes(AsterView *,AsterDrawTarget,bool lost,AsterPixelRect *out);
/* True while parser-inserted render-blocking stylesheets are still pending.
 * Triggers discovery of parsed stylesheet links so hosts can suppress FOUC
 * on the first paint of a newly committed document. */
bool aster_view_render_blocked(AsterView *);
/* Pending update areas. Thin crossing regions may overlap. The borrowed
 * array is valid until the next render, resize, acknowledgment or destroy. */
enum { ASTER_VIEW_MAX_PRESENT_REGIONS=8 };
size_t aster_view_present_regions(const AsterView *,const AsterPixelRect **out);
void aster_view_presented(AsterView *);
/* Consume queued modal input only and paint over the last retained page.
 * pending becomes false after a decision. Returning from wait_dialog without
 * a decision dismisses the request. The target may resize during the wait. */
AsterStatus aster_view_modal_frame(AsterView *,AsterDrawTarget,bool *pending);
/* Focused editable caret in viewport CSS pixels, for a host IME candidate box. */
AsterStatus aster_view_caret_rect(AsterView *,AsterRect *);
/* Structured host IME state snapshot (active, composing, purpose, caret & control rects). */
AsterStatus aster_view_ime_state(AsterView *,AsterImeState *);
/* Attach or detach the host IME state callback after view creation (NULL detaches). */
void aster_view_set_ime_callback(AsterView *,AsterImeCallback,void *context);
AsterStatus aster_view_node_rect(AsterView *,AsterNode *,AsterRect *);
/* Untransformed CSS pixels before JS integer rounding. Missing boxes return
 * zero metrics. Reads flush pending layout; no retained snapshot is allocated. */
AsterStatus aster_view_node_metrics(AsterView *,AsterNode *,AsterBoxMetrics *);
typedef AsterStatus (*AsterRectVisitor)(void *,const AsterRect *);
/* Enumerates current border-box fragments. Empty result is OK; rectangles are
 * borrowed only for each callback. Destruction/reentrant layout returns BUSY. */
AsterStatus aster_view_node_rects(AsterView *,AsterNode *,AsterRectVisitor,void *);
#ifdef __cplusplus
}
#endif
#endif
