/* Aster | CLDR-backed locale preference queries | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "intl_locale.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unicode/ucal.h>
#include <unicode/ucol.h>
#include <unicode/udatpg.h>
#include <unicode/unumsys.h>
#include <unicode/uloc.h>
#include <unicode/uscript.h>
#include <unicode/uchar.h>
#include <unicode/ures.h>

static JSValue failure(JSContext *ctx, UErrorCode error)
{
    return error == U_MEMORY_ALLOCATION_ERROR
               ? JS_ThrowOutOfMemory(ctx)
               : JS_ThrowRangeError(ctx, "ICU locale data: %s", u_errorName(error));
}
static JSValue singleton(JSContext *ctx, JSValue item)
{
    if (JS_IsException(item))
        return item;
    JSValue array = JS_NewArray(ctx);
    if (JS_IsException(array)) {
        JS_FreeValue(ctx, item);
        return array;
    }
    if (JS_DefinePropertyValueUint32(ctx, array, 0, item, JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, array);
        return JS_EXCEPTION;
    }
    return array;
}
static void sort_strings(char **values, size_t count)
{
    for (size_t gap = count / 2; gap > 0; gap /= 2) {
        for (size_t i = gap; i < count; ++i) {
            char *cur = values[i];
            size_t j = i;
            while (j >= gap && strcmp(cur, values[j - gap]) < 0) {
                values[j] = values[j - gap];
                j -= gap;
            }
            values[j] = cur;
        }
    }
}
static JSValue enumeration(JSContext *ctx, UEnumeration *it, enum LocaleQuery q, UErrorCode error)
{
    JSValue result = JS_EXCEPTION;
    char **values = NULL;
    size_t count = 0;
    if (U_FAILURE(error))
        goto icu_error;
    int32_t capacity = uenum_count(it, &error);
    if (U_FAILURE(error))
        goto icu_error;
    if (capacity > 0) {
        values = js_malloc(ctx, (size_t)capacity * sizeof(*values));
        if (!values)
            goto done;
    }
    const char *value;
    while ((value = uenum_next(it, NULL, &error))) {
        if (q != L_ZONES)
            value = uloc_toUnicodeLocaleType(q == L_CALENDARS ? "calendar" : "collation", value);
        if (!value || (q == L_COLLATIONS && (!strcmp(value, "standard") || !strcmp(value, "search"))))
            continue;
        if (count >= (size_t)capacity) {
            error = U_INTERNAL_PROGRAM_ERROR;
            goto icu_error;
        }
        values[count] = js_strdup(ctx, value);
        if (!values[count])
            goto done;
        ++count;
    }
    if (U_FAILURE(error))
        goto icu_error;
    if (q != L_CALENDARS && count > 1)
        sort_strings(values, count);
    result = JS_NewArray(ctx);
    if (JS_IsException(result))
        goto done;
    for (size_t i = 0; i < count; ++i) {
        JSValue text = JS_NewString(ctx, values[i]);
        if (JS_IsException(text) ||
            JS_DefinePropertyValueUint32(ctx, result, (uint32_t)i, text, JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, result);
            result = JS_EXCEPTION;
            break;
        }
    }
    goto done;
icu_error:
    result = failure(ctx, error);
done:
    if (it)
        uenum_close(it);
    for (size_t i = 0; i < count; ++i)
        js_free(ctx, values[i]);
    js_free(ctx, values);
    return result;
}
static void extract(const ScriptLocale *l, enum LocaleField field, char *out, size_t capacity)
{
    LocalePart p = l->parts[field];
    size_t n = p.begin && p.size < capacity ? p.size : 0;
    if (n)
        memcpy(out, l->tag + p.begin - 1, n);
    out[n] = 0;
}
static void region_prefix(const ScriptLocale *l, enum LocaleField field, char region[4])
{
    LocalePart p = l->parts[field];
    if (!p.begin || p.size < 3)
        return;
    const char *s = l->tag + p.begin - 1;
    size_t n = (*s >= '0' && *s <= '9') ? 3 : 2;
    if (field == L_RG && (p.size != n + 4 || memcmp(s + n, "zzzz", 4)))
        return;
    for (size_t i = 0; i < n; ++i) {
        if (n == 3 ? (s[i] < '0' || s[i] > '9') : (s[i] < 'a' || s[i] > 'z'))
            return;
    }
    for (size_t i = 0; i < n; ++i)
        region[i] = n == 3 ? s[i] : (char)(s[i] - 'a' + 'A');
    region[n] = 0;
}
/* Supply the territory explicitly to the ICU regional-data services. This
 * covers ICU versions which do not use the subdivision keyword as fallback. */
