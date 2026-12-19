/* Aster | Xtensa premultiplied ARGB32 rows | 2026-12-14 */
#pragma once
#include <stdint.h>

/* Windowed ABI, aligned pixels. Count is in pixels. adjacent may point one
 * pixel past src on the same row, or into the following row. */
void aster_xtensa_over(uint32_t *dst, const uint32_t *src, int count);
void aster_xtensa_mix_over(uint32_t *dst, const uint32_t *src, int count,
                           const uint32_t *adjacent, unsigned weight);
void aster_xtensa_solid_over(uint32_t *dst, uint32_t color, int count);
void aster_xtensa_a8_over(uint32_t *dst, uint32_t color, int count, const uint8_t *mask);
