/* Aster | A S T E R | Remote Inspector JSON codec | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- JSON Writer ---- */

void ins_jw_init(InsJsonWriter *w)
{
    memset(w, 0, sizeof(*w));
}

void ins_jw_reset(InsJsonWriter *w)
{
    w->len = 0;
    w->oom = false;
    w->depth = 0;
    w->need_comma[0] = false;
    if (w->data && w->cap) w->data[0] = '\0';
}

void ins_jw_free(InsJsonWriter *w)
{
    free(w->data);
    memset(w, 0, sizeof(*w));
}

static bool jw_reserve(InsJsonWriter *w, size_t extra)
{
    if (w->oom) return false;
    if (extra > SIZE_MAX - w->len - 1u) { w->oom = true; return false; }
    size_t needed = w->len + extra + 1u;
    if (needed <= w->cap) return true;
    size_t cap = w->cap ? w->cap * 2u : 1024u;
    while (cap < needed) {
        if (cap > SIZE_MAX / 2u) { cap = needed; break; }
        cap *= 2u;
    }
    char *p = realloc(w->data, cap);
    if (!p) { w->oom = true; return false; }
    w->data = p;
    w->cap = cap;
    return true;
}

static void jw_put_raw(InsJsonWriter *w, const char *s, size_t n)
{
    if (!n || !jw_reserve(w, n)) return;
    memcpy(w->data + w->len, s, n);
    w->len += n;
    w->data[w->len] = '\0';
}

static void jw_put_ch(InsJsonWriter *w, char c)
{
    if (!jw_reserve(w, 1u)) return;
    w->data[w->len++] = c;
    w->data[w->len] = '\0';
}

static void jw_sep(InsJsonWriter *w)
{
    if (w->depth < 32 && w->need_comma[w->depth]) {
        jw_put_ch(w, ',');
    }
    if (w->depth < 32) {
        w->need_comma[w->depth] = true;
    }
}

void ins_jw_obj_begin(InsJsonWriter *w)
{
    jw_sep(w);
    jw_put_ch(w, '{');
    if (w->depth + 1u < 32u) {
        ++w->depth;
        w->need_comma[w->depth] = false;
    }
}

void ins_jw_obj_end(InsJsonWriter *w)
{
    if (w->depth > 0u) --w->depth;
    jw_put_ch(w, '}');
}

void ins_jw_arr_begin(InsJsonWriter *w)
{
    jw_sep(w);
    jw_put_ch(w, '[');
    if (w->depth + 1u < 32u) {
        ++w->depth;
        w->need_comma[w->depth] = false;
    }
}

void ins_jw_arr_end(InsJsonWriter *w)
{
    if (w->depth > 0u) --w->depth;
    jw_put_ch(w, ']');
}

static void jw_escape_str(InsJsonWriter *w, const char *s, size_t n)
{
    static const char hex[] = "0123456789abcdef";
    jw_put_ch(w, '"');
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"':  jw_put_raw(w, "\\\"", 2); break;
        case '\\': jw_put_raw(w, "\\\\", 2); break;
        case '\b': jw_put_raw(w, "\\b", 2); break;
        case '\f': jw_put_raw(w, "\\f", 2); break;
        case '\n': jw_put_raw(w, "\\n", 2); break;
        case '\r': jw_put_raw(w, "\\r", 2); break;
        case '\t': jw_put_raw(w, "\\t", 2); break;
        default:
            if (c < 0x20u) {
                char esc[6] = { '\\', 'u', '0', '0', hex[c >> 4], hex[c & 0xFu] };
                jw_put_raw(w, esc, 6);
            } else {
                jw_put_ch(w, (char)c);
            }
            break;
        }
    }
    jw_put_ch(w, '"');
}

void ins_jw_key(InsJsonWriter *w, const char *key)
{
    jw_sep(w);
    jw_escape_str(w, key, strlen(key));
    jw_put_ch(w, ':');
    if (w->depth < 32u) w->need_comma[w->depth] = false;
}