static void data_locale(const ScriptLocale *l, bool regional, char *id)
{
    char language[9], script[5], region[4] = {0};
    extract(l, L_LANGUAGE, language, sizeof(language));
    extract(l, L_SCRIPT, script, sizeof(script));
    if (regional)
        region_prefix(l, L_RG, region);
    if (!*region)
        extract(l, L_REGION, region, sizeof(region));
    if (regional && !*region)
        region_prefix(l, L_SD, region);
    strcpy(id, language);
    if (*script) {
        strcat(id, "_");
        strcat(id, script);
    }
    if (*region) {
        strcat(id, "_");
        strcat(id, region);
    } else if (regional) {
        char likely[ULOC_FULLNAME_CAPACITY];
        UErrorCode error = U_ZERO_ERROR;
        uloc_addLikelySubtags(id, likely, sizeof(likely), &error);
        if (U_SUCCESS(error))
            uloc_getCountry(likely, region, sizeof(region), &error);
        strcat(id, "_");
        strcat(id, U_SUCCESS(error) && *region ? region : "001");
    }
}
static JSValue week_info(JSContext *ctx, const ScriptLocale *l, const char *id)
{
    UErrorCode error = U_ZERO_ERROR;
    UCalendar *cal = ucal_open(NULL, 0, id, UCAL_GREGORIAN, &error);
    if (U_FAILURE(error)) {
        if (cal)
            ucal_close(cal);
        return failure(ctx, error);
    }
    int first = (ucal_getAttribute(cal, UCAL_FIRST_DAY_OF_WEEK) + 5) % 7 + 1;
    static const char *const weekdays[] = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};
    LocalePart fw = l->parts[L_FIRST_DAY];
    for (int i = 0; fw.size == 3 && i < 7; ++i)
        if (!memcmp(l->tag + fw.begin - 1, weekdays[i], 3))
            first = i + 1;
    JSValue result = JS_NewObject(ctx), weekend = JS_NewArray(ctx);
    int index = 0;
    if (JS_IsException(result) || JS_IsException(weekend))
        goto failed;
    for (int i = 1; i <= 7; ++i) {
        UCalendarWeekdayType t = ucal_getDayOfWeekType(cal, (UCalendarDaysOfWeek)(i % 7 + 1), &error);
        if (U_FAILURE(error)) {
            failure(ctx, error);
            goto failed;
        }
        if (t != UCAL_WEEKDAY &&
            JS_DefinePropertyValueUint32(ctx, weekend, index++, JS_NewInt32(ctx, i), JS_PROP_C_W_E) < 0)
            goto failed;
    }
    if (JS_DefinePropertyValueStr(ctx, result, "firstDay", JS_NewInt32(ctx, first), JS_PROP_C_W_E) < 0)
        goto failed;
    if (JS_DefinePropertyValueStr(ctx, result, "weekend", JS_DupValue(ctx, weekend), JS_PROP_C_W_E) < 0)
        goto failed;
    JS_FreeValue(ctx, weekend);
    ucal_close(cal);
    return result;
