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
    uint8_t *out;
    JSValue result = aster_qjs_new_latin1(ctx, length, &out);
    if (out) decode(input, out);
    return result;
}

static JSValue btoa_string(JSContext *ctx, AsterQJSStringView input)
{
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
