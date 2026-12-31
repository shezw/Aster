/*
 * XJS Engine — Aster-Specific QuickJS Extension Hooks (`xjs_aster_hooks.c`)
 * projects/xjs/bridge/qjs_compat/xjs_aster_hooks.c
 *
 * Implements all `aster_qjs_*` symbols declared in Aster's `qjs_modules.h`
 * and `qjs_encoding.h` on top of XJS.
 */
#include "xjs_qjs_internal.h"
#include "qjs_modules.h"
#include "qjs_encoding.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static bool xjs_vm_oom(JSContext *ctx)
{
    if (!ctx || !ctx->vm) return true;
    XjsStats st;
    xjs_stats(ctx->vm, &st);
    return st.oom_triggered;
}

void aster_qjs_prepare_teardown(JSContext *ctx)
{
    if (ctx && ctx->vm) xjs_clear_oom(ctx->vm);
}

/* ─── Script Evaluation, Content Functions, Error Sites ─────────────────── */

JSValue aster_qjs_eval_at(JSContext *ctx, const char *input, size_t len,
                          const char *filename, int eval_flags, uint32_t line, uint32_t col)
{
    return xjs_qjs_eval_source_internal(ctx, input, len, filename, eval_flags, line, col);
}

JSValue aster_qjs_content_function(JSContext *ctx, int argc, JSValueConst *argv, const char *filename)
{
    xjs_qjs_set_active(ctx);
    XjsVal out = JS_UNDEFINED;
    XjsStatus st = xjs_function_construct_at(ctx->vm, argc, (const XjsVal *)argv, filename, &out);
    if (st == XJS_ERR_OOM || xjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    if (st != XJS_OK) return JS_EXCEPTION;
    xjs_qjs_own_host(ctx, out);
    return out;
}

int aster_qjs_running_script_muted(JSContext *ctx)
{
    if (!ctx) return 0;
    if (ctx->vm && xjs_running_script_muted(ctx->vm)) return 1;
    return ctx->cur_muted;
}

AsterQJSErrorSite aster_qjs_take_error_site(JSContext *ctx)
{
    AsterQJSErrorSite s;
    memset(&s, 0, sizeof(s));
    if (!ctx) return s;
    const char *ufn = NULL;
    size_t ufn_len = 0;
    int uline = 0, ucol = 0;
    bool umuted = false;
    if (ctx->vm && xjs_take_uncaught_site(ctx->vm, &ufn, &ufn_len, &uline, &ucol, &umuted)) {
        ctx->err_captured = 0;
        s.filename = (ufn && ufn_len > 0) ? JS_NewAtomLen(ctx, ufn, ufn_len) : JS_ATOM_NULL;
        s.line = uline;
        s.column = ucol;
        s.muted = umuted ? 1 : 0;
        s.captured = 1;
        return s;
    }
    if (!ctx->err_captured) return s;
    s.filename = ctx->err_filename ? JS_NewAtom(ctx, ctx->err_filename) : JS_ATOM_NULL;
    s.line = ctx->err_line;
    s.column = ctx->err_col;
    s.muted = ctx->err_muted;
    s.captured = 1;
    ctx->err_captured = 0;
    return s;
}

AsterQJSErrorSite aster_qjs_current_site(JSContext *ctx)
{
    AsterQJSErrorSite s;
    memset(&s, 0, sizeof(s));
    if (!ctx) return s;
    const char *afn = NULL;
    size_t afn_len = 0;
    int aline = 0, acol = 0;
    bool amuted = false;
    if (ctx->vm && xjs_current_script_site(ctx->vm, &afn, &afn_len, &aline, &acol, &amuted)) {
        s.filename = (afn && afn_len > 0) ? JS_NewAtomLen(ctx, afn, afn_len) : JS_ATOM_NULL;
        s.line = aline;
        s.column = acol;
        s.muted = amuted ? 1 : 0;
        s.captured = 1;
        return s;
    }
    if (!ctx->cur_filename) return s;
    s.filename = JS_NewAtom(ctx, ctx->cur_filename);
    s.line = ctx->cur_line;
    s.column = ctx->cur_col;
    s.muted = ctx->cur_muted;
    s.captured = 1;
    return s;
}

static bool xjs_is_plain_error_obj(JSContext *ctx, JSValueConst val)
{
    if (!ctx || !ctx->vm || !xjs_is_object(val)) return false;
    uint8_t sk = 0;
    return xjs_obj_get_special(ctx->vm, val, &sk, NULL, NULL, NULL, NULL) && sk == XJS_OBJ_ERROR;
}

static XjsVal xjs_plain_error_field(JSContext *ctx, JSValueConst err, const char *key, size_t klen)
{
    XjsVal k = xjs_intern_key(ctx->vm, key, klen);
    uint8_t flags = 0;
    XjsVal v = JS_UNDEFINED;
    if (xjs_obj_get_desc(ctx->vm, err, k, &flags, &v, NULL, NULL)) {
        return (!(flags & XJS_PROP_ACCESSOR) && xjs_is_string(v)) ? v : JS_UNDEFINED;
    }
    XjsVal proto = xjs_get_proto(ctx->vm, err);
    if (xjs_is_object(proto)) {
        uint8_t psk = 0;
        if (xjs_obj_get_special(ctx->vm, proto, &psk, NULL, NULL, NULL, NULL) && psk != XJS_OBJ_PROXY &&
            xjs_obj_get_desc(ctx->vm, proto, k, &flags, &v, NULL, NULL)) {
            return (!(flags & XJS_PROP_ACCESSOR) && xjs_is_string(v)) ? v : JS_UNDEFINED;
        }
    }
    return JS_UNDEFINED;
}

JSValue aster_qjs_error_text(JSContext *ctx, JSValueConst err)
{
    xjs_qjs_set_active(ctx);
    if (JS_IsSymbol(err)) {
        XjsVal desc = xjs_symbol_desc(ctx->vm, err);
        size_t dl = 0;
        const char *ds = xjs_is_string(desc) ? xjs_as_cstr(ctx->vm, desc, &dl) : "";
        char buf[256];
        int n = xjs_is_string(desc)
            ? snprintf(buf, sizeof(buf), "Symbol(%.*s)", (int)(dl < 240 ? dl : 240), ds ? ds : "")
            : snprintf(buf, sizeof(buf), "Symbol()");
        return JS_NewStringLen(ctx, buf, (size_t)n);
    }
    if (!JS_IsObject(err)) return JS_ToString(ctx, err);
    if (!xjs_is_plain_error_obj(ctx, err)) return JS_NewString(ctx, "[object Object]");
    XjsVal nv = xjs_plain_error_field(ctx, err, "name", 4);
    XjsVal mv = xjs_plain_error_field(ctx, err, "message", 7);
    size_t nl = 0, ml = 0;
    const char *ns = xjs_is_string(nv) ? xjs_as_cstr(ctx->vm, nv, &nl) : "Error";
    if (!xjs_is_string(nv)) nl = 5;
    const char *ms = xjs_is_string(mv) ? xjs_as_cstr(ctx->vm, mv, &ml) : "";
    if (ml == 0) return JS_NewStringLen(ctx, ns, nl);
    if (nl == 0) return JS_NewStringLen(ctx, ms, ml);
    size_t total = nl + 2u + ml;
    char *buf = (char *)js_malloc(ctx, total + 1u);
    if (!buf) return JS_ThrowOutOfMemory(ctx);
    memcpy(buf, ns, nl);
    buf[nl] = ':';
    buf[nl + 1] = ' ';
    memcpy(buf + nl + 2, ms, ml);
    buf[total] = '\0';
    JSValue out = JS_NewStringLen(ctx, buf, total);
    js_free(ctx, buf);
    return out;
}

JSValue aster_qjs_error_stack(JSContext *ctx, JSValueConst err)
{
    xjs_qjs_set_active(ctx);
    if (xjs_is_plain_error_obj(ctx, err)) {
        XjsVal trace = JS_UNDEFINED;
        uint8_t sk = 0;
        uint8_t flags = 0;
        XjsVal sv = JS_UNDEFINED;
        if (xjs_obj_get_desc(ctx->vm, err, xjs_intern_key(ctx->vm, "stack", 5), &flags, &sv, NULL, NULL)) {
            if (!(flags & XJS_PROP_ACCESSOR) && xjs_is_string(sv)) {
                xjs_qjs_own_host(ctx, sv);
                return sv;
            }
            return JS_UNDEFINED;
        }
        if (xjs_obj_get_special(ctx->vm, err, &sk, &trace, NULL, NULL, NULL) && xjs_is_string(trace)) {
            xjs_qjs_own_host(ctx, trace);
            return trace;
        }
    }
    return JS_UNDEFINED;
}

void aster_qjs_consume_module_rejection(JSContext *ctx, JSValueConst val)
{
    if (ctx && ctx->vm) xjs_promise_mark_handled(ctx->vm, val);
}

int aster_qjs_promise_handled(JSValueConst val)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm) return 0;
    return xjs_promise_is_handled(ctx->vm, val) ? 1 : 0;
}

int aster_qjs_exchange_reported(JSValueConst val, int new_val)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    return ctx && xjs_promise_exchange_reported(ctx->vm, val, new_val != 0);
}

/* ─── Strings, UTF-16, Latin-1, Encoding ────────────────────────────────── */

AsterQJSStringView aster_qjs_string_view(JSValueConst val)
{
    AsterQJSStringView v;
    memset(&v, 0, sizeof(v));
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm || !xjs_is_string(val)) return v;
    xjs_qjs_flush_latin1(ctx);
    size_t l = 0;
    const char *s = xjs_as_cstr(ctx->vm, val, &l);
    if (!s || l == 0) {
        v.bytes = (const uint8_t *)"";
        v.length = 0;
        v.wide = NULL;
        return v;
    }
    bool ascii = true;
    for (size_t i = 0; i < l; i++) {
        if ((uint8_t)s[i] >= 0x80u) {
            ascii = false;
            break;
        }
    }
    if (ascii) {
        v.bytes = (const uint8_t *)s;
        v.length = l;
        v.wide = NULL;
        return v;
    }
    JSRuntime *rt = ctx->rt;
    if (rt) {
        for (XjsQjsWideView *wv = rt->wide_views; wv; wv = wv->next) {
            if (wv->val == val) {
                v.bytes = NULL;
                v.wide = wv->u16;
                v.length = wv->u16_len;
                return v;
            }
        }
    }
    uint16_t *u16 = (uint16_t *)malloc((l + 1u) * sizeof(uint16_t));
    if (!u16) return v;
    size_t ulen = 0;
    for (size_t i = 0; i < l;) {
        uint8_t b0 = (uint8_t)s[i];
        uint32_t cp = 0xFFFDu;
        if (b0 < 0x80u) {
            cp = b0;
            i += 1;
        } else if ((b0 & 0xE0u) == 0xC0u && i + 1 < l) {
            cp = ((uint32_t)(b0 & 0x1Fu) << 6) | ((uint32_t)s[i + 1] & 0x3Fu);
            i += 2;
        } else if ((b0 & 0xF0u) == 0xE0u && i + 2 < l) {
            cp = ((uint32_t)(b0 & 0x0Fu) << 12) | (((uint32_t)s[i + 1] & 0x3Fu) << 6) | ((uint32_t)s[i + 2] & 0x3Fu);
            i += 3;
        } else if ((b0 & 0xF8u) == 0xF0u && i + 3 < l) {
            cp = ((uint32_t)(b0 & 0x07u) << 18) | (((uint32_t)s[i + 1] & 0x3Fu) << 12) |
                 (((uint32_t)s[i + 2] & 0x3Fu) << 6) | ((uint32_t)s[i + 3] & 0x3Fu);
            i += 4;
        } else {
            i += 1;
        }
        if (cp <= 0xFFFFu) {
            u16[ulen++] = (uint16_t)cp;
        } else {
            cp -= 0x10000u;
            u16[ulen++] = (uint16_t)(0xD800u | (cp >> 10));
            u16[ulen++] = (uint16_t)(0xDC00u | (cp & 0x3FFu));
        }
    }
    u16[ulen] = 0;
    if (rt) {
        if (rt->wide_views_cnt >= 32 && rt->wide_views) {
            XjsQjsWideView **tail = &rt->wide_views;
            while ((*tail)->next) tail = &(*tail)->next;
            XjsQjsWideView *old = *tail;
            *tail = NULL;
            rt->wide_views_cnt--;
            free(old->u16);
            free(old);
        }
        XjsQjsWideView *wv = (XjsQjsWideView *)malloc(sizeof(XjsQjsWideView));
        if (wv) {
            wv->val = val;
            wv->u16 = u16;
            wv->u16_len = ulen;
            wv->next = rt->wide_views;
            rt->wide_views = wv;
            rt->wide_views_cnt++;
            v.bytes = NULL;
            v.wide = u16;
            v.length = ulen;
            return v;
        }
    }
    free(u16);
    return v;
}

