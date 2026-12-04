/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_LENGTH_BLEND_H
#define ASTER_CSS_LENGTH_BLEND_H
#include "values.h"
typedef struct CssLengthBlend CssLengthBlend;
enum { CSS_LENGTH_PX,CSS_LENGTH_PERCENT,CSS_LENGTH_EXPRESSION,CSS_LENGTH_BLEND };
typedef struct {
    union { double number;CssNumericExpression *expression;CssLengthBlend *blend; } data;
    uint8_t kind;
} CssLengthValue;
/* Parse a computed length without resolving percentage-dependent geometry.
 * NULL output validates without allocation. Authored values use PX/PERCENT/
 * EXPRESSION; a sampled BLEND serializes as a CSS math sum. */
AsterStatus css_length_parse(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,bool percent,bool nonnegative,CssLengthValue *);
AsterStatus css_length_serialize(Aster *,const CssLengthValue *,HtmlBuffer *);
AsterStatus css_length_specified(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
AsterStatus css_length_equivalent(const CssLengthValue *,const CssLengthValue *,bool *);
bool css_length_equal(const CssLengthValue *,const CssLengthValue *);
/* Hash structural values, including flattened samples. The hash preserves the
 * kind, so a matching consumer must distinguish 0px from 0% for CSSOM. */
uint64_t css_length_hash(const CssLengthValue *);
void css_length_retain(CssLengthValue *);
void css_length_release(CssLengthValue *);
double css_length_resolve(const CssLengthValue *,double basis);
/* Captures a value, not a live endpoint pair: affine parts are folded, and
 * nonlinear math is a flat weighted set of original expression leaves. No
 * references to older blends. Sampling and retaining allocate nothing. */
AsterStatus css_length_blend(Aster *,const CssLengthValue *,const CssLengthValue *,double,CssLengthValue *);
#endif
