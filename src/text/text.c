/* Aster | A S T E R | 2026-12-30
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_internal.h"
#include "layout_cache.h"
#include "visibility.h"
#include "miniz_tinfl.h"
#if ASTER_WOFF2_COMPILED
#include "brotli/decode.h"
#endif
#include <stdatomic.h>
#include <limits.h>
#include <math.h>
#include <string.h>

static atomic_flag text_in_use = ATOMIC_FLAG_INIT;
static Aster *text_domain_owner;
static size_t text_domain_refs;

static void *xf_mem_alloc(void *user, size_t bytes)
{
    (void)user;
    return bytes > 0 ? aster_vendor_malloc(bytes) : NULL;
}

static void xf_mem_free(void *user, void *block)
{
    (void)user;
    aster_vendor_free(block);
}

static void *xf_mem_realloc(void *user, void *block, size_t old_bytes, size_t new_bytes)
{
    (void)user;
    (void)old_bytes;
    return aster_vendor_realloc(block, new_bytes);
}

typedef struct {
    tinfl_decompressor inflator;
} WoffInflateScratch;

static XF_SfntStatus xf_woff_zlib_inflate(void *user, const uint8_t *src, size_t src_len,
                                          uint8_t *dst, size_t dst_len)
{
    AsterText *t = user;
    WoffInflateScratch *sc = aster_vendor_malloc(sizeof(*sc));
    if (!sc) return XF_SFNT_ERR_NOMEM;
    tinfl_init(&sc->inflator);
    size_t in_bytes = src_len, out_bytes = dst_len;
    tinfl_status st = tinfl_decompress(&sc->inflator, src, &in_bytes, dst, dst, &out_bytes,
                                       TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    aster_vendor_free(sc);
    if (t->scope.failed) return XF_SFNT_ERR_NOMEM;
    return (st == TINFL_STATUS_DONE && out_bytes == dst_len) ? XF_SFNT_OK : XF_SFNT_ERR_CORRUPT;
}

#if ASTER_WOFF2_COMPILED
static XF_SfntStatus xf_woff2_brotli_decompress(void *user, const uint8_t *src, size_t src_len,
                                                uint8_t *dst, size_t *inout_dst_len)
{
    AsterText *t = user;
    BrotliDecoderResult res = BrotliDecoderDecompress(src_len, src, inout_dst_len, dst);
    if (t->scope.failed) return XF_SFNT_ERR_NOMEM;
    return (res == BROTLI_DECODER_RESULT_SUCCESS) ? XF_SFNT_OK : XF_SFNT_ERR_CORRUPT;
}
#endif

AsterStatus aster_xf_status(AsterText *t, XF_SfntStatus st)
{
    if (t->scope.failed || st == XF_SFNT_ERR_NOMEM) return aster_text_error(t, ASTER_NOMEM);
    switch (st) {
        case XF_SFNT_OK:              return aster_text_error(t, ASTER_OK);
        case XF_SFNT_ERR_INVALID:     return aster_text_error(t, ASTER_INVALID);
        case XF_SFNT_ERR_LIMIT:       return aster_text_error(t, ASTER_LIMIT);
        case XF_SFNT_ERR_IO:          return aster_text_error(t, ASTER_IO);
        case XF_SFNT_ERR_UNSUPPORTED: return aster_text_error(t, ASTER_UNSUPPORTED);
        case XF_SFNT_ERR_NOT_FOUND:   return aster_text_error(t, ASTER_NOT_FOUND);
        case XF_SFNT_ERR_CORRUPT:
        default:                      return aster_text_error(t, ASTER_CORRUPT);
    }
}

AsterStatus aster_text_error(AsterText *t, AsterStatus fallback)
{
    AsterStatus status = t->scope.failed ? ASTER_NOMEM : fallback;
    bool read_failed = false;
    for (size_t i = 0; i < ASTER_MAX_FONTS; ++i) {
        if (t->fonts[i].io_status != ASTER_OK) {
            read_failed = true;
            if (status != ASTER_NOMEM) status = t->fonts[i].io_status;
        }
    }
    if (t->scope.failed || read_failed) {
#if MCU_OPTIMIZE
        memset(t->nominal, 0, sizeof(t->nominal));
#endif
    }
    return status;
}

static void close_text(void *text) { aster_text_destroy(text); }

AsterStatus aster_text_create(Aster *owner, size_t cache_bytes, AsterText **out)
{
    if (!owner || !out) return ASTER_INVALID;
    *out = NULL;
    if (owner->closed) return ASTER_CLOSED;
    Aster *domain = owner->presentation_owner;
    Aster *dom = domain ? domain : owner;
    if (owner->text) return ASTER_BUSY;
    if (domain && text_domain_owner != domain) return ASTER_BUSY;
    bool acquired = false;
    if (!domain) {
        if (text_domain_refs == 0) {
            if (atomic_flag_test_and_set(&text_in_use)) return ASTER_BUSY;
            text_domain_owner = owner;
            acquired = true;
        } else if (text_domain_owner != owner) {
            return ASTER_BUSY;
        }
    }
    AsterText *t = aster_allocate(owner, sizeof(*t));
    if (!t) {
        if (acquired) { text_domain_owner = NULL; atomic_flag_clear(&text_in_use); }
        return ASTER_NOMEM;
    }
    ++text_domain_refs;
    memset(t, 0, sizeof(*t));
    t->owner = owner;
    t->cache_limit = cache_bytes;
    for (uint32_t i = 0; i < ASTER_MAX_FONTS; ++i) {
        t->fonts[i].id = i;
        t->fonts[i].text = t;
    }
    t->scope = (AsterVendorScope){ .owner = dom, .tag = dom };
    t->xf_alloc = (XF_SfntAlloc){
        .user = t,
        .alloc = xf_mem_alloc,
        .realloc_fn = xf_mem_realloc,
        .free_fn = xf_mem_free
    };
    t->xf_decompress = (XF_SfntDecompress){
        .user = t,
        .zlib_inflate = xf_woff_zlib_inflate,
#if ASTER_WOFF2_COMPILED
        .brotli_decompress = xf_woff2_brotli_decompress,
#endif
    };
    owner->text = t;
    owner->text_close = close_text;
    *out = t;
    return ASTER_OK;
}

AsterStatus aster_font_size(AsterText *t, uint32_t font, int size)
{
    AsterFont *f = aster_font(t, font);
    if (!f) return ASTER_INVALID;
    f->size = size;
    return ASTER_OK;
}

size_t aster_text_font_count(const AsterText *t) { return t ? t->font_count : 0; }

void aster_text_trim_cache(AsterText *t)
{
    if (!t) return;
    text_layout_cache_clear(t);
    text_stream_cache_clear(t);
    memset(t->metric_cache, 0, sizeof(t->metric_cache));
#if MCU_OPTIMIZE
    memset(t->nominal, 0, sizeof(t->nominal));
#else
    memset(t->shape_cache, 0, sizeof(t->shape_cache));
#endif
    if (t->uncached_pixels) {
        aster_free(t->owner, t->uncached_pixels);
        t->uncached_pixels = NULL;
        t->uncached_bytes = 0;
    }
    while (t->cache_first) {
        AsterGlyphCache *c = t->cache_first;
        t->cache_first = c->next;
        aster_free(t->owner, c);
    }
    t->cache_last = NULL;
    memset(t->cache_buckets, 0, sizeof(t->cache_buckets));
    t->cache_bytes = 0;
}

void aster_text_destroy(AsterText *t)
{
    if (!t) return;
    Aster *owner = t->owner;
    bool last = (text_domain_refs <= 1u);
    if (text_domain_refs) --text_domain_refs;
    AsterVendorScope *previous = aster_vendor_enter(&t->scope);
    aster_text_trim_cache(t);
    /* Owner destruction invalidates every outstanding public handle. */
    while (t->layouts) {
        t->layouts->references = 1;
        aster_text_layout_destroy(t->layouts);
    }
    for (size_t i = 0; i < ASTER_MAX_FONTS; ++i) aster_font_dispose(t, &t->fonts[i]);
    aster_vendor_leave(previous);
    if (owner->text == t) { owner->text = NULL; owner->text_close = NULL; }
    aster_free(owner, t);
    if (last) { text_domain_owner = NULL; atomic_flag_clear(&text_in_use); }
}

