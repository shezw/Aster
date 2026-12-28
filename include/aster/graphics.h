/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_GRAPHICS_H
#define ASTER_GRAPHICS_H
#include "aster.h"
#include "image.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { double x,y,width,height; } AsterRect;
typedef struct AsterGraphics AsterGraphics;
typedef struct AsterPath AsterPath;
typedef struct AsterImage AsterImage;
typedef struct AsterDrawNode AsterDrawNode;
typedef struct AsterClip AsterClip;
typedef enum { ASTER_CAIRO, ASTER_THORVG, ASTER_GPU, ASTER_ROMAN } AsterBackend;
typedef struct { uint8_t r, g, b, a; } AsterColor;
/* CSS affine order: x'=a*x+c*y+e; y'=b*x+d*y+f. */
typedef struct { float a, b, c, d, e, f; } AsterTransform;
#define ASTER_TRANSFORM_IDENTITY ((AsterTransform){1, 0, 0, 1, 0, 0})
typedef enum { ASTER_MOVE, ASTER_LINE, ASTER_CUBIC, ASTER_CLOSE } AsterPathOp;
typedef struct { AsterPathOp op; float p[6]; } AsterPathCommand;
typedef enum { ASTER_FILL_NONZERO, ASTER_FILL_EVENODD } AsterFillRule;
typedef enum { ASTER_BRUSH_NONE, ASTER_BRUSH_SOLID, ASTER_BRUSH_LINEAR, ASTER_BRUSH_RADIAL } AsterBrushKind;
typedef struct { float offset; AsterColor color; } AsterColorStop;
typedef enum { ASTER_SPREAD_PAD, ASTER_SPREAD_REFLECT, ASTER_SPREAD_REPEAT } AsterGradientSpread;
typedef struct {
    AsterGradientSpread spread;
    /* Forward mapping from gradient coordinates to the path's local space. */
    AsterTransform transform;
    float focal_x, focal_y, focal_radius;
    bool has_transform, has_focal;
} AsterGradientOptions;
typedef struct {
    AsterBrushKind kind;
    AsterColor color;
    /* Linear: x1,y1,x2,y2. Radial: center x1,y1 and radius. */
    float x1, y1, x2, y2, radius;
    const AsterColorStop *stops;
    size_t stop_count;
    /* NULL preserves identity/pad/concentric defaults. The draw API copies
     * options and stops; the caller may release both immediately afterward.
     * Radial brushes use two circles; the focal circle may be outside or
     * larger than the end circle. Pixels with no valid circle are transparent. */
    const AsterGradientOptions *gradient;
} AsterBrush;
typedef enum { ASTER_CAP_BUTT, ASTER_CAP_ROUND, ASTER_CAP_SQUARE } AsterLineCap;
typedef enum { ASTER_JOIN_MITER, ASTER_JOIN_ROUND, ASTER_JOIN_BEVEL } AsterLineJoin;
/* Local stroke coordinates; nonnegative finite lengths, signed finite offset.
 * Odd lists repeat; an empty/all-zero list is solid. Copied by draw_style.
 * At most 4096 entries; the software backends use float stroke geometry. */
typedef struct {const double *lengths;size_t count;double offset;} AsterStrokeDash;
typedef struct {
    AsterBrush fill, stroke;
    AsterFillRule rule;
    float stroke_width, miter_limit;
    AsterLineCap cap;
    AsterLineJoin join;
    const AsterStrokeDash *dash;
} AsterPathStyle;
/* Caller owns target storage; native-endian premultiplied 0xAARRGGBB pixels.
 * Target/stride changes are explicit; there is no backend hot switching. */
typedef struct { uint32_t x,y,width,height; } AsterPixelRect;
typedef struct { uint32_t *pixels; uint32_t width, height, stride_pixels; } AsterDrawTarget;

bool aster_backend_compiled(AsterBackend backend);
AsterStatus aster_graphics_create(Aster *instance, AsterBackend backend, AsterGraphics **out);
/* Independent retained scene/target, sharing the source's selected backend
 * and instance budget. No target storage is allocated by creation. Handles
 * cannot cross scenes; use immutable bitmaps to share pixel content.
 * Destroy/reset invalidates only this scene's handles. Backend failure
 * recovery may evict sibling caches without invalidating their handles.
 * It may outlive the source; closing
 * the Aster instance destroys every remaining scene. Owner-thread only.
 * At most one primary (create) scene exists; after destroying it, create may
 * replace it using the same backend while offscreen scenes remain alive. */
AsterStatus aster_graphics_create_offscreen(AsterGraphics *source, AsterGraphics **out);
void aster_graphics_destroy(AsterGraphics *graphics);
AsterStatus aster_graphics_target(AsterGraphics *graphics, AsterDrawTarget target);
/* Clear and composite only the indicated target pixels. */
AsterStatus aster_graphics_render_region(AsterGraphics *,AsterColor,AsterPixelRect);
AsterStatus aster_graphics_render(AsterGraphics *graphics, AsterColor clear);
/* Draw the retained scene source-over the existing target without clearing.
 * Repeating this call paints again (translucent content accumulates). Target
 * pixels may have been edited since the preceding call. As with render(), a
 * failed draw may leave partial pixels; callers must not blindly replay it
 * over that partial result. This is not a transactional surface operation. */
