/* Aster | Per-Window HTML import map parsing and module resolution | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../resource/web_url.h"

enum MapKind { MAP_IMPORT, MAP_INTEGRITY, MAP_RESOLVED };
typedef struct ScriptMapEntry Entry;
struct ScriptMapEntry {
    Entry *next;
    AsterStringView scope, key, value;
    enum MapKind kind;
    bool prefix_allowed;
    char text[];
};
static AsterStringView str(const char *p) { return (AsterStringView){p, strlen(p)}; }
static AsterStringView view(const HtmlBuffer *b) { return (AsterStringView){html_string(b), b->length}; }
static bool equal(AsterStringView a, AsterStringView b)
{
    return a.length == b.length && (!a.length || !memcmp(a.data, b.data, a.length));
}
static bool starts(AsterStringView a, AsterStringView b)
{
    return a.length >= b.length && (!b.length || !memcmp(a.data, b.data, b.length));
}
static bool slash(AsterStringView s) { return s.length && s.data[s.length - 1] == '/'; }
static bool scope_matches(AsterStringView scope, AsterStringView base)
{
    return !scope.length || equal(scope, base) || (slash(scope) && starts(base, scope));
}
static bool key_matches(AsterStringView key, AsterStringView spec, bool prefix_allowed)
{
    return equal(key, spec) || (prefix_allowed && slash(key) && starts(spec, key));
}

static AsterStringView copy_field(char **slot, AsterStringView s)
{
    if (!s.data)
        return (AsterStringView){0};
    char *p = *slot;
    memcpy(p, s.data, s.length);
    p[s.length] = 0;
    *slot = p + s.length + 1;
    return (AsterStringView){p, s.length};
}
static AsterStatus add(Aster *a, Entry **list, enum MapKind kind, AsterStringView scope, AsterStringView key,
                       AsterStringView value, bool prefix_allowed)
{
    size_t size = sizeof(Entry) + 3;
    if (scope.length > SIZE_MAX - size || key.length > SIZE_MAX - (size + scope.length) ||
        value.length > SIZE_MAX - (size + scope.length + key.length))
        return ASTER_LIMIT;
    Entry *e = aster_allocate(a, size + scope.length + key.length + value.length);
    if (!e)
        return ASTER_NOMEM;
    char *p = e->text;
    *e = (Entry){.next = *list, .kind = kind, .prefix_allowed = prefix_allowed};
    e->scope = copy_field(&p, scope);
    e->key = copy_field(&p, key);
    e->value = copy_field(&p, value);
    *list = e;
    return ASTER_OK;
}
static void clear(Aster *a, Entry **list)
{
    while (*list) {
        Entry *e = *list;
        *list = e->next;
        aster_free(a, e);
    }
}
void script_import_map_destroy(AsterScript *s)
{
    clear(s->owner, &s->import_map);
    clear(s->owner, &s->resolved_specifiers);
}

static AsterStatus canonical(Aster *a, const WebUrl *base, AsterStringView s, HtmlBuffer *out, bool *special)
{
    WebUrl url = {0};
    AsterStatus st = web_url_parse(a, s.data, s.length, base, &url);
    if (st == ASTER_OK) {
        if (special) {
            const char *p = html_string(&url.scheme);
            *special = !strcmp(p, "http") || !strcmp(p, "https") || !strcmp(p, "file") || !strcmp(p, "ws") ||
                       !strcmp(p, "wss") || !strcmp(p, "ftp");
        }
        st = web_url_read(a, &url, WEB_HREF, out);
    }
    web_url_free(a, &url);
    return st;
}
static AsterStatus parse_base(AsterScript *s, const char *name, WebUrl *base)
{
    if (!name || !*name)
        name = dom_resource_path(s->document);
    /* A colon after a path separator belongs to a mounted filename. */
    size_t scheme_length = strcspn(name, ":/?#");
    if (name[scheme_length] == ':')
        return web_url_parse(s->owner, name, strlen(name), NULL, base);
    /* A mounted directory and an .astp both expose a virtual file root. */
    WebUrl root = {0};
    AsterStatus st = web_url_parse(s->owner, "file:///", 8, NULL, &root);
    if (st == ASTER_OK)
        st = web_url_parse(s->owner, name, strlen(name), &root, base);
    web_url_free(s->owner, &root);
    return st;
}
/* Only these relative spellings refer to URLs in module specifiers. Other
 * strings, including "lib.js", are eligible for exact bare-name matching. */
