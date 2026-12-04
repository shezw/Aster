/* Aster | Native Intl.Locale constructor, slots and accessors | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "intl_locale.h"
#include "qjs_modules.h"
#include <stdbool.h>
#include <string.h>
#include <limits.h>
#include <unicode/uloc.h>

static JSClassID locale_class;
static const char *const names[L_OPTIONS] = {"language",  "script",    "region",         "variants",
                                             "calendar",  "collation", "firstDayOfWeek", "hourCycle",
                                             "caseFirst", "numeric",   "numberingSystem"};
static const char *const keys[L_FIELDS - L_CALENDAR] = {"ca", "co", "fw", "hc", "kf",
                                                        "kn", "nu", NULL, "rg", "sd"};
static const char *const days[] = {"sun", "mon", "tue", "wed", "thu", "fri", "sat", "sun"};

static bool alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static bool digit(char c) { return c >= '0' && c <= '9'; }
static bool letters(const char *s, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if (!alpha(s[i]))
            return false;
    return true;
}
static size_t part_size(const char *s) { return strcspn(s, "-"); }
static bool equal_folded(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if ((a[i] | 32) != (b[i] | 32))
            return false;
    return true;
}
static bool valid_subtags(const char *s, bool variants)
{
    for (const char *p = s;;) {
        size_t n = part_size(p);
        if (n > 8 || n < (variants ? 4u : 3u) || (variants && n == 4 && !digit(*p)))
            return false;
        for (size_t i = 0; i < n; ++i)
            if (!alpha(p[i]) && !digit(p[i]))
                return false;
        if (variants) {
            for (const char *q = s; q < p; q += part_size(q) + 1)
                if (part_size(q) == n && equal_folded(q, p, n))
                    return false;
        }
        if (!p[n])
            return true;
        p += n + 1;
    }
}
static bool valid_option(int field, const char *s, size_t n)
{
    switch (field) {
    case L_LANGUAGE:
        return (n == 2 || n == 3 || (n >= 5 && n <= 8)) && letters(s, n);
    case L_SCRIPT:
        return n == 4 && letters(s, n);
    case L_REGION:
        return (n == 2 && letters(s, n)) || (n == 3 && digit(s[0]) && digit(s[1]) && digit(s[2]));
    case L_CASE:
        return !strcmp(s, "upper") || !strcmp(s, "lower") || !strcmp(s, "false");
    case L_HOUR:
        return !strcmp(s, "h11") || !strcmp(s, "h12") || !strcmp(s, "h23") || !strcmp(s, "h24");
    case L_FIRST_DAY:
        if (n == 1 && *s >= '0' && *s <= '7')
            return true;
        break;
    }
    return valid_subtags(s, field == L_VARIANTS);
}
static LocalePart slice(const char *tag, const char *s, size_t n)
{
    return (LocalePart){(uint32_t)(s - tag) + 1, (uint32_t)n};
}

/* Parse the canonical ASCII tag once. Getters neither allocate ICU objects
 * nor reparse extensions. Private use and transformed extensions stay opaque. */
static void index_tag(ScriptLocale *l)
{
    const char *tag = l->tag, *s = tag;
    size_t n = part_size(s);
    l->parts[L_LANGUAGE] = slice(tag, s, n);
    s += n;
    while (*s && (n = part_size(s + 1)) > 1) {
        ++s;
        if (n == 4 && alpha(*s) && !l->parts[L_VARIANTS].begin)
            l->parts[L_SCRIPT] = slice(tag, s, n);
        else if (n <= 3)
            l->parts[L_REGION] = slice(tag, s, n);
        else if (!l->parts[L_VARIANTS].begin)
            l->parts[L_VARIANTS] = slice(tag, s, n);
        else
            l->parts[L_VARIANTS].size += (uint32_t)n + 1;
        s += n;
    }
    l->parts[L_BASE] = slice(tag, tag, (size_t)(s - tag));
    char extension = 0;
    while (*s) {
        ++s;
        n = part_size(s);
        if (n == 1) {
            extension = *s;
            if (extension == 'x')
                break;
        } else if (extension == 'u' && n == 2) {
            const char *key = s;
            s += 2;
            const char *start = *s ? s + 1 : s;
            while (*s && (n = part_size(s + 1)) >= 3)
                s += n + 1;
            for (int k = L_CALENDAR; k < L_FIELDS; ++k)
                if (keys[k - L_CALENDAR] && !memcmp(key, keys[k - L_CALENDAR], 2))
                    l->parts[k] = slice(tag, start, s > start ? (size_t)(s - start) : 0);
            continue;
        }
        s += n;
    }
}

