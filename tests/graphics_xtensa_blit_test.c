/* Aster | Differential check of Xtensa blit selection and edge geometry.
 * Use reference rows on the host. graphics_xtensa_rows_test.c checks
 * the actual assembly on the target. */
#include "aster/graphics.h"
#include "posix.h"
#include "vendor_memory.h"
#include "platform/xtensa/cairo_blit.h"
#include "platform/xtensa/rows.h"
#include <stdio.h>
#include <string.h>

static uint32_t rng(void)
{
    static uint32_t state = 0x7234abcdu;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static uint32_t pixel(void)
{
    unsigned a = rng() & 255;
    if (a < 48) return 0;
    if (a > 215) a = 255;
    return a << 24 | (rng() % (a + 1)) << 16 | (rng() % (a + 1)) << 8 | (rng() % (a + 1));
}

void aster_xtensa_mix_over(uint32_t *d, const uint32_t *a, int n, const uint32_t *b, unsigned k)
{
    for (int j = 0; j < n; ++j) {
        unsigned inverse = 0;
        uint32_t result = 0;
        for (int shift = 24; shift >= 0; shift -= 8) {
            unsigned x = (a[j] >> shift) & 255, y = (b[j] >> shift) & 255;
            unsigned s = (x * (256 - k) + y * k) >> 8;
            if (shift == 24) inverse = 255 - s;
            unsigned z = (d[j] >> shift) & 255;
            result |= (s + (z * inverse + 127) / 255) << shift;
        }
        d[j] = result;
    }
}

void aster_xtensa_over(uint32_t *d, const uint32_t *a, int n)
{
    aster_xtensa_mix_over(d, a, n, a, 0);
}

enum { W = 37, H = 25, STRIDE = W + 4, TRIALS = 12000 };

static bool render(uint32_t *dst, uint32_t *src, int w, int h, double tx, double ty,
                   int cx, int cy, int cw, int ch, bool fast)
{
    cairo_surface_t *surface = cairo_image_surface_create_for_data((unsigned char *)dst,
        CAIRO_FORMAT_ARGB32, W, H, STRIDE * 4);
    cairo_t *cr = cairo_create(surface);
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_GRAY);
    cairo_rectangle(cr, cx, cy, cw, ch);
    cairo_clip(cr);
    cairo_translate(cr, tx, ty);
    bool ok;
    if (fast) {
        cairo_matrix_t m;
        cairo_get_matrix(cr, &m);
        ok = aster_xtensa_cairo_blit(cr, &m, src, w, h, false);
    } else {
        cairo_surface_t *image = cairo_image_surface_create_for_data((unsigned char *)src,
            CAIRO_FORMAT_ARGB32, w, h, w * 4);
        cairo_set_source_surface(cr, image, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
        cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
        cairo_rectangle(cr, 0, 0, w, h);
        cairo_clip(cr);
        cairo_paint(cr);
        cairo_surface_destroy(image);
        ok = cairo_status(cr) == CAIRO_STATUS_SUCCESS;
    }
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    return ok;
}

static int compare_images(void)
{
    uint32_t src[W * H], ref[STRIDE * H], test[STRIDE * H];
    int hits[3] = {0};
    for (int t = 0; t < TRIALS; ++t) {
        int w = 1 + rng() % W, h = 1 + rng() % H;
        double f = (1 + rng() % 255) / 256.0;
        if (t & 1) f = (rng() % 1000001) / 1000000.0;
        int axis = t % 3;
        double tx = (int)(rng() % 13) - 5 + (axis == 1 ? f : 0);
        double ty = (int)(rng() % 11) - 4 + (axis == 2 ? f : 0);
        int cx = t % 4 ? 0 : rng() % W, cy = t % 4 ? 0 : rng() % H;
        int cw = t % 4 ? W : 1 + rng() % (W - cx), ch = t % 4 ? H : 1 + rng() % (H - cy);
        for (int i = 0; i < w * h; ++i) src[i] = pixel();
        for (int i = 0; i < STRIDE * H; ++i) ref[i] = pixel();
        memcpy(test, ref, sizeof(ref));
        if (!render(test, src, w, h, tx, ty, cx, cy, cw, ch, true)) {
            if (memcmp(test, ref, sizeof(test))) return 2;
            continue;
        }
        ++hits[axis];
        if (!render(ref, src, w, h, tx, ty, cx, cy, cw, ch, false)) return 3;
        for (int i = 0; i < STRIDE * H; ++i) {
            if (test[i] == ref[i]) continue;
            fprintf(stderr, "trial=%d size=%dx%d translation=%.9f,%.9f clip=%d,%d %dx%d at=%d,%d "
                    "got=%08x want=%08x\n", t, w, h, tx, ty, cx, cy, cw, ch, i % STRIDE,
                    i / STRIDE, (unsigned)test[i], (unsigned)ref[i]);
            return 1;
        }
    }
    printf("Cairo %s, integer=%d horizontal=%d vertical=%d\n",
           cairo_version_string(), hits[0], hits[1], hits[2]);
    return hits[0] < 1000 || hits[1] < 1000 || hits[2] < 1000;
}

static int check_fallbacks(void)
{
    uint32_t data[64] = {0}, src[4] = {0xffffffffu};
    cairo_surface_t *surface = cairo_image_surface_create_for_data((unsigned char *)data,
        CAIRO_FORMAT_ARGB32, 8, 8, 32);
    cairo_t *cr = cairo_create(surface);
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_GRAY);
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    bool accepted = aster_xtensa_cairo_blit(cr, &m, data, 2, 2, false);
    cairo_translate(cr, 0.5, 0);
    cairo_get_matrix(cr, &m);
    accepted |= aster_xtensa_cairo_blit(cr, &m, src, 2, 2, true);
    cairo_translate(cr, 0, 0.5);
    cairo_get_matrix(cr, &m);
    accepted |= aster_xtensa_cairo_blit(cr, &m, src, 2, 2, false);
    cairo_scale(cr, 1.2, 1.0);
    cairo_get_matrix(cr, &m);
    accepted |= aster_xtensa_cairo_blit(cr, &m, src, 2, 2, false);
    cairo_identity_matrix(cr);
    cairo_get_matrix(cr, &m);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    accepted |= aster_xtensa_cairo_blit(cr, &m, src, 2, 2, false);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    cairo_rectangle(cr, 0, 0, 1, 1);
    cairo_rectangle(cr, 3, 3, 1, 1);
    cairo_clip(cr);
    accepted |= aster_xtensa_cairo_blit(cr, &m, src, 2, 2, false);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    return accepted || memcmp(data, (uint32_t[64]){0}, sizeof(data));
}

int main(void)
{
    AsterConfig config;
    aster_config_init(&config);
    config.platform = aster_posix_platform();
    Aster *owner = NULL;
    AsterGraphics *graphics = NULL;
    if (aster_create(&config, &owner) != ASTER_OK) return 1;
    if (aster_graphics_create(owner, ASTER_CAIRO, &graphics) != ASTER_OK) {
        aster_destroy(owner);
        return 1;
    }
    AsterVendorScope scope = {.owner = owner};
    AsterVendorScope *prev = aster_vendor_enter(&scope);
    int failed = check_fallbacks() || compare_images() || scope.failed;
    aster_vendor_leave(prev);
    aster_graphics_destroy(graphics);
    return aster_destroy(owner) != ASTER_OK || failed;
}
