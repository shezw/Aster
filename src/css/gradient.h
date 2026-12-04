/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_GRADIENT_H
#define ASTER_CSS_GRADIENT_H
#include "position.h"
/* color(srgb) is currently a private gradient value. Public flat-color
 * properties still use css_color until their typed CSSOM storage is ready. */
enum {CSS_GRADIENT_COLOR_SRGB=CSS_OKLCH+1};
bool css_gradient_color(const CssSyntax *,CssRange,CssColor *);
enum {CSS_GRADIENT_FARTHEST_CORNER,CSS_GRADIENT_CLOSEST_SIDE,CSS_GRADIENT_FARTHEST_SIDE,CSS_GRADIENT_CLOSEST_CORNER,CSS_GRADIENT_EXPLICIT};
/* Ordinary colors are normalized to sRGB. Missing components retain their
 * source coordinates; the two bytes fit the existing stop's tail padding. */
typedef struct {CssLengthValue position;float color[4];bool specified,hint,current_color,is_angle;uint8_t color_space,missing;} CssGradientStop;
void css_gradient_stop_color(const CssColor *,CssGradientStop *);
typedef struct CssGradient {
    Aster *owner;
    size_t references,count;
    CssPosition center;
    CssLengthValue radius[2];
    double angle;
    int8_t direction[2];
    uint8_t extent;
    bool radial,conic,repeating,circle;
    CssGradientStop stops[];
} CssGradient;
/* Computed geometry-independent image. Validation does not allocate; computing
 * freezes relative length units while preserving percentage dependencies. */
bool css_gradient_valid(const CssSyntax *,CssRange);
AsterStatus css_gradient_compute(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssGradient **);
void css_gradient_retain(CssGradient *);
void css_gradient_release(CssGradient *);
uint64_t css_gradient_hash(const CssGradient *);
bool css_gradient_equal(const CssGradient *,const CssGradient *);
AsterStatus css_gradient_serialize(const CssGradient *,const float current[4],HtmlBuffer *);
AsterStatus css_gradient_specified(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
void css_gradient_stop_rgba(const CssGradientStop *,const float current[4],float rgba[4]);
AsterStatus css_gradient_stop_serialize(Aster *,const CssGradientStop *,const float current[4],HtmlBuffer *);
typedef struct {double position,exponent;float color[4];bool hint;} CssGradientUsedStop;
typedef struct {float from[4],to[4];} CssGradientUsedPair;
typedef struct {
    Aster *owner;
    CssGradientUsedStop *stops;
    /* Optional pair-specific premultiplied endpoints, in the stops allocation.
     * Ordinary gradients allocate none. Missing colors can borrow different
     * values from their left and right neighbors. */
    CssGradientUsedPair *pairs;
    size_t count;
    double x,y,dx,dy,length,rx,ry,angle;
    float average[4]; /* premultiplied, for unresolved/subpixel repetition */
    bool radial,conic,repeating,solid,nonlinear,uniform;
} CssGradientUsed;
void css_gradient_colors(const CssGradient *,const float current[4],CssGradientUsed *);
/* Convert an interpolated premultiplied Oklab sample to premultiplied sRGB. */
void css_gradient_color_output(float color[4]);
AsterStatus css_gradient_resolve(const CssGradient *,double width,double height,const float current[4],CssGradientUsed *);
void css_gradient_used_clear(CssGradientUsed *);
/* Color animation only: update an already resolved image without allocation.
 * The used geometry must come from this same immutable gradient. */
void css_gradient_current_color(const CssGradient *,const float current[4],CssGradientUsed *);
/* Unquantized premultiplied color at a gradient-line parameter. */
void css_gradient_sample_line(const CssGradientUsed *,double t,float out[4]);
typedef struct {double x,y,dx,dy,ex,ey,width,height;} CssGradientFootprint;
/* CSS Images' prescribed mean for a subpixel repeat; also used by bounded
 * quadrature of many repeated background tiles, independently of clipping. */
bool css_gradient_pixel_mean(const CssGradientUsed *,const CssGradientFootprint *);
#endif