/* ICU's legacy locale-ID conversion turns all standalone "yes" keyword
 * values into flags. UTS 35 assigns this alias only to five collation keys.
 * Preserve the other explicit values across ICU canonicalization. */
typedef struct {
    const char *cursor;
} KeywordIterator;
static KeywordIterator unicode_keywords(const char *tag)
{
    for (const char *s = tag; *s;) {
        size_t n = part_size(s);
        if (n == 1 && (*s | 32) == 'x')
            break;
        if (n == 1 && (*s | 32) == 'u')
            return (KeywordIterator){s + n + (s[n] == '-')};
        s += n + (s[n] == '-');
    }
    return (KeywordIterator){""};
}
static const char *next_keyword(KeywordIterator *it, size_t *value_length)
{
    while (*it->cursor) {
        const char *key = it->cursor;
        size_t n = part_size(key);
        if (n == 1)
            break;
        it->cursor = key + n + (key[n] == '-');
        if (n != 2)
            continue;
        const char *end = key + 2;
        while (*it->cursor && (n = part_size(it->cursor)) > 2) {
            end = it->cursor + n;
            it->cursor = end + (*end == '-');
        }
        *value_length = (size_t)(end - (key + 2)); /* includes the first '-' */
        return key;
    }
    return NULL;
}
static unsigned keyword_index(const char *key)
{
    unsigned a = (unsigned char)key[0] | 32, b = (unsigned char)key[1] | 32;
    return (a >= 'a' ? a - 'a' : 26 + a - '0') * 26 + b - 'a';
}
static bool boolean_alias(const char *key)
{
    return (key[0] | 32) == 'k' && strchr("bchkn", key[1] | 32) != NULL;
}
JSValue script_locale_from_icu(JSContext *ctx, const char *source, const char *const *options,
                               const char *out, size_t length)
{
    KeywordIterator original = unicode_keywords(source);
    if (!*original.cursor && !options)
        return JS_NewStringLen(ctx, out, length);
    unsigned char seen[117] = {0}, keep[117] = {0}; /* 36 * 26 permitted two-character keys */
    bool any = false;
    size_t n;
    const char *key;
    while ((key = next_keyword(&original, &n))) {
        unsigned k = keyword_index(key), bit = 1u << (k % 8);
        if (!(seen[k / 8] & bit) && n == 4 && equal_folded(key + 3, "yes", 3) && !boolean_alias(key)) {
            keep[k / 8] |= bit;
            any = true;
        }
        seen[k / 8] |= bit;
    }
    for (int i = L_CALENDAR; options && i < L_OPTIONS; ++i) {
        if (!options[i])
            continue;
        const char *option_key = keys[i - L_CALENDAR];
        unsigned k = keyword_index(option_key), bit = 1u << (k % 8);
        if (!boolean_alias(option_key) && strlen(options[i]) == 3 && equal_folded(options[i], "yes", 3)) {
            keep[k / 8] |= bit;
            any = true;
        } else
            keep[k / 8] &= ~bit;
    }
    if (!any)
        return JS_NewStringLen(ctx, out, length);
    KeywordIterator canonical = unicode_keywords(out);
    size_t insertions = 0;
    while ((key = next_keyword(&canonical, &n))) {
        unsigned k = keyword_index(key);
        if (!n && (keep[k / 8] & (1u << (k % 8))))
            ++insertions;
    }
    if (!insertions)
        return JS_NewStringLen(ctx, out, length);
    if (insertions > (SIZE_MAX - length) / 4)
        return JS_ThrowOutOfMemory(ctx);
    char *text = js_malloc(ctx, length + 4 * insertions);
    if (!text)
        return JS_EXCEPTION;
    char *dest = text;
    const char *start = out;
    canonical = unicode_keywords(out);
    while ((key = next_keyword(&canonical, &n))) {
        unsigned k = keyword_index(key);
        if (n || !(keep[k / 8] & (1u << (k % 8))))
            continue;
        size_t chunk = (size_t)(key + 2 - start);
        memcpy(dest, start, chunk);
        dest += chunk;
        start = key + 2;
        memcpy(dest, "-yes", 4);
        dest += 4;
    }
    memcpy(dest, start, length - (size_t)(start - out));
    JSValue result = JS_NewStringLen(ctx, text, length + 4 * insertions);
    js_free(ctx, text);
    return result;
}

