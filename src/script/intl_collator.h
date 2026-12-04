/* Aster | ICU collation | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SCRIPT_INTL_COLLATOR_H
#define ASTER_SCRIPT_INTL_COLLATOR_H
#include "quickjs.h"
char *script_intl_locale_id(JSContext *, const char *);
int script_intl_collator_class(JSRuntime *);
JSValue script_intl_collator(JSContext *, JSValueConst, int, JSValueConst *);
JSValue script_intl_bound_compare(JSContext *, JSValueConst, int, JSValueConst *);
JSValue script_intl_register_collator(JSContext *, JSValueConst, int, JSValueConst *);
JSValue script_intl_collator_options(JSContext *, JSValueConst, int, JSValueConst *);
#endif
