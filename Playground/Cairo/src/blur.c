/*
 * Aster | A S T E R
 * Playground/Cairo/src/blur.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#include "blur.h"

static int clamp(int x, int end) { return x < 0 ? 0 : x > end ? end : x; }
static void horizontal(uint32_t *dst, const uint32_t *src, int w, int h)
{
    const float reciprocal = 1.0f / 11;
    for (int y = 0; y < h; ++y) {
        const uint8_t *row = (const uint8_t *)(src + y * w);
        uint8_t *out = (uint8_t *)(dst + y * w);
        int sum[4] = {0};
        for (int x = -5; x <= 5; ++x)
            for (int c = 0; c < 4; ++c) sum[c] += row[4 * clamp(x, w - 1) + c];
        for (int x = 0; x < w; ++x) {
            for (int c = 0; c < 4; ++c) {
                out[4 * x + c] = (uint8_t)(sum[c] * reciprocal);
                sum[c] += row[4 * clamp(x + 6, w - 1) + c]
                        - row[4 * clamp(x - 5, w - 1) + c];
            }
        }
    }
}
static void transpose(uint32_t *dst, const uint32_t *src, int w, int h)
{
    /* Small tiles keep both sides local without a square allocation. */
    for (int by = 0; by < h; by += 16)
        for (int bx = 0; bx < w; bx += 16)
            for (int y = by; y < h && y < by + 16; ++y)
                for (int x = bx; x < w && x < bx + 16; ++x)
                    dst[x * h + y] = src[y * w + x];
}
void play_blur(uint32_t *pixels, uint32_t *scratch, int width, int height)
{
    horizontal(scratch, pixels, width, height);
    horizontal(pixels, scratch, width, height);
    transpose(scratch, pixels, width, height);
    horizontal(pixels, scratch, height, width);
    horizontal(scratch, pixels, height, width);
    transpose(pixels, scratch, height, width);
}
