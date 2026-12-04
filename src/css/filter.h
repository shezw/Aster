/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_FILTER_H
#define ASTER_CSS_FILTER_H
#include "values.h"
#include "../graphics/filter.h"
typedef struct CssFilterList {
    Aster *owner;
    size_t references,count;
    AsterFilterOp ops[];
} CssFilterList;
bool css_filter_valid(const CssSyntax *,CssRange);
AsterStatus css_filter_specified(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
AsterStatus css_filter_compute(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssFilterList **);
AsterStatus css_filter_serialize(const CssFilterList *,const float current[4],HtmlBuffer *);
#endif