static AsterStatus url_like(Aster *a, const WebUrl *base, AsterStringView spec, HtmlBuffer *url,
                            bool *special)
{
    bool relative = starts(spec, str("/")) || starts(spec, str("./")) || starts(spec, str("../"));
    return canonical(a, relative ? base : NULL, spec, url, special);
}
static const Entry *lookup(AsterScript *s, AsterStringView base, AsterStringView key, bool prefix_allowed)
{
    const Entry *best = NULL;
    for (Entry *e = s->import_map; e; e = e->next) {
        if (e->kind != MAP_IMPORT || !scope_matches(e->scope, base) ||
            !key_matches(e->key, key, prefix_allowed))
            continue;
        if (!best || e->scope.length > best->scope.length ||
            (e->scope.length == best->scope.length && e->key.length > best->key.length))
            best = e;
    }
    return best;
}
static AsterStatus remember(AsterScript *s, AsterStringView base, AsterStringView spec, bool prefix_allowed)
{
    for (Entry *e = s->resolved_specifiers; e; e = e->next)
        if (equal(base, e->scope) && equal(spec, e->key))
            return ASTER_OK;
    return add(s->owner, &s->resolved_specifiers, MAP_RESOLVED, base, spec, (AsterStringView){0},
               prefix_allowed);
}
AsterStatus script_import_url(AsterScript *s, const char *referrer, AsterStringView spec, HtmlBuffer *out)
{
    Aster *a = s->owner;
    WebUrl base = {0};
    HtmlBuffer base_text = {0}, normalized = {0};
    AsterStatus st = parse_base(s, referrer, &base);
    if (st == ASTER_OK)
        st = web_url_read(a, &base, WEB_HREF, &base_text);
    bool special = false;
    if (st == ASTER_OK) {
        st = url_like(a, &base, spec, &normalized, &special);
        bool bare = st == ASTER_INVALID;
        if (bare)
            st = ASTER_OK;
        AsterStringView key = bare ? spec : view(&normalized);
        const Entry *e = st == ASTER_OK ? lookup(s, view(&base_text), key, bare || special) : NULL;
        if (st == ASTER_OK && e && !e->value.data)
            st = ASTER_INVALID;
        else if (st == ASTER_OK && e && e->key.length < key.length) {
            WebUrl target = {0};
            st = web_url_parse(a, e->value.data, e->value.length, NULL, &target);
            if (st == ASTER_OK)
                st = canonical(a, &target,
                               (AsterStringView){key.data + e->key.length, key.length - e->key.length}, out,
                               NULL);
            web_url_free(a, &target);
            if (st == ASTER_OK && !starts(view(out), e->value))
                st = ASTER_INVALID;
        } else if (st == ASTER_OK) {
            AsterStringView result = e ? e->value : view(&normalized);
            if (!e && bare)
                st = ASTER_UNSUPPORTED;
            else if (!html_buffer_append(a, out, result.data, result.length))
                st = ASTER_NOMEM;
        }
        if (st == ASTER_OK)
            st = remember(s, view(&base_text), key, bare || special);
    }
    html_buffer_free(a, &base_text);
    html_buffer_free(a, &normalized);
    web_url_free(a, &base);
    return st;
}

