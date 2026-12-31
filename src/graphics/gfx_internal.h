/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_GFX_INTERNAL_H
#define ASTER_GFX_INTERNAL_H
#include "aster/graphics.h"
#include "aster/gpu.h"
#include "acc2d_internal.h"
#include "raster.h"
#include "blur.h"
#include "filter.h"
#include "vendor_memory.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
    ASTER_NODE_GROUP, ASTER_NODE_PATH, ASTER_NODE_IMAGE, ASTER_NODE_RASTER,
    ASTER_NODE_BACKDROP, ASTER_NODE_SHADOW, ASTER_NODE_GLYPHS, ASTER_NODE_VIDEO
} AsterNodeKind;
typedef enum {
    ASTER_BLEND_NORMAL = 0,
    ASTER_BLEND_MULTIPLY = 1,
    ASTER_BLEND_SCREEN = 2,
    ASTER_BLEND_OVERLAY = 3,
    ASTER_BLEND_DARKEN = 4,
    ASTER_BLEND_LIGHTEN = 5,
    ASTER_BLEND_PLUS_LIGHTER = 6,
    ASTER_BLEND_DEST_OUT = 7, /* Porter-Duff DEST_OUT: dst * (1 - src_a) for AA rounded hole-punching */
    ASTER_BLEND_COLOR_DODGE,
    ASTER_BLEND_COLOR_BURN,
    ASTER_BLEND_HARD_LIGHT,
    ASTER_BLEND_SOFT_LIGHT,
    ASTER_BLEND_DIFFERENCE,
    ASTER_BLEND_EXCLUSION,
    ASTER_BLEND_HUE,
    ASTER_BLEND_SATURATION,
    ASTER_BLEND_COLOR,
    ASTER_BLEND_LUMINOSITY,
} AsterBlendMode;
typedef struct AsterBackdropPayload {
    AsterRect bounds;
    double filter_scale;
    uint32_t halo_px;
    bool use_parent_surface;
    size_t op_count;
    AsterFilterOp ops[1]; /* Flexible trailing array */
} AsterBackdropPayload;
typedef struct AsterPerspPayload {
    /* 3x3 projective homography in local coordinates + reference bounds. */
    double h[9];
    AsterRect bounds;
} AsterPerspPayload;
typedef struct AsterShadowPayload {
    float x, y, w, h;
    float radii[4]; /* tl, tr, br, bl */
    float sigma;    /* Gaussian blur sigma (CSS blur_radius * 0.5) */
    AsterColor color;
    bool cutout;    /* True to analytically exclude interior rounded box */
} AsterShadowPayload;
typedef struct AsterGlyphInstance {
    float    x, y, w, h;     /* Local device-scaled glyph quad */
    float    u0, v0, u1, v1; /* Normalized atlas UVs */
    uint32_t color;          /* Premultiplied 0xAARRGGBB */
} AsterGlyphInstance;
typedef struct AsterGlyphRunPayload {
    AsterRect bounds;
    uint32_t  atlas_gen;
    uint32_t  count;
    AsterGlyphInstance items[1]; /* Flexible trailing array */
} AsterGlyphRunPayload;
typedef struct AsterVideoPayload {
    AsterGpuVideoSurface *surface;
    AsterRect dst_rect;
    float     radii[4];
} AsterVideoPayload;
typedef struct { double x1,y1,x2,y2; bool valid; } AsterBounds;
AsterStatus aster_draw_mask_group(AsterGraphics *,AsterDrawNode *parent,AsterDrawNode **coverage,AsterDrawNode **content);
AsterStatus aster_draw_backdrop(AsterGraphics *,AsterRect bounds,AsterPath *clip_path,const AsterFilterOp *ops,size_t op_count,double filter_scale,uint32_t halo_px,AsterDrawNode **out);
AsterStatus aster_draw_rrect_shadow(AsterGraphics *,float x,float y,float w,float h,const float radii[4],float sigma,AsterColor color,bool cutout,AsterDrawNode **out);
AsterStatus aster_draw_glyph_run(AsterGraphics *,const AsterGlyphInstance *items,size_t count,AsterRect bounds,uint32_t atlas_gen,AsterDrawNode **out);
AsterStatus aster_gpu_atlas_upload_glyph(AsterGraphics *,uint64_t key,uint32_t w,uint32_t h,const uint8_t *alpha,int32_t stride,float *u0,float *v0,float *u1,float *v1,uint32_t *out_gen);
AsterStatus aster_draw_blend_mode(AsterDrawNode *,AsterBlendMode);
AsterStatus aster_draw_perspective(AsterDrawNode *,const double h[9],AsterRect bounds);
bool aster_gpu_filter_scene(AsterGraphics *dst_gfx,AsterGraphics *source,const AsterFilterOp *ops,size_t count,double box_x,double box_y,double scale,AsterImage *output);
AsterBounds aster_node_local_bounds(const AsterDrawNode *node);
void aster_draw_invalidate_bounds(AsterDrawNode *node);
void aster_draw_destroy_detached(AsterDrawNode *node);
void aster_draw_move_after(AsterDrawNode *parent,AsterDrawNode *child,AsterDrawNode *after);
AsterBounds aster_path_bounds(const AsterPath *);
AsterBounds aster_clip_bounds(const AsterClip *);
bool aster_clip_simple(const AsterClip *,AsterPath **,AsterFillRule *,AsterTransform *);
/* Geometric region membership, independent of backend/pixel coverage. */
AsterStatus aster_clip_contains(const AsterClip *,double,double,double,bool *);
AsterStatus aster_clip_contains_bounded(const AsterClip *,double,double,double,size_t *,bool *);
/* Start in the node's local coordinates and check every ancestor clip while
 * mapping upward. Opacity never affects geometric input. */
