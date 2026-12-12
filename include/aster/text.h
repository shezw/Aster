/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_H
#define ASTER_TEXT_H
#include "graphics.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct AsterText AsterText;
typedef struct AsterTextLayout AsterTextLayout;
typedef enum { ASTER_DIRECTION_AUTO, ASTER_DIRECTION_LTR, ASTER_DIRECTION_RTL } AsterTextDirection;
typedef struct { float advance,ascent,descent; } AsterTextObject;
typedef enum { ASTER_TEXT_LEFT,ASTER_TEXT_CENTER,ASTER_TEXT_RIGHT } AsterTextAlign;
typedef struct {
    float size, max_width, line_height; /* Pixels; zero width means no wrapping. */
    AsterTextDirection direction;
    const char *language; /* BCP 47; NULL means "und", never the host locale. */
    /* Ordered CSS family selection. Other fallback-enabled fonts remain fallbacks.
     * Borrowed for this call; NULL/zero keeps registration order. */
    const uint32_t *fonts;
    size_t font_count;
    bool line_height_set; /* Allows an explicit zero line-height; otherwise zero means normal. */
    /* An atomic inline object's metrics. Valid only for a span containing one
     * U+FFFC. The view paints the object; text only places it in visual order. */
    const AsterTextObject *object;
    bool trim_spaces,nowrap; /* CSS collapsed line-edge spaces and suppressed soft wraps. */
    AsterTextAlign align;
    bool caret_mapping; /* Retain optional grapheme/visual positions for editing and selection. */
    bool pixel_metrics; /* HTML line boxes: rounded font ascent/descent, floored half-leading. */
    bool single_line; /* Canvas: one bidi line, including Unicode paragraph controls. */
    bool synthetic_bold; /* Embolden regular faces when CSS requests a bold weight. */
    float first_line_indent; /* Logical inline-start offset in pixels, applied once per paragraph. */
} AsterTextStyle;
typedef enum { ASTER_TEXT_SPAN,ASTER_TEXT_INLINE_START,ASTER_TEXT_INLINE_END } AsterTextSpanKind;
typedef struct {
    uint32_t begin,end; /* UTF-8 byte offsets; ordered, contiguous, complete coverage. */
    AsterTextStyle style; /* max_width/direction come from the paragraph instead. */
    AsterTextSpanKind kind;
    float advance; /* Inline boundaries have begin==end and a signed box-edge advance. */
    bool break_shaping; /* Also split a zero advance when nonzero margin/padding cancel. */
} AsterTextSpan;
#define ASTER_TEXT_EDGE_FONT (UINT32_MAX-1u)
typedef struct {
    uint32_t font, glyph, cluster; /* UINT32_MAX: atomic object; ASTER_TEXT_EDGE_FONT: box edge. */
    float x, y, advance; /* Baseline coordinates in pixels. */
    uint32_t span,size_26_6; /* Source span and raster size; uniform text uses span 0. */
    uint8_t bidi_level; /* Resolved embedding level for caret/fragment placement. */
    bool invisible; /* No ink; advances, geometry and caret mapping remain present. */
    bool bold; /* Synthesize bold outline when the chosen face is not already bold. */
} AsterGlyph;
typedef struct { float width, height; size_t lines, glyphs; float first_baseline,line_height; } AsterTextMetrics;
typedef struct {
    uint32_t begin,end; /* Logical source range, excluding the hard separator. */
    size_t first_glyph,glyph_count; /* Visual-order glyphs. */
    float width,top,baseline,height,x;
} AsterTextLine;
typedef struct {
    float ascent,descent,line_height; /* Positive distances, unhinted pixels. */
    float average,max_advance; /* Intrinsic text-control character widths. */
    float ex,ch,cap,ic; /* CSS-relative unit metrics; missing glyphs use defined em fallbacks. */
} AsterFontMetrics;

typedef enum {
    ASTER_FONT_CACHE_DEFAULT = 0, /* medium normally; low under MCU_OPTIMIZE */
    ASTER_FONT_CACHE_NONE,        /* 0 bytes: direct unbuffered stream reads */
    ASTER_FONT_CACHE_LOW,         /* ~0.1% of memory_limit, clamped to 32..64 KiB */
    ASTER_FONT_CACHE_MEDIUM,      /* ~0.4% of memory_limit, clamped to 128..256 KiB */
    ASTER_FONT_CACHE_HIGH         /* ~1.5% of memory_limit, clamped to 512 KiB..1 MiB */
} AsterFontCacheTier;

