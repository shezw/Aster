/* Aster | A S T E R | Static Bitmap Font (.astf) Loader | 2026-12-03
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "static_font.h"
#include "internal.h"
#include <string.h>

bool astf_validate(const uint8_t *data, size_t size, AstfFont *out)
{
    if (!data || !out || size < sizeof(AstfHeader)) return false;
    if (((uintptr_t)data & 3u) != 0) return false;
    const AstfHeader *h = (const AstfHeader *)data;
    if (h->magic != ASTF_MAGIC || h->version != ASTF_VERSION) return false;
    if (!h->face_count || h->total_bytes > size || h->total_bytes < sizeof(AstfHeader)) return false;
    if (!h->units_per_em) return false;

    size_t map_len = (size_t)h->max_glyph_id + 1u;
    if (h->glyph_map_off < sizeof(AstfHeader) || h->glyph_map_off > h->total_bytes ||
        map_len > h->total_bytes - h->glyph_map_off)
        return false;

    if ((h->faces_off & 3u) != 0 || h->faces_off < sizeof(AstfHeader) || h->faces_off > h->total_bytes)
        return false;
    size_t faces_bytes = (size_t)h->face_count * sizeof(AstfFace);
    if (faces_bytes > h->total_bytes - h->faces_off) return false;

    const AstfFace *faces = (const AstfFace *)(data + h->faces_off);
    for (uint16_t i = 0; i < h->face_count; ++i) {
        const AstfFace *f = &faces[i];
        if (i > 0) {
            const AstfFace *prev = &faces[i - 1u];
            if (prev->size_26_6 > f->size_26_6 ||
                (prev->size_26_6 == f->size_26_6 && prev->bold >= f->bold))
                return false;
        }
        for (unsigned c = 0; c < ASTF_ASCII_COUNT; ++c) {
            const AstfGlyph *g = &f->glyphs[c];
            if (g->width && g->height) {
                size_t stride = ((size_t)g->width + 3u) & ~(size_t)3u;
                size_t bytes = stride * (size_t)g->height;
                if (!g->bitmap_off || (g->bitmap_off & 3u) != 0 ||
                    g->bitmap_off > h->total_bytes || bytes > h->total_bytes - g->bitmap_off)
                    return false;
            }
        }
    }

    out->base = data;
    out->size = h->total_bytes;
    out->header = h;
    out->glyph_map = data + h->glyph_map_off;
    out->faces = faces;
    return true;
}

AsterStatus astf_load_sidecar(Aster *owner, const char *font_path, AstfFont *out)
{
    if (!owner || !font_path || !*font_path || !out) return ASTER_OK;
    memset(out, 0, sizeof(*out));

    size_t len = strlen(font_path);
    const char *dot = strrchr(font_path, '.');
    const char *slash = strrchr(font_path, '/');
    size_t stem = (dot && (!slash || dot > slash)) ? (size_t)(dot - font_path) : len;
    if (stem + 5u >= 512u) return ASTER_OK;

    char sidecar[512];
    memcpy(sidecar, font_path, stem);
    memcpy(sidecar + stem, ".astf", 6u);

    AsterResource *r = NULL;
    AsterStatus open_st = aster_resource_open(owner, sidecar, &r);
    if (open_st == ASTER_NOMEM) return ASTER_NOMEM;
    if (open_st != ASTER_OK || !r) return ASTER_OK;

    uint64_t rsize = aster_resource_size(r);
    if (rsize < sizeof(AstfHeader) || rsize > (uint64_t)(4u * 1024u * 1024u)) {
        aster_resource_close(r);
        return ASTER_OK;
    }

    const void *mapped = aster_resource_map(r);
    if (mapped && (((uintptr_t)mapped & 3u) == 0)) {
        if (astf_validate((const uint8_t *)mapped, (size_t)rsize, out)) {
            out->mapped_resource = r;
            return ASTER_OK;
        }
        aster_resource_close(r);
        memset(out, 0, sizeof(*out));
        return ASTER_OK;
    }

    uint8_t *buf = (uint8_t *)aster_allocate(owner, (size_t)rsize);
    if (!buf) {
        aster_resource_close(r);
        return ASTER_NOMEM;
    }
    size_t got = 0;
    AsterStatus st = aster_resource_read(r, buf, (size_t)rsize, &got);
    aster_resource_close(r);
    if ((st != ASTER_OK && st != ASTER_EOF) || got != (size_t)rsize ||
        !astf_validate(buf, got, out)) {
        aster_free(owner, buf);
        memset(out, 0, sizeof(*out));
        return st == ASTER_NOMEM ? ASTER_NOMEM : ASTER_OK;
    }
    out->owned_copy = buf;
    return ASTER_OK;
}

void astf_unload(Aster *owner, AstfFont *font)
{
    if (!font) return;
    if (font->mapped_resource) aster_resource_close(font->mapped_resource);
    if (font->owned_copy && owner) aster_free(owner, font->owned_copy);
    memset(font, 0, sizeof(*font));
}
