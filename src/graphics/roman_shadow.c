/* Aster | A S T E R | Pure-C11 Roman Rounded-Box Shadow Coverage | 2026-12-30
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "shadow_mask.h"
#include "roman.h"
#include <limits.h>
#include <math.h>
#include <string.h>

void aster_flip_coverage(uint8_t *, const uint8_t *, size_t);

/* Evaluate rounded-box coverage on 8x8 tiles upscaled 4x (32x32 ARGB32 stack
 * buffer -> 4x16 = 64x64 analytic ellipse subpixel precision, zero heap). */
enum { TILE = 8, SCALE = 4, STILE = TILE * SCALE };

AsterStatus aster_roman_shadow_coverage(Aster *owner, uint8_t *pixels, uint32_t w, uint32_t h,
                                        unsigned pad, const AsterShadowShape *shape)
{
    (void)owner;
    if ((double)pad + shape->width > (double)(INT32_MAX / (SCALE * 32)) ||
        (double)pad + shape->height > (double)(INT32_MAX / (SCALE * 32))) {
        return ASTER_LIMIT;
    }

    const double (*r)[2] = shape->radius;
    bool mirror_x = shape->width == floor(shape->width) &&
                    !memcmp(r[0], r[1], sizeof(r[0])) &&
                    !memcmp(r[3], r[2], sizeof(r[0]));
    bool mirror_y = shape->height == floor(shape->height) &&
                    !memcmp(r[0], r[3], sizeof(r[0])) &&
                    !memcmp(r[1], r[2], sizeof(r[0]));
    uint32_t end_x = mirror_x ? (w + 1u) / 2u : (w - pad);
    uint32_t end_y = mirror_y ? (h + 1u) / 2u : (h - pad);

    uint32_t tile[STILE * STILE];
    uint8_t alpha[STILE * STILE];

    for (uint32_t y = pad; y < end_y; y += TILE) {
        for (uint32_t x = pad; x < end_x; x += TILE) {
            unsigned tw = (end_x - x < TILE) ? (end_x - x) : TILE;
            unsigned th = (end_y - y < TILE) ? (end_y - y) : TILE;
            double left   = (double)(x - pad);
            double top    = (double)(y - pad);
            double right  = shape->width - left - (double)tw;
            double bottom = shape->height - top - (double)th;

            /* Fast path: tile lies completely inside the flat opaque interior. */
            if (right >= 0.0 && bottom >= 0.0 &&
                (left >= r[0][0] || top >= r[0][1]) &&
                (right >= r[1][0] || top >= r[1][1]) &&
                (right >= r[2][0] || bottom >= r[2][1]) &&
                (left >= r[3][0] || bottom >= r[3][1])) {
                for (unsigned row = 0; row < th; ++row) {
                    memset(pixels + (size_t)(y + row) * w + x, 255, tw);
                }
                continue;
            }

            /* Fast path: tile lies strictly outside a rounded corner ellipse. */
            if (r[0][0] > 0.0 && r[0][1] > 0.0 && left + tw <= r[0][0] && top + th <= r[0][1]) {
                double dx = (r[0][0] - (left + tw)) / r[0][0];
                double dy = (r[0][1] - (top + th)) / r[0][1];
                if (dx * dx + dy * dy > 1.0001) continue;
            }
            if (r[1][0] > 0.0 && r[1][1] > 0.0 && right + tw <= r[1][0] && top + th <= r[1][1]) {
                double dx = (r[1][0] - (right + tw)) / r[1][0];
                double dy = (r[1][1] - (top + th)) / r[1][1];
                if (dx * dx + dy * dy > 1.0001) continue;
            }
            if (r[2][0] > 0.0 && r[2][1] > 0.0 && right + tw <= r[2][0] && bottom + th <= r[2][1]) {
                double dx = (r[2][0] - (right + tw)) / r[2][0];
                double dy = (r[2][1] - (bottom + th)) / r[2][1];
                if (dx * dx + dy * dy > 1.0001) continue;
            }
            if (r[3][0] > 0.0 && r[3][1] > 0.0 && left + tw <= r[3][0] && bottom + th <= r[3][1]) {
                double dx = (r[3][0] - (left + tw)) / r[3][0];
                double dy = (r[3][1] - (bottom + th)) / r[3][1];
                if (dx * dx + dy * dy > 1.0001) continue;
            }

            int32_t sw = (int32_t)(tw * SCALE);
            int32_t sh = (int32_t)(th * SCALE);
            memset(tile, 0, (size_t)sw * (size_t)sh * sizeof(uint32_t));

            RomanShape box = {
                .bounds = {
                    (float)(((double)pad - (double)x) * SCALE),
                    (float)(((double)pad - (double)y) * SCALE),
                    (float)(((double)pad + shape->width - (double)x) * SCALE),
                    (float)(((double)pad + shape->height - (double)y) * SCALE)
                },
                .rx = {
                    (float)(r[0][0] * SCALE), (float)(r[1][0] * SCALE),
                    (float)(r[2][0] * SCALE), (float)(r[3][0] * SCALE)
                },
                .ry = {
                    (float)(r[0][1] * SCALE), (float)(r[1][1] * SCALE),
                    (float)(r[2][1] * SCALE), (float)(r[3][1] * SCALE)
                }
            };
            RomanTarget dst = { .pixels = tile, .width = sw, .height = sh, .stride = sw };
            RomanWindow clip = { 0.0f, 0.0f, (float)sw, (float)sh };
            roman_fill_box(dst, clip, &box, NULL, 0xFFFFFFFFu);
            roman_extract_alpha(tile, alpha, (size_t)sw * (size_t)sh);

            for (unsigned py = 0; py < th; ++py) {
                uint8_t *dst_row = pixels + (size_t)(y + py) * w + x;
                for (unsigned px = 0; px < tw; ++px) {
                    uint32_t sum = 0;
                    for (unsigned sy = 0; sy < SCALE; ++sy) {
                        const uint8_t *ar = alpha + (size_t)(py * SCALE + sy) * (size_t)sw + px * SCALE;
                        sum += (uint32_t)ar[0] + ar[1] + ar[2] + ar[3];
                    }
                    dst_row[px] = (uint8_t)((sum + 8u) >> 4);
                }
            }
        }
    }

    if (mirror_x) {
        for (uint32_t y = pad; y < end_y; ++y) {
            uint8_t *row = pixels + (size_t)y * w;
            aster_flip_coverage(row + end_x, row + pad, w - pad - end_x);
        }
    }
    if (mirror_y) {
        for (uint32_t y = end_y; y < h - pad; ++y) {
            memcpy(pixels + (size_t)y * w, pixels + (size_t)(h - 1u - y) * w, w);
        }
    }
    return ASTER_OK;
}
