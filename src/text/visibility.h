/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_VISIBILITY_H
#define ASTER_TEXT_VISIBILITY_H
#include "aster/text.h"
typedef struct {uint32_t begin,end;} TextHiddenRange;
/* Private view/text boundary. Sorted disjoint UTF-8 grapheme ranges borrow
 * their bytes only for this call. Invisible fallback retains layout/carets;
 * shaping runs split at visibility boundaries while retaining context. */
AsterStatus aster_text_layout_spans_hidden(AsterText *,const char *,size_t,
    const AsterTextStyle *,const AsterTextSpan *,size_t,
    const TextHiddenRange *,size_t,AsterTextLayout **);
typedef struct {
    const AsterRect *regions;
    size_t count;
    AsterColor foreground;
    bool (*includes_span)(void *,uint32_t);
    void *context;
} TextHighlight;
AsterStatus text_highlight_image(AsterTextLayout *,AsterGraphics *,const AsterTextPaint *,size_t,
    const AsterRect *clip,const TextHighlight *,AsterImage **,float *,float *,bool *clipped);
AsterStatus text_highlight_spans_image(AsterTextLayout *,AsterGraphics *,const AsterTextPaint *,size_t,
    uint32_t span_begin,uint32_t span_end,const AsterRect *clip,const TextHighlight *,
    AsterImage **,float *,float *,bool *clipped);
AsterStatus text_image_spans_clipped(AsterTextLayout *,AsterGraphics *,const AsterTextPaint *,size_t,
    uint32_t span_begin,uint32_t span_end,const AsterRect *clip,
    AsterImage **,float *,float *,bool *clipped);
typedef struct {size_t first,count;} TextGlyphSlice;
/* A paint-only projection. Its glyph positions remain in the source paragraph's coordinates. */
AsterStatus text_slice_ink(const AsterTextLayout *,const TextGlyphSlice *,size_t,AsterTextLayout **);
AsterStatus text_refresh_image(AsterTextLayout *,AsterImage *,const AsterTextPaint *,const AsterRect *,float,float,bool *done,bool *clipped);
/* GPU R8 Glyph Atlas fast path: uploads each unique glyph once and emits a batched ASTER_NODE_GLYPHS. */
AsterStatus text_draw_gpu_glyphs(AsterTextLayout *,AsterGraphics *,const AsterTextPaint *,size_t,
    const AsterRect *clip,bool *clipped,AsterDrawNode **out);
AsterStatus text_draw_gpu_glyphs_spans(AsterTextLayout *,AsterGraphics *,const AsterTextPaint *,size_t,
    uint32_t span_begin,uint32_t span_end,const AsterRect *clip,bool *clipped,AsterDrawNode **out);
bool text_span_bounds(const AsterTextLayout *,uint32_t,AsterRect *);
/* Paragraph-local groups are one-based indexes into this span array. A root
 * carries the stable box key used by the view when building inline fragments. */
typedef struct {
    uint32_t group,box;
    uint32_t outer,next,edge; /* Closest line-top/bottom group, or zero for the line baseline. */
    float shift;             /* Baseline offset from that group's baseline. */
    float strut_above,strut_below,above,below;
    bool bottom,active;
} TextVerticalSpan;
void text_inline_strut(AsterText *,const AsterTextStyle *,uint32_t font,float *above,float *below);
float text_vertical_shift(const AsterTextLayout *,size_t line,uint32_t box);
/* Per-line geometry belongs to the surrounding block formatting context.
 * The coordinates are paragraph-relative. Variable shapes bypass the shared
 * layout cache, whose keys describe constant-width paragraphs. */
typedef struct {float top,left,width;} TextLineBox;
typedef void (*TextLineSpace)(void *,float top,float height,float minimum_width,TextLineBox *);
AsterStatus aster_text_layout_spans_flow(AsterText *,const char *,size_t,const AsterTextStyle *,const AsterTextSpan *,size_t,
    const TextHiddenRange *,size_t,TextLineSpace,void *,AsterTextLayout **);
AsterStatus text_layout_aligned(AsterText *,const char *,size_t,const AsterTextStyle *,const AsterTextSpan *,size_t,
    const TextHiddenRange *,size_t,TextLineSpace,void *,const AsterTextLayout *replay,TextVerticalSpan *,AsterTextLayout **);
/* Measure min-content and max-content widths in a single shaping pass without
 * allocating a retained AsterTextLayout or emitting glyphs. */
AsterStatus text_measure_intrinsics(AsterText *,const char *,size_t,const AsterTextStyle *,const AsterTextSpan *,size_t,
    const TextHiddenRange *,size_t,float *min_width,float *max_width);
AsterStatus text_document_hit_test(const AsterTextLayout *,float,float,AsterTextPosition *);
void text_layout_retain(AsterTextLayout *);
#endif
