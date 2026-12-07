/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_PAINT_H
#define ASTER_CANVAS_PAINT_H
#include "aster/graphics.h"

/* Private native pipeline used by the DOM/JS Canvas binding.
 * Owner-thread only. The instance must have selected a graphics backend first.
 * Instance close destroys remaining contexts; borrowed handles then expire. */
typedef struct CanvasPaint CanvasPaint;
typedef struct CanvasPath CanvasPath;
typedef struct CanvasGradient CanvasGradient;
typedef struct CanvasPattern CanvasPattern;
typedef struct CanvasFont CanvasFont;
typedef struct CanvasDash CanvasDash;
typedef enum {CANVAS_TEXT_START,CANVAS_TEXT_END,CANVAS_TEXT_LEFT,CANVAS_TEXT_RIGHT,CANVAS_TEXT_CENTER} CanvasTextAlign;
typedef enum {CANVAS_TEXT_ALPHABETIC,CANVAS_TEXT_TOP,CANVAS_TEXT_HANGING,CANVAS_TEXT_MIDDLE,CANVAS_TEXT_IDEOGRAPHIC,CANVAS_TEXT_BOTTOM} CanvasTextBaseline;
typedef enum {CANVAS_TEXT_INHERIT,CANVAS_TEXT_LTR,CANVAS_TEXT_RTL} CanvasTextDirection;
typedef enum {
    CANVAS_SOURCE_OVER,CANVAS_SOURCE_IN,CANVAS_SOURCE_OUT,CANVAS_SOURCE_ATOP,
    CANVAS_DESTINATION_OVER,CANVAS_DESTINATION_IN,CANVAS_DESTINATION_OUT,CANVAS_DESTINATION_ATOP,
    CANVAS_LIGHTER,CANVAS_COPY,CANVAS_XOR,CANVAS_MULTIPLY,CANVAS_SCREEN
} CanvasCompositeOperation;
typedef enum {
    CANVAS_PATH_BEGIN,CANVAS_PATH_CLOSE,CANVAS_PATH_MOVE,CANVAS_PATH_LINE,
    CANVAS_PATH_QUADRATIC,CANVAS_PATH_CUBIC,CANVAS_PATH_RECT,CANVAS_PATH_ELLIPSE,CANVAS_PATH_ARC_TO,CANVAS_PATH_ROUND_RECT
} CanvasPathOperation;
typedef struct {double a,b,c,d,e,f;} CanvasMatrix;
typedef struct {double r,g,b,a;} CanvasColor; /* sRGB channels in 0..255. */
typedef struct {double sx,sy,sw,sh,dx,dy,dw,dh;} CanvasImageRect;
#define CANVAS_MATRIX_IDENTITY ((CanvasMatrix){1,0,0,1,0,0})
typedef struct {
    CanvasColor fill,stroke;
    CanvasGradient *fill_gradient,*stroke_gradient; /* Borrowed by state getter; retained by setter/save. */
    CanvasPattern *fill_pattern,*stroke_pattern; /* Mutually exclusive with corresponding gradient. */
    CanvasFont *font; /* NULL is the initial 10px sans-serif; retained by setter/save. */
    CanvasDash *dash;
    double dash_offset;
    CanvasMatrix transform;
    double alpha,line_width,miter_limit;
    AsterLineCap cap;
    AsterLineJoin join;
    bool image_smoothing;
    uint8_t image_quality; /* low/medium/high preference; current smooth filter is bilinear. */
    uint8_t composite; /* CanvasCompositeOperation; default source-over. */
    CanvasTextAlign text_align;
    CanvasTextBaseline text_baseline;
    CanvasTextDirection text_direction;
} CanvasPaintState;
typedef struct {
    uint32_t width,height;
    uint64_t revision;
    size_t pending_operations,pending_payload,saved_states;
    bool lost;
    uint64_t state_epoch; /* Reset/loss invalidates script-owned style identity references. */
} CanvasPaintInfo;
enum {
    CANVAS_PAINT_BATCH_BYTES=32768,
    CANVAS_PAINT_BATCH_OPERATIONS=128,
    CANVAS_PAINT_PATH_COMMANDS=65536,
    CANVAS_PAINT_SAVED_STATES=256
};
AsterStatus canvas_paint_create(Aster *,uint32_t,uint32_t,CanvasPaint **);
typedef struct {bool alpha,will_read_frequently;} CanvasContextOptions;
AsterStatus canvas_paint_create_options(Aster *,uint32_t,uint32_t,CanvasContextOptions,CanvasPaint **);
CanvasContextOptions canvas_paint_options(const CanvasPaint *);
typedef struct {void *context;void (*reset)(void *);void (*destroy)(void *);} CanvasStateObserver;
/* Private binding observer, called on reset/loss, detached before node wrapper
 * finalization. Replacing or destroying it releases only its binding data. */
