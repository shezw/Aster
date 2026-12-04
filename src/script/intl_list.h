/* Aster | ICU list formatting | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SCRIPT_INTL_LIST_H
#define ASTER_SCRIPT_INTL_LIST_H
#include "quickjs.h"
JSValue script_intl_list_register(JSContext *, JSValueConst, int, JSValueConst *);
JSValue script_intl_list_format(JSContext *, JSValueConst, int, JSValueConst *);
JSValue script_intl_list_options(JSContext *, JSValueConst, int, JSValueConst *);
#endif
