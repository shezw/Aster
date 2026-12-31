/* Aster | Window binary-string bindings | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "../core/base64.h"

static size_t decode(AsterQJSStringView input, uint8_t *out)
{
    AsterBase64Decoder decoder = {0};
    size_t count = 0;
    for (size_t i = 0; i < input.length; ++i) {
        unsigned c = input.bytes ? input.bytes[i] : input.wide[i];
        int byte = aster_base64_feed(&decoder, c);
        if (byte == ASTER_BASE64_INVALID) return SIZE_MAX;
        if (byte >= 0) {
            if (out) out[count] = (uint8_t)byte;
            ++count;
        }
    }
    return aster_base64_finished(&decoder) ? count : SIZE_MAX;
}

static JSValue atob_string(JSContext *ctx, AsterQJSStringView input)
{
    size_t length = decode(input, NULL);
    if (length == SIZE_MAX)
        return script_dom_error(ctx, "InvalidCharacterError", "Invalid Base64 data");
#if defined(ASTER_JS_ENGINE_XJS)
    if (length == 0) return JS_NewStringLen(ctx, "", 0);
    uint8_t *raw = (uint8_t *)js_malloc(ctx, length);
    if (!raw) return JS_EXCEPTION;
    decode(input, raw);
    size_t utf8_len = length;
    for (size_t i = 0; i < length; ++i) {
        if (raw[i] >= 0x80u) ++utf8_len;
    }
    char *utf8 = (char *)js_malloc(ctx, utf8_len + 1u);
    if (!utf8) {
        js_free(ctx, raw);
        return JS_EXCEPTION;
    }
    size_t p = 0;
    for (size_t i = 0; i < length; ++i) {
        uint8_t b = raw[i];
        if (b < 0x80u) {
            utf8[p++] = (char)b;
        } else {
            utf8[p++] = (char)(0xC0u | (b >> 6u));
            utf8[p++] = (char)(0x80u | (b & 0x3Fu));
        }
    }
    utf8[p] = '\0';
    js_free(ctx, raw);
    JSValue result = JS_NewStringLen(ctx, utf8, p);
    js_free(ctx, utf8);
    return result;
#else
    uint8_t *out;
    JSValue result = aster_qjs_new_latin1(ctx, length, &out);
    if (out) decode(input, out);
    return result;
#endif
}

static JSValue btoa_string(JSContext *ctx, AsterQJSStringView input)
{
#if defined(ASTER_JS_ENGINE_XJS)
    if (input.bytes) {
        uint8_t *latin1 = (uint8_t *)js_malloc(ctx, input.length ? input.length : 1u);
        if (!latin1) return JS_EXCEPTION;
        size_t n = 0;
        for (size_t i = 0; i < input.length; ) {
            uint8_t b0 = input.bytes[i];
            if (b0 < 0x80u) {
                latin1[n++] = b0;
                ++i;
            } else if ((b0 & 0xE0u) == 0xC0u && i + 1u < input.length &&
                       (input.bytes[i + 1u] & 0xC0u) == 0x80u) {
                uint32_t cp = ((uint32_t)(b0 & 0x1Fu) << 6u) | (uint32_t)(input.bytes[i + 1u] & 0x3Fu);
                if (cp > 0xFFu) {
                    js_free(ctx, latin1);
                    return script_dom_error(ctx, "InvalidCharacterError", "Expected a binary string");
                }
                latin1[n++] = (uint8_t)cp;
                i += 2u;
            } else {
                js_free(ctx, latin1);
                return script_dom_error(ctx, "InvalidCharacterError", "Expected a binary string");
            }
        }
        size_t b64_len = 4u * ((n + 2u) / 3u);
        uint8_t *b64 = (uint8_t *)js_malloc(ctx, b64_len + 1u);
        if (!b64) {
            js_free(ctx, latin1);
            return JS_EXCEPTION;
        }
        aster_base64_encode(latin1, n, b64);
        js_free(ctx, latin1);
        JSValue result = JS_NewStringLen(ctx, (const char *)b64, b64_len);
        js_free(ctx, b64);
        return result;
    }
#endif
    if (input.wide) {
        for (size_t i = 0; i < input.length; ++i)
            if (input.wide[i] > 255)
                return script_dom_error(ctx, "InvalidCharacterError", "Expected a binary string");
    }
    uint8_t *out;
    JSValue result = aster_qjs_new_latin1(ctx, 4 * ((input.length + 2) / 3), &out);
    if (!out) return result;
    if (input.bytes) {
        aster_base64_encode(input.bytes, input.length, out);
    } else {
        /* A wide substring may consist entirely of Latin-1 code units. */
        for (size_t pos = 0; pos < input.length; pos += 3) {
            uint8_t bytes[3];
            size_t count = input.length - pos;
            if (count > 3) count = 3;
            for (size_t i = 0; i < count; ++i) bytes[i] = (uint8_t)input.wide[pos+i];
            aster_base64_encode(bytes, count, out);
            out += 4;
        }
    }
    return result;
}

static JSValue binary_string(JSContext *ctx, JSValueConst self, int argc,
                             JSValueConst *argv, int encode)
{
    if (!script_window_receiver(ctx, self)) return JS_ThrowTypeError(ctx, "Illegal invocation");
    if (!argc) return JS_ThrowTypeError(ctx, "Expected one argument");
    JSValue flat = JS_ToString(ctx, argv[0]);
    if (JS_IsException(flat)) return flat;
    AsterQJSStringView input = aster_qjs_string_view(flat);
    JSValue result = encode ? btoa_string(ctx, input) : atob_string(ctx, input);
    JS_FreeValue(ctx, flat);
    return result;
}

JSValue script_base64_encode_bytes(JSContext *ctx, const uint8_t *data, size_t len)
{
    uint8_t *out = NULL;
    JSValue result = aster_qjs_new_latin1(ctx, 4 * ((len + 2) / 3), &out);
    if (out && len) aster_base64_encode(data, len, out);
    return result;
}

int script_base64_init(JSContext *ctx)
{
    const char *names[] = { "atob", "btoa" };
    JSValue global = JS_GetGlobalObject(ctx);
    int status = 0;
    for (int i = 0; i < 2; ++i) {
        JSValue fn = JS_NewCFunctionMagic(ctx, binary_string, names[i], 1, JS_CFUNC_generic_magic, i);
        if (JS_IsException(fn) || JS_DefinePropertyValueStr(ctx, global, names[i], fn, JS_PROP_C_W_E) < 0) {
            status = -1;
            break;
        }
    }
    JS_FreeValue(ctx, global);
    return status;
}