typedef struct {
    AsterScript *s;
    WebUrl base;
    Entry *pending;
} Parser;
typedef AsterStatus (*Member)(Parser *, AsterStringView, AsterStringView, JSValueConst);
static AsterStatus members(Parser *p, JSValueConst object, AsterStringView scope, Member visit)
{
    JSContext *ctx = p->s->context;
    if (!JS_IsObject(object) || JS_IsArray(ctx, object)) {
        JS_ThrowTypeError(ctx, "Import map member must be an object");
        return ASTER_INVALID;
    }
    JSPropertyEnum *keys = NULL;
    uint32_t count = 0;
    if (JS_GetOwnPropertyNames(ctx, &keys, &count, object, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0)
        return ASTER_NOMEM;
    AsterStatus st = ASTER_OK;
    for (uint32_t i = 0; st == ASTER_OK && i < count; ++i) {
        JSValue name = JS_AtomToString(ctx, keys[i].atom), v = JS_GetProperty(ctx, object, keys[i].atom);
        size_t length = 0;
        const char *key = JS_IsException(name) ? NULL : JS_ToCStringLen(ctx, &length, name);
        st = key && !JS_IsException(v) ? visit(p, scope, (AsterStringView){key, length}, v) : ASTER_NOMEM;
        JS_FreeCString(ctx, key);
        JS_FreeValue(ctx, name);
        JS_FreeValue(ctx, v);
    }
    JS_FreePropertyEnum(ctx, keys, count);
    return st;
}
static AsterStatus mapping(Parser *p, AsterStringView scope, AsterStringView raw, JSValueConst value)
{
    if (!raw.length)
        return ASTER_OK;
    Aster *a = p->s->owner;
    HtmlBuffer key = {0}, target = {0};
    AsterStatus st = url_like(a, &p->base, raw, &key, NULL);
    AsterStringView normalized = st == ASTER_INVALID ? raw : view(&key);
    if (st == ASTER_INVALID)
        st = ASTER_OK;
    bool valid = false;
    if (st == ASTER_OK && JS_IsString(value)) {
        size_t n = 0;
        const char *v = JS_ToCStringLen(p->s->context, &n, value);
        st = v ? url_like(a, &p->base, (AsterStringView){v, n}, &target, NULL) : ASTER_NOMEM;
        JS_FreeCString(p->s->context, v);
        valid = st == ASTER_OK && (!slash(raw) || slash(view(&target)));
        if (st == ASTER_INVALID)
            st = ASTER_OK;
    }
    if (st == ASTER_OK)
        st = add(a, &p->pending, MAP_IMPORT, scope, normalized, valid ? view(&target) : (AsterStringView){0},
                 false);
    html_buffer_free(a, &key);
    html_buffer_free(a, &target);
    return st;
}
static AsterStatus scope_map(Parser *p, AsterStringView unused, AsterStringView raw, JSValueConst value)
{
    (void)unused;
    Aster *a = p->s->owner;
    HtmlBuffer url = {0};
    if (!JS_IsObject(value) || JS_IsArray(p->s->context, value)) {
        JS_ThrowTypeError(p->s->context, "Import map scope must contain an object");
        return ASTER_INVALID;
    }
    AsterStatus st = canonical(a, &p->base, raw, &url, NULL);
    if (st == ASTER_OK) {
        Entry **link = &p->pending;
        while (*link) {
            Entry *e = *link;
            if (e->kind == MAP_IMPORT && equal(e->scope, view(&url))) {
                *link = e->next;
                aster_free(a, e);
            } else
                link = &e->next;
        }
        st = members(p, value, view(&url), mapping);
    } else if (st == ASTER_INVALID)
        st = ASTER_OK;
    html_buffer_free(a, &url);
    return st;
}
static AsterStatus integrity(Parser *p, AsterStringView scope, AsterStringView raw, JSValueConst value)
{
    if (!JS_IsString(value))
        return ASTER_OK;
    HtmlBuffer url = {0};
    AsterStatus st = url_like(p->s->owner, &p->base, raw, &url, NULL);
    if (st == ASTER_OK) {
        size_t n = 0;
        const char *v = JS_ToCStringLen(p->s->context, &n, value);
        st = v ? add(p->s->owner, &p->pending, MAP_INTEGRITY, scope, view(&url), (AsterStringView){v, n},
                     false)
               : ASTER_NOMEM;
        JS_FreeCString(p->s->context, v);
    } else if (st == ASTER_INVALID)
        st = ASTER_OK;
    html_buffer_free(p->s->owner, &url);
    return st;
}
static AsterStatus top(Parser *p, AsterStringView scope, AsterStringView key, JSValueConst v)
{
    if (equal(key, str("imports")))
        return members(p, v, scope, mapping);
    if (equal(key, str("scopes")))
        return members(p, v, scope, scope_map);
    if (equal(key, str("integrity")))
        return members(p, v, scope, integrity);
    return ASTER_OK;
}
static bool conflicts(AsterScript *s, const Entry *entry)
{
    for (const Entry *e = s->import_map; e; e = e->next)
        if (e->kind == entry->kind && equal(e->scope, entry->scope) && equal(e->key, entry->key))
            return true;
    if (entry->kind == MAP_IMPORT)
        for (const Entry *e = s->resolved_specifiers; e; e = e->next)
            if (scope_matches(entry->scope, e->scope) && key_matches(entry->key, e->key, e->prefix_allowed))
                return true;
    return false;
}
AsterStatus script_register_import_map(AsterScript *s, const char *referrer, const HtmlBuffer *source)
{
    Parser p = {.s = s};
    AsterStatus st = parse_base(s, referrer, &p.base);
    if (st != ASTER_OK)
        return st;
    JSContext *ctx = s->context;
    uint64_t failures = s->owner->memory.allocation_failures;
    JSValue object = JS_ParseJSON(ctx, html_string(source), source->length, "<importmap>");
    st = JS_IsException(object) ? ASTER_INVALID : members(&p, object, (AsterStringView){0}, top);
    JS_FreeValue(ctx, object);
    web_url_free(s->owner, &p.base);
    if (st == ASTER_OK) {
        /* The last spelling normalized to a key wins within this map. Across
         * separate script elements the existing mapping wins instead. */
        while (p.pending) {
            Entry *e = p.pending;
            p.pending = e->next;
            if (conflicts(s, e))
                aster_free(s->owner, e);
            else {
                e->next = s->import_map;
                s->import_map = e;
                if (e->kind == MAP_INTEGRITY)
                    s->has_import_integrity = true;
            }
        }
    } else {
        clear(s->owner, &p.pending);
        if (JS_HasException(ctx))
            script_report_exception(s);
        if (s->owner->memory.allocation_failures != failures)
            st = ASTER_NOMEM;
    }
    return st;
}
/* Capture the metadata for the original request before following redirects.
 * The module graph uses mount-relative cache keys for local documents. */
AsterStatus script_module_integrity(AsterScript *s, const char *name, HtmlBuffer *metadata)
{
    if (!s->has_import_integrity)
        return ASTER_OK;
    WebUrl base = {0};
    HtmlBuffer key = {0};
    AsterStatus status = parse_base(s, name, &base);
    if (status == ASTER_OK)
        status = web_url_read(s->owner, &base, WEB_HREF, &key);
    if (status == ASTER_OK) {
        for (Entry *entry = s->import_map; entry; entry = entry->next) {
            if (entry->kind != MAP_INTEGRITY || !equal(entry->key, view(&key)))
                continue;
            if (!html_buffer_append(s->owner, metadata, entry->value.data, entry->value.length))
                status = ASTER_NOMEM;
            break;
        }
    }
    web_url_free(s->owner, &base);
    html_buffer_free(s->owner, &key);
    return status;
}

static JSValue meta_resolve(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int magic,
                            JSValue *data)
{
    (void)self;
    (void)magic;
    size_t length = 0;
    const char *spec = JS_ToCStringLen(ctx, &length, argc ? argv[0] : JS_UNDEFINED);
    if (!spec)
        return JS_EXCEPTION;
    const char *base = JS_ToCString(ctx, data[0]);
    AsterScript *s = script_context(ctx);
    HtmlBuffer url = {0};
    AsterStatus st = base ? script_import_url(s, base, (AsterStringView){spec, length}, &url) : ASTER_NOMEM;
    JS_FreeCString(ctx, spec);
    JS_FreeCString(ctx, base);
    JSValue result =
        st == ASTER_OK ? JS_NewStringLen(ctx, html_string(&url), url.length) : script_status(ctx, st);
    html_buffer_free(s->owner, &url);
    return result;
}
int script_module_meta(AsterScript *s, JSValueConst meta, const char *name)
{
    WebUrl base = {0};
    HtmlBuffer text = {0};
    AsterStatus st = parse_base(s, name, &base);
    if (st == ASTER_OK)
        st = web_url_read(s->owner, &base, WEB_HREF, &text);
    web_url_free(s->owner, &base);
    JSContext *ctx = s->context;
    if (st != ASTER_OK) {
        html_buffer_free(s->owner, &text);
        script_status(ctx, st);
        return -1;
    }
    JSValue url = JS_NewStringLen(ctx, html_string(&text), text.length);
    html_buffer_free(s->owner, &text);
    if (JS_IsException(url))
        return -1;
    int rc = JS_DefinePropertyValueStr(ctx, meta, "url", JS_DupValue(ctx, url), JS_PROP_C_W_E);
    if (rc >= 0) {
        JSValue func = JS_NewCFunctionData(ctx, meta_resolve, 1, 0, 1, &url);
        if (JS_IsException(func))
            rc = -1;
        else if (JS_DefinePropertyValueStr(ctx, func, "name", JS_NewString(ctx, "resolve"),
                                           JS_PROP_CONFIGURABLE) < 0) {
            JS_FreeValue(ctx, func);
            rc = -1;
        } else
            rc = JS_DefinePropertyValueStr(ctx, meta, "resolve", func, JS_PROP_C_W_E);
    }
    JS_FreeValue(ctx, url);
    return rc;
}