AsterStatus aster_graphics_render_over(AsterGraphics *graphics);
/* All handles belong to this graphics instance. reset/destroy invalidates them.
 * Nodes have one parent; resources can be shared by nodes and updated in place. */
void aster_graphics_reset(AsterGraphics *graphics);
AsterDrawNode *aster_graphics_root(AsterGraphics *graphics);

AsterStatus aster_path_create(AsterGraphics *graphics, AsterPath **out);
AsterStatus aster_path_set(AsterPath *path, const AsterPathCommand *commands, size_t count);
AsterStatus aster_path_round_rect(AsterPath *path, float x, float y, float w, float h, float radius);
AsterStatus aster_path_destroy(AsterPath *path); /* BUSY while used by a node. */
AsterStatus aster_image_create(AsterGraphics *graphics, uint32_t width, uint32_t height, AsterImage **out);
AsterImageSize aster_image_size(const AsterImage *image);
AsterStatus aster_image_update(AsterImage *image, const uint32_t *premultiplied_argb, size_t stride_pixels);
/* Retains the bitmap without copying pixels. reset destroys this wrapper,
 * leaving other bitmap references valid. update detaches before writing. */
AsterStatus aster_image_from_bitmap(AsterGraphics *,AsterBitmap *,AsterImage **);
/* PNG/JPEG by content, including JPEG EXIF orientation. */
AsterStatus aster_image_load(AsterGraphics *,const char *resource_path,AsterImage **out);
AsterStatus aster_image_load_png(AsterGraphics *graphics, const char *resource_path, AsterImage **out);
/* Shared CPU rounded-box shadow mask; blur is the CSS blur-radius convention.
 * The image includes the silhouette; CSS outset painting must clip its interior.
 * Returned origin includes spread and filter support. Blur range: 0..1024 px. */
AsterStatus aster_image_round_rect_shadow(AsterGraphics *graphics, float width, float height,
    float corner_radius, float blur_radius, float spread, AsterColor color,
    AsterImage **out, float *origin_x, float *origin_y);
AsterStatus aster_image_destroy(AsterImage *image); /* BUSY while used by a node. */

AsterStatus aster_draw_group(AsterGraphics *graphics, AsterDrawNode **out);
AsterStatus aster_draw_path(AsterGraphics *graphics, AsterPath *path, const AsterPathStyle *style, AsterDrawNode **out);
AsterStatus aster_draw_image(AsterGraphics *graphics, AsterImage *image, AsterDrawNode **out);
typedef enum {ASTER_IMAGE_BILINEAR,ASTER_IMAGE_NEAREST} AsterImageSampling;
/* Per drawing node, so one image can be reused with different sampling. */
AsterStatus aster_draw_image_sampling(AsterDrawNode *,AsterImageSampling);
/* Maximum graph depth is 256 below the root; excessive moves return LIMIT. */
AsterStatus aster_draw_append(AsterDrawNode *parent, AsterDrawNode *child);
void aster_draw_destroy(AsterDrawNode *node); /* Removes and destroys the subtree. */
AsterStatus aster_draw_transform(AsterDrawNode *node, AsterTransform transform);
AsterStatus aster_draw_opacity(AsterDrawNode *node, uint8_t opacity);
/* Clip coordinates are local to node; its transform and all ancestor
 * transforms apply to both the node's content and this clip. NULL removes it. */
AsterStatus aster_draw_clip(AsterDrawNode *node, AsterPath *path, AsterFillRule rule);
/* Immutable region expressions; geometry paths may still be updated in place.
 * Resources belong to one graphics instance. Destroy returns BUSY while used
 * by another region or draw node; reset/destroy releases all remaining handles.
 * An empty union/intersection clips everything away. Counts/expanded work and
 * depth are bounded (65536 nodes, 64 levels), including repeated DAG branches. */
typedef enum { ASTER_CLIP_UNION,ASTER_CLIP_INTERSECTION } AsterClipOperation;
AsterStatus aster_clip_path(AsterGraphics *,AsterPath *,AsterFillRule,AsterClip **out);
AsterStatus aster_clip_combine(AsterGraphics *,AsterClipOperation,AsterClip *const *children,size_t count,AsterClip **out);
AsterStatus aster_clip_transform(AsterClip *,AsterTransform,AsterClip **out);
AsterStatus aster_clip_destroy(AsterClip *);
/* Replaces the node's previous simple/region clip. NULL removes clipping.
 * All coordinates are local to node; ancestor transforms apply normally. */
AsterStatus aster_draw_clip_region(AsterDrawNode *,AsterClip *);
AsterStatus aster_draw_style(AsterDrawNode *node, const AsterPathStyle *style);
#ifdef __cplusplus
}
#endif
#endif
