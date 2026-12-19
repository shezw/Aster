/* Aster | Xtensa Cairo image adapter | 2026-12-14 */
#pragma once
#include <cairo.h>
#include <stdbool.h>
#include <stdint.h>

/* A false result leaves the target unchanged. The caller has synchronized
 * CPU access and ruled out group opacity and opaque SOURCE blits. */
bool aster_xtensa_cairo_blit(cairo_t *cr, const cairo_matrix_t *matrix,
                             const uint32_t *src, uint32_t width, uint32_t height,
                             bool nearest);