void ins_jw_strn(InsJsonWriter *w, const char *s, size_t n)
{
    jw_sep(w);
    jw_escape_str(w, s ? s : "", s ? n : 0u);
}

void ins_jw_str(InsJsonWriter *w, const char *s)
{
    if (!s) { ins_jw_null(w); return; }
    ins_jw_strn(w, s, strlen(s));
}

void ins_jw_u64(InsJsonWriter *w, uint64_t v)
{
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%" PRIu64, v);
    jw_sep(w);
    if (n > 0) jw_put_raw(w, buf, (size_t)n);
}

void ins_jw_i64(InsJsonWriter *w, int64_t v)
{
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%" PRId64, v);
    jw_sep(w);
    if (n > 0) jw_put_raw(w, buf, (size_t)n);
}

void ins_jw_f64(InsJsonWriter *w, double v)
{
    if (!isfinite(v)) { ins_jw_null(w); return; }
    if (v == 0.0) v = 0.0; /* avoid -0 */
    char buf[48];
    int n = snprintf(buf, sizeof(buf), "%.6g", v);
    jw_sep(w);
    if (n > 0) jw_put_raw(w, buf, (size_t)n);
}

void ins_jw_bool(InsJsonWriter *w, bool v)
{
    jw_sep(w);
    if (v) jw_put_raw(w, "true", 4);
    else jw_put_raw(w, "false", 5);
}

void ins_jw_null(InsJsonWriter *w)
{
    jw_sep(w);
    jw_put_raw(w, "null", 4);
}

void ins_jw_raw(InsJsonWriter *w, const char *raw, size_t len)
{
    jw_sep(w);
    jw_put_raw(w, raw, len);
}

/* ---- Minimal Safe JSON Parser ---- */

typedef struct {
    const char *src;
    size_t len;
    size_t pos;
    InsJsonDoc *doc;
} JParser;

static InsJsonVal *jp_alloc_val(InsJsonDoc *doc, InsJsonKind kind)
{
    if (doc->pool_len == doc->pool_cap) {
        size_t ncap = doc->pool_cap ? doc->pool_cap * 2u : 32u;
        InsJsonVal **np = realloc(doc->pool, ncap * sizeof(*np));
        if (!np) return NULL;
        doc->pool = np;
        doc->pool_cap = ncap;
    }
    InsJsonVal *v = calloc(1, sizeof(*v));
    if (!v) return NULL;
    v->kind = kind;
    doc->pool[doc->pool_len++] = v;
    return v;
}

static char *jp_track_str(InsJsonDoc *doc, char *s)
{
    if (!s) return NULL;
    if (doc->str_len == doc->str_cap) {
        size_t ncap = doc->str_cap ? doc->str_cap * 2u : 32u;
        char **ns = realloc(doc->strings, ncap * sizeof(*ns));
        if (!ns) { free(s); return NULL; }
        doc->strings = ns;
        doc->str_cap = ncap;
    }
    doc->strings[doc->str_len++] = s;
    return s;
}