AsterStatus aster_draw_clips_contains(const AsterDrawNode *,double,double,double,size_t *,bool *);
typedef enum { ASTER_CLIP_PATH_NODE,ASTER_CLIP_UNION_NODE,ASTER_CLIP_INTERSECTION_NODE,ASTER_CLIP_TRANSFORM_NODE } AsterClipKind;
struct AsterClip {
    AsterClip *next;
    AsterGraphics *graphics;
    AsterClipKind kind;
    AsterPath *path;
    AsterFillRule rule;
    AsterTransform transform;
    AsterClip **children;
    size_t count,users,work;
    unsigned depth;
};
struct AsterPath {
    AsterPath *next;
    AsterGraphics *graphics;
    AsterPathCommand *commands;
    size_t count, users;
    uint64_t revision;
};
struct AsterImage {
    AsterImage *next;
    AsterGraphics *graphics;
    uint32_t *pixels, width, height;
    AsterBitmap *bitmap; /* NULL for a mutable, privately owned pixel buffer. */
    size_t users;
    uint64_t revision,layer_hash,layer_hash_revision;
    bool layer_hash_valid;
    bool opaque; /* True when every pixel has alpha == 0xFF (allows RGB24 SRC fast path). */
    AsterAcc2DOwnedSurface *hw_surface;
    bool hw_import_failed;
    AsterGpuTexture *gpu_texture;
    AsterGpuRenderTarget *gpu_rt;
    uint64_t gpu_texture_revision;
    bool persistent; /* Survives aster_graphics_clear_scene; owned by caller cache until graphics_destroy. */
};
struct AsterDrawNode {
    AsterDrawNode *next_all, *parent, *first, *last, *next, *prev;
    AsterGraphics *graphics;
    AsterNodeKind kind;
    AsterPath *path, *clip;
    AsterClip *clip_region;
    AsterImage *image;
    AsterPathStyle style;
    union {
        AsterColorStop *stops;
        AsterRasterSource *raster;
        AsterBackdropPayload *backdrop;
        AsterShadowPayload *shadow;
        AsterGlyphRunPayload *glyphs;
        AsterVideoPayload *video;
    };
    AsterPerspPayload *persp;
    AsterTransform transform;
    AsterFillRule clip_rule;
    uint8_t opacity;
    uint8_t image_sampling;
    uint8_t blend_mode;
    bool mask_source; /* First child of a private identity group, consumed as coverage. */
    bool cache_subtree; /* Static vector/SVG subtree eligible for software-paint bitmap caching. */
    bool bounds_valid;
    AsterBounds cached_bounds;
    uint64_t cached_bounds_path_epoch;
    uint64_t revision, cached_revision, cached_path_revision, cached_image_revision, cached_clip_revision;
    void *backend_data;
};
struct CanvasCompositeTile;
typedef struct {
    AsterStatus (*create)(AsterGraphics *graphics);
    AsterStatus (*render)(AsterGraphics *graphics, AsterColor clear, bool clear_target);
    void (*reset)(AsterGraphics *graphics);
    void (*destroy)(AsterGraphics *graphics);
    AsterStatus (*composite)(AsterGraphics *,const struct CanvasCompositeTile *);
} AsterGraphicsBackend;
/* One selected backend and allocation domain per Aster. The vendor globals
 * are released only after the last independent retained scene is destroyed. */