static void drop(JSRuntime *rt, JSValue value) { js_free_rt(rt, JS_GetOpaque(value, locale_class)); }
static int install_tag(JSContext *ctx, JSValue object, const char *tag, size_t length)
{
    ScriptLocale *l = js_mallocz(ctx, sizeof(*l) + length + 1);
    if (!l)
        return -1;
    memcpy(l->tag, tag, length);
    index_tag(l);
    JS_SetOpaque(object, l);
    return 0;
}
static int update_tag(JSContext *ctx, JSValue object, const char *tag, const char *const *options,
                      enum LocaleAction action)
{
    char local[128], *out = local;
    UErrorCode error = U_ZERO_ERROR;
    int32_t n = aster_icu_locale_update(tag, options, action, local, sizeof(local), &error);
    if (U_SUCCESS(error) && n >= (int32_t)sizeof(local)) {
        if (n == INT32_MAX) {
            JS_ThrowOutOfMemory(ctx);
            return -1;
        }
        out = js_malloc(ctx, (size_t)n + 1);
        if (!out)
            return -1;
        n = aster_icu_locale_update(tag, options, action, out, n + 1, &error);
    }
    int rc = -1;
    if (U_SUCCESS(error)) {
        out[n] = 0;
        JSValue normalized = script_locale_from_icu(ctx, tag, options, out, (size_t)n);
        if (!JS_IsException(normalized)) {
            size_t length;
            const char *s = JS_ToCStringLen(ctx, &length, normalized);
            if (s)
                rc = install_tag(ctx, object, s, length);
            JS_FreeCString(ctx, s);
            JS_FreeValue(ctx, normalized);
        }
    } else if (error == U_MEMORY_ALLOCATION_ERROR)
        JS_ThrowOutOfMemory(ctx);
    else
        JS_ThrowRangeError(ctx, "Invalid locale identifier");
    if (out != local)
        js_free(ctx, out);
    return rc;
}
JSValue script_intl_locale_tag(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    (void)argc;
    ScriptLocale *l = JS_GetOpaque(argv[0], locale_class);
    return l ? JS_NewString(ctx, l->tag) : JS_UNDEFINED;
}
static JSValue construct(JSContext *ctx, JSValueConst target, int argc, JSValueConst *argv)
{
    JSValue object = aster_qjs_object_from_constructor(ctx, target, locale_class);
    if (JS_IsException(object))
        return object;
    JSValue input = JS_UNDEFINED, canonical = JS_UNDEFINED;
    const char *held[L_OPTIONS] = {0}, *values[L_OPTIONS] = {0}, *tag = NULL;
    int rc = -1;
    if (!argc || (!JS_IsString(argv[0]) && !JS_IsObject(argv[0]))) {
        JS_ThrowTypeError(ctx, "Locale requires a string or object");
        goto done;
    }
    ScriptLocale *from = JS_GetOpaque(argv[0], locale_class);
    input = from ? JS_NewString(ctx, from->tag) : JS_ToString(ctx, argv[0]);
    if (JS_IsException(input))
        goto done;
    JSValue options = argc > 1 ? argv[1] : JS_UNDEFINED;
    if (JS_IsNull(options)) {
        JS_ThrowTypeError(ctx, "Locale options cannot be null");
        goto done;
    }
    canonical = from ? JS_DupValue(ctx, input) : script_intl_canonical_tag(ctx, JS_UNDEFINED, 1, &input);
    if (JS_IsException(canonical))
        goto done;
    size_t length;
    tag = JS_ToCStringLen(ctx, &length, canonical);
    if (!tag)
        goto done;
    bool changed = false;
    for (int i = 0; !JS_IsUndefined(options) && i < L_OPTIONS; ++i) {
        JSValue v = JS_GetPropertyStr(ctx, options, names[i]);
        if (JS_IsException(v))
            goto done;
        if (JS_IsUndefined(v))
            continue;
        changed = true;
        if (i == L_NUMERIC)
            values[i] = JS_ToBool(ctx, v) ? "true" : "false";
        else {
            size_t n;
            values[i] = held[i] = JS_ToCStringLen(ctx, &n, v);
            if (!held[i]) {
                JS_FreeValue(ctx, v);
                goto done;
            }
            if (strlen(held[i]) != n || !valid_option(i, held[i], n)) {
                JS_FreeValue(ctx, v);
                JS_ThrowRangeError(ctx, "Invalid Locale option %s", names[i]);
                goto done;
            }
            if (i == L_FIRST_DAY && n == 1)
                values[i] = days[*held[i] - '0'];
        }
        JS_FreeValue(ctx, v);
    }
    rc = changed ? update_tag(ctx, object, tag, values, L_BUILD) : install_tag(ctx, object, tag, length);
done:
    for (int i = 0; i < L_OPTIONS; ++i)
        JS_FreeCString(ctx, held[i]);
    JS_FreeCString(ctx, tag);
    JS_FreeValue(ctx, canonical);
    JS_FreeValue(ctx, input);
    if (rc < 0) {
        JS_FreeValue(ctx, object);
        return JS_EXCEPTION;
    }
    return object;
}
JSValue script_locale_field(JSContext *ctx, const ScriptLocale *l, enum LocaleField field)
{
    LocalePart p = l->parts[field];
    if (field == L_NUMERIC)
        return JS_NewBool(ctx, p.begin && !p.size);
    return p.begin ? JS_NewStringLen(ctx, l->tag + p.begin - 1, p.size) : JS_UNDEFINED;
}
static JSValue getter(JSContext *ctx, JSValueConst self, int field)
{
    ScriptLocale *l = JS_GetOpaque2(ctx, self, locale_class);
    return l ? script_locale_field(ctx, l, field) : JS_EXCEPTION;
}
static JSValue stringify(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)argc;
    (void)argv;
    ScriptLocale *l = JS_GetOpaque2(ctx, self, locale_class);
    return l ? JS_NewString(ctx, l->tag) : JS_EXCEPTION;
}
static JSValue likely(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int action)
{
    (void)argc;
    (void)argv;
    ScriptLocale *l = JS_GetOpaque2(ctx, self, locale_class);
    if (!l)
        return JS_EXCEPTION;
    JSValue result = JS_NewObjectClass(ctx, locale_class);
    if (JS_IsException(result))
        return result;
    /* Likely subtags only operate on language, script and region. Variants,
     * extensions and private use are copied verbatim even on older ICU. */
    size_t base = 0;
    for (int i = L_LANGUAGE; i <= L_REGION; ++i) {
        LocalePart p = l->parts[i];
        if (p.begin)
            base = (size_t)p.begin - 1 + p.size;
    }
    char root[24], out[ULOC_FULLNAME_CAPACITY];
    memcpy(root, l->tag, base);
    root[base] = 0;
    UErrorCode error = U_ZERO_ERROR;
    int32_t n = aster_icu_locale_update(root, NULL, (enum LocaleAction)action, out, sizeof(out), &error);
    int rc = -1;
    if (error == U_MEMORY_ALLOCATION_ERROR)
        JS_ThrowOutOfMemory(ctx);
    else if (U_FAILURE(error) || n <= 0 || n >= (int32_t)sizeof(out))
        rc = install_tag(ctx, result, l->tag, strlen(l->tag));
    else {
        size_t tail = strlen(l->tag + base);
        ScriptLocale *updated = js_mallocz(ctx, sizeof(*updated) + (size_t)n + tail + 1);
        if (updated) {
            memcpy(updated->tag, out, (size_t)n);
            memcpy(updated->tag + n, l->tag + base, tail);
            index_tag(updated);
            JS_SetOpaque(result, updated);
            rc = 0;
        }
    }
    if (rc < 0) {
        JS_FreeValue(ctx, result);
        return JS_EXCEPTION;
    }
    return result;
}
static JSValue info(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int query)
{
    (void)argc;
    (void)argv;
    ScriptLocale *l = JS_GetOpaque2(ctx, self, locale_class);
    return l ? script_intl_locale_info(ctx, l, (enum LocaleQuery)query) : JS_EXCEPTION;
}
static const JSCFunctionListEntry members[] = {
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Intl.Locale", JS_PROP_CONFIGURABLE),
    JS_CFUNC_DEF("toString", 0, stringify),
    JS_CFUNC_MAGIC_DEF("maximize", 0, likely, L_MAXIMIZE),
    JS_CFUNC_MAGIC_DEF("minimize", 0, likely, L_MINIMIZE),
    JS_CGETSET_MAGIC_DEF("language", getter, NULL, L_LANGUAGE),
    JS_CGETSET_MAGIC_DEF("script", getter, NULL, L_SCRIPT),
    JS_CGETSET_MAGIC_DEF("region", getter, NULL, L_REGION),
    JS_CGETSET_MAGIC_DEF("variants", getter, NULL, L_VARIANTS),
    JS_CGETSET_MAGIC_DEF("baseName", getter, NULL, L_BASE),
    JS_CGETSET_MAGIC_DEF("calendar", getter, NULL, L_CALENDAR),
    JS_CGETSET_MAGIC_DEF("collation", getter, NULL, L_COLLATION),
    JS_CGETSET_MAGIC_DEF("firstDayOfWeek", getter, NULL, L_FIRST_DAY),
    JS_CGETSET_MAGIC_DEF("hourCycle", getter, NULL, L_HOUR),
    JS_CGETSET_MAGIC_DEF("caseFirst", getter, NULL, L_CASE),
    JS_CGETSET_MAGIC_DEF("numeric", getter, NULL, L_NUMERIC),
    JS_CGETSET_MAGIC_DEF("numberingSystem", getter, NULL, L_NUMBERING),
    JS_CFUNC_MAGIC_DEF("getCalendars", 0, info, L_CALENDARS),
    JS_CFUNC_MAGIC_DEF("getCollations", 0, info, L_COLLATIONS),
    JS_CFUNC_MAGIC_DEF("getHourCycles", 0, info, L_CYCLES),
    JS_CFUNC_MAGIC_DEF("getNumberingSystems", 0, info, L_NUMBERS),
    JS_CFUNC_MAGIC_DEF("getTimeZones", 0, info, L_ZONES),
    JS_CFUNC_MAGIC_DEF("getTextInfo", 0, info, L_TEXT),
    JS_CFUNC_MAGIC_DEF("getWeekInfo", 0, info, L_WEEK),
};
JSValue script_intl_locale_register(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    (void)argc;
    (void)argv;
    JSRuntime *rt = JS_GetRuntime(ctx);
    JS_NewClassID(&locale_class);
    JSClassDef def = {.class_name = "Locale", .finalizer = drop};
    if (!JS_IsRegisteredClass(rt, locale_class) && JS_NewClass(rt, locale_class, &def) < 0)
        return JS_EXCEPTION;
    JSValue proto = JS_NewObject(ctx),
            ctor = JS_NewCFunction2(ctx, construct, "Locale", 1, JS_CFUNC_constructor, 0);
    if (JS_IsException(proto) || JS_IsException(ctor) || JS_SetConstructor(ctx, ctor, proto) < 0 ||
        JS_SetPropertyFunctionList(ctx, proto, members, sizeof(members) / sizeof(*members)) < 0) {
        JS_FreeValue(ctx, proto);
        JS_FreeValue(ctx, ctor);
        return JS_EXCEPTION;
    }
    JS_SetClassProto(ctx, locale_class, proto);
    return ctor;
}