static void jp_skip_ws(JParser *p)
{
    while (p->pos < p->len) {
        char c = p->src[p->pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++p->pos;
        else break;
    }
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static bool jp_parse_hex4(JParser *p, uint32_t *out)
{
    if (p->pos + 4u > p->len) return false;
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        int d = hex_val(p->src[p->pos++]);
        if (d < 0) return false;
        v = (v << 4) | (uint32_t)d;
    }
    *out = v;
    return true;
}

static bool append_utf8(char **buf, size_t *len, size_t *cap, uint32_t cp)
{
    if (*len + 5u > *cap) {
        size_t ncap = *cap ? (*cap * 2u) : 64u;
        while (ncap < *len + 5u) ncap *= 2u;
        char *nb = realloc(*buf, ncap);
        if (!nb) return false;
        *buf = nb;
        *cap = ncap;
    }
    char *b = *buf;
    if (cp <= 0x7Fu) {
        b[(*len)++] = (char)cp;
    } else if (cp <= 0x7FFu) {
        b[(*len)++] = (char)(0xC0u | (cp >> 6));
        b[(*len)++] = (char)(0x80u | (cp & 0x3Fu));
    } else if (cp <= 0xFFFFu) {
        b[(*len)++] = (char)(0xE0u | (cp >> 12));
        b[(*len)++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        b[(*len)++] = (char)(0x80u | (cp & 0x3Fu));
    } else {
        b[(*len)++] = (char)(0xF0u | (cp >> 18));
        b[(*len)++] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        b[(*len)++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        b[(*len)++] = (char)(0x80u | (cp & 0x3Fu));
    }
    return true;
}

static bool jp_parse_string_raw(JParser *p, char **out, size_t *out_len)
{
    if (p->pos >= p->len || p->src[p->pos] != '"') return false;
    ++p->pos;
    char *buf = NULL;
    size_t len = 0, cap = 0;
    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->src[p->pos++];
        if (c == '"') {
            if (!append_utf8(&buf, &len, &cap, 0u)) { free(buf); return false; }
            --len;
            buf[len] = '\0';
            char *tracked = jp_track_str(p->doc, buf);
            if (!tracked) return false;
            *out = tracked;
            *out_len = len;
            return true;
        }
        if (c < 0x20u) { free(buf); return false; }
        if (c == '\\') {
            if (p->pos >= p->len) { free(buf); return false; }
            char e = p->src[p->pos++];
            uint32_t cp = 0;
            switch (e) {
            case '"': cp = '"'; break;
            case '\\': cp = '\\'; break;
            case '/': cp = '/'; break;
            case 'b': cp = '\b'; break;
            case 'f': cp = '\f'; break;
            case 'n': cp = '\n'; break;
            case 'r': cp = '\r'; break;
            case 't': cp = '\t'; break;
            case 'u': {
                uint32_t hi = 0;
                if (!jp_parse_hex4(p, &hi)) { free(buf); return false; }
                if (hi >= 0xD800u && hi <= 0xDBFFu) {
                    if (p->pos + 2u <= p->len && p->src[p->pos] == '\\' && p->src[p->pos + 1u] == 'u') {
                        p->pos += 2u;
                        uint32_t lo = 0;
                        if (!jp_parse_hex4(p, &lo) || lo < 0xDC00u || lo > 0xDFFFu) { free(buf); return false; }
                        cp = 0x10000u + (((hi - 0xD800u) << 10) | (lo - 0xDC00u));
                    } else {
                        cp = 0xFFFDu;
                    }
                } else {
                    cp = hi;
                }
                break;
            }
            default: free(buf); return false;
            }
            if (!append_utf8(&buf, &len, &cap, cp)) { free(buf); return false; }
        } else {
            if (len + 2u > cap) {
                size_t ncap = cap ? cap * 2u : 64u;
                char *nb = realloc(buf, ncap);
                if (!nb) { free(buf); return false; }
                buf = nb;
                cap = ncap;
            }
            buf[len++] = (char)c;
        }
    }
    free(buf);
    return false;
}

static InsJsonVal *jp_parse_val(JParser *p, unsigned depth);

static InsJsonVal *jp_parse_array(JParser *p, unsigned depth)
{
    ++p->pos; /* '[' */
    InsJsonVal *arr = jp_alloc_val(p->doc, INS_JV_ARRAY);
    if (!arr) return NULL;
    jp_skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == ']') { ++p->pos; return arr; }
    size_t cap = 0;
    for (;;) {
        jp_skip_ws(p);
        InsJsonVal *item = jp_parse_val(p, depth + 1u);
        if (!item) return NULL;
        if (arr->count == cap) {
            size_t ncap = cap ? cap * 2u : 8u;
            InsJsonVal **ni = realloc(arr->items, ncap * sizeof(*ni));
            if (!ni) return NULL;
            arr->items = ni;
            cap = ncap;
        }
        arr->items[arr->count++] = item;
        jp_skip_ws(p);
        if (p->pos >= p->len) return NULL;
        if (p->src[p->pos] == ']') { ++p->pos; return arr; }
        if (p->src[p->pos] != ',') return NULL;
        ++p->pos;
    }
}

static InsJsonVal *jp_parse_object(JParser *p, unsigned depth)
{
    ++p->pos; /* '{' */
    InsJsonVal *obj = jp_alloc_val(p->doc, INS_JV_OBJECT);
    if (!obj) return NULL;
    jp_skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == '}') { ++p->pos; return obj; }
    size_t cap = 0;
    for (;;) {
        jp_skip_ws(p);
        char *key = NULL;
        size_t key_len = 0;
        if (!jp_parse_string_raw(p, &key, &key_len)) return NULL;
        jp_skip_ws(p);
        if (p->pos >= p->len || p->src[p->pos] != ':') return NULL;
        ++p->pos;
        jp_skip_ws(p);
        InsJsonVal *val = jp_parse_val(p, depth + 1u);
        if (!val) return NULL;
        if (obj->count == cap) {
            size_t ncap = cap ? cap * 2u : 8u;
            InsJsonProp *np = realloc(obj->props, ncap * sizeof(*np));
            if (!np) return NULL;
            obj->props = np;
            cap = ncap;
        }
        obj->props[obj->count++] = (InsJsonProp){ .key = key, .key_len = key_len, .val = val };
        jp_skip_ws(p);
        if (p->pos >= p->len) return NULL;
        if (p->src[p->pos] == '}') { ++p->pos; return obj; }
        if (p->src[p->pos] != ',') return NULL;
        ++p->pos;
    }
}

