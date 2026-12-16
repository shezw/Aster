/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_INTERNAL_H
#define ASTER_TEXT_INTERNAL_H
#include "aster/text.h"
#include "static_font.h"
#include "unicode.h"
#include "internal.h"
#include "vendor_memory.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#if !MCU_OPTIMIZE
#include "hb.h"
#include "hb-ft.h"
#endif
enum {
    ASTER_MAX_FONTS = 32,
    ASTER_TEXT_FINALIZERS = 64,
    ASTER_GLYPH_BUCKETS = 256,
    ASTER_FONT_PAGE_SHIFT = 12,
    ASTER_FONT_PAGE_SIZE = 1u << ASTER_FONT_PAGE_SHIFT,
    ASTER_FONT_PAGE_BUCKETS = 128
};
typedef struct FontStreamPage {
    struct FontStreamPage *next, *prev, *bucket_next;
    uint32_t font_id;
    uint64_t page;
    size_t valid;
    bool in_use;
    uint8_t data[ASTER_FONT_PAGE_SIZE];
} FontStreamPage;
typedef struct {
    AsterText *text;
    AsterResource *resource;
    AsterFontStream host_stream;
    unsigned char *memory;
    size_t memory_size;
    uint64_t file_size;
    AsterFontRange *ranges;
    size_t range_count;
    uint32_t id;
    bool fallback;
    FT_StreamRec stream;
    FT_Face face;
#if !MCU_OPTIMIZE
    bool shaping_invalid;
    hb_font_t *hb,*hb_base;
#endif
    AsterStatus io_status;
    int size;
    uint64_t ascii_known[2];
    uint64_t ascii_covered[2];
    AstfFont astf;
} AsterFont;
typedef struct { uint32_t font_id,cp; uint8_t covered,valid; } TextCmapCache;
typedef struct AsterGlyphCache {
    struct AsterGlyphCache *next, *prev, *bucket_next;
    uint32_t font, glyph;
    int size, left, top;
    bool bold;
    unsigned width, height;
    size_t bytes;
    uint8_t pixels[];
} AsterGlyphCache;
typedef struct TextLayoutCache TextLayoutCache;
typedef struct {uint32_t font;float size;uint64_t used;AsterFontMetrics metrics;} TextMetricCache;
typedef struct {
    uint64_t hash;
    float size,first_line_indent,min_width,max_width;
    uint32_t fonts[4];
    uint16_t length;
    uint8_t font_count,direction,flags,lang_len,valid;
    char lang[12];
    char text[96];
} TextIntrinsicCache;
#if MCU_OPTIMIZE
typedef struct {
    uint32_t codepoint,font,glyph;
    int size_key,advance_26_6;
} TextNominalGlyph;
#endif
#if !MCU_OPTIMIZE
enum { TEXT_SHAPE_CACHE_SLOTS = 64, TEXT_SHAPE_CACHE_MAX_LEN = 32 };
typedef struct {
    uint32_t codepoint;
    int32_t x_advance;
    int16_t x_offset, y_offset;
} TextShapedGlyph;
typedef struct {
    uint64_t hash;
    uint32_t font_id;
    int size;
    hb_script_t script;
    uint8_t len, glyph_count, lang_len, valid;
    char lang[12];
    uint8_t chars[TEXT_SHAPE_CACHE_MAX_LEN];
    uint8_t clusters[TEXT_SHAPE_CACHE_MAX_LEN];
    TextShapedGlyph glyphs[TEXT_SHAPE_CACHE_MAX_LEN];
} TextShapeEntry;
#endif
struct AsterText {
    Aster *owner;
    AsterVendorScope scope;
    struct FT_MemoryRec_ memory;
    FT_Library library;
    AsterFont fonts[ASTER_MAX_FONTS];
    size_t font_count;
#if MCU_OPTIMIZE
    TextNominalGlyph nominal[128];
#else
    hb_buffer_t *hb_buffer;
    TextShapeEntry shape_cache[TEXT_SHAPE_CACHE_SLOTS];
    size_t finalizer_count;
    void (*finalizers[ASTER_TEXT_FINALIZERS])(void);
#endif
    TextCmapCache cmap_cache[256];
    AsterTextLayout *layouts;
    AsterGlyphCache *cache_first, *cache_last, *cache_buckets[ASTER_GLYPH_BUCKETS];
    size_t cache_limit, cache_bytes;
    TextLayoutCache *layout_first,*layout_last,*layout_buckets[128];
    size_t layout_limit,layout_bytes;
    uint64_t layout_hits,layout_misses;
    TextMetricCache metric_cache[32];
    uint64_t metric_tick;
    TextIntrinsicCache intrinsic_cache[128];
    AsterFontCacheTier stream_tier;
    FontStreamPage *stream_pool;
    size_t stream_capacity;
    FontStreamPage *stream_first, *stream_last, *stream_buckets[ASTER_FONT_PAGE_BUCKETS];
};
typedef struct { uint32_t begin,end,line; float leading,trailing; uint8_t level; bool paragraph_rtl; } TextCaretCell;
typedef struct { size_t count; uint32_t length; TextCaretCell cells[]; } TextCaretMap;
typedef struct { uint32_t line,box; float shift; } TextVerticalPosition;
typedef struct { uint32_t first,end; float min_y,max_y; } TextSpanGlyphRange;
struct AsterTextLayout {
    AsterTextLayout *next, *prev;
    AsterText *text;
    AsterTextMetrics metrics;
    AsterGlyph *glyphs;
    size_t capacity;
    AsterTextLine *lines;
    size_t line_capacity;
    TextCaretMap *carets;
    TextVerticalPosition *vertical;
    size_t vertical_count,vertical_capacity;
    TextSpanGlyphRange *span_ranges;
    uint32_t span_range_count;
    size_t references;
};
void text_layout_build_span_ranges(AsterTextLayout *l);
/* Slots never move: FreeType retains the address of the embedded stream. */
static inline AsterFont *aster_font(AsterText *t,uint32_t id)
{
    AsterFont *f=&t->fonts[id&31u];
    return f->face && f->id==id ? f : NULL;
}
void aster_font_dispose(AsterText *,AsterFont *);
#if MCU_OPTIMIZE
AsterStatus text_nominal_glyph(AsterText *,AsterFont *,uint32_t,TextNominalGlyph *);
#else
AsterStatus aster_font_rebuild(AsterText *,AsterFont *);
#endif
bool aster_font_covers(AsterText *,AsterFont *,uint32_t codepoint);
AsterStatus aster_font_size(AsterText *text, uint32_t font, int size);
AsterStatus aster_text_error(AsterText *text, AsterStatus fallback);
void text_glyph_cache_remove_font(AsterText *text, uint32_t font);
void text_stream_cache_remove_font(AsterText *text, uint32_t font);
void text_stream_cache_clear(AsterText *text);
#endif
