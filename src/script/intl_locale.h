/* Aster | ECMA-402 Locale slots and ICU adapter | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_INTL_LOCALE_H
#define ASTER_INTL_LOCALE_H
#include <unicode/utypes.h>
enum LocaleField {
    L_LANGUAGE,
    L_SCRIPT,
    L_REGION,
    L_VARIANTS,
    L_CALENDAR,
    L_COLLATION,
    L_FIRST_DAY,
    L_HOUR,
    L_CASE,
    L_NUMERIC,
    L_NUMBERING,
    L_OPTIONS,
    L_BASE = L_OPTIONS,
    L_RG,
    L_SD,
    L_FIELDS
};
enum LocaleAction { L_BUILD, L_MAXIMIZE, L_MINIMIZE };
#ifdef __cplusplus
extern "C" {
#endif
int32_t aster_icu_locale_update(const char *, const char *const *, enum LocaleAction, char *, int32_t,
                                UErrorCode *);
#ifdef __cplusplus
}
#else
#include "quickjs.h"
typedef struct {
    uint32_t begin, size;
} LocalePart; /* begin is one-based; zero means absent. */
typedef struct {
    LocalePart parts[L_FIELDS];
    char tag[];
} ScriptLocale;
JSValue script_intl_canonical_tag(JSContext *, JSValueConst, int, JSValueConst *);
JSValue script_intl_locale_register(JSContext *, JSValueConst, int, JSValueConst *);
JSValue script_intl_locale_tag(JSContext *, JSValueConst, int, JSValueConst *);
enum LocaleQuery { L_CALENDARS, L_COLLATIONS, L_CYCLES, L_NUMBERS, L_ZONES, L_TEXT, L_WEEK };
JSValue script_intl_locale_info(JSContext *, const ScriptLocale *, enum LocaleQuery);
JSValue script_locale_from_icu(JSContext *, const char *, const char *const *, const char *, size_t);
JSValue script_locale_field(JSContext *, const ScriptLocale *, enum LocaleField);
#endif
#endif