AsterStatus aster_text_create(Aster *owner, size_t glyph_cache_bytes, AsterText **out);
void aster_text_set_font_cache_tier(AsterText *text, AsterFontCacheTier tier);
AsterStatus aster_text_parse_font_cache_tier(const char *name, AsterFontCacheTier *out);
/* Destroys layouts, glyph caches, faces and font streams. */
void aster_text_destroy(AsterText *text);
/* Ordered fallback list. Package fonts must use STORE for random reads. */
AsterStatus aster_text_add_font(AsterText *text, const char *path, uint32_t *font_id);
typedef struct { uint32_t first,last; } AsterFontRange;
typedef struct {
    bool fallback; /* Eligible for implicit fallback, beyond explicit style.fonts. */
    const AsterFontRange *ranges; /* Copied; zero ranges means all Unicode. */
    size_t range_count; /* At most 256 ranges, normalized on registration. */
} AsterFontOptions;
/* Host-supplied external font stream (OS system fonts, ROM/flash XIP, or mmap).
 * Kernel stays OS-agnostic and streams pages through AsterText's shared LRU
 * cache without copying the font file into the instance heap budget.
 * Ownership: on ASTER_OK, AsterText owns the stream and invokes close(context)
 * when the font is removed or AsterText is destroyed; on error, close is NOT
 * called and the caller retains ownership. */
typedef struct {
    void *context;
    uint64_t size;
    uint32_t face_index; /* 0 for TTF/OTF; face index inside TTC/OTC collections. */
    AsterStatus (*read)(void *context,uint64_t offset,void *buffer,size_t count,size_t *got);
    void (*close)(void *context); /* Optional. */
} AsterFontStream;
/* NULL options preserve the ordinary implicit-fallback behavior. Memory input
 * is copied into the instance budget; caller bytes are borrowed for this call. */
AsterStatus aster_text_add_font_source(AsterText *,const char *path,const AsterFontOptions *,uint32_t *font_id);
AsterStatus aster_text_add_font_memory(AsterText *,const void *,size_t,const AsterFontOptions *,uint32_t *font_id);
AsterStatus aster_text_add_font_stream(AsterText *,const AsterFontStream *,const AsterFontOptions *,uint32_t *font_id);
/* Register the built-in minimal ASCII fallback font (Noto Sans Regular subset, <10 KiB). */
AsterStatus aster_text_add_builtin_font(AsterText *,uint32_t *font_id);
/* BUSY while a live layout references this face. Removes its glyph cache too.
 * IDs carry a generation: a removed ID never aliases a later font in this text
 * context. At most 32 faces may be simultaneously registered. */
AsterStatus aster_text_remove_font(AsterText *,uint32_t font_id);
bool aster_text_font_present(const AsterText *,uint32_t font_id);
/* Enumerate active registrations; index is not a font ID after removal. */
AsterStatus aster_text_font_at(const AsterText *,size_t index,uint32_t *font_id);
size_t aster_text_font_count(const AsterText *text);
/* Nominal cmap coverage, with registered Unicode ranges. Formatting controls
 * and variation selectors do not require standalone glyphs. This is a query,
 * not proof of shaping features or canonical-equivalent substitution support.
 * Malformed UTF-8 has the same replacement behavior as text layout. Font I/O
 * and allocator failures are errors, never silently reported as missing glyphs. */
AsterStatus aster_text_font_covers_text(AsterText *,uint32_t font_id,const char *utf8,size_t,bool *out);
AsterStatus aster_text_font_metrics(AsterText *text,uint32_t font_id,float size,AsterFontMetrics *out);
AsterStatus aster_text_layout(AsterText *text, const char *utf8, size_t length,
                              const AsterTextStyle *style, AsterTextLayout **out);
/* Resolve bidi over the whole paragraph, then shape with context across span
 * boundaries. Styles are borrowed only during the call. A zero span count is
 * equivalent to aster_text_layout. Boundaries must be codepoint boundaries;
 * an extended grapheme uses the style at its first codepoint. */
AsterStatus aster_text_layout_spans(AsterText *text,const char *utf8,size_t length,
    const AsterTextStyle *paragraph,const AsterTextSpan *spans,size_t span_count,AsterTextLayout **out);
