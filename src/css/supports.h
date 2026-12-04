/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_SUPPORTS_H
#define ASTER_CSS_SUPPORTS_H
#include "properties.h"
/* Distinguish invalid grammar from valid false conditions. A stylesheet must
 * discard the former but retain the latter for CSSOM. OOM is never false. */
AsterStatus css_supports_condition(const CssSyntax *,CssRange,bool implied_parentheses,bool *valid,bool *matches);
AsterStatus css_supports_property(Aster *,AsterStringView name,AsterStringView value,bool *matches);
#endif