void canvas_paint_observe(CanvasPaint *,CanvasStateObserver);
void canvas_paint_destroy(CanvasPaint *);
CanvasPaintInfo canvas_paint_info(const CanvasPaint *);
bool canvas_paint_is_lost(const CanvasPaint *);
uint64_t canvas_paint_state_epoch(const CanvasPaint *);
bool canvas_paint_note_change(CanvasPaint *);
CanvasPaintState canvas_paint_state(const CanvasPaint *);
AsterStatus canvas_paint_set_state(CanvasPaint *,const CanvasPaintState *);
AsterStatus canvas_paint_set_solid_color(CanvasPaint *,bool stroke,CanvasColor);
AsterStatus canvas_paint_set_solid_rgba8(CanvasPaint *,bool stroke,uint8_t r,uint8_t g,uint8_t b,uint8_t a);
bool canvas_paint_try_fill_rect_i32(CanvasPaint *,int32_t x,int32_t y,int32_t w,int32_t h,AsterStatus *status_out);
AsterStatus canvas_paint_save(CanvasPaint *);
AsterStatus canvas_paint_restore(CanvasPaint *);
AsterStatus canvas_paint_build(CanvasPaint *,CanvasPathOperation,const double *);
AsterStatus canvas_paint_current(CanvasPaint *,bool stroke,AsterFillRule);
/* Intersects the saved drawing state's clip with a snapshot of the current
 * path. No pixels/path mutation; allocation failure preserves the old clip. */
AsterStatus canvas_paint_clip(CanvasPaint *,AsterFillRule);
AsterStatus canvas_paint_object(CanvasPaint *,const CanvasPath *,bool stroke,AsterFillRule);
AsterStatus canvas_paint_clip_object(CanvasPaint *,const CanvasPath *,AsterFillRule);
/* NULL path queries the current path. Point is in Canvas coordinates; ignores
 * clip, paint/alpha, and does not flush, allocate pixels or invalidate layout. */
AsterStatus canvas_paint_hit(CanvasPaint *,const CanvasPath *,bool stroke,AsterFillRule,double,double,bool *);
/* Even same-sized reset clears image, pending operations and saved state,
 * restoring defaults and recovering a lost context without pixel allocation. */
AsterStatus canvas_paint_reset(CanvasPaint *,uint32_t,uint32_t);
void canvas_paint_abandon(CanvasPaint *);
/* Explicit path in local coordinates, copied with current state at submission.
 * This is not the HTML current-path builder (which transforms each command at
 * insertion). fill_rule is relevant only to fill. The queue is bounded by
 * operations and payload; a single oversized legal path is flushed immediately.
 * Backend internal memory is separately budgeted, not included in payload. */
AsterStatus canvas_paint_path(CanvasPaint *,const AsterPathCommand *,size_t,
                              bool stroke,AsterFillRule);
AsterStatus canvas_paint_rect(CanvasPaint *,float,float,float,float,bool stroke);
/* A valid drawing operation with a transparent source (e.g. empty text).
 * Unbounded compositing modes can still modify the destination. */
AsterStatus canvas_paint_empty_source(CanvasPaint *);
AsterStatus canvas_paint_clear_rect(CanvasPaint *,double,double,double,double);
/* Entire immutable bitmap at origin, current transform/alpha applied. Retains
 * source until flush; same-owner snapshots can be used for safe self-drawing. */
AsterStatus canvas_paint_image(CanvasPaint *,AsterBitmap *);
AsterStatus canvas_paint_image_rect(CanvasPaint *,AsterBitmap *,const CanvasImageRect *);
/* The installed vector provider builds owned drawing commands synchronously;
 * source need only survive this call. No whole-image intermediate bitmap. */
AsterStatus canvas_paint_vector(CanvasPaint *,void *source,double width,double height,const CanvasImageRect *);
/* A batch executes once. An enqueue/render failure discards the pending batch
 * and image and enters lost state; subsequent draws return IO until reset.
 * Old snapshots remain valid. No retry over partially modified target pixels.
 * Invalid arguments and save/put allocation failures do not lose the context. */
AsterStatus canvas_paint_flush(CanvasPaint *);
AsterStatus canvas_paint_snapshot(CanvasPaint *,AsterBitmap **);
AsterStatus canvas_paint_read_rgba(CanvasPaint *,int64_t,int64_t,uint32_t,uint32_t,
                                  uint8_t *,size_t,size_t);
/* Flushes pending drawing first; raw pixel replacement ignores drawing state.
 * Failed pixel allocation leaves the previously completed image unchanged. */
AsterStatus canvas_paint_put_rgba(CanvasPaint *,int64_t,int64_t,uint32_t,uint32_t,
                                 const uint8_t *,size_t,size_t);
#endif