JSValue aster_qjs_from_utf16(JSContext *ctx, const uint16_t *u16, size_t length)
{
    xjs_qjs_set_active(ctx);
    if (!u16 || length == 0) {
        JSValue empty = xjs_string(ctx->vm, "", 0);
        if (xjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
        xjs_qjs_own_host(ctx, empty);
        return empty;
    }
    size_t cap = length * 3 + 4, pos = 0;
    char *out = (char *)js_malloc(ctx, cap);
    if (!out) return JS_ThrowOutOfMemory(ctx);
    for (size_t i = 0; i < length; i++) {
        uint32_t cp = u16[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < length && u16[i + 1] >= 0xDC00 && u16[i + 1] <= 0xDFFF) {
            cp = 0x10000u + (((cp - 0xD800u) << 10) | (u16[i + 1] - 0xDC00u));
            i++;
        }
        if (cp < 0x80) out[pos++] = (char)cp;
        else if (cp < 0x800) {
            out[pos++] = (char)(0xC0 | (cp >> 6));
            out[pos++] = (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out[pos++] = (char)(0xE0 | (cp >> 12));
            out[pos++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[pos++] = (char)(0x80 | (cp & 0x3F));
        } else {
            out[pos++] = (char)(0xF0 | (cp >> 18));
            out[pos++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[pos++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[pos++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    JSValue res = xjs_string(ctx->vm, out, pos);
    js_free(ctx, out);
    if (xjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    xjs_qjs_own_host(ctx, res);
    return res;
}

JSValue aster_qjs_new_latin1(JSContext *ctx, size_t length, uint8_t **bytes)
{
    if (bytes) *bytes = NULL;
    xjs_qjs_set_active(ctx);
    uint8_t *buf = NULL;
    JSValue sv = xjs_alloc_latin1_buffer(ctx->vm, length, &buf);
    if (xjs_vm_oom(ctx) || !xjs_is_string(sv)) return JS_ThrowOutOfMemory(ctx);
    if (bytes) *bytes = buf;
    if (length > 0) {
        ctx->pending_latin1_val = sv;
        ctx->pending_latin1_len = length;
    }
    xjs_qjs_own_host(ctx, sv);
    return sv;
}

int aster_qjs_encoding_bytes(JSValueConst input, int uint8_only, uint8_t **bytes, size_t *length)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm || !xjs_is_typed_array(input)) return -1;
    uint32_t state = xjs_typed_state(ctx->vm, input, NULL);
    if (state & XJS_RESIZABLE) return -1;
    uint8_t kind = 0; uint32_t elen = 0, blen = 0;
    uint8_t *p = xjs_typed_info(ctx->vm, input, &kind, &elen, &blen, NULL, NULL);
    if (uint8_only && kind != 0 /* TYPED_UINT8 */) return -1;
    if (state & (XJS_DETACHED | XJS_INVALID_VIEW)) {
        if (length) *length = 0;
        if (bytes) *bytes = NULL;
        return 0;
    }
    if (length) *length = blen;
    if (bytes) *bytes = blen ? p : NULL;
    return 0;
}

int aster_qjs_buffer_source(JSValueConst input, const uint8_t **bytes, size_t *length)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm || !xjs_is_typed_array(input)) return -1;
    uint32_t state = xjs_typed_state(ctx->vm, input, NULL);
    if (state & XJS_RESIZABLE) return -1;
    uint8_t kind = 0; uint32_t elen = 0, blen = 0; XjsVal backing = JS_UNDEFINED;
    uint8_t *p = xjs_typed_info(ctx->vm, input, &kind, &elen, &blen, NULL, &backing);
    if (kind == 14 /* SharedArrayBuffer */) return -1;
    if (!xjs_is_undefined(backing) && xjs_typed_kind(ctx->vm, backing) == 14) return -1;
    if (state & XJS_DETACHED) {
        if (length) *length = 0;
        if (bytes) *bytes = NULL;
        return 0;
    }
    if (state & XJS_INVALID_VIEW) return -1;
    if (length) *length = blen;
    if (bytes) *bytes = blen ? p : NULL;
    return 0;
}

AsterQJSViewKind aster_qjs_fixed_view(JSValueConst val, uint8_t **bytes, size_t *length)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm || !xjs_is_typed_array(val)) return ASTER_QJS_INVALID_VIEW;
    uint32_t state = xjs_typed_state(ctx->vm, val, NULL);
    if (state & (XJS_RESIZABLE | XJS_TRACKING)) return ASTER_QJS_INVALID_VIEW;
    if ((state & XJS_VIEW_OOB) && !(state & XJS_DETACHED)) return ASTER_QJS_INVALID_VIEW;
    uint8_t kind = 0; uint32_t elen = 0, blen = 0; XjsVal backing = JS_UNDEFINED;
    uint8_t *p = xjs_typed_info(ctx->vm, val, &kind, &elen, &blen, NULL, &backing);
    if (kind == 12 || kind == 14) {
        /* XJS kind 12 = ArrayBuffer, 14 = SharedArrayBuffer, 11 = DataView, 13 = Float16 */
        return ASTER_QJS_INVALID_VIEW;
    }
    if (!xjs_is_undefined(backing)) {
        if (xjs_typed_kind(ctx->vm, backing) == 14) return ASTER_QJS_INVALID_VIEW;
        if (xjs_typed_state(ctx->vm, backing, NULL) & XJS_RESIZABLE) return ASTER_QJS_INVALID_VIEW;
    }
    if (!(kind == 0 || kind == 1 || kind == 4 || kind == 5 || kind == 6 || kind == 7 || kind == 8 || kind == 9 || kind == 10))
        return ASTER_QJS_OTHER_VIEW;
    size_t eff_len = (state & XJS_DETACHED) ? 0 : (size_t)blen;
    if (length) *length = eff_len;
    if (bytes) *bytes = eff_len ? p : NULL;
    return ASTER_QJS_INTEGER_VIEW;
}

JSValue aster_qjs_own_string_name(JSContext *ctx, JSValueConst obj)
{
    xjs_qjs_set_active(ctx);
    if (!JS_IsObject(obj)) return JS_UNDEFINED;
    uint8_t sk = 0;
    if (xjs_obj_get_special(ctx->vm, obj, &sk, NULL, NULL, NULL, NULL) && sk != XJS_OBJ_NORMAL && sk != XJS_OBJ_ERROR)
        return JS_UNDEFINED;
    if (xjs_obj_get_class_id(ctx->vm, obj) != 0) return JS_UNDEFINED;
    uint8_t flags = 0; XjsVal v = JS_UNDEFINED;
    if (xjs_obj_get_desc(ctx->vm, obj, xjs_intern_key(ctx->vm, "name", 4), &flags, &v, NULL, NULL) &&
        !(flags & XJS_PROP_ACCESSOR) && xjs_is_string(v)) {
        xjs_qjs_own_host(ctx, v);
        return v;
    }
    return JS_UNDEFINED;
}

enum { XJS_ENC_PENDING = 0x110000u, XJS_ENC_ERROR = 0x110001u };

static uint32_t xjs_decode_utf8_byte(AsterDecodeState *s, uint8_t byte, int *consumed)
{
    if (!s->remaining) {
        if (byte < 0x80) return byte;
        if (byte < 0xc2 || byte > 0xf4) return XJS_ENC_ERROR;
        s->remaining = byte < 0xe0 ? 1 : byte < 0xf0 ? 2 : 3;
        s->scalar = byte & (0x7fu >> (s->remaining + 1));
        s->lower = byte == 0xe0 ? 0xa0 : byte == 0xf0 ? 0x90 : 0x80;
        s->upper = byte == 0xed ? 0x9f : byte == 0xf4 ? 0x8f : 0xbf;
        return XJS_ENC_PENDING;
    }
    if (byte < s->lower || byte > s->upper) {
        s->remaining = 0;
        *consumed = 0;
        return XJS_ENC_ERROR;
    }
    s->lower = 0x80;
    s->upper = 0xbf;
    s->scalar = (s->scalar << 6) | (byte & 63u);
    return --s->remaining ? XJS_ENC_PENDING : s->scalar;
}

static uint32_t xjs_decode_utf16_byte(AsterDecodeState *s, uint8_t byte, int little, int *consumed)
{
    if (!s->has_first) {
        s->first = byte;
        s->has_first = 1;
        return XJS_ENC_PENDING;
    }
    uint16_t unit = little ? (uint16_t)(s->first | ((uint16_t)byte << 8))
                           : (uint16_t)(((uint16_t)s->first << 8) | byte);
    if (s->lead) {
        uint16_t lead = s->lead;
        s->lead = 0;
        if (unit < 0xdc00 || unit > 0xdfff) {
            *consumed = 0;
            return XJS_ENC_ERROR;
        }
        s->has_first = 0;
        return 0x10000u + ((uint32_t)(lead - 0xd800u) << 10) + (unit - 0xdc00u);
    }
    s->has_first = 0;
    if (unit < 0xd800 || unit > 0xdfff) return unit;
    if (unit >= 0xdc00) return XJS_ENC_ERROR;
    s->lead = unit;
    return XJS_ENC_PENDING;
}

JSValue aster_qjs_decode(JSContext *ctx, AsterTextDecoder *d, const uint8_t *bytes, size_t length, int stream)
{
    xjs_qjs_set_active(ctx);
    if (!d->streaming) memset(&d->state, 0, sizeof d->state);
    d->streaming = stream;
    AsterDecodeState *s = &d->state;
    int bom_seen = s->bom_seen;
    size_t cap = length < 256 ? (length * 3 + 16) : 256;
    char *out = (char *)js_malloc(ctx, cap);
    if (!out) return JS_ThrowOutOfMemory(ctx);
    size_t pos = 0;
    for (size_t i = 0;;) {
        uint32_t scalar;
        if (i == length) {
            if (stream || !(s->remaining || s->lead || s->has_first)) break;
            s->remaining = s->lead = s->has_first = 0;
            scalar = XJS_ENC_ERROR;
        } else {
            int consumed = 1;
            scalar = d->encoding == ASTER_UTF8
                ? xjs_decode_utf8_byte(s, bytes[i], &consumed)
                : xjs_decode_utf16_byte(s, bytes[i], d->encoding == ASTER_UTF16LE, &consumed);
            i += (size_t)consumed;
        }
        if (scalar == XJS_ENC_PENDING) continue;
        if (scalar == XJS_ENC_ERROR) {
            if (d->fatal) {
                s->has_first = 0;
                js_free(ctx, out);
                return JS_ThrowTypeError(ctx, "Invalid encoded text");
            }
            scalar = 0xfffdu;
        }
        if (!bom_seen) {
            bom_seen = 1;
            if (!d->ignore_bom && scalar == 0xfeffu) continue;
        }
        if (pos + 4 >= cap) {
            size_t ncap = cap > SIZE_MAX / 2 ? SIZE_MAX : cap * 2;
            if (ncap < pos + 8) { js_free(ctx, out); return JS_ThrowOutOfMemory(ctx); }
            char *nout = (char *)js_realloc(ctx, out, ncap);
            if (!nout) { js_free(ctx, out); return JS_ThrowOutOfMemory(ctx); }
            out = nout;
            cap = ncap;
        }
        if (scalar < 0x80u) {
            out[pos++] = (char)scalar;
        } else if (scalar < 0x800u) {
            out[pos++] = (char)(0xc0u | (scalar >> 6));
            out[pos++] = (char)(0x80u | (scalar & 0x3fu));
        } else if (scalar < 0x10000u) {
            out[pos++] = (char)(0xe0u | (scalar >> 12));
            out[pos++] = (char)(0x80u | ((scalar >> 6) & 0x3fu));
            out[pos++] = (char)(0x80u | (scalar & 0x3fu));
        } else {
            out[pos++] = (char)(0xf0u | (scalar >> 18));
            out[pos++] = (char)(0x80u | ((scalar >> 12) & 0x3fu));
            out[pos++] = (char)(0x80u | ((scalar >> 6) & 0x3fu));
            out[pos++] = (char)(0x80u | (scalar & 0x3fu));
        }
    }
    s->bom_seen = (uint8_t)bom_seen;
    JSValue res = xjs_string(ctx->vm, out, pos);
    js_free(ctx, out);
    if (xjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
    xjs_qjs_own_host(ctx, res);
    return res;
}

size_t aster_qjs_encode(AsterQJSStringView v, uint8_t *out, size_t capacity, size_t *read)
{
    size_t pos = 0, written = 0, u16_read = 0;
    if (v.wide) {
        const uint16_t *w = v.wide;
        size_t wlen = v.length;
        while (pos < wlen) {
            uint32_t cp = w[pos];
            size_t in_units = 1, out_step = 1;
            if (cp >= 0xD800u && cp <= 0xDBFFu && pos + 1 < wlen && w[pos + 1] >= 0xDC00u && w[pos + 1] <= 0xDFFFu) {
                cp = 0x10000u + (((cp - 0xD800u) << 10) | (w[pos + 1] - 0xDC00u));
                in_units = 2;
                out_step = 4;
            } else if (cp >= 0xD800u && cp <= 0xDFFFu) {
                cp = 0xFFFDu;
                out_step = 3;
            } else if (cp < 0x80u) {
                out_step = 1;
            } else if (cp < 0x800u) {
                out_step = 2;
            } else {
                out_step = 3;
            }
            if (capacity - written < out_step) break;
            if (out) {
                if (out_step == 1) out[written] = (uint8_t)cp;
                else if (out_step == 2) {
                    out[written] = (uint8_t)(0xC0u | (cp >> 6));
                    out[written + 1] = (uint8_t)(0x80u | (cp & 0x3Fu));
                } else if (out_step == 3) {
                    out[written] = (uint8_t)(0xE0u | (cp >> 12));
                    out[written + 1] = (uint8_t)(0x80u | ((cp >> 6) & 0x3Fu));
                    out[written + 2] = (uint8_t)(0x80u | (cp & 0x3Fu));
                } else {
                    out[written] = (uint8_t)(0xF0u | (cp >> 18));
                    out[written + 1] = (uint8_t)(0x80u | ((cp >> 12) & 0x3Fu));
                    out[written + 2] = (uint8_t)(0x80u | ((cp >> 6) & 0x3Fu));
                    out[written + 3] = (uint8_t)(0x80u | (cp & 0x3Fu));
                }
            }
            pos += in_units;
            written += out_step;
            u16_read += in_units;
        }
        if (read) *read = u16_read;
        return written;
    }
    const uint8_t *src = v.bytes;
    size_t len = v.length;
    if (!src || len == 0) {
        if (read) *read = 0;
        return 0;
    }
    while (pos < len) {
        uint8_t b0 = src[pos];
        size_t in_step = 1, out_step = 1, units = 1;
        uint8_t repl = 0;
        if (b0 < 0x80u) {
            in_step = out_step = 1;
        } else if (b0 < 0xe0u && pos + 1 < len) {
            in_step = out_step = 2;
        } else if (b0 < 0xf0u && pos + 2 < len) {
            in_step = out_step = 3;
            if (b0 == 0xedu && (src[pos + 1] & 0xe0u) == 0xa0u) repl = 1;
        } else if (b0 >= 0xf0u && pos + 3 < len) {
            in_step = out_step = 4;
            units = 2;
        } else {
            in_step = 1;
            out_step = 3;
            repl = 1;
        }
        if (capacity - written < out_step) break;
        if (out) {
            if (repl) {
                out[written] = 0xefu;
                out[written + 1] = 0xbfu;
                out[written + 2] = 0xbdu;
            } else {
                memcpy(out + written, src + pos, out_step);
            }
        }
        pos += in_step;
        written += out_step;
        u16_read += units;
    }
    if (read) *read = u16_read;
    return written;
}

/* ─── Property / Constructor / Exotic / RegExp Helpers ──────────────────── */

void aster_qjs_set_index_only_exotic(JSRuntime *rt, JSClassID cid)
{
    xjs_qjs_set_index_only_exotic(rt, cid);
}

int aster_qjs_readonly_property(JSContext *ctx, int flags, JSAtom prop)
{
    (void)prop;
    if (flags & JS_PROP_THROW) {
        JS_ThrowTypeError(ctx, "property is read-only");
        return -1;
    }
    return 0;
}

int aster_qjs_atom_array_index(JSContext *ctx, JSAtom atom, uint32_t *out_idx)
{
    if (!ctx || !ctx->rt || atom == 0 || atom >= ctx->rt->atoms_len) return 0;
    XjsQjsAtomEntry *e = &ctx->rt->atoms[atom];
    return !e->is_symbol && xjs_qjs_parse_index(e->str, e->len, out_idx);
}

JSValue aster_qjs_object_from_constructor(JSContext *ctx, JSValueConst new_target, JSClassID class_id)
{
    xjs_qjs_set_active(ctx);
    JSValue proto = JS_UNDEFINED;
    bool owned_proto = false;
    if (JS_IsObject(new_target) || JS_IsFunction(ctx, new_target)) {
        proto = JS_GetPropertyStr(ctx, new_target, "prototype");
        if (JS_IsException(proto)) return JS_EXCEPTION;
        owned_proto = true;
    }
    JSValue use_proto = proto;
    if (!JS_IsObject(use_proto)) {
        use_proto = (class_id < ctx->class_protos_cap) ? ctx->class_protos[class_id]
                                                       : xjs_class_get_proto(ctx->vm, xjs_get_global(ctx->vm, "Object"));
    }
    JSValue res = JS_NewObjectProtoClass(ctx, use_proto, class_id);
    if (owned_proto) JS_FreeValue(ctx, proto);
    return res;
}

JSValue aster_qjs_dup_traced(JSContext *ctx, JSValueConst v)
{
    xjs_qjs_publish(ctx, v);
    return v;
}

JSValue aster_qjs_own_traced(JSContext *ctx, JSValue v)
{
    xjs_qjs_consume_host(ctx, v);
    return v;
}

int aster_qjs_enable_regexp_captures(JSContext *ctx) { (void)ctx; return 0; }

int lre_check_stack_overflow(void *opaque, size_t alloca_size)
{
    (void)opaque; (void)alloca_size;
    return 0;
}

/* ─── Binary Cycle-Safe Structured Clone & Session Storage (`XJSC`) ─────── */

enum {
    XJSC_UNDEF = 1,
    XJSC_NULL,
    XJSC_FALSE,
    XJSC_TRUE,
    XJSC_NUM,
    XJSC_STR,
    XJSC_BIGINT,
    XJSC_REF,
    XJSC_TRANSFER,
    XJSC_DATE,
    XJSC_REGEXP,
    XJSC_BOXED,
    XJSC_ARRAYBUF,
    XJSC_VIEW,
    XJSC_OBJECT,
    XJSC_ARRAY,
    XJSC_MAP,
    XJSC_SET,
    XJSC_ERROR
};

typedef struct XjscWriter {
    JSContext      *ctx;
    uint8_t        *buf;
    size_t          len;
    size_t          cap;
    JSValue        *seen;
    uint32_t        seen_len;
    uint32_t        seen_cap;
    const JSValue  *transfers;
    uint32_t        transfer_count;
    int            *uncloneable;
    bool            oom;
    uint32_t        depth;
} XjscWriter;

static bool xjsc_put_bytes(XjscWriter *w, const void *src, size_t n)
{
    if (w->oom) return false;
    if (n == 0) return true;
    if (n > SIZE_MAX - w->len) { w->oom = true; return false; }
    if (w->len + n > w->cap) {
        size_t ncap = w->cap ? w->cap * 2 : 128;
        while (ncap < w->len + n) ncap *= 2;
        uint8_t *nb = (uint8_t *)js_realloc(w->ctx, w->buf, ncap);
        if (!nb) { w->oom = true; return false; }
        w->buf = nb;
        w->cap = ncap;
    }
    memcpy(w->buf + w->len, src, n);
    w->len += n;
    return true;
}

static bool xjsc_put_u8(XjscWriter *w, uint8_t v)
{
    return xjsc_put_bytes(w, &v, 1);
}

static bool xjsc_put_u32(XjscWriter *w, uint32_t v)
{
    uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    return xjsc_put_bytes(w, b, 4);
}

static bool xjsc_put_f64(XjscWriter *w, double d)
{
    uint64_t bits = 0;
    memcpy(&bits, &d, 8);
    uint8_t b[8];
    for (int i = 0; i < 8; i++) b[i] = (uint8_t)(bits >> (i * 8));
    return xjsc_put_bytes(w, b, 8);
}

static bool xjsc_put_str(XjscWriter *w, const char *s, size_t len)
{
    if (len > UINT32_MAX) { w->oom = true; return false; }
    return xjsc_put_u32(w, (uint32_t)len) && xjsc_put_bytes(w, s, len);
}

static int32_t xjsc_find_seen(const XjscWriter *w, JSValueConst v)
{
    for (uint32_t i = 0; i < w->seen_len; i++) {
        if (w->seen[i] == v) return (int32_t)i;
    }
    return -1;
}

static bool xjsc_add_seen(XjscWriter *w, JSValueConst v)
{
    if (w->seen_len + 1 > w->seen_cap) {
        uint32_t ncap = w->seen_cap ? w->seen_cap * 2 : 16;
        JSValue *ns = (JSValue *)js_realloc(w->ctx, w->seen, (size_t)ncap * sizeof(JSValue));
        if (!ns) { w->oom = true; return false; }
        w->seen = ns;
        w->seen_cap = ncap;
    }
    xjs_pin(w->ctx->vm, v);
    if (xjs_vm_oom(w->ctx)) { w->oom = true; return false; }
    w->seen[w->seen_len++] = v;
    return true;
}

static int32_t xjsc_find_transfer(const XjscWriter *w, JSValueConst v)
{
    for (uint32_t i = 0; i < w->transfer_count; i++) {
        if (w->transfers[i] == v) return (int32_t)i;
    }
    return -1;
}

static bool xjsc_write_val(XjscWriter *w, JSValueConst v);

static bool xjsc_write_props(XjscWriter *w, JSValueConst obj)
{
    JSPropertyEnum *keys = NULL;
    uint32_t count = 0;
    if (JS_GetOwnPropertyNames(w->ctx, &keys, &count, obj, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0) {
        w->oom = true;
        return false;
    }
    if (xjs_vm_oom(w->ctx)) {
        JS_FreePropertyEnum(w->ctx, keys, count);
        w->oom = true;
        return false;
    }
    bool ok = true;
    for (uint32_t i = 0; i < count; i++) {
        JSAtom key = keys[i].atom;
        int present = JS_GetOwnProperty(w->ctx, NULL, obj, key);
        if (present < 0) { ok = false; break; }
        if (present == 0) continue;
        JSValue val = JS_GetProperty(w->ctx, obj, key);
        if (JS_IsException(val)) { ok = false; break; }
        if (xjs_vm_oom(w->ctx)) { JS_FreeValue(w->ctx, val); w->oom = true; ok = false; break; }
        size_t klen = 0;
        const char *kstr = JS_AtomToCStringLen(w->ctx, &klen, key);
        if (!kstr) { JS_FreeValue(w->ctx, val); w->oom = true; ok = false; break; }
        ok = xjsc_put_u8(w, 1) && xjsc_put_str(w, kstr, klen);
        JS_FreeCString(w->ctx, kstr);
        if (ok) {
            xjs_pin(w->ctx->vm, val);
            ok = !xjs_vm_oom(w->ctx) && xjsc_write_val(w, val);
            xjs_unpin(w->ctx->vm, val);
        }
        JS_FreeValue(w->ctx, val);
        if (!ok) break;
    }
    JS_FreePropertyEnum(w->ctx, keys, count);
    return ok && xjsc_put_u8(w, 0);
}

static bool xjsc_write_val(XjscWriter *w, JSValueConst v)
{
    JSContext *ctx = w->ctx;
    XjsVm *vm = ctx->vm;
    if (w->depth > 512) {
        JS_ThrowRangeError(ctx, "Maximum structured clone depth exceeded");
        return false;
    }
    if (JS_IsUndefined(v)) return xjsc_put_u8(w, XJSC_UNDEF);
    if (JS_IsNull(v))      return xjsc_put_u8(w, XJSC_NULL);
    if (JS_IsBool(v))      return xjsc_put_u8(w, JS_VALUE_GET_BOOL(v) ? XJSC_TRUE : XJSC_FALSE);
    if (JS_IsNumber(v))    return xjsc_put_u8(w, XJSC_NUM) && xjsc_put_f64(w, JS_VALUE_GET_FLOAT64(v));
    if (JS_IsString(v)) {
        size_t l = 0;
        const char *s = xjs_as_cstr(vm, v, &l);
        if (!s && xjs_vm_oom(ctx)) { w->oom = true; return false; }
        return xjsc_put_u8(w, XJSC_STR) && xjsc_put_str(w, s ? s : "", l);
    }
    if (xjs_is_bigint(v)) {
        XjsVal sv = xjs_to_string(vm, v);
        if (xjs_vm_oom(ctx) || !xjs_is_string(sv)) { w->oom = true; return false; }
        size_t l = 0;
        const char *s = xjs_as_cstr(vm, sv, &l);
        if (!s && xjs_vm_oom(ctx)) { w->oom = true; return false; }
        return xjsc_put_u8(w, XJSC_BIGINT) && xjsc_put_str(w, s ? s : "0", l);
    }
    if (JS_IsSymbol(v) || xjs_is_function(v) || xjs_is_promise(v)) {
        if (w->uncloneable) *w->uncloneable = 1;
        return false;
    }

    int32_t prev = xjsc_find_seen(w, v);
    if (prev >= 0) {
        return xjsc_put_u8(w, XJSC_REF) && xjsc_put_u32(w, (uint32_t)prev);
    }

    if (xjs_is_typed_array(v)) {
        uint8_t kind = 0;
        uint32_t elen = 0, blen = 0, boff = 0, max_len = 0;
        XjsVal backing = JS_UNDEFINED;
        uint32_t state = xjs_typed_state(vm, v, &max_len);
        uint8_t *data = xjs_typed_info(vm, v, &kind, &elen, &blen, &boff, &backing);
        if (kind == 12 || kind == 14) {
            int32_t tidx = (kind == 12) ? xjsc_find_transfer(w, v) : -1;
            if (tidx >= 0) {
                if (state & XJS_DETACHED) {
                    if (w->uncloneable) *w->uncloneable = 1;
                    return false;
                }
                if (!xjsc_add_seen(w, v)) return false;
                return xjsc_put_u8(w, XJSC_TRANSFER) && xjsc_put_u32(w, (uint32_t)tidx);
            }
            if (state & XJS_DETACHED) {
                if (w->uncloneable) *w->uncloneable = 1;
                return false;
            }
            if (!xjsc_add_seen(w, v)) return false;
            uint8_t flags = (state & XJS_RESIZABLE) ? 1 : 0;
            return xjsc_put_u8(w, XJSC_ARRAYBUF) && xjsc_put_u8(w, kind) && xjsc_put_u8(w, flags) &&
                   xjsc_put_u32(w, blen) && xjsc_put_u32(w, max_len) && xjsc_put_bytes(w, data, blen);
        }
        if ((state & XJS_INVALID_VIEW) || xjs_is_undefined(backing) ||
            (xjs_typed_state(vm, backing, NULL) & XJS_DETACHED)) {
            if (w->uncloneable) *w->uncloneable = 1;
            return false;
        }
        if (!xjsc_add_seen(w, v)) return false;
        uint8_t tracking = (state & XJS_TRACKING) ? 1 : 0;
        uint32_t count = (kind == 11) ? blen : elen;
        w->depth++;
        bool ok = xjsc_put_u8(w, XJSC_VIEW) && xjsc_put_u8(w, kind) && xjsc_put_u8(w, tracking) &&
                  xjsc_put_u32(w, boff) && xjsc_put_u32(w, count) && xjsc_write_val(w, backing);
        w->depth--;
        return ok;
    }

    if (xjs_is_array(v)) {
        if (!xjsc_add_seen(w, v)) return false;
        uint32_t alen = xjs_arr_len(vm, v);
        w->depth++;
        bool ok = xjsc_put_u8(w, XJSC_ARRAY) && xjsc_put_u32(w, alen) && xjsc_write_props(w, v);
        w->depth--;
        return ok;
    }

    if (!xjs_is_object(v) || xjs_obj_get_class_id(vm, v) != 0) {
        if (w->uncloneable) *w->uncloneable = 1;
        return false;
    }

    uint8_t sk = XJS_OBJ_NORMAL;
    XjsVal a0 = JS_UNDEFINED, a1 = JS_UNDEFINED, a2 = JS_UNDEFINED;
    double f0 = 0.0;
    (void)xjs_obj_get_special(vm, v, &sk, &a0, &a1, &a2, &f0);

    if (sk == XJS_OBJ_WEAKMAP || sk == XJS_OBJ_WEAKSET || sk == XJS_OBJ_WEAKREF ||
        sk == XJS_OBJ_FINREG || sk == XJS_OBJ_PROXY || sk == XJS_OBJ_BOUND_FN || sk == XJS_OBJ_GEN ||
        (sk != XJS_OBJ_NORMAL && sk != XJS_OBJ_DATE && sk != XJS_OBJ_REGEX &&
         sk != XJS_OBJ_BOXED_STRING && sk != XJS_OBJ_BOXED_PRIMITIVE &&
         sk != XJS_OBJ_MAP && sk != XJS_OBJ_SET && sk != XJS_OBJ_ERROR)) {
        if (w->uncloneable) *w->uncloneable = 1;
        return false;
    }

    if (sk == XJS_OBJ_BOXED_PRIMITIVE && JS_IsSymbol(a0)) {
        if (w->uncloneable) *w->uncloneable = 1;
        return false;
    }

    if (!xjsc_add_seen(w, v)) return false;

    if (sk == XJS_OBJ_DATE) {
        return xjsc_put_u8(w, XJSC_DATE) && xjsc_put_f64(w, f0);
    }
    if (sk == XJS_OBJ_BOXED_STRING || sk == XJS_OBJ_BOXED_PRIMITIVE) {
        w->depth++;
        bool ok = xjsc_put_u8(w, XJSC_BOXED) && xjsc_write_val(w, a0);
        w->depth--;
        return ok;
    }
    if (sk == XJS_OBJ_REGEX) {
        XjsVal src_v = xjs_obj_get(vm, v, "source");
        XjsVal flg_v = xjs_obj_get(vm, v, "flags");
        if (xjs_has_exception(vm)) return false;
        if (xjs_vm_oom(ctx)) { w->oom = true; return false; }
        size_t sl = 0, fl = 0;
        const char *ss = xjs_is_string(src_v) ? xjs_as_cstr(vm, src_v, &sl) : "";
        const char *fs = xjs_is_string(flg_v) ? xjs_as_cstr(vm, flg_v, &fl) : "";
        if (xjs_vm_oom(ctx)) { w->oom = true; return false; }
        return xjsc_put_u8(w, XJSC_REGEXP) && xjsc_put_str(w, ss ? ss : "", sl) && xjsc_put_str(w, fs ? fs : "", fl);
    }
    if (sk == XJS_OBJ_MAP || sk == XJS_OBJ_SET) {
        bool is_map = (sk == XJS_OBJ_MAP);
        XjsVal entries = xjs_map_entries_arr(vm, v);
        if (xjs_vm_oom(ctx) || !xjs_is_array(entries)) { w->oom = true; return false; }
        xjs_pin(vm, entries);
        if (xjs_vm_oom(ctx)) { w->oom = true; return false; }
        uint32_t cnt = xjs_arr_len(vm, entries);
        bool ok = xjsc_put_u8(w, is_map ? XJSC_MAP : XJSC_SET) && xjsc_put_u32(w, cnt);
        w->depth++;
        for (uint32_t i = 0; ok && i < cnt; i++) {
            XjsVal item = xjs_arr_get(vm, entries, i);
            if (is_map) {
                XjsVal k = xjs_arr_get(vm, item, 0);
                XjsVal val = xjs_arr_get(vm, item, 1);
                ok = xjsc_write_val(w, k) && xjsc_write_val(w, val);
            } else {
                ok = xjsc_write_val(w, item);
            }
        }
        w->depth--;
        xjs_unpin(vm, entries);
        return ok;
    }
    if (sk == XJS_OBJ_ERROR || JS_IsError(ctx, v)) {
        static const char *const enames[6] = {
            "EvalError", "RangeError", "ReferenceError", "SyntaxError", "TypeError", "URIError"
        };
        XjsVal nv = xjs_obj_get(vm, v, "name");
        if (xjs_has_exception(vm)) return false;
        if (xjs_vm_oom(ctx)) { w->oom = true; return false; }
        uint8_t etype = 6;
        if (xjs_is_string(nv)) {
            size_t nl = 0;
            const char *ns = xjs_as_cstr(vm, nv, &nl);
            if (xjs_vm_oom(ctx)) { w->oom = true; return false; }
            for (uint8_t i = 0; i < 6; i++) {
                if (ns && nl == strlen(enames[i]) && memcmp(ns, enames[i], nl) == 0) {
                    etype = i;
                    break;
                }
            }
        }
        if (!xjsc_put_u8(w, XJSC_ERROR) || !xjsc_put_u8(w, etype)) return false;
        static const char *const efields[3] = { "message", "stack", "cause" };
        w->depth++;
        for (int i = 0; i < 3; i++) {
            uint8_t df = 0;
            XjsVal dv = JS_UNDEFINED;
            bool has = false;
            if (i == 1) {
                dv = xjs_obj_get(vm, v, "stack");
                if (xjs_has_exception(vm)) { w->depth--; return false; }
                has = xjs_is_string(dv);
            } else {
                has = xjs_obj_get_desc(vm, v, xjs_intern_key(vm, efields[i], strlen(efields[i])), &df, &dv, NULL, NULL) &&
                      !(df & XJS_PROP_ACCESSOR);
            }
            if (xjs_vm_oom(ctx)) { w->oom = true; w->depth--; return false; }
            if (!xjsc_put_u8(w, has ? 1 : 0)) { w->depth--; return false; }
            if (has) {
                if (i == 0 && !xjs_is_string(dv)) {
                    dv = JS_ToString(ctx, dv);
                    if (JS_IsException(dv)) { w->depth--; return false; }
                }
                xjs_pin(vm, dv);
                bool ok = !xjs_vm_oom(ctx) && xjsc_write_val(w, dv);
                xjs_unpin(vm, dv);
                if (!ok) { w->depth--; return false; }
            }
        }
        w->depth--;
        return true;
    }

    w->depth++;
    bool ok = xjsc_put_u8(w, XJSC_OBJECT) && xjsc_write_props(w, v);
    w->depth--;
    return ok;
}

static uint8_t *xjsc_serialize(JSContext *ctx, size_t *psize, JSValueConst val,
                               const JSValue *transfers, uint32_t transfer_count, int *uncloneable)
{
    if (psize) *psize = 0;
    if (uncloneable) *uncloneable = 0;
    XjscWriter w;
    memset(&w, 0, sizeof(w));
    w.ctx = ctx;
    w.transfers = transfers;
    w.transfer_count = transfer_count;
    w.uncloneable = uncloneable;
    bool ok = xjsc_put_bytes(&w, "XJSC", 4) && xjsc_write_val(&w, val);
    for (uint32_t i = 0; i < w.seen_len; i++) xjs_unpin(ctx->vm, w.seen[i]);
    js_free(ctx, w.seen);
    if (!ok || w.oom || xjs_vm_oom(ctx)) {
        js_free(ctx, w.buf);
        if (w.oom || xjs_vm_oom(ctx)) {
            if (uncloneable) *uncloneable = 0;
            if (!JS_HasException(ctx)) JS_ThrowOutOfMemory(ctx);
        }
        return NULL;
    }
    if (psize) *psize = w.len;
    return w.buf;
}

typedef struct XjscReader {
    JSContext      *ctx;
    const uint8_t  *buf;
    size_t          len;
    size_t          pos;
    JSValue        *objs;
    uint32_t        objs_len;
    uint32_t        objs_cap;
    const JSValue  *transfers;
    uint32_t        transfer_count;
    bool            oom;
    bool            corrupt;
} XjscReader;

static bool xjsc_get_bytes(XjscReader *r, void *dst, size_t n)
{
    if (r->pos > r->len || r->len - r->pos < n) { r->corrupt = true; return false; }
    if (n) memcpy(dst, r->buf + r->pos, n);
    r->pos += n;
    return true;
}

static bool xjsc_get_u8(XjscReader *r, uint8_t *out)
{
    return xjsc_get_bytes(r, out, 1);
}

static bool xjsc_get_u32(XjscReader *r, uint32_t *out)
{
    uint8_t b[4];
    if (!xjsc_get_bytes(r, b, 4)) return false;
    *out = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return true;
}

static bool xjsc_get_f64(XjscReader *r, double *out)
{
    uint8_t b[8];
    if (!xjsc_get_bytes(r, b, 8)) return false;
    uint64_t bits = 0;
    for (int i = 0; i < 8; i++) bits |= ((uint64_t)b[i] << (i * 8));
    memcpy(out, &bits, 8);
    return true;
}

static bool xjsc_reserve_obj(XjscReader *r, uint32_t *out_idx)
{
    if (r->objs_len + 1 > r->objs_cap) {
        uint32_t ncap = r->objs_cap ? r->objs_cap * 2 : 16;
        JSValue *no = (JSValue *)js_realloc(r->ctx, r->objs, (size_t)ncap * sizeof(JSValue));
        if (!no) { r->oom = true; return false; }
        r->objs = no;
        r->objs_cap = ncap;
    }
    uint32_t idx = r->objs_len++;
    r->objs[idx] = JS_UNDEFINED;
    *out_idx = idx;
    return true;
}

static bool xjsc_set_obj(XjscReader *r, uint32_t idx, JSValue v)
{
    xjs_pin(r->ctx->vm, v);
    if (xjs_vm_oom(r->ctx)) { r->oom = true; return false; }
    r->objs[idx] = v;
    return true;
}

static JSValue xjsc_read_val(XjscReader *r);

static bool xjsc_read_props(XjscReader *r, JSValue obj)
{
    for (;;) {
        uint8_t more = 0;
        if (!xjsc_get_u8(r, &more)) return false;
        if (!more) return true;
        uint32_t klen = 0;
        if (!xjsc_get_u32(r, &klen) || r->len - r->pos < klen) { r->corrupt = true; return false; }
        const char *kptr = (const char *)(r->buf + r->pos);
        r->pos += klen;
        JSAtom katom = JS_NewAtomLen(r->ctx, kptr, klen);
        if (katom == JS_ATOM_NULL && klen > 0) { r->oom = true; return false; }
        JSValue val = xjsc_read_val(r);
        if (JS_IsException(val)) { JS_FreeAtom(r->ctx, katom); return false; }
        xjs_pin(r->ctx->vm, val);
        int rc = JS_DefinePropertyValue(r->ctx, obj, katom, val, JS_PROP_C_W_E);
        xjs_unpin(r->ctx->vm, val);
        JS_FreeAtom(r->ctx, katom);
        if (rc < 0 || xjs_vm_oom(r->ctx)) { r->oom = true; return false; }
    }
}

static JSValue xjsc_read_val(XjscReader *r)
{
    JSContext *ctx = r->ctx;
    XjsVm *vm = ctx->vm;
    uint8_t tag = 0;
    if (!xjsc_get_u8(r, &tag)) return JS_EXCEPTION;
    switch (tag) {
        case XJSC_UNDEF: return JS_UNDEFINED;
        case XJSC_NULL:  return JS_NULL;
        case XJSC_FALSE: return JS_FALSE;
        case XJSC_TRUE:  return JS_TRUE;
        case XJSC_NUM: {
            double d = 0.0;
            if (!xjsc_get_f64(r, &d)) return JS_EXCEPTION;
            return JS_NewFloat64(ctx, d);
        }
        case XJSC_STR: {
            uint32_t sl = 0;
            if (!xjsc_get_u32(r, &sl) || r->len - r->pos < sl) { r->corrupt = true; return JS_EXCEPTION; }
            const char *sp = (const char *)(r->buf + r->pos);
            r->pos += sl;
            JSValue sv = xjs_string(vm, sp, sl);
            if (xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            return sv;
        }
        case XJSC_BIGINT: {
            uint32_t sl = 0;
            if (!xjsc_get_u32(r, &sl) || r->len - r->pos < sl) { r->corrupt = true; return JS_EXCEPTION; }
            const char *sp = (const char *)(r->buf + r->pos);
            r->pos += sl;
            JSValue sv = xjs_string(vm, sp, sl);
            if (xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            JSValue bv = xjs_to_bigint(vm, sv);
            if (xjs_vm_oom(ctx) || xjs_has_exception(vm)) { r->oom = true; return JS_EXCEPTION; }
            return bv;
        }
        case XJSC_REF: {
            uint32_t idx = 0;
            if (!xjsc_get_u32(r, &idx) || idx >= r->objs_len || JS_IsUndefined(r->objs[idx])) {
                r->corrupt = true;
                return JS_EXCEPTION;
            }
            return r->objs[idx];
        }
        case XJSC_TRANSFER: {
            uint32_t tidx = 0, slot = 0;
            if (!xjsc_get_u32(r, &tidx) || tidx >= r->transfer_count) {
                r->corrupt = true;
                return JS_EXCEPTION;
            }
            if (!xjsc_reserve_obj(r, &slot) || !xjsc_set_obj(r, slot, r->transfers[tidx]))
                return JS_EXCEPTION;
            return r->transfers[tidx];
        }
        case XJSC_DATE: {
            uint32_t slot = 0;
            double ms = 0.0;
            if (!xjsc_get_f64(r, &ms) || !xjsc_reserve_obj(r, &slot)) return JS_EXCEPTION;
            JSValue dv = JS_NewDate(ctx, ms);
            if (JS_IsException(dv) || xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            if (!xjsc_set_obj(r, slot, dv)) return JS_EXCEPTION;
            return dv;
        }
        case XJSC_BOXED: {
            uint32_t slot = 0;
            if (!xjsc_reserve_obj(r, &slot)) return JS_EXCEPTION;
            JSValue inner = xjsc_read_val(r);
            if (JS_IsException(inner)) return JS_EXCEPTION;
            XjsVal obj_ctor = xjs_get_global(vm, "Object");
            XjsVal boxed = JS_UNDEFINED;
            if (xjs_construct(vm, obj_ctor, 1, &inner, &boxed) != XJS_OK || xjs_vm_oom(ctx)) {
                r->oom = true;
                return JS_EXCEPTION;
            }
            if (!xjsc_set_obj(r, slot, boxed)) return JS_EXCEPTION;
            return boxed;
        }
        case XJSC_REGEXP: {
            uint32_t slot = 0, pl = 0, fl = 0;
            if (!xjsc_reserve_obj(r, &slot)) return JS_EXCEPTION;
            if (!xjsc_get_u32(r, &pl) || r->len - r->pos < pl) { r->corrupt = true; return JS_EXCEPTION; }
            const char *pp = (const char *)(r->buf + r->pos);
            r->pos += pl;
            if (!xjsc_get_u32(r, &fl) || r->len - r->pos < fl) { r->corrupt = true; return JS_EXCEPTION; }
            const char *fp = (const char *)(r->buf + r->pos);
            r->pos += fl;
            JSValue re = xjs_regexp_create(vm, pp, pl, fp, fl);
            if (xjs_vm_oom(ctx) || xjs_has_exception(vm)) { r->oom = !xjs_has_exception(vm); return JS_EXCEPTION; }
            if (!xjsc_set_obj(r, slot, re)) return JS_EXCEPTION;
            return re;
        }
        case XJSC_ARRAYBUF: {
            uint32_t slot = 0, blen = 0, max_len = 0;
            uint8_t kind = 0, flags = 0;
            if (!xjsc_reserve_obj(r, &slot)) return JS_EXCEPTION;
            if (!xjsc_get_u8(r, &kind) || !xjsc_get_u8(r, &flags) ||
                !xjsc_get_u32(r, &blen) || !xjsc_get_u32(r, &max_len) || r->len - r->pos < blen) {
                r->corrupt = true;
                return JS_EXCEPTION;
            }
            XjsVal ab = xjs_buffer_create(vm, kind, blen, max_len, flags ? XJS_RESIZABLE : 0);
            if (xjs_is_undefined(ab) || xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            uint8_t *dst = xjs_typed_data(vm, ab, NULL);
            if (dst && blen) memcpy(dst, r->buf + r->pos, blen);
            r->pos += blen;
            if (!xjsc_set_obj(r, slot, ab)) return JS_EXCEPTION;
            return ab;
        }
        case XJSC_VIEW: {
            uint32_t slot = 0, boff = 0, count = 0;
            uint8_t kind = 0, tracking = 0;
            if (!xjsc_reserve_obj(r, &slot)) return JS_EXCEPTION;
            if (!xjsc_get_u8(r, &kind) || !xjsc_get_u8(r, &tracking) ||
                !xjsc_get_u32(r, &boff) || !xjsc_get_u32(r, &count)) {
                r->corrupt = true;
                return JS_EXCEPTION;
            }
            JSValue backing = xjsc_read_val(r);
            if (JS_IsException(backing)) return JS_EXCEPTION;
            XjsVal view = xjs_new_typed_view(vm, kind, backing, boff, count);
            if (xjs_is_undefined(view) || xjs_vm_oom(ctx) || xjs_has_exception(vm)) {
                r->oom = !xjs_has_exception(vm);
                return JS_EXCEPTION;
            }
            if (tracking) view = xjs_view_tracking(vm, view);
            if (!xjsc_set_obj(r, slot, view)) return JS_EXCEPTION;
            return view;
        }
        case XJSC_OBJECT: {
            uint32_t slot = 0;
            if (!xjsc_reserve_obj(r, &slot)) return JS_EXCEPTION;
            JSValue obj = JS_NewObject(ctx);
            if (JS_IsException(obj) || xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            if (!xjsc_set_obj(r, slot, obj) || !xjsc_read_props(r, obj)) return JS_EXCEPTION;
            return obj;
        }
        case XJSC_ARRAY: {
            uint32_t slot = 0, alen = 0;
            if (!xjsc_reserve_obj(r, &slot) || !xjsc_get_u32(r, &alen)) return JS_EXCEPTION;
            JSValue arr = JS_NewArray(ctx);
            if (JS_IsException(arr) || xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            if (!xjsc_set_obj(r, slot, arr)) return JS_EXCEPTION;
            if (!xjs_arr_set_len(vm, arr, alen) || xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            if (!xjsc_read_props(r, arr)) return JS_EXCEPTION;
            return arr;
        }
        case XJSC_MAP:
        case XJSC_SET: {
            bool is_map = (tag == XJSC_MAP);
            uint32_t slot = 0, cnt = 0;
            if (!xjsc_reserve_obj(r, &slot) || !xjsc_get_u32(r, &cnt)) return JS_EXCEPTION;
            JSValue col = xjs_new_map_obj(vm, is_map ? XJS_OBJ_MAP : XJS_OBJ_SET, JS_UNDEFINED);
            if (xjs_is_undefined(col) || xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            if (!xjsc_set_obj(r, slot, col)) return JS_EXCEPTION;
            for (uint32_t i = 0; i < cnt; i++) {
                JSValue k = xjsc_read_val(r);
                if (JS_IsException(k)) return JS_EXCEPTION;
                xjs_pin(vm, k);
                JSValue v = is_map ? xjsc_read_val(r) : JS_TRUE;
                if (JS_IsException(v)) { xjs_unpin(vm, k); return JS_EXCEPTION; }
                xjs_pin(vm, v);
                xjs_map_set(vm, col, k, v);
                xjs_unpin(vm, v);
                xjs_unpin(vm, k);
                if (xjs_vm_oom(ctx) || xjs_has_exception(vm)) { r->oom = true; return JS_EXCEPTION; }
            }
            return col;
        }
        case XJSC_ERROR: {
            static const char *const enames[7] = {
                "EvalError", "RangeError", "ReferenceError", "SyntaxError", "TypeError", "URIError", "Error"
            };
            uint32_t slot = 0;
            uint8_t etype = 6;
            if (!xjsc_reserve_obj(r, &slot) || !xjsc_get_u8(r, &etype)) return JS_EXCEPTION;
            const char *cname = etype < 6 ? enames[etype] : "Error";
            XjsVal ctor = xjs_error_constructor(vm, cname);
            XjsVal proto = xjs_class_get_proto(vm, ctor);
            JSValue err = xjs_new_object_proto(vm, proto);
            if (!xjs_is_object(err) || xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            xjs_obj_set_special(vm, err, XJS_OBJ_ERROR, JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED, 0.0);
            if (!xjsc_set_obj(r, slot, err)) return JS_EXCEPTION;
            static const char *const efields[3] = { "message", "stack", "cause" };
            for (int i = 0; i < 3; i++) {
                uint8_t has = 0;
                if (!xjsc_get_u8(r, &has)) return JS_EXCEPTION;
                if (!has) continue;
                JSValue fv = xjsc_read_val(r);
                if (JS_IsException(fv)) return JS_EXCEPTION;
                xjs_pin(vm, fv);
                bool ok = xjs_obj_define_prop(vm, err, xjs_intern_key(vm, efields[i], strlen(efields[i])),
                                              XJS_PROP_WRITABLE | XJS_PROP_CONFIGURABLE, fv, JS_UNDEFINED, JS_UNDEFINED);
                xjs_unpin(vm, fv);
                if (!ok || xjs_vm_oom(ctx)) { r->oom = true; return JS_EXCEPTION; }
            }
            return err;
        }
        default:
            r->corrupt = true;
            return JS_EXCEPTION;
    }
}

JSValue xjs_qjs_read_storage_bytes(JSContext *ctx, const uint8_t *buf, size_t len,
                                   const JSValue *transfers, uint32_t transfer_count, bool pin_root)
{
    if (!buf || len < 5 || memcmp(buf, "XJSC", 4) != 0)
        return JS_ThrowSyntaxError(ctx, "invalid serialized storage record");
    XjscReader r;
    memset(&r, 0, sizeof(r));
    r.ctx = ctx;
    r.buf = buf;
    r.len = len;
    r.pos = 4;
    r.transfers = transfers;
    r.transfer_count = transfer_count;
    JSValue root = xjsc_read_val(&r);
    if (!JS_IsException(root) && r.pos != r.len) {
        r.corrupt = true;
        root = JS_EXCEPTION;
    }
    if (!JS_IsException(root) && pin_root) {
        xjs_pin(ctx->vm, root);
        if (xjs_vm_oom(ctx)) {
            r.oom = true;
            root = JS_EXCEPTION;
        }
    }
    for (uint32_t i = 0; i < r.objs_len; i++) {
        if (!JS_IsUndefined(r.objs[i])) xjs_unpin(ctx->vm, r.objs[i]);
    }
    js_free(ctx, r.objs);
    if (JS_IsException(root)) {
        if (r.oom || xjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
        if (r.corrupt && !JS_HasException(ctx)) return JS_ThrowTypeError(ctx, "corrupt serialized storage record");
    }
    return root;
}

uint8_t *aster_qjs_write_storage(JSContext *ctx, size_t *psize, JSValueConst val, int *uncloneable)
{
    xjs_qjs_set_active(ctx);
    return xjsc_serialize(ctx, psize, val, NULL, 0, uncloneable);
}

static int xjsc_collect_transfers(JSContext *ctx, JSValueConst options, JSValue **out_list,
                                  uint32_t *out_count, int *uncloneable)
{
    *out_list = NULL;
    *out_count = 0;
    if (JS_IsNull(options) || JS_IsUndefined(options)) return 0;
    if (!JS_IsObject(options)) {
        JS_ThrowTypeError(ctx, "structuredClone options must be a dictionary");
        return -1;
    }
    JSValue seq = JS_GetPropertyStr(ctx, options, "transfer");
    if (JS_IsException(seq)) return -1;
    if (JS_IsUndefined(seq)) return 0;
    if (!JS_IsObject(seq)) {
        JS_FreeValue(ctx, seq);
        JS_ThrowTypeError(ctx, "transfer must be an iterable object");
        return -1;
    }
    XjsVal iter_method = xjs_obj_get_val(ctx->vm, seq, xjs_well_known_symbol(0));
    if (xjs_has_exception(ctx->vm)) return -1;
    if (!JS_IsFunction(ctx, iter_method)) {
        JS_ThrowTypeError(ctx, "transfer is not iterable");
        return -1;
    }
    XjsVal iter = JS_UNDEFINED;
    XjsStatus st = xjs_call(ctx->vm, iter_method, seq, 0, NULL, &iter);
    if (st == XJS_ERR_OOM) { JS_ThrowOutOfMemory(ctx); return -1; }
    if (st != XJS_OK) return -1;
    if (!JS_IsObject(iter)) {
        JS_ThrowTypeError(ctx, "iterator must be an object");
        return -1;
    }
    xjs_pin(ctx->vm, iter);
    if (xjs_vm_oom(ctx)) { xjs_unpin(ctx->vm, iter); JS_ThrowOutOfMemory(ctx); return -1; }
    XjsVal next_fn = xjs_obj_get(ctx->vm, iter, "next");
    if (xjs_has_exception(ctx->vm)) { xjs_unpin(ctx->vm, iter); return -1; }
    if (!JS_IsFunction(ctx, next_fn)) {
        xjs_unpin(ctx->vm, iter);
        JS_ThrowTypeError(ctx, "iterator.next is not callable");
        return -1;
    }
    xjs_pin(ctx->vm, next_fn);
    if (xjs_vm_oom(ctx)) { xjs_unpin(ctx->vm, next_fn); xjs_unpin(ctx->vm, iter); JS_ThrowOutOfMemory(ctx); return -1; }

    JSValue *list = NULL;
    uint32_t count = 0, cap = 0;
    bool invalid = false;
    int status = -1;

    for (;;) {
        XjsVal step = JS_UNDEFINED;
        st = xjs_call(ctx->vm, next_fn, iter, 0, NULL, &step);
        if (st == XJS_ERR_OOM) { JS_ThrowOutOfMemory(ctx); break; }
        if (st != XJS_OK) break;
        if (!JS_IsObject(step)) {
            JS_ThrowTypeError(ctx, "iterator result is not an object");
            break;
        }
        xjs_pin(ctx->vm, step);
        XjsVal done_v = xjs_obj_get(ctx->vm, step, "done");
        if (xjs_has_exception(ctx->vm)) { xjs_unpin(ctx->vm, step); break; }
        if (JS_ToBool(ctx, done_v) > 0) {
            xjs_unpin(ctx->vm, step);
            if (invalid) {
                if (uncloneable) *uncloneable = 1;
                status = -1;
            } else {
                status = 0;
            }
            break;
        }
        XjsVal item = xjs_obj_get(ctx->vm, step, "value");
        xjs_unpin(ctx->vm, step);
        if (xjs_has_exception(ctx->vm)) break;
        if (!JS_IsObject(item)) {
            JS_ThrowTypeError(ctx, "transfer entries must be objects");
            break;
        }
        bool is_ab = xjs_is_typed_array(item) && xjs_typed_kind(ctx->vm, item) == 12;
        bool dup = false;
        for (uint32_t i = 0; i < count; i++) {
            if (list[i] == item) { dup = true; break; }
        }
        if (invalid || !is_ab || dup) {
            invalid = true;
            continue;
        }
        if (count + 1 > cap) {
            uint32_t ncap = cap ? cap * 2 : 8;
            JSValue *nl = (JSValue *)js_realloc(ctx, list, (size_t)ncap * sizeof(JSValue));
            if (!nl) { JS_ThrowOutOfMemory(ctx); break; }
            list = nl;
            cap = ncap;
        }
        xjs_pin(ctx->vm, item);
        if (xjs_vm_oom(ctx)) { JS_ThrowOutOfMemory(ctx); break; }
        list[count++] = item;
    }

    xjs_unpin(ctx->vm, next_fn);
    xjs_unpin(ctx->vm, iter);
    if (status < 0) {
        for (uint32_t i = 0; i < count; i++) xjs_unpin(ctx->vm, list[i]);
        js_free(ctx, list);
        return -1;
    }
    *out_list = list;
    *out_count = count;
    return 0;
}

JSValue aster_qjs_structured_clone(JSContext *ctx, JSValueConst value, JSValueConst options, int *uncloneable)
{
    xjs_qjs_set_active(ctx);
    if (uncloneable) *uncloneable = 0;
    JSValue *transfers = NULL;
    uint32_t transfer_count = 0;
    if (xjsc_collect_transfers(ctx, options, &transfers, &transfer_count, uncloneable) < 0)
        return JS_EXCEPTION;

    if (transfer_count == 0 && !JS_IsObject(value) && !JS_IsSymbol(value)) {
        return JS_DupValue(ctx, value);
    }

    size_t blen = 0;
    uint8_t *bytes = xjsc_serialize(ctx, &blen, value, transfers, transfer_count, uncloneable);
    if (!bytes) {
        for (uint32_t i = 0; i < transfer_count; i++) xjs_unpin(ctx->vm, transfers[i]);
        js_free(ctx, transfers);
        return JS_EXCEPTION;
    }

    JSValue *moved = NULL;
    uint32_t moved_count = 0;
    if (transfer_count > 0) {
        moved = (JSValue *)js_malloc(ctx, (size_t)transfer_count * sizeof(JSValue));
        if (!moved) {
            js_free(ctx, bytes);
            for (uint32_t i = 0; i < transfer_count; i++) xjs_unpin(ctx->vm, transfers[i]);
            js_free(ctx, transfers);
            return JS_ThrowOutOfMemory(ctx);
        }
    }

    JSValue result = JS_EXCEPTION;
    for (; moved_count < transfer_count; moved_count++) {
        JSValue ab = transfers[moved_count];
        uint32_t max_len = 0, byte_len = 0;
        uint32_t state = xjs_typed_state(ctx->vm, ab, &max_len);
        if (state & XJS_DETACHED) {
            if (uncloneable) *uncloneable = 1;
            goto cleanup;
        }
        (void)xjs_typed_info(ctx->vm, ab, NULL, NULL, &byte_len, NULL, NULL);
        XjsVal dst = xjs_buffer_transfer(ctx->vm, ab, byte_len, max_len, state & XJS_RESIZABLE);
        if (xjs_is_undefined(dst) || xjs_vm_oom(ctx)) {
            if (xjs_vm_oom(ctx)) JS_ThrowOutOfMemory(ctx);
            goto cleanup;
        }
        xjs_pin(ctx->vm, dst);
        if (xjs_vm_oom(ctx)) {
            JS_ThrowOutOfMemory(ctx);
            goto cleanup;
        }
        moved[moved_count] = dst;
    }

    result = xjs_qjs_read_storage_bytes(ctx, bytes, blen, moved, moved_count, false);

cleanup:
    js_free(ctx, bytes);
    for (uint32_t i = 0; i < moved_count; i++) xjs_unpin(ctx->vm, moved[i]);
    js_free(ctx, moved);
    for (uint32_t i = 0; i < transfer_count; i++) xjs_unpin(ctx->vm, transfers[i]);
    js_free(ctx, transfers);
    return result;
}

/* ─── Ordered IndexedDB Binary Key Encoding (`qjs_idb.inc` Compatible) ──── */

enum { IDBK_NUMBER = 1, IDBK_DATE, IDBK_STRING, IDBK_BINARY, IDBK_ARRAY };

typedef struct IdbkWriter {
    JSContext *ctx;
    uint8_t   *buf;
    size_t     len;
    size_t     cap;
    JSValue   *seen;
    uint32_t   seen_len;
    uint32_t   seen_cap;
    bool       oom;
    uint32_t   depth;
} IdbkWriter;

static bool idbk_put(IdbkWriter *w, const void *p, size_t n)
{
    if (w->oom) return false;
    if (!n) return true;
    if (n > SIZE_MAX - w->len) { w->oom = true; return false; }
    if (w->len + n > w->cap) {
        size_t ncap = w->cap ? w->cap * 2 : 64;
        while (ncap < w->len + n) ncap *= 2;
        uint8_t *nb = (uint8_t *)js_realloc(w->ctx, w->buf, ncap);
        if (!nb) { w->oom = true; return false; }
        w->buf = nb;
        w->cap = ncap;
    }
    memcpy(w->buf + w->len, p, n);
    w->len += n;
    return true;
}

static bool idbk_putc(IdbkWriter *w, uint8_t c) { return idbk_put(w, &c, 1); }

static int idbk_write_utf8_as_utf16(IdbkWriter *w, const uint8_t *p, size_t n)
{
    size_t i = 0;
    while (i < n && !w->oom) {
        uint32_t cp = p[i++];
        if (cp >= 0x80) {
            if ((cp & 0xE0) == 0xC0 && i < n) {
                cp = ((cp & 0x1F) << 6) | (p[i++] & 0x3F);
            } else if ((cp & 0xF0) == 0xE0 && i + 1 < n) {
                cp = ((cp & 0x0F) << 12) | ((uint32_t)(p[i] & 0x3F) << 6) | (p[i + 1] & 0x3F);
                i += 2;
            } else if ((cp & 0xF8) == 0xF0 && i + 2 < n) {
                cp = ((cp & 0x07) << 18) | ((uint32_t)(p[i] & 0x3F) << 12) |
                     ((uint32_t)(p[i + 1] & 0x3F) << 6) | (p[i + 2] & 0x3F);
                i += 3;
            }
        }
        if (cp <= 0xFFFF) {
            uint8_t u[3] = { 1, (uint8_t)(cp >> 8), (uint8_t)cp };
            if (!idbk_put(w, u, 3)) return -1;
        } else {
            cp -= 0x10000u;
            uint16_t hi = (uint16_t)(0xD800u | (cp >> 10));
            uint16_t lo = (uint16_t)(0xDC00u | (cp & 0x3FFu));
            uint8_t u[6] = { 1, (uint8_t)(hi >> 8), (uint8_t)hi, 1, (uint8_t)(lo >> 8), (uint8_t)lo };
            if (!idbk_put(w, u, 6)) return -1;
        }
    }
    return idbk_putc(w, 0) ? 0 : -1;
}

static int idbk_write(IdbkWriter *w, JSValueConst v)
{
    JSContext *ctx = w->ctx;
    XjsVm *vm = ctx->vm;
    if (w->depth > 256) {
        JS_ThrowRangeError(ctx, "Maximum IndexedDB key depth exceeded");
        return -1;
    }
    uint8_t sk = XJS_OBJ_NORMAL;
    double date_ms = 0.0;
    bool is_date = xjs_is_object(v) && xjs_obj_get_class_id(vm, v) == 0 &&
                   xjs_obj_get_special(vm, v, &sk, NULL, NULL, NULL, &date_ms) && sk == XJS_OBJ_DATE;
    if (JS_IsNumber(v) || is_date) {
        double n = is_date ? date_ms : JS_VALUE_GET_FLOAT64(v);
        if (isnan(n)) return 1;
        if (n == 0.0) n = 0.0;
        uint64_t bits = 0;
        memcpy(&bits, &n, 8);
        bits = (bits >> 63) ? ~bits : (bits ^ (UINT64_C(1) << 63));
        if (!idbk_putc(w, is_date ? IDBK_DATE : IDBK_NUMBER)) return -1;
        for (int shift = 56; shift >= 0; shift -= 8) {
            if (!idbk_putc(w, (uint8_t)(bits >> shift))) return -1;
        }
        return 0;
    }
    if (JS_IsString(v)) {
        size_t sl = 0;
        const char *sp = xjs_as_cstr(vm, v, &sl);
        if (!sp && xjs_vm_oom(ctx)) { w->oom = true; return -1; }
        if (!idbk_putc(w, IDBK_STRING)) return -1;
        return idbk_write_utf8_as_utf16(w, (const uint8_t *)(sp ? sp : ""), sl);
    }
    if (xjs_is_typed_array(v)) {
        uint8_t kind = 0;
        uint32_t elen = 0, blen = 0;
        XjsVal backing = JS_UNDEFINED;
        uint32_t state = xjs_typed_state(vm, v, NULL);
        uint8_t *data = xjs_typed_info(vm, v, &kind, &elen, &blen, NULL, &backing);
        if (kind == 14) return 1;
        if (kind != 12 && !xjs_is_undefined(backing) && xjs_typed_kind(vm, backing) == 14) return 1;
        if (state & XJS_DETACHED) return 1;
        if (kind != 12 && !xjs_is_undefined(backing) && (xjs_typed_state(vm, backing, NULL) & XJS_DETACHED)) return 1;
        if (state & XJS_VIEW_OOB) blen = 0;
        if (!idbk_putc(w, IDBK_BINARY)) return -1;
        for (uint32_t i = 0; i < blen; i++) {
            uint8_t pair[2] = { 1, data[i] };
            if (!idbk_put(w, pair, 2)) return -1;
        }
        return idbk_putc(w, 0) ? 0 : -1;
    }
    if (xjs_is_array(v)) {
        for (uint32_t i = 0; i < w->seen_len; i++) {
            if (w->seen[i] == v) return 1;
        }
        if (w->seen_len + 1 > w->seen_cap) {
            uint32_t ncap = w->seen_cap ? w->seen_cap * 2 : 8;
            JSValue *ns = (JSValue *)js_realloc(ctx, w->seen, (size_t)ncap * sizeof(JSValue));
            if (!ns) { w->oom = true; return -1; }
            w->seen = ns;
            w->seen_cap = ncap;
        }
        xjs_pin(vm, v);
        if (xjs_vm_oom(ctx)) { w->oom = true; return -1; }
        w->seen[w->seen_len++] = v;
        uint32_t length = xjs_arr_len(vm, v);
        if (!idbk_putc(w, IDBK_ARRAY)) return -1;
        w->depth++;
        for (uint32_t i = 0; i < length; i++) {
            JSAtom atom = JS_NewAtomUInt32(ctx, i);
            if (!atom) { w->oom = true; w->depth--; return -1; }
            int own = JS_GetOwnProperty(ctx, NULL, v, atom);
            JSValue item = own > 0 ? JS_GetProperty(ctx, v, atom) : JS_UNDEFINED;
            JS_FreeAtom(ctx, atom);
            if (own <= 0) { w->depth--; return own < 0 ? -1 : 1; }
            if (JS_IsException(item)) { w->depth--; return -1; }
            xjs_pin(vm, item);
            int rc = xjs_vm_oom(ctx) ? -1 : idbk_write(w, item);
            xjs_unpin(vm, item);
            JS_FreeValue(ctx, item);
            if (rc != 0) { w->depth--; return rc; }
        }
        w->depth--;
        return idbk_putc(w, 0) ? 0 : -1;
    }
    return 1;
}

int aster_qjs_idb_key_object(JSValueConst val)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    if (!ctx || !ctx->vm) return 0;
    if (xjs_is_array(val)) return 1;
    if (xjs_is_object(val) && xjs_obj_get_class_id(ctx->vm, val) == 0) {
        uint8_t sk = XJS_OBJ_NORMAL;
        (void)xjs_obj_get_special(ctx->vm, val, &sk, NULL, NULL, NULL, NULL);
        return sk == XJS_OBJ_NORMAL ? 1 : 0;
    }
    return 0;
}

JSValue aster_qjs_idb_key(JSContext *ctx, JSValueConst val)
{
    xjs_qjs_set_active(ctx);
    IdbkWriter w;
    memset(&w, 0, sizeof(w));
    w.ctx = ctx;
    int rc = idbk_write(&w, val);
    for (uint32_t i = 0; i < w.seen_len; i++) xjs_unpin(ctx->vm, w.seen[i]);
    js_free(ctx, w.seen);
    JSValue res = JS_UNDEFINED;
    if (rc < 0 || w.oom || xjs_vm_oom(ctx)) {
        if (w.oom || xjs_vm_oom(ctx)) res = JS_ThrowOutOfMemory(ctx);
        else res = JS_EXCEPTION;
    } else if (rc == 0) {
        res = JS_NewArrayBufferCopy(ctx, w.buf, w.len);
    }
    js_free(ctx, w.buf);
    return res;
}

static JSValue idbk_read(JSContext *ctx, const uint8_t **cursor, const uint8_t *end, uint32_t depth)
{
    if (depth > 256) return JS_ThrowRangeError(ctx, "Maximum IndexedDB key depth exceeded");
    const uint8_t *p = *cursor;
    if (p >= end) return JS_ThrowTypeError(ctx, "Invalid stored database key");
    uint8_t kind = *p++;
    if (kind == IDBK_NUMBER || kind == IDBK_DATE) {
        if (end - p < 8) return JS_ThrowTypeError(ctx, "Invalid stored database key");
        uint64_t bits = 0;
        for (unsigned i = 0; i < 8; i++) bits = (bits << 8) | *p++;
        bits = (bits >> 63) ? (bits ^ (UINT64_C(1) << 63)) : ~bits;
        double n = 0.0;
        memcpy(&n, &bits, 8);
        if (isnan(n)) return JS_ThrowTypeError(ctx, "Invalid stored database key");
        *cursor = p;
        return kind == IDBK_DATE ? JS_NewDate(ctx, n) : JS_NewFloat64(ctx, n);
    }
    if (kind == IDBK_STRING || kind == IDBK_BINARY) {
        size_t unit = (kind == IDBK_STRING) ? 3 : 2, n = 0;
        const uint8_t *base = p;
        while (p < end && *p == 1 && (size_t)(end - p) >= unit) { p += unit; n++; }
        if (p == end || *p++ != 0) return JS_ThrowTypeError(ctx, "Invalid stored database key");
        *cursor = p;
        if (kind == IDBK_STRING) {
            if (n == 0) return JS_NewString(ctx, "");
            uint16_t *u16 = (uint16_t *)js_malloc(ctx, n * sizeof(uint16_t));
            if (!u16) return JS_ThrowOutOfMemory(ctx);
            for (size_t i = 0; i < n; i++) u16[i] = (uint16_t)(((uint16_t)base[3 * i + 1] << 8) | base[3 * i + 2]);
            JSValue sv = aster_qjs_from_utf16(ctx, u16, n);
            js_free(ctx, u16);
            return sv;
        }
        uint8_t *bytes = (uint8_t *)js_malloc(ctx, n ? n : 1);
        if (!bytes) return JS_ThrowOutOfMemory(ctx);
        for (size_t i = 0; i < n; i++) bytes[i] = base[2 * i + 1];
        JSValue ab = JS_NewArrayBufferCopy(ctx, bytes, n);
        js_free(ctx, bytes);
        return ab;
    }
    if (kind == IDBK_ARRAY) {
        JSValue arr = JS_NewArray(ctx);
        if (JS_IsException(arr)) return arr;
        uint32_t index = 0;
        while (p < end && *p != 0) {
            JSValue item = idbk_read(ctx, &p, end, depth + 1);
            if (JS_IsException(item)) { JS_FreeValue(ctx, arr); return JS_EXCEPTION; }
            int rc = JS_DefinePropertyValueUint32(ctx, arr, index++, item, JS_PROP_C_W_E);
            if (rc < 0 || xjs_vm_oom(ctx)) {
                JS_FreeValue(ctx, arr);
                return JS_ThrowOutOfMemory(ctx);
            }
        }
        if (p < end && *p == 0) {
            *cursor = p + 1;
            return arr;
        }
        JS_FreeValue(ctx, arr);
    }
    return JS_ThrowTypeError(ctx, "Invalid stored database key");
}

JSValue aster_qjs_idb_read_key(JSContext *ctx, const uint8_t *buf, size_t len)
{
    xjs_qjs_set_active(ctx);
    if (!buf || !len) return JS_ThrowTypeError(ctx, "Empty stored key");
    const uint8_t *p = buf, *end = buf + len;
    JSValue v = idbk_read(ctx, &p, end, 0);
    if (!JS_IsException(v) && p != end) return JS_ThrowTypeError(ctx, "Trailing key bytes");
    return v;
}

/* ─── ES Module Graph Hooks ─────────────────────────────────────────────── */

void aster_qjs_set_dynamic_import(JSRuntime *rt, AsterQJSDynamicImport *fn, void *opaque)
{
    if (rt) { rt->dyn_import_fn = fn; rt->dyn_import_opaque = opaque; }
}

int aster_qjs_module_request_count(JSValueConst mod)
{
    XjsQjsCompiledUnit *u = xjs_qjs_get_unit(xjs_qjs_tls_ctx, mod);
    return u ? (int)u->mod_meta.req_count : 0;
}

JSValue aster_qjs_module_request(JSContext *ctx, JSValueConst mod, unsigned index)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCompiledUnit *u = xjs_qjs_get_unit(ctx, mod);
    if (!u || index >= u->mod_meta.req_count) return JS_UNDEFINED;
    return JS_NewString(ctx, u->mod_meta.reqs[index].specifier);
}

JSValue aster_qjs_module_request_attributes(JSContext *ctx, JSValueConst mod, unsigned index)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCompiledUnit *u = xjs_qjs_get_unit(ctx, mod);
    if (!u || index >= u->mod_meta.req_count) return JS_UNDEFINED;
    const XjsModuleReq *req = &u->mod_meta.reqs[index];
    if (req->attr_count == 0) return JS_UNDEFINED;
    JSValue obj = JS_NewObject(ctx);
    if (JS_IsException(obj)) return JS_EXCEPTION;
    for (uint32_t i = 0; i < req->attr_count; i++) {
        JSValue val = JS_NewString(ctx, req->attrs[i].val);
        if (JS_IsException(val) || xjs_vm_oom(ctx) ||
            JS_DefinePropertyValueStr(ctx, obj, req->attrs[i].key, val, JS_PROP_C_W_E) < 0) {
            if (!JS_IsException(val) && xjs_vm_oom(ctx)) JS_FreeValue(ctx, val);
            JS_FreeValue(ctx, obj);
            return JS_ThrowOutOfMemory(ctx);
        }
    }
    return obj;
}

JSValue aster_qjs_new_json_module(JSContext *ctx, const char *name, JSValue val)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCompiledUnit *u = xjs_qjs_new_unit(name ? name : "<json>");
    if (!u) {
        JS_FreeValue(ctx, val);
        return JS_ThrowOutOfMemory(ctx);
    }
    u->is_module = true;
    u->is_json_module = true;
    u->ready = true;
    u->json_val = val;
    JS_FreeValue(ctx, val);
    return xjs_qjs_make_unit(ctx, u);
}

int aster_qjs_module_bind(JSValueConst module, unsigned index, JSValueConst dependency)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    XjsQjsCompiledUnit *u = xjs_qjs_get_unit(ctx, module);
    XjsQjsCompiledUnit *dep_u = xjs_qjs_get_unit(ctx, dependency);
    if (!u || !dep_u || !u->is_module || index >= u->mod_meta.req_count) return -1;
    if (u->ready) {
        return (u->req_deps && u->req_bound && u->req_bound[index] && u->req_deps[index] == dependency) ? 0 : -1;
    }
    if (!u->req_deps) {
        u->req_deps = (JSValue *)js_mallocz(ctx, (size_t)u->mod_meta.req_count * sizeof(JSValue));
        if (!u->req_deps) return -1;
        for (uint32_t i = 0; i < u->mod_meta.req_count; i++) u->req_deps[i] = JS_UNDEFINED;
    }
    if (!u->req_bound) {
        u->req_bound = (uint8_t *)js_mallocz(ctx, u->mod_meta.req_count);
        if (!u->req_bound) return -1;
    }
    u->req_deps[index] = dependency;
    u->req_bound[index] = 1;
    return 0;
}

int aster_qjs_module_ready(JSValueConst module)
{
    JSContext *ctx = xjs_qjs_tls_ctx;
    XjsQjsCompiledUnit *u = xjs_qjs_get_unit(ctx, module);
    if (!u || !u->is_module) return -1;
    if (u->ready) return 0;
    if (u->mod_meta.req_count > 0) {
        if (!u->req_bound) return -1;
        for (uint32_t i = 0; i < u->mod_meta.req_count; i++) {
            if (!u->req_bound[i]) return -1;
        }
    }
    u->ready = true;
    return 0;
}

static JSValue mod_ns_then_data_cb(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv,
                                   int magic, JSValue *func_data)
{
    (void)this_val; (void)argc; (void)argv; (void)magic;
    return JS_DupValue(ctx, func_data[0]);
}

JSValue aster_qjs_module_namespace_promise(JSContext *ctx, JSValueConst module, JSValueConst evaluation)
{
    xjs_qjs_set_active(ctx);
    XjsQjsCompiledUnit *u = xjs_qjs_get_unit(ctx, module);
    JSValue ns = JS_GetModuleNamespace(ctx, (JSModuleDef *)u);
    if (JS_IsException(ns)) return JS_EXCEPTION;
    int pst = xjs_promise_state(ctx->vm, evaluation);
    if (pst == 0) {
        /* Pending top-level await: resolve to namespace only after evaluation fulfills */
        JSValue on_ful = JS_NewCFunctionData(ctx, mod_ns_then_data_cb, 0, 0, 1, (JSValueConst *)&ns);
        JS_FreeValue(ctx, ns);
        if (JS_IsException(on_ful) || xjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
        XjsVal chained = xjs_promise_then(ctx->vm, evaluation, on_ful, JS_UNDEFINED);
        if (xjs_vm_oom(ctx)) return JS_ThrowOutOfMemory(ctx);
        xjs_pin(ctx->vm, chained);
        return chained;
    }
    JSValue funcs[2] = { JS_UNDEFINED, JS_UNDEFINED };
    JSValue p = JS_NewPromiseCapability(ctx, funcs);
    if (JS_IsException(p)) {
        JS_FreeValue(ctx, ns);
        return JS_EXCEPTION;
    }
    if (pst == 2) {
        xjs_promise_mark_handled(ctx->vm, evaluation);
        XjsVal reason = xjs_promise_result(ctx->vm, evaluation);
        JSValue r = JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, &reason);
        JS_FreeValue(ctx, r);
    } else {
        JSValue r = JS_Call(ctx, funcs[0], JS_UNDEFINED, 1, &ns);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, ns);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return p;
}

/* ─── PBT-NATV / Bytecode Inspection Stubs (when ASTER_PBT_JIT_ENABLE=OFF) ─ */

int aster_qjs_inspect_bytecode(JSContext *ctx, JSValueConst obj, AsterQJSBcStats *stats,
                               AsterQJSFuncVisitor visitor, void *opaque)
{
    (void)ctx; (void)obj; (void)visitor; (void)opaque;
    if (stats) memset(stats, 0, sizeof(*stats));
    return 0;
}

void aster_qjs_get_layout(AsterQJSLayout *out)
{
    if (out) memset(out, 0, sizeof(*out));
}

uint64_t aster_qjs_layout_hash(const AsterQJSLayout *lay)
{
    (void)lay;
    return UINT64_C(0x584A535F4C415931); /* "XJS_LAY1" */
}

const AsterJsAbiTable *aster_qjs_get_abi_table(void)
{
    static const AsterJsAbiTable empty_abi = { 0 };
    return &empty_abi;
}

int aster_qjs_collect_funcs(JSContext *ctx, JSValueConst obj, AsterQJSTreeFunc **out_funcs, uint32_t *out_count)
{
    (void)ctx; (void)obj;
    if (out_funcs) *out_funcs = NULL;
    if (out_count) *out_count = 0;
    return 0;
}

void aster_qjs_free_funcs(JSContext *ctx, AsterQJSTreeFunc *funcs) { js_free(ctx, funcs); }
void aster_qjs_bind_jit_entry(void *func_bc, AsterJitEntry entry) { (void)func_bc; (void)entry; }
void aster_qjs_register_jit_pool(JSRuntime *rt, void *base, size_t len, void (*free_fn)(void *, size_t))
{ (void)rt; (void)base; (void)len; (void)free_fn; }
