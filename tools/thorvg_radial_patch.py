# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Fixed-version CPU patch: preserve SVG2/Canvas two-circle radial geometry.

The pinned Pixman radial kernel selects the root and validates the radius.
ThorVG's prepared color table still supplies colors, opacity and compositing.
"""

HELPERS = r'''
namespace AsterRadial {
using pixman_gradient_walker_t = const SwFill;
using pixman_repeat_t = int;
using pixman_gradient_walker_write_t = void (*)(const SwFill*, double, uint32_t*);
constexpr int PIXMAN_REPEAT_NONE = 0, pixman_fixed_1 = 65536;
#include "pixman_radial.inc"
static void paint(const SwFill* fill, double parameter, uint32_t* out)
{
    double t = parameter / pixman_fixed_1;
    if (!std::isfinite(t)) { *out = 0; return; }
    if (fill->spread == FillSpread::Pad) t = std::max(0., std::min(t, 1.));
    else {
        const double period = fill->spread == FillSpread::Reflect ? 2. : 1.;
        t = std::fmod(t, period);
        if (t < 0) t += period;
        if (t > 1) t = 2 - t;
    }
    *out = _pixel(fill, static_cast<float>(t));
}
}

static inline bool _asterGeneralRadial(const SwFill* fill)
{
    return fill->radial.dr <= 0 || fill->radial.a <=
        std::max(RADIAL_A_THRESHOLD, fill->radial.dr * fill->radial.dr * 1e-4f);
}

static inline uint32_t _asterRadialPixel(const SwFill* fill, uint32_t x, uint32_t y)
{
    const auto& r = fill->radial;
    const double px = (double(x) + .5) * r.a11 + (double(y) + .5) * r.a12 + r.a13 - r.fx;
    const double py = (double(x) + .5) * r.a21 + (double(y) + .5) * r.a22 + r.a23 - r.fy;
    const double dx = r.dx, dy = r.dy, dr = r.dr, fr = r.fr;
    const double a = dx * dx + dy * dy - dr * dr;
    uint32_t pixel;
    AsterRadial::radial_write_color(a, px * dx + py * dy + fr * dr, px * px + py * py - fr * fr,
        a != 0 ? AsterRadial::pixman_fixed_1 / a : 0, dr, -AsterRadial::pixman_fixed_1 * fr,
        fill, 1, sizeof(pixel), AsterRadial::paint, &pixel);
    return pixel;
}

'''


def patch_radial(text, replace_once):
    text = replace_once(text,
        'if ((fill->solid = !CONST_RADIAL(radial)->correct(fx, fy, fr))) return true;',
        'fill->solid = false; // Aster: keep both circles, including outside foci.')
    text = replace_once(text, '''    // relative epsilon
    auto precision = std::max(1e-5f, std::max(fill->radial.dr * fill->radial.dr, 1.0f) * 1e-4f);

    if (fill->radial.a < precision) fill->radial.a = precision;
    fill->radial.invA = 1.0f / fill->radial.a;''',
        '''    fill->radial.invA = fill->radial.a != 0 ? 1.0f / fill->radial.a : 0;
    // Aster: non-enclosing circles leave transparent pixels even when every
    // stop is opaque. The raster dispatcher must blend, not overwrite them.
    if (fill->radial.a <= 0 || fill->radial.dr <= 0) fill->translucent = true;''')
    marker = 'void fillRadial(const SwFill* fill, uint32_t* dst, uint32_t y, uint32_t x, uint32_t len, uint8_t* cmp, SwAlpha alpha, uint8_t csize, uint8_t opacity)'
    text = replace_once(text, marker, HELPERS + marker)
    signatures = [
        (marker, 'cmp += csize', '*dst = opBlendNormal(pixel, *dst, opacity == 255 ? alpha(cmp) : MULTIPLY(opacity, alpha(cmp)));'),
        ('void fillRadial(const SwFill* fill, uint32_t* dst, uint32_t y, uint32_t x, uint32_t len, SwBlenderA op, uint8_t a)', '', '*dst = op(pixel, *dst, a);'),
        ('void fillRadial(const SwFill* fill, uint8_t* dst, uint32_t y, uint32_t x, uint32_t len, SwMask maskOp, uint8_t a)', '', 'auto src = MULTIPLY(a, A(pixel)); *dst = maskOp(src, *dst, ~src);'),
        ('void fillRadial(const SwFill* fill, uint8_t* dst, uint32_t y, uint32_t x, uint32_t len, uint8_t* cmp, SwMask maskOp, uint8_t a)', '++cmp', 'auto src = MULTIPLY(A(pixel), a); auto tmp = maskOp(src, *cmp, 0); *dst = tmp + MULTIPLY(*dst, ~tmp);'),
        ('void fillRadial(const SwSurface* surface, const SwFill* fill, uint32_t* dst, uint32_t y, uint32_t x, uint32_t len, SwBlenderA op, SwBlender op2, uint8_t a)', '', 'auto tmp = op2(surface, op(pixel, *dst, 255), *dst); *dst = a == 255 ? tmp : INTERPOLATE(tmp, *dst, a);'),
    ]
    for signature, advance, blend in signatures:
        start = signature + '\n{\n'
        branch = '''    if (_asterGeneralRadial(fill)) {
        for (uint32_t i = 0; i < len; ++i, ++dst%s) {
            auto pixel = _asterRadialPixel(fill, x + i, y);
            %s
        }
        return;
    }
''' % (', ' + advance if advance else '', blend)
        text = replace_once(text, start, start + branch)
    # The fourth overload's existing fast path had omitted b; its near-linear
    # path extracted alpha twice. Preserve the same sample across blend modes.
    text = replace_once(text, 'MULTIPLY(A(A(_pixel(fill, x0))), a)', 'MULTIPLY(A(_pixel(fill, x0)), a)')
    text = replace_once(text, 'MULTIPLY(A(_pixel(fill, sqrtf(det))), a)', 'MULTIPLY(A(_pixel(fill, sqrtf(det) - b)), a)')
    return text
