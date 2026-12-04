/*
 * Aster | A S T E R
 * Playground/Cairo/src/blur_test.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#include "blur.h"
#include <stdio.h>
#include <string.h>

/* Independent direct convolution checks rectangular transposes, edge extension,
 * channel order and truncation against the optimized sliding-window filter. */
static void reference(uint32_t *dst, const uint32_t *src, int w, int h, int vertical)
{
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t pixel = 0;
            for (int c = 0; c < 4; ++c) {
                int sum = 0;
                for (int k = -5; k <= 5; ++k) {
                    int xx = x + (vertical ? 0 : k), yy = y + (vertical ? k : 0);
                    if (xx < 0) xx = 0; if (xx >= w) xx = w - 1;
                    if (yy < 0) yy = 0; if (yy >= h) yy = h - 1;
                    sum += (src[yy * w + xx] >> (c * 8)) & 255;
                }
                pixel |= (uint32_t)(uint8_t)(sum * (1.0f / 11)) << (c * 8);
            }
            dst[y * w + x] = pixel;
        }
}
int main(void)
{
    uint32_t actual[17 * 19], expected[17 * 19], scratch[17 * 19], temp[17 * 19];
    const int sizes[][2] = {{1,1}, {1,19}, {17,1}, {17,19}, {4,3}};
    for (unsigned s = 0; s < sizeof(sizes)/sizeof(sizes[0]); ++s) {
        int w = sizes[s][0], h = sizes[s][1];
        for (int i = 0; i < w * h; ++i) {
            unsigned a = (i * 79 + 47) & 255;
            actual[i] = (a << 24) | ((a / 2) << 16) | ((a / 3) << 8) | (a / 4);
        }
        memcpy(expected, actual, (size_t)w * h * 4);
        reference(temp, expected, w, h, 0); reference(expected, temp, w, h, 0);
        reference(temp, expected, w, h, 1); reference(expected, temp, w, h, 1);
        play_blur(actual, scratch, w, h);
        if (memcmp(actual, expected, (size_t)w * h * 4)) {
            fprintf(stderr, "Blur reference mismatch: %dx%d\n", w, h); return 1;
        }
    }
    puts("PASS blur: direct convolution, rectangular/degenerate surfaces, borders");
    return 0;
}
