/* Aster | A S T E R | Static Bitmap Font (.astf) Loader | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "static_font.h"
#include "aster/pbt.h"
#include "internal.h"
#include <string.h>

bool astf_validate(const uint8_t *data, size_t size, AstfFont *out)
{
    if (!out || !aster_astf_validate_bytes(data, size)) return false;
    const AstfHeader *h = (const AstfHeader *)data;
    out->base = data;
    out->size = h->total_bytes;
    out->header = h;
    out->glyph_map = data + h->glyph_map_off;
    out->faces = (const AstfFace *)(data + h->faces_off);
    return true;
}

static bool astf_verify_source_font(Aster *owner, const char *font_path, const uint8_t expected[32])
{
    AsterResource *src = NULL;
    if (aster_resource_open(owner, font_path, &src) != ASTER_OK || !src)
        return false;
    uint64_t fsize = aster_resource_size(src);
    uint8_t digest[32];
    const void *mapped = aster_resource_map(src);
    if (mapped) {
        pbt_sha256(mapped, (size_t)fsize, digest);
        aster_resource_close(src);
        return memcmp(digest, expected, 32) == 0;
    }
    PbtSha256Ctx sha;
    pbt_sha256_init(&sha);
    uint8_t chunk[4096];
    uint64_t remaining = fsize;
    bool ok = true;
    while (remaining > 0) {
        size_t want = remaining > sizeof(chunk) ? sizeof(chunk) : (size_t)remaining;
        size_t got = 0;
        AsterStatus st = aster_resource_read(src, chunk, want, &got);
        if ((st != ASTER_OK && st != ASTER_EOF) || got == 0) { ok = false; break; }
        pbt_sha256_update(&sha, chunk, got);
        remaining -= got;
    }
    aster_resource_close(src);
    if (!ok) return false;
    pbt_sha256_final(&sha, digest);
    return memcmp(digest, expected, 32) == 0;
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
            const uint8_t *sha = astf_source_sha256(out->base, out->header);
            if (!sha || astf_verify_source_font(owner, font_path, sha)) {
                out->mapped_resource = r;
                return ASTER_OK;
            }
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
    const uint8_t *sha = astf_source_sha256(out->base, out->header);
    if (sha && !astf_verify_source_font(owner, font_path, sha)) {
        aster_free(owner, buf);
        memset(out, 0, sizeof(*out));
        return ASTER_OK;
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
