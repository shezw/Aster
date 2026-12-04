/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_INTL_PARTS_H
#define ASTER_INTL_PARTS_H
#include "quickjs.h"
#include <unicode/uformattedvalue.h>
#include <unicode/ufieldpositer.h>
JSValue script_intl_text(JSContext *, const UChar *, int32_t);
int script_intl_append_part(JSContext *, JSValue, uint32_t, const char *, const UChar *, int32_t);
JSValue script_intl_number_parts(JSContext *, const UChar *, int32_t, const UFormattedValue *,
                                 int nan, int infinite, int negative, int unit);
JSValue script_intl_date_parts(JSContext *, const UChar *, int32_t, UFieldPositionIterator *);
#endif