void aster_text_layout_destroy(AsterTextLayout *layout);
AsterTextMetrics aster_text_metrics(const AsterTextLayout *layout);
const AsterGlyph *aster_text_glyphs(const AsterTextLayout *layout);
const AsterTextLine *aster_text_lines(const AsterTextLayout *layout);
typedef enum { ASTER_TEXT_UPSTREAM,ASTER_TEXT_DOWNSTREAM } AsterTextAffinity;
typedef struct { uint32_t offset; AsterTextAffinity affinity; } AsterTextPosition;
typedef struct { float x,y,height; size_t line; } AsterTextCaret;
typedef struct { float x,y,width,height; size_t line; } AsterTextSelectionRect;
/* Byte offsets refer to the original UTF-8 input. Upstream selects the preceding
 * grapheme's trailing edge; downstream the following grapheme's leading edge.
 * An offset inside a grapheme snaps to its start/end respectively. Returns
 * UNSUPPORTED unless paragraph.caret_mapping was set. Queries allocate nothing. */
AsterStatus aster_text_caret(const AsterTextLayout *,AsterTextPosition,AsterTextCaret *);
AsterStatus aster_text_hit_test(const AsterTextLayout *,float x,float y,AsterTextPosition *);
/* Strict previous/next extended grapheme boundary, clamped at input endpoints. */
AsterStatus aster_text_grapheme_boundary(const AsterTextLayout *,uint32_t offset,bool next,uint32_t *);
/* Selected graphemes are reported in logical order; bidi can yield disjoint
 * visual rectangles. Empty selection emits none. Borrowed layout must remain
 * alive and unchanged for the visitor; false stops. No newline-width marker. */
typedef bool (*AsterTextSelectionVisitor)(void *,const AsterTextSelectionRect *);
AsterStatus aster_text_selection(const AsterTextLayout *,uint32_t begin,uint32_t end,AsterTextSelectionVisitor,void *);
/* Enumerate extended grapheme ranges without shaping. UTF-8 input is borrowed;
 * visitor must not destroy the text context. Temporary storage is budgeted. */
typedef AsterStatus (*AsterTextGraphemeVisitor)(void *,uint32_t begin,uint32_t end);
AsterStatus aster_text_graphemes(AsterText *,const char *,size_t,AsterTextGraphemeVisitor,void *);
/* Shared FreeType A8 rasterization, then premultiplied source-over composition.
 * Returns an independent image, with its origin relative to layout origin.
 * No backend-specific font objects or system fonts are used. */
AsterStatus aster_text_image(AsterTextLayout *layout, AsterGraphics *graphics,
                            AsterColor color, AsterImage **out, float *x, float *y);
/* Rasterize only the intersection with this rectangle in layout coordinates.
 * Output pixels are identical to cropping the full image at integer bounds;
 * the draw caller applies the exact fractional clip. Empty output is 1x1. */
AsterStatus aster_text_image_clipped(AsterTextLayout *,AsterGraphics *,AsterColor,AsterRect,
    AsterImage **out,float *x,float *y);
/* One paint color per source span; shapes and positions are unchanged. */
AsterStatus aster_text_image_styled(AsterTextLayout *,AsterGraphics *,const AsterColor *colors,
    size_t color_count,AsterImage **out,float *x,float *y);
/* Painting offsets leave shaping, advances and line breaking unchanged. */
typedef struct { AsterColor color; float x,y; } AsterTextPaint;
AsterStatus aster_text_image_positioned(AsterTextLayout *,AsterGraphics *,const AsterTextPaint *,
    size_t paint_count,AsterImage **out,float *x,float *y);
/* Repaint into an existing image at its saved integer-pixel layout origin.
 * Geometry/layout and image dimensions stay unchanged; image edges clip output.
 * Reuses the glyph cache. Cache misses can allocate/fail; a failed repaint may
 * leave partial pixels and must be retried before presenting the image. */
AsterStatus aster_text_image_repaint(AsterTextLayout *,AsterImage *,AsterColor,float x,float y);
/* Rasterize only the conservative visible area. clipped reports whether any
 * glyph ink was discarded: moving the clip then requires a fresh image.
 * No visible ink returns OK with a NULL image and zero origin. */
AsterStatus aster_text_image_positioned_clipped(AsterTextLayout *,AsterGraphics *,const AsterTextPaint *,size_t paint_count,AsterRect clip,AsterImage **,float *x,float *y,bool *clipped);
AsterStatus aster_text_image_repaint_positioned(AsterTextLayout *,AsterImage *,const AsterTextPaint *,size_t paint_count,float x,float y);
/* Conservative outline-bound query for one source span, in layout coordinates.
 * False proves that the span cannot affect clip; true can include empty glyphs.
 * Uses loaded font bounds only: no rasterization, I/O or allocation. Unknown
 * bounds/invalid inputs return true, so callers retain the ordinary paint path. */
bool aster_text_span_may_intersect(const AsterTextLayout *,uint32_t span,AsterRect clip);
void aster_text_trim_cache(AsterText *text);
#ifdef __cplusplus
}
#endif
#endif
