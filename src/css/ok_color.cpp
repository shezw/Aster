/* Aster | A S T E R | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ok_color.h"
#include <cmath>
#include <cfloat>
#include <complex>
namespace {
#include <bottosson/ok_color.h>
}

void css_srgb_to_oklab(const float rgb[3],float lab[3])
{
    // Preserve the sign of extended sRGB gradient stops through gamma decoding.
    auto linear=[](float c) { return std::copysign(ok_color::srgb_transfer_function_inv(std::fabs(c)),c); };
    const auto c=ok_color::linear_srgb_to_oklab({linear(rgb[0]),linear(rgb[1]),linear(rgb[2])});
    lab[0]=c.L; lab[1]=c.a; lab[2]=c.b;
}

void css_oklab_to_surface(const float lab[3],float rgb[3])
{
    const auto c=ok_color::oklab_to_linear_srgb({lab[0],lab[1],lab[2]});
    auto encode=[](float value) {
        // The byte surface has exact black/white endpoints (also at half alpha).
        if (value >= 1) return 1.f;
        if (!(value > 0)) return 0.f;
        return ok_color::srgb_transfer_function(value);
    };
    rgb[0]=encode(c.r); rgb[1]=encode(c.g); rgb[2]=encode(c.b);
}

void css_oklch_to_oklab(const float lch[3],float lab[3])
{
    const auto ab=std::polar(lch[1],lch[2]*(ok_color::pi/180.f));
    lab[0]=lch[0]; lab[1]=ab.real(); lab[2]=ab.imag();
}