static InsJsonVal *jp_parse_number(JParser *p)
{
    size_t start = p->pos;
    if (p->pos < p->len && p->src[p->pos] == '-') ++p->pos;
    if (p->pos >= p->len || !isdigit((unsigned char)p->src[p->pos])) return NULL;
    if (p->src[p->pos] == '0') ++p->pos;
    else while (p->pos < p->len && isdigit((unsigned char)p->src[p->pos])) ++p->pos;
    bool is_float = false;
    if (p->pos < p->len && p->src[p->pos] == '.') {
        is_float = true;
        ++p->pos;
        if (p->pos >= p->len || !isdigit((unsigned char)p->src[p->pos])) return NULL;
        while (p->pos < p->len && isdigit((unsigned char)p->src[p->pos])) ++p->pos;
    }
    if (p->pos < p->len && (p->src[p->pos] == 'e' || p->src[p->pos] == 'E')) {
        is_float = true;
        ++p->pos;
        if (p->pos < p->len && (p->src[p->pos] == '+' || p->src[p->pos] == '-')) ++p->pos;
        if (p->pos >= p->len || !isdigit((unsigned char)p->src[p->pos])) return NULL;
        while (p->pos < p->len && isdigit((unsigned char)p->src[p->pos])) ++p->pos;
    }
    size_t n = p->pos - start;
    if (n >= 64u) return NULL;
    char tmp[64];
    memcpy(tmp, p->src + start, n);
    tmp[n] = '\0';
    if (!is_float) {
        errno = 0;
        char *end = NULL;
        long long iv = strtoll(tmp, &end, 10);
        if (errno == 0 && end == tmp + n) {
            InsJsonVal *v = jp_alloc_val(p->doc, INS_JV_INT);
            if (v) { v->i = (int64_t)iv; v->d = (double)iv; }
            return v;
        }
    }
    errno = 0;
    char *end = NULL;
    double dv = strtod(tmp, &end);
    if (errno != 0 || end != tmp + n || !isfinite(dv)) return NULL;
    InsJsonVal *v = jp_alloc_val(p->doc, INS_JV_DOUBLE);
    if (v) v->d = dv;
    return v;
}

