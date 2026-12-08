/* Aster | Static Bitmap Font (.astf) Public C11 Wire Format ABI | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_ASTF_H
#define ASTER_ASTF_H

#include "aster/text.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ASTF_MAGIC           UINT32_C(0x46545341) /* "ASTF" */
#define ASTF_VERSION         1u
#define ASTF_ASCII_FIRST     0x20u
#define ASTF_ASCII_LAST      0x7Eu
#define ASTF_ASCII_COUNT     95u
#define ASTF_FLAG_NO_KERNING UINT32_C(1)
#define ASTF_FLAG_BOLD_FACE  UINT32_C(2)
/* When set, the trailing 32 bytes [total_bytes - 32 .. total_bytes) store the exact
 * SHA-256 digest of the source .ttf/.otf file, verified at sidecar load time. */
#define ASTF_FLAG_HAS_SHA256 UINT32_C(4)
#define ASTF_SHA256_SIZE     32u

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t face_count;
    uint32_t total_bytes;
    uint32_t flags;
    uint16_t units_per_em;
    uint16_t max_glyph_id;
    int16_t  bbox_xmin, bbox_ymin, bbox_xmax, bbox_ymax;
    int16_t  ascender, descender, height;
    uint16_t reserved;
    uint32_t glyph_map_off; /* offset to uint8_t[max_glyph_id + 1] */
    uint32_t faces_off;     /* offset to AstfFace[face_count] (4-byte aligned) */
} AstfHeader;

typedef struct {
    uint16_t glyph_id;
    int16_t  advance_26_6;
    int16_t  left;
    int16_t  top;
    uint16_t width;
    uint16_t height;
    uint32_t bitmap_off; /* 4-byte aligned offset from file start; 0 if empty */
} AstfGlyph;

typedef struct {
    int32_t  size_26_6;
    uint8_t  bold;
    uint8_t  pad[3];
    float    size_px;
    AsterFontMetrics metrics;
    AstfGlyph glyphs[ASTF_ASCII_COUNT];
} AstfFace;

/* Pure structural wire validator for a .astf image (no graphics/FreeType dependency). */
bool aster_astf_validate_bytes(const uint8_t *data, size_t size);

static inline const uint8_t *astf_source_sha256(const uint8_t *base, const AstfHeader *h)
{
    if (!base || !h || (h->flags & ASTF_FLAG_HAS_SHA256) == 0)
        return NULL;
    if (h->total_bytes < sizeof(AstfHeader) + ASTF_SHA256_SIZE)
        return NULL;
    return base + (h->total_bytes - ASTF_SHA256_SIZE);
}

#ifdef __cplusplus
}
#endif

#endif /* ASTER_ASTF_H */
