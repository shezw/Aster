/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_COMPUTED_VALUE_H
#define ASTER_CSS_COMPUTED_VALUE_H
#include "computed.h"
/* Internal shared value conversion/ownership for sparse style extensions. */
static inline bool css_value_is_scalar(CssComputedKind k)
{
    return ((1u << (unsigned)k) &
            ((1u << CSS_COMPUTED_NUMBER) | (1u << CSS_COMPUTED_PERCENT) |
             (1u << CSS_COMPUTED_KEYWORD) | (1u << CSS_COMPUTED_COLOR) |
             (1u << CSS_COMPUTED_CURRENT_COLOR) | (1u << CSS_COMPUTED_RATIO))) != 0;
}
void css_value_retain(CssComputedValue *);
void css_value_release(CssComputedValue *);
AsterStatus css_value_convert(Aster *,CssProperty,const CssSyntax *,CssRange,CssRange,
    const CssNumericContext *,const AsterNode *,CssComputedValue *);
void css_assignment_classify_static(Aster *,const CssSyntax *,CssAssignment *);
const CssComputedValue *css_computed_value(const CssComputed *,CssProperty);
AsterStatus css_value_serialize(const CssComputed *,CssProperty,const CssComputedValue *,HtmlBuffer *);
#endif
