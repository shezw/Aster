/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_VARIABLES_H
#define ASTER_CSS_VARIABLES_H
#include "syntax.h"
typedef struct CssVariables CssVariables;
typedef struct { AsterStringView name; const CssSyntax *syntax; CssRange value; bool tainted; } CssVariableInput;
/* Inputs are already cascaded (one winner per exact custom-property name).
 * NULL syntax means the guaranteed-invalid initial value. Inherit/unset/revert
 * are resolved by the cascade before this layer. Parent is immutable and is
 * retained; descendants inherit computed token streams, never raw var(). */
AsterStatus css_variables_create(Aster *,CssVariables *parent,const CssVariableInput *,size_t,CssVariables **);
void css_variables_retain(CssVariables *);
void css_variables_release(CssVariables *);
bool css_variables_tainted(const CssVariables *,AsterStringView);
const CssSyntax *css_variables_get(const CssVariables *,AsterStringView);
/* Enumerate effective, valid computed variables, including inherited values.
 * Local guaranteed-invalid declarations shadow ancestors but are omitted. */
size_t css_variables_count(const CssVariables *);
AsterStringView css_variables_item(const CssVariables *,size_t);
/* Enumerate only custom properties declared directly on this element
 * (never inherited from ancestors). Used by non-inherited --aster-* hints. */
size_t css_variables_own_count(const CssVariables *);
bool css_variables_own_entry(const CssVariables *,size_t index,AsterStringView *name,const CssSyntax **value);
bool css_variables_equal(const CssVariables *,const CssVariables *);
/* Validates declaration-value and every var(), including unused fallbacks. */
bool css_variable_value(const CssSyntax *,CssRange,bool *has_variables);
/* Output owns copied tokens: substitution cannot merge adjacent tokens.
 * INVALID means invalid at computed-value time. Allocation/limit failures stay
 * distinguishable so the caller does not silently apply an incomplete style. */
AsterStatus css_variables_substitute_checked(Aster *,const CssVariables *,const CssSyntax *,CssRange,bool allow_tainted,CssSyntax *);
AsterStatus css_variables_substitute(Aster *,const CssVariables *,const CssSyntax *,CssRange,CssSyntax *);
#endif
