/* Aster | Xtensa Cairo image adapter | 2026-12-14 */
#include "cairo_blit.h"
#include "rows.h"
#include <math.h>
#include <stddef.h>

/* Cairo clips at 24.8 precision. Pixman samples the inverse translation
 * in 16.16, retaining seven fraction bits. Keep those two roundings separate. */
typedef struct {
    int origin;
    unsigned fraction, weight;
} Axis;

static bool translate(double offset, Axis *axis)
{
    if (!(fabs(offset) <= 16384.0)) return false;
    axis->origin = (int)floor(offset);
    double f = offset - axis->origin;
    axis->fraction = (unsigned)nearbyint(f * 256.0);
    if (f && (axis->fraction == 0 || axis->fraction == 256)) return false;
    axis->weight = ((unsigned)nearbyint((1.0 - f) * 65536.0) >> 8) & 254u;
    return true;
}

/* PAD replicates the outermost sample on either fractional edge. There is
 * no need for an A8 scratch surface or two-sample filtering on that edge. */
static inline uint32_t scale(uint32_t p, unsigned a)
{
    const uint32_t mask = 0x00ff00ffu;
    uint32_t rb = (p & mask) * a + 0x00800080u;
    uint32_t ag = ((p >> 8) & mask) * a + 0x00800080u;
    rb += (rb >> 8) & mask;
    ag += (ag >> 8) & mask;
    return ((rb >> 8) & mask) | (ag & 0xff00ff00u);
}

static inline void edge(uint32_t *dst, uint32_t src, unsigned coverage)
{
    uint32_t s = scale(src, coverage);
    if (s) *dst = s + scale(*dst, 255u - (s >> 24));
}

static void blit(uint32_t *dst, int stride, const uint32_t *src, int sw, int sh,
                 int x, int y, int w, int h, Axis tx, Axis ty)
{
    if (tx.fraction) {
        int left = x == 0, right = x + w == sw + 1;
        int inside = w - left - right;
        for (int j = 0; j < h; ++j) {
            const uint32_t *s = src + (y + j) * sw;
            uint32_t *d = dst + j * stride;
            if (left) edge(d, s[0], 256u - tx.fraction);
            if (inside) {
                const uint32_t *p = s + (x + left - 1);
                aster_xtensa_mix_over(d + left, p, inside, p + 1, tx.weight);
            }
            if (right) edge(d + w - 1, s[sw - 1], tx.fraction);
        }
        return;
    }
    for (int j = 0; j < h; ++j) {
        uint32_t *d = dst + j * stride;
        int row = y + j;
        if (!ty.fraction) {
            aster_xtensa_over(d, src + row * sw + x, w);
        } else if (row == 0 || row == sh) {
            const uint32_t *s = src + (row ? sh - 1 : 0) * sw + x;
            unsigned a = row ? ty.fraction : 256u - ty.fraction;
            for (int k = 0; k < w; ++k) edge(d + k, s[k], a);
        } else {
            const uint32_t *s = src + row * sw + x;
            aster_xtensa_mix_over(d, s - sw, w, s, ty.weight);
        }
    }
}

bool aster_xtensa_cairo_blit(cairo_t *cr, const cairo_matrix_t *matrix,
                             const uint32_t *src, uint32_t width, uint32_t height,
                             bool nearest)
{
    Axis tx, ty;
    if (!src || !width || !height || (uint64_t)width * height >= 8192 ||
        matrix->xx != 1 || matrix->yy != 1 || matrix->xy != 0 || matrix->yx != 0 ||
        !translate(matrix->x0, &tx) || !translate(matrix->y0, &ty) ||
        (tx.fraction && ty.fraction) || cairo_status(cr) != CAIRO_STATUS_SUCCESS ||
        cairo_get_operator(cr) != CAIRO_OPERATOR_OVER) return false;
    if ((tx.fraction || ty.fraction) &&
        (nearest || cairo_get_antialias(cr) != CAIRO_ANTIALIAS_GRAY)) return false;
    cairo_surface_t *target = cairo_get_group_target(cr);
    if (cairo_surface_get_type(target) != CAIRO_SURFACE_TYPE_IMAGE ||
        cairo_image_surface_get_format(target) != CAIRO_FORMAT_ARGB32) return false;
    double ox, oy, sx, sy;
    cairo_surface_get_device_offset(target, &ox, &oy);
    cairo_surface_get_device_scale(target, &sx, &sy);
    if (ox || oy || sx != 1 || sy != 1) return false;

    cairo_rectangle_list_t *clips = cairo_copy_clip_rectangle_list(cr);
    if (!clips) return false;
    bool valid = clips->status == CAIRO_STATUS_SUCCESS && clips->num_rectangles == 1;
    cairo_rectangle_t c = valid ? clips->rectangles[0] : (cairo_rectangle_t){0};
    cairo_rectangle_list_destroy(clips);
    if (!valid) return false;
    double l = c.x + matrix->x0, t = c.y + matrix->y0;
    double r = l + c.width, b = t + c.height;
    if (fabs(l - round(l)) > 1e-6 || fabs(t - round(t)) > 1e-6 ||
        fabs(r - round(r)) > 1e-6 || fabs(b - round(b)) > 1e-6) return false;

    int dw = cairo_image_surface_get_width(target), dh = cairo_image_surface_get_height(target);
    int stride = cairo_image_surface_get_stride(target);
    if (dw <= 0 || dh <= 0 || stride / 4 < dw || (stride & 3) ||
        (size_t)stride > SIZE_MAX / (size_t)dh) return false;
    int x = (int)fmax(0, fmax(round(l), tx.origin));
    int y = (int)fmax(0, fmax(round(t), ty.origin));
    int w = (int)fmin(dw, fmin(round(r), tx.origin + (int)width + !!tx.fraction)) - x;
    int h = (int)fmin(dh, fmin(round(b), ty.origin + (int)height + !!ty.fraction)) - y;
    if (w <= 0 || h <= 0) return false;

    cairo_surface_flush(target);
    uint32_t *data = (uint32_t *)cairo_image_surface_get_data(target);
    if (!data || cairo_surface_status(target) != CAIRO_STATUS_SUCCESS ||
        (((uintptr_t)data | (uintptr_t)src) & 3)) return false;
    uintptr_t from = (uintptr_t)src, to = (uintptr_t)data;
    if (from >= to ? from - to < (size_t)stride * dh : to - from < width * height * 4u)
        return false;
    blit(data + y * (stride / 4) + x, stride / 4, src, (int)width, (int)height,
         x - tx.origin, y - ty.origin, w, h, tx, ty);
    cairo_surface_mark_dirty_rectangle(target, x, y, w, h);
    return true;
}
