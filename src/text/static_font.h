/* Aster | A S T E R | Static Bitmap Font (.astf) Internal Loader | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_STATIC_FONT_H
#define ASTER_TEXT_STATIC_FONT_H
#include "aster/astf.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const uint8_t *base;
    size_t size;
    const AstfHeader *header;
    const uint8_t *glyph_map;
    const AstfFace *faces;
    AsterResource *mapped_resource; /* Non-NULL when zero-copy mapped from ROM. */
    uint8_t *owned_copy;            /* Non-NULL when loaded into heap memory. */
} AstfFont;

bool astf_validate(const uint8_t *data, size_t size, AstfFont *out);
AsterStatus astf_load_sidecar(Aster *owner, const char *font_path, AstfFont *out);
void astf_unload(Aster *owner, AstfFont *font);

static inline const AstfFace *astf_find_face(const AstfFont *font, int32_t size_26_6, bool bold)
{
    if (!font || !font->header) return NULL;
    uint8_t b = bold ? 1u : 0u;
    uint16_t lo = 0, hi = font->header->face_count;
    while (lo < hi) {
        uint16_t mid = (uint16_t)(lo + ((hi - lo) >> 1));
        const AstfFace *f = &font->faces[mid];
        if (f->size_26_6 < size_26_6 || (f->size_26_6 == size_26_6 && f->bold < b))
            lo = (uint16_t)(mid + 1u);
        else if (f->size_26_6 > size_26_6 || f->bold > b)
            hi = mid;
        else
            return f;
    }
    return NULL;
}

static inline const AstfFace *astf_find_face_any_weight(const AstfFont *font, int32_t size_26_6)
{
    if (!font || !font->header) return NULL;
    uint16_t lo = 0, hi = font->header->face_count;
    while (lo < hi) {
        uint16_t mid = (uint16_t)(lo + ((hi - lo) >> 1));
        const AstfFace *f = &font->faces[mid];
        if (f->size_26_6 < size_26_6) lo = (uint16_t)(mid + 1u);
        else if (f->size_26_6 > size_26_6) hi = mid;
        else return f;
    }
    return NULL;
}

static inline const AstfGlyph *astf_glyph_for_id(const AstfFont *font, uint32_t glyph_id,
                                                  int32_t size_26_6, bool bold,
                                                  const uint8_t **out_pixels)
{
    if (!font || !font->header || glyph_id > font->header->max_glyph_id) return NULL;
    uint8_t idx = font->glyph_map[glyph_id];
    if (idx >= ASTF_ASCII_COUNT) return NULL;
    const AstfFace *face = astf_find_face(font, size_26_6, bold);
    if (!face) return NULL;
    const AstfGlyph *g = &face->glyphs[idx];
    if (g->glyph_id != (uint16_t)glyph_id) return NULL;
    if (out_pixels)
        *out_pixels = (g->width && g->height && g->bitmap_off) ? (font->base + g->bitmap_off) : NULL;
    return g;
}

#ifdef __cplusplus
}
#endif
#endif