AsterStatus text_slice_ink(const AsterTextLayout *source, const TextGlyphSlice *slices, size_t count, AsterTextLayout **out)
{
    *out = NULL;
    size_t total = 0;
    for (size_t i = 0; i < count; ++i) {
        if (slices[i].first > source->metrics.glyphs || slices[i].count > source->metrics.glyphs - slices[i].first ||
            slices[i].count > SIZE_MAX / sizeof(AsterGlyph) - total) return ASTER_LIMIT;
        total += slices[i].count;
    }
    AsterText *t = source->text;
    AsterTextLayout *ink = aster_allocate(t->owner, sizeof(*ink));
    if (!ink) return ASTER_NOMEM;
    *ink = (AsterTextLayout){ .text = t, .next = t->layouts, .references = 1 };
    if (ink->next) ink->next->prev = ink;
    t->layouts = ink;
    if (total) {
        ink->glyphs = aster_allocate(t->owner, total * sizeof(*ink->glyphs));
        if (!ink->glyphs) { aster_text_layout_destroy(ink); return ASTER_NOMEM; }
        for (size_t i = 0; i < count; ++i) if (slices[i].count) {
            memcpy(ink->glyphs + ink->metrics.glyphs, source->glyphs + slices[i].first, slices[i].count * sizeof(*ink->glyphs));
            ink->metrics.glyphs += slices[i].count;
        }
        text_layout_build_span_ranges(ink);
    }
    *out = ink;
    return ASTER_OK;
}