failed:
    JS_FreeValue(ctx, result);
    JS_FreeValue(ctx, weekend);
    ucal_close(cal);
    return JS_EXCEPTION;
}
static JSValue text_info(JSContext *ctx, const ScriptLocale *l, const char *id)
{
    char script[ULOC_SCRIPT_CAPACITY];
    extract(l, L_SCRIPT, script, sizeof(script));
    UErrorCode error = U_ZERO_ERROR;
    if (!*script) {
        char likely[ULOC_FULLNAME_CAPACITY];
        uloc_addLikelySubtags(id, likely, sizeof(likely), &error);
        if (U_SUCCESS(error))
            uloc_getScript(likely, script, sizeof(script), &error);
    }
    if (error == U_ILLEGAL_ARGUMENT_ERROR)
        script[0] = 0; /* Unknown language, no inferred direction. */
    else if (U_FAILURE(error))
        return failure(ctx, error);
    int32_t code = u_getPropertyValueEnum(UCHAR_SCRIPT, script);
    JSValue direction = JS_UNDEFINED;
    if (code > USCRIPT_INHERITED && code != USCRIPT_UNKNOWN && code != USCRIPT_BRAILLE &&
        uscript_getUsage((UScriptCode)code) != USCRIPT_USAGE_NOT_ENCODED)
        direction = JS_NewString(ctx, uscript_isRightToLeft((UScriptCode)code) ? "rtl" : "ltr");
    JSValue result = JS_NewObject(ctx);
    if (JS_IsException(result)) {
        JS_FreeValue(ctx, direction);
        return result;
    }
    if (JS_IsException(direction) ||
        JS_DefinePropertyValueStr(ctx, result, "direction", direction, JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, result);
        return JS_EXCEPTION;
    }
    return result;
}
JSValue script_intl_locale_info(JSContext *ctx, const ScriptLocale *l, enum LocaleQuery query)
{
    const enum LocaleField preferred[] = {L_CALENDAR, L_COLLATION, L_HOUR, L_NUMBERING};
    if (query <= L_NUMBERS && l->parts[preferred[query]].begin)
        return singleton(ctx, script_locale_field(ctx, l, preferred[query]));
    UErrorCode error = U_ZERO_ERROR;
    char id[32];
    data_locale(l, query == L_WEEK || query == L_CALENDARS || query == L_CYCLES, id);
    if (query == L_WEEK)
        return week_info(ctx, l, id);
    if (query == L_TEXT)
        return text_info(ctx, l, id);
    if (query == L_ZONES) {
        char region[4];
        extract(l, L_REGION, region, sizeof(region));
        if (!*region)
            return JS_UNDEFINED;
        UEnumeration *it =
            ucal_openTimeZoneIDEnumeration(UCAL_ZONE_TYPE_CANONICAL_LOCATION, region, NULL, &error);
        return enumeration(ctx, it, query, error);
    }
    if (query == L_CYCLES) {
        const char *const cycles[] = {"h11", "h12", "h23", "h24"};
        UDateTimePatternGenerator *pg = udatpg_open(id, &error);
        int cycle = U_SUCCESS(error) ? (int)udatpg_getDefaultHourCycle(pg, &error) : 0;
        if (pg)
            udatpg_close(pg);
        return U_FAILURE(error) ? failure(ctx, error) : singleton(ctx, JS_NewString(ctx, cycles[cycle]));
    }
    if (query == L_NUMBERS || query == L_COLLATIONS) {
        /* For an unrecognized language ICU can fall back to the *process*
         * default. ECMA-402 requires CLDR root instead. */
        UResourceBundle *bundle = ures_open(NULL, id, &error);
        if (error == U_USING_DEFAULT_WARNING || !strncmp(id, "und_", 4) || !strcmp(id, "und"))
            strcpy(id, "root");
        if (bundle)
            ures_close(bundle);
        if (U_FAILURE(error))
            return failure(ctx, error);
        error = U_ZERO_ERROR;
    }
    if (query == L_NUMBERS) {
        UNumberingSystem *ns = unumsys_open(id, &error);
        JSValue result =
            U_FAILURE(error) ? failure(ctx, error) : singleton(ctx, JS_NewString(ctx, unumsys_getName(ns)));
        if (ns)
            unumsys_close(ns);
        return result;
    }
    UEnumeration *it = query == L_CALENDARS ? ucal_getKeywordValuesForLocale("calendar", id, 1, &error)
                                            : ucol_getKeywordValuesForLocale("collation", id, 1, &error);
    return enumeration(ctx, it, query, error);
}
