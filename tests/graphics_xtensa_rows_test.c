/* Aster | Run against the actual row object on the ESP32-S3. */
#include "platform/xtensa/rows.h"
#include <stdio.h>
#include <string.h>

static uint32_t random_word(void)
{
    static uint32_t seed = 0x107abcde;
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

static uint32_t pixel(void)
{
    unsigned a = random_word() & 255;
    if (a < 60) return 0;
    if (a > 200) a = 255;
    return (a << 24) | ((random_word() % (a + 1)) << 16) |
           ((random_word() % (a + 1)) << 8) | (random_word() % (a + 1));
}

static uint32_t reference(uint32_t x, uint32_t y, unsigned k, unsigned coverage, uint32_t dst)
{
    uint32_t result = 0;
    unsigned inverse = 0;
    for (int shift = 24; shift >= 0; shift -= 8) {
        unsigned a = (x >> shift) & 255, b = (y >> shift) & 255;
        unsigned s = ((a * (256 - k) + b * k) >> 8);
        s = (s * coverage + 127) / 255;
        if (shift == 24) inverse = 255 - s;
        unsigned d = (dst >> shift) & 255;
        result |= (s + (d * inverse + 127) / 255) << shift;
    }
    return result;
}

int main(void)
{
    enum { N = 35, TRIALS = 4096 };
    uint32_t a[N], b[N], initial[N], actual[N], expected[N];
    uint8_t mask[N];
    for (int t = 0; t < TRIALS; ++t) {
        int count = t % (N - 1);
        unsigned weight = t & 254;
        uint32_t color = pixel();
        for (int x = 0; x < N; ++x) {
            initial[x] = pixel();
            a[x] = pixel();
            b[x] = pixel();
            mask[x] = x % 4 == 0 ? 0 : x % 4 == 1 ? 255 : (uint8_t)random_word();
        }
        const uint32_t *other = t & 1 ? a + 1 : b;
        for (int op = 0; op < 4; ++op) {
            memcpy(actual, initial, sizeof(actual));
            memcpy(expected, initial, sizeof(expected));
            switch (op) {
            case 0: aster_xtensa_over(actual + 1, a, count); break;
            case 1: aster_xtensa_mix_over(actual + 1, a, count, other, weight); break;
            case 2: aster_xtensa_solid_over(actual + 1, color, count); break;
            case 3: aster_xtensa_a8_over(actual + 1, color, count, mask + 1); break;
            }
            for (int x = 0; x < count; ++x)
                expected[x + 1] = reference(op < 2 ? a[x] : color, other[x], op == 1 ? weight : 0,
                                            op == 3 ? mask[x + 1] : 255, initial[x + 1]);
            if (memcmp(actual, expected, sizeof(actual))) {
                printf("Xtensa mismatch trial=%d op=%d width=%d\n", t, op, count);
                return 1;
            }
        }
    }
    printf("Xtensa ARGB32 OK, %d rows\n", TRIALS * 4);
    return 0;
}