void text_layout_build_span_ranges(AsterTextLayout *l)
{
    if (!l || l->span_ranges || l->metrics.glyphs <= 32u || !l->glyphs) return;
    uint32_t max_span = 0;
    for (size_t i = 0; i < l->metrics.glyphs; ++i) {
        if (l->glyphs[i].span > max_span) max_span = l->glyphs[i].span;
    }
    if (max_span == 0u || max_span >= UINT32_MAX / 2u) return;
    uint32_t count = max_span + 1u;
    if ((size_t)count > SIZE_MAX / sizeof(TextSpanGlyphRange)) return;
    TextSpanGlyphRange *ranges = aster_allocate(l->text->owner, (size_t)count * sizeof(*ranges));
    if (!ranges) return;
    for (uint32_t s = 0; s < count; ++s) {
        ranges[s].first = UINT32_MAX; ranges[s].end = 0u;
        ranges[s].min_y = INFINITY; ranges[s].max_y = -INFINITY;
    }
    for (size_t i = 0; i < l->metrics.glyphs; ++i) {
        const AsterGlyph *g = &l->glyphs[i];
        uint32_t s = g->span;
        if (ranges[s].first == UINT32_MAX) ranges[s].first = (uint32_t)i;
        ranges[s].end = (uint32_t)i + 1u;
        if (g->invisible) continue;
        const AsterFont *af = aster_font(l->text, g->font);
        int upem = 0, xmin = 0, ymin = 0, xmax = 0, ymax = 0;
        if (af) {
            if (af->astf.header) {
                const AstfHeader *h = af->astf.header;
                upem = h->units_per_em; xmin = h->bbox_xmin; ymin = h->bbox_ymin; xmax = h->bbox_xmax; ymax = h->bbox_ymax;
            } else if (af->face) {
                upem = af->info.units_per_em;
                xmin = af->info.bbox_xmin; ymin = af->info.bbox_ymin;
                xmax = af->info.bbox_xmax; ymax = af->info.bbox_ymax;
            }
        }
        if (!af || !upem || xmax <= xmin || ymax <= ymin) {
            ranges[s].min_y = -INFINITY; ranges[s].max_y = INFINITY;
        } else {
            double scale = (double)g->size_26_6 / (64.0 * upem);
            double pad = 2.0 + (g->bold ? ceil((double)g->size_26_6 / (64.0 * 24.0)) : 0.0);
            float gy0 = (float)(g->y - ymax * scale - pad);
            float gy1 = (float)(g->y - ymin * scale + pad);
            if (gy0 < ranges[s].min_y) ranges[s].min_y = gy0;
            if (gy1 > ranges[s].max_y) ranges[s].max_y = gy1;
        }
    }
    l->span_ranges = ranges;
    l->span_range_count = count;
}

void text_layout_retain(AsterTextLayout *l)
{
    if (l) ++l->references;
}

void aster_text_layout_destroy(AsterTextLayout *l)
{
    if (!l) return;
    if (--l->references) return;
    if (l->prev) l->prev->next = l->next; else l->text->layouts = l->next;
    if (l->next) l->next->prev = l->prev;
    aster_free(l->text->owner, l->span_ranges);
    aster_free(l->text->owner, l->vertical);
    aster_free(l->text->owner, l->carets);
    aster_free(l->text->owner, l->glyphs);
    aster_free(l->text->owner, l->lines);
    aster_free(l->text->owner, l);
}

AsterTextMetrics aster_text_metrics(const AsterTextLayout *l)
{ return l ? l->metrics : (AsterTextMetrics){0}; }
const AsterGlyph *aster_text_glyphs(const AsterTextLayout *l) { return l ? l->glyphs : NULL; }
const AsterTextLine *aster_text_lines(const AsterTextLayout *l) { return l ? l->lines : NULL; }