static InsJsonVal *jp_parse_val(JParser *p, unsigned depth)
{
    if (depth > INS_JSON_MAX_DEPTH) return NULL;
    jp_skip_ws(p);
    if (p->pos >= p->len) return NULL;
    char c = p->src[p->pos];
    if (c == '{') return jp_parse_object(p, depth);
    if (c == '[') return jp_parse_array(p, depth);
    if (c == '"') {
        char *s = NULL;
        size_t sl = 0;
        if (!jp_parse_string_raw(p, &s, &sl)) return NULL;
        InsJsonVal *v = jp_alloc_val(p->doc, INS_JV_STRING);
        if (v) { v->s = s; v->s_len = sl; }
        return v;
    }
    if (c == 't' && p->pos + 4u <= p->len && memcmp(p->src + p->pos, "true", 4) == 0) {
        p->pos += 4u;
        InsJsonVal *v = jp_alloc_val(p->doc, INS_JV_BOOL);
        if (v) v->b = true;
        return v;
    }
    if (c == 'f' && p->pos + 5u <= p->len && memcmp(p->src + p->pos, "false", 5) == 0) {
        p->pos += 5u;
        InsJsonVal *v = jp_alloc_val(p->doc, INS_JV_BOOL);
        if (v) v->b = false;
        return v;
    }
    if (c == 'n' && p->pos + 4u <= p->len && memcmp(p->src + p->pos, "null", 4) == 0) {
        p->pos += 4u;
        return jp_alloc_val(p->doc, INS_JV_NULL);
    }
    if (c == '-' || isdigit((unsigned char)c)) return jp_parse_number(p);
    return NULL;
}

bool ins_jp_parse(const char *src, size_t len, InsJsonDoc *doc)
{
    memset(doc, 0, sizeof(*doc));
    if (!src || !len) return false;
    JParser p = { .src = src, .len = len, .pos = 0, .doc = doc };
    doc->root = jp_parse_val(&p, 0);
    if (!doc->root) { ins_jp_free(doc); return false; }
    jp_skip_ws(&p);
    if (p.pos != p.len) { ins_jp_free(doc); return false; }
    return true;
}

void ins_jp_free(InsJsonDoc *doc)
{
    if (!doc) return;
    for (size_t i = 0; i < doc->pool_len; ++i) {
        free(doc->pool[i]->items);
        free(doc->pool[i]->props);
        free(doc->pool[i]);
    }
    free(doc->pool);
    for (size_t i = 0; i < doc->str_len; ++i) free(doc->strings[i]);
    free(doc->strings);
    memset(doc, 0, sizeof(*doc));
}

const InsJsonVal *ins_jp_get(const InsJsonVal *obj, const char *key)
{
    if (!obj || obj->kind != INS_JV_OBJECT || !key) return NULL;
    size_t kl = strlen(key);
    for (size_t i = 0; i < obj->count; ++i) {
        if (obj->props[i].key_len == kl && memcmp(obj->props[i].key, key, kl) == 0)
            return obj->props[i].val;
    }
    return NULL;
}

bool ins_jp_str(const InsJsonVal *v, const char **out, size_t *out_len)
{
    if (!v || v->kind != INS_JV_STRING) return false;
    if (out) *out = v->s ? v->s : "";
    if (out_len) *out_len = v->s_len;
    return true;
}

bool ins_jp_i64(const InsJsonVal *v, int64_t *out)
{
    if (!v) return false;
    if (v->kind == INS_JV_INT) { if (out) *out = v->i; return true; }
    if (v->kind == INS_JV_DOUBLE && isfinite(v->d)) { if (out) *out = (int64_t)v->d; return true; }
    return false;
}

bool ins_jp_f64(const InsJsonVal *v, double *out)
{
    if (!v) return false;
    if (v->kind == INS_JV_INT) { if (out) *out = (double)v->i; return true; }
    if (v->kind == INS_JV_DOUBLE) { if (out) *out = v->d; return true; }
    return false;
}

bool ins_jp_bool(const InsJsonVal *v, bool *out)
{
    if (!v || v->kind != INS_JV_BOOL) return false;
    if (out) *out = v->b;
    return true;
}
