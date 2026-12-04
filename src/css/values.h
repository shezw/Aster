/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_VALUES_H
#define ASTER_CSS_VALUES_H
#include "syntax.h"
typedef enum { CSS_SRGB,CSS_HSL,CSS_HWB,CSS_CURRENT_COLOR,CSS_OKLAB,CSS_OKLCH } CssColorSpace;
typedef struct { float c[3],alpha; CssColorSpace space; unsigned missing; } CssColor;
static inline bool css_ok_space(unsigned space) { return space==CSS_OKLAB || space==CSS_OKLCH; }
/* Preserve source-space/missing-component information for later interpolation.
 * HSL/HWB hue is degrees; other channels and alpha are normalized to 0..1. */
bool css_color(const CssSyntax *,CssRange,CssColor *);
bool css_color_for_scheme(const CssSyntax *,CssRange,bool dark,CssColor *);
void css_color_rgba(const CssColor *,const float current[4],float out[4]);
typedef enum { CSS_NUMBER_VALUE,CSS_LENGTH_VALUE,CSS_ANGLE_VALUE,CSS_TIME_VALUE,CSS_NUMBER_OR_PERCENTAGE_VALUE } CssNumericType;
typedef struct {
    double font_size,root_font_size,ex,ch,cap,ic,line_height,root_line_height;
    double viewport_width,viewport_height,percent_basis;
    double container_width,container_height;
    bool dark_scheme;
} CssNumericContext;
typedef struct { double value; bool percentage,math; } CssNumeric;
/* NUMBER_OR_PERCENTAGE keeps percentages dimensionally separate from numbers;
 * unlike a number-percentage hint it rejects calc(50% + 1).
 * Validate and evaluate using CSS typed arithmetic. Set percent_basis to NAN
 * while validating an expression whose containing-block size is not known.
 * The returned percentage flag preserves that layout dependency. */
/* A NULL context accepts only units independent of an element. An allowed
 * number-percentage then resolves against one. */
bool css_numeric(const CssSyntax *,CssRange,CssNumericType,bool allow_percentage,const CssNumericContext *,CssNumeric *);
typedef struct CssNumericExpression CssNumericExpression;
/* Freeze font/viewport units at computed-value time, retain percentage nodes
 * until layout supplies a basis. Expressions are shared within one instance;
 * evaluation uses a bounded, non-recursive cache and allocates no memory. */
AsterStatus css_numeric_compile(Aster *,const CssSyntax *,CssRange,CssNumericType,bool,const CssNumericContext *,CssNumericExpression **);
void css_numeric_retain(CssNumericExpression *);
void css_numeric_release(CssNumericExpression *);
double css_numeric_evaluate(CssNumericExpression *,double percent_basis);
AsterStatus css_numeric_serialize(const CssNumericExpression *,HtmlBuffer *);
AsterStatus css_numeric_serialize_length(const CssNumericExpression *,HtmlBuffer *);
/* Canonicalize a specified math function without resolving font/viewport
 * units. The temporary tree and borrowed syntax never escape this call. */
AsterStatus css_numeric_specified(Aster *,const CssSyntax *,CssRange,CssNumericType,bool,HtmlBuffer *);
/* Optional affine reduction, using budgeted temporary storage. false means
 * retain the original percentage-dependent expression, not an error. */
AsterStatus css_numeric_affine(const CssNumericExpression *,double *pixels,double *percent,bool *linear);
bool css_numeric_equal(const CssNumericExpression *,const CssNumericExpression *);
uint64_t css_numeric_hash(const CssNumericExpression *);
#endif
