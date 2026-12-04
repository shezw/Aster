/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_sample.h"
#include "../graphics/native_pixels.h"
#include "../image/bitmap_internal.h"
#include <math.h>

/* One source interval represents all whole periods. Two more can represent a
 * wrapped tail. Narrow intervals use two bilinear taps each on magnified axes. */
typedef struct {
    double begin, end, weight;
} Interval;

typedef struct {
    Interval items[6];
    unsigned count;
} AxisFilter;

static void tap(AxisFilter *filter, uint32_t index, double weight)
{
    if (weight > 0)
        filter->items[filter->count++] = (Interval){index, index + 1., weight};
}

static void linear_taps(AxisFilter *filter, double position, double fraction,
                        double tile, uint32_t size, bool wrap)
{
    double texel = position / tile * size - .5;
    int64_t left = (int64_t)floor(texel);
    double mix = texel - left;
    uint32_t a = left < 0 ? (wrap ? size - 1 : 0) : (uint32_t)left;
    uint32_t b = left + 1 >= size ? (wrap ? 0 : size - 1) : (uint32_t)(left + 1);
    tap(filter, a, fraction * (1 - mix));
    tap(filter, b, fraction * mix);
}

static void narrow_tile(AxisFilter *filter, double center, double width, double tile, uint32_t size)
{
    /* Clip in destination-pixel units. Adding half a tiny footprint to a
     * source-space center can round both endpoints to the same coordinate. */
    double first = fmax(-.5, -center / width);
    double last = fmin(.5, (tile - center) / width);
    if (last <= first) return;
    double position = fmax(0, fmin(tile, center + (first + last) * .5 * width));
    linear_taps(filter, position, last - first, tile, size, false);
}

static void interval(AxisFilter *filter, double begin, double end, double fraction,
                     double tile, uint32_t size)
{
    if (end <= begin || fraction <= 0) return;
    double first = begin / tile * size;
    double last = end / tile * size;
    if (last > first)
        filter->items[filter->count++] = (Interval){first, last, fraction};
    else
        tap(filter, (uint32_t)fmin(first, size - 1.), fraction);
}

static AxisFilter axis_filter(const CssBackgroundGeometry *geometry, unsigned axis,
                              double center, double width, uint32_t size)
{
    AxisFilter filter = {0};
    double tile = geometry->size[axis];
    double step = geometry->step[axis];
    center -= geometry->origin[axis];
    if (width / tile * size < 1) {
        if (!geometry->repeat[axis]) {
            narrow_tile(&filter, center, width, tile, size);
        } else if (step == tile) {
            double phase = fmod(center, step);
            linear_taps(&filter, phase < 0 ? phase + step : phase, 1., tile, size, true);
        } else {
            double phase = fmod(center, step);
            if (phase < 0) phase += step;
            narrow_tile(&filter, phase, width, tile, size);
            if (phase < width * .5)
                narrow_tile(&filter, phase + step, width, tile, size);
            else
                narrow_tile(&filter, phase - step, width, tile, size);
        }
        return filter;
    }
    if (!geometry->repeat[axis]) {
        double begin = fmax(0, center - width * .5);
        double end = fmin(tile, center + width * .5);
        interval(&filter, begin, end, (end - begin) / width, tile, size);
        return filter;
    }

    double remainder = fmod(width, step);
    if (width >= step) {
        double fraction = (1 - remainder / width) * (tile / step);
        interval(&filter, 0, tile, fraction, tile, size);
    }
    if (remainder == 0) return filter;

    double phase = fmod(center, step);
    phase = fmod(phase - fmod(width * .5, step), step);
    if (phase < 0) phase += step;
    double end = fmin(tile, phase + remainder);
    interval(&filter, phase, end, (end - phase) / width, tile, size);
    end = fmin(tile, remainder - (step - phase));
    interval(&filter, 0, end, end / width, tile, size);
    return filter;
}

static double overlap(Interval range, uint32_t index)
{
    return fmin(range.end, index + 1.) - fmax(range.begin, index);
}

/* A padded native brush is constant outside its stop interval. Resolve
 * those two colors at style time precision without populating virtual
 * texture tiles. CSS intervals already account for fractional tile edges. */