typedef struct AsterGraphicsDomain {
    Aster *owner;
    AsterBackend backend;
    AsterGraphics *contexts,*primary;
    void *pixel_dispatch;
    int32_t *pattern_weights;
    int pattern_weight_count;
    bool initialized;
    unsigned render_depth;
    AsterStatus render_error;
    AsterStatus (*vector_painter)(void *,AsterGraphics *,AsterDrawNode *,double,double);
    Aster2DAccelerator acc2d;
    Aster2DCaps acc2d_caps;
    Aster2DStats acc2d_stats;
    AsterAcc2DOwnedSurface *acc2d_owned_surfaces;
    AsterAcc2DOwnedSurface *acc2d_group_pool[2];
    AsterAcc2DOwnedSurface *acc2d_recycle_pool[2];
    AsterAcc2DOwnedSurface *acc2d_a8_pool;
    bool acc2d_group_in_use[2];
    unsigned acc2d_frame_depth;
    bool acc2d_active, acc2d_in_batch, acc2d_pending_hw;
    AsterGpuDevice gpu_device;
    bool gpu_attached, gpu_owned;
    void *gpu_surface;
    uint32_t gpu_surface_w, gpu_surface_h;
    void *gpu_atlas;
    void *gpu_active_rc;
    AsterGraphics *gpu_present_ctx;
    bool gpu_present_pending;
} AsterGraphicsDomain;
AsterStatus aster_graphics_recolor(AsterDrawNode *,bool stroke,AsterColor);
AsterStatus aster_image_create_cpu(AsterGraphics *,uint32_t width,uint32_t height,AsterImage **out);
AsterStatus aster_image_set_bitmap(AsterImage *,AsterBitmap *);
void aster_draw_replace_image(AsterDrawNode *,AsterImage *);
void aster_graphics_clear_scene(AsterGraphics *);
AsterStatus aster_gpu_ensure_attached(AsterGraphics *);
AsterStatus aster_gpu_flush_present(AsterGraphicsDomain *);
void aster_draw_clear_children(AsterDrawNode *);
void aster_clip_release_tree(AsterClip *);
void aster_pixels_close(AsterGraphicsDomain *);
AsterStatus aster_pixels_composite(AsterGraphics *,const struct CanvasCompositeTile *);
struct AsterGraphics {
    double text_raster_scale; /* View text only. Standalone surfaces default to 1. */
    Aster *owner;
    AsterGraphicsDomain *domain;
    AsterGraphics *domain_next;
    AsterBackend backend;
    const AsterGraphicsBackend *ops;
    AsterVendorScope scope;
    void *backend_data;
    AsterDrawTarget target;
    Aster2DSurface *target_surface;
    AsterPixelRect region; /* Only valid during a regional submit. */
    AsterDrawNode *nodes, *root;
    AsterPath *paths;
    AsterClip *clips;
    uint64_t path_epoch;
    AsterImage *images;
    bool topology_changed, target_changed,rendering,primary;
};
static inline bool aster_graphics_domain_last(const AsterGraphics *g)
{return g->domain->contexts==g && !g->domain_next;}
AsterStatus aster_graphics_canvas_context(Aster *,AsterGraphics **);
extern const AsterGraphicsBackend aster_cairo_backend;
void aster_cairo_reset_surface(AsterGraphics *graphics);
void aster_graphics_reset_surface(AsterGraphics *graphics);
extern const AsterGraphicsBackend aster_thorvg_backend;
extern const AsterGraphicsBackend aster_gpu_backend;
void aster_gpu_detach_domain(AsterGraphicsDomain *domain);
void aster_gpu_release_image(AsterGraphics *g, AsterImage *img);
#ifdef __cplusplus
}
#endif
#endif