static const float *padding_color(const ViewBackgroundSample *source,AsterImageSize size,
                                  Interval x,Interval y)
{
    const CssGradientUsed *g=&source->gradient;
    if(!g->count || g->repeating || !source->vector)return NULL;
    double sx=source->geometry.size[0]/size.width,sy=source->geometry.size[1]/size.height;
    double left=x.begin*sx-g->x,right=x.end*sx-g->x;
    double top=y.begin*sy-g->y,bottom=y.end*sy-g->y,near,far;
    if(g->radial){
        double ratio=g->rx/g->ry;
        near=hypot(fmax(0,fmax(left,-right)),fmax(0,fmax(top,-bottom))*ratio);
        far=hypot(fmax(fabs(left),fabs(right)),fmax(fabs(top),fabs(bottom))*ratio);
    }else{
        near=fmin(left*g->dx,right*g->dx)+fmin(top*g->dy,bottom*g->dy);
        far=fmax(left*g->dx,right*g->dx)+fmax(top*g->dy,bottom*g->dy);
    }
    if(near>=g->stops[g->count-1].position)return g->stops[g->count-1].color;
    if(far<g->stops[0].position)return g->stops[0].color;
    return NULL;
}

static AsterStatus filter_pixel(const ViewBackgroundSample *source, AsterImageSize size,
                                const AxisFilter *xs, const AxisFilter *ys, uint32_t *out)
{
    double total[4] = {0};
    for (unsigned j = 0; j < ys->count; ++j) {
        Interval yr = ys->items[j];
        for (unsigned i = 0; i < xs->count; ++i) {
            Interval xr = xs->items[i];
            const float *pad=padding_color(source,size,xr,yr);
            if(pad){
                double weight=255.*xr.weight*yr.weight;
                total[0]+=pad[2]*weight;total[1]+=pad[1]*weight;
                total[2]+=pad[0]*weight;total[3]+=pad[3]*weight;
                continue;
            }
            for (uint32_t y = (uint32_t)yr.begin; y < yr.end; ++y) {
                double row = yr.weight * (overlap(yr, y) / (yr.end - yr.begin));
                uint32_t x=(uint32_t)xr.begin, end=(uint32_t)ceil(xr.end);
                double weight=row*xr.weight/(xr.end-xr.begin);
                while(x<end){
                    uint32_t n=end-x;
                    const uint32_t *pixels;
                    if(source->vector){
                        uint32_t available=0;
                        AsterStatus status=aster_vector_texture_row(source->vector,x,y,&pixels,&available);
                        if(status!=ASTER_OK)return status;
                        if(n>available)n=available;
                    }else pixels=source->bitmap->pixels+(size_t)y*size.width+x;
                    double fraction=overlap(xr,x);
                    if(fraction<1)n=1;
                    else if(n>1 && x+n==end && xr.end!=end)--n;
                    aster_pixel_accumulate(pixels,n,weight*fraction,total);
                    x+=n;
                }
            }
        }
    }
    uint32_t packed = 0;
    for (unsigned k = 0; k < 4; ++k)
        packed |= (uint32_t)lround(fmin(255., total[k])) << (8 * k);
    *out = packed;
    return ASTER_OK;
}

static bool axis_invariant(const CssBackgroundGeometry *g, unsigned axis, double delta, double width)
{
    if (delta == 0) return true;
    if (!g->repeat[axis]) return false;
    double step = g->step[axis];
    return fmod(width, step) == 0 || fmod(delta, step) == 0;
}

bool view_background_minify_span(const ViewBackgroundSample *source, const AsterRasterSpan *span,
                                 uint32_t *out, AsterStatus *status)
{
    if (!span->count || !(source->bitmap || source->vector)) return false;
    if (!((span->dy == 0 && span->ex == 0) || (span->dx == 0 && span->ey == 0))) return false;
    const CssBackgroundGeometry *g = &source->geometry;
    double width = fabs(span->dx) + fabs(span->ex);
    double height = fabs(span->dy) + fabs(span->ey);
    if (!(width > 0 && height > 0 && g->size[0] > 0 && g->size[1] > 0) ||
        !isfinite(width) || !isfinite(height) || !isfinite(span->x) || !isfinite(span->y)) return false;
    AsterImageSize size = source->vector ? aster_vector_texture_size(source->vector) : aster_bitmap_size(source->bitmap);
    if (width / g->size[0] * size.width <= 1 && height / g->size[1] * size.height <= 1) return false;

    bool fixed_x = axis_invariant(g, 0, span->dx, width);
    bool fixed_y = axis_invariant(g, 1, span->dy, height);
    AxisFilter xs = axis_filter(g, 0, span->x, width, size.width);
    AxisFilter ys = axis_filter(g, 1, span->y, height, size.height);
    for (uint32_t i = 0; i < span->count; ++i) {
        if (i && fixed_x && fixed_y) {
            out[i] = out[0];
            continue;
        }
        if (i && !fixed_x) xs = axis_filter(g, 0, span->x + i * span->dx, width, size.width);
        if (i && !fixed_y) ys = axis_filter(g, 1, span->y + i * span->dy, height, size.height);
        *status = filter_pixel(source, size, &xs, &ys, out + i);
        if (*status != ASTER_OK) break;
    }
    return true;
}
