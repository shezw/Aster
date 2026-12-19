/* Aster | Window TextEncoder and TextDecoder | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_encoding.h"
#include <string.h>

static JSClassID encoder_id, decoder_id;
static const char *const names[] = {"utf-8", "utf-16le", "utf-16be"};

static int ascii_space(unsigned c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static int label_id(const char *text, size_t length)
{
    static const struct { const char *label; AsterEncoding id; } labels[] = {
        {"utf-8", ASTER_UTF8}, {"utf8", ASTER_UTF8}, {"unicode-1-1-utf-8", ASTER_UTF8},
        {"unicode11utf8", ASTER_UTF8}, {"unicode20utf8", ASTER_UTF8}, {"x-unicode20utf8", ASTER_UTF8},
        {"utf-16", ASTER_UTF16LE}, {"utf-16le", ASTER_UTF16LE}, {"csunicode", ASTER_UTF16LE},
        {"iso-10646-ucs-2", ASTER_UTF16LE}, {"ucs-2", ASTER_UTF16LE}, {"unicode", ASTER_UTF16LE},
        {"unicodefeff", ASTER_UTF16LE}, {"utf-16be", ASTER_UTF16BE}, {"unicodefffe", ASTER_UTF16BE}
    };
    while (length && ascii_space((unsigned char)*text)) { ++text; --length; }
    while (length && ascii_space((unsigned char)text[length-1])) --length;
    for (size_t i = 0; i < sizeof labels / sizeof labels[0]; ++i) {
        if (strlen(labels[i].label) != length) continue;
        size_t j = 0;
        for (; j < length; ++j) {
            unsigned char c = text[j];
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (c != labels[i].label[j]) break;
        }
        if (j == length) return labels[i].id;
    }
    return -1;
}

static int option(JSContext *ctx, JSValueConst dict, const char *name)
{
    if (JS_IsNull(dict) || JS_IsUndefined(dict)) return 0;
    if (!JS_IsObject(dict)) {
        JS_ThrowTypeError(ctx, "Expected an options dictionary");
        return -1;
    }
    JSValue value = JS_GetPropertyStr(ctx, dict, name);
    if (JS_IsException(value)) return -1;
    int result = JS_ToBool(ctx, value);
    JS_FreeValue(ctx, value);
    return result;
}

static void finalize_decoder(JSRuntime *rt, JSValue obj)
{
    js_free_rt(rt, JS_GetOpaque(obj, decoder_id));
}

static JSValue construct(JSContext *ctx, JSValueConst target, int argc, JSValueConst *argv, int decoder)
{
    int encoding = ASTER_UTF8, fatal = 0, ignore_bom = 0;
    if (decoder) {
        if (argc && !JS_IsUndefined(argv[0])) {
            size_t length;
            const char *label = JS_ToCStringLen(ctx, &length, argv[0]);
            if (!label) return JS_EXCEPTION;
            encoding = label_id(label, length);
            JS_FreeCString(ctx, label);
        }
        JSValueConst options = argc > 1 ? argv[1] : JS_UNDEFINED;
        fatal = option(ctx, options, "fatal");
        if (fatal < 0) return JS_EXCEPTION;
        ignore_bom = option(ctx, options, "ignoreBOM");
        if (ignore_bom < 0) return JS_EXCEPTION;
        if (encoding < 0) return JS_ThrowRangeError(ctx, "Unsupported encoding label");
    }
    JSClassID id = decoder ? decoder_id : encoder_id;
    JSValue proto = JS_GetPropertyStr(ctx, target, "prototype");
    if (JS_IsException(proto)) return proto;
    if (!JS_IsObject(proto)) {
        JS_FreeValue(ctx, proto);
        proto = JS_GetClassProto(ctx, id);
    }
    JSValue obj = JS_NewObjectProtoClass(ctx, proto, id);
    JS_FreeValue(ctx, proto);
    if (decoder && !JS_IsException(obj)) {
        AsterTextDecoder *state = js_mallocz(ctx, sizeof *state);
        if (!state) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
        state->encoding = (AsterEncoding)encoding;
        state->fatal = fatal;
        state->ignore_bom = ignore_bom;
        JS_SetOpaque(obj, state);
    }
    return obj;
}

static JSValue decoder_property(JSContext *ctx, JSValueConst self, int field)
{
    AsterTextDecoder *d = JS_GetOpaque2(ctx, self, decoder_id);
    if (!d) return JS_EXCEPTION;
    if (!field) return JS_NewString(ctx, names[d->encoding]);
    return JS_NewBool(ctx, field == 1 ? d->fatal : d->ignore_bom);
}

static JSValue decode(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    AsterTextDecoder *d = JS_GetOpaque2(ctx, self, decoder_id);
    if (!d) return JS_EXCEPTION;
    uint8_t *bytes = NULL;
    size_t length = 0;
    int has_input = argc && !JS_IsUndefined(argv[0]);
    if (has_input && aster_qjs_encoding_bytes(argv[0], 0, &bytes, &length) < 0)
        return JS_ThrowTypeError(ctx, "Expected a fixed BufferSource");
    int stream = option(ctx, argc > 1 ? argv[1] : JS_UNDEFINED, "stream");
    if (stream < 0) return JS_EXCEPTION;
    /* The options getter can transfer the input buffer or re-enter decode(). */
    if (has_input && aster_qjs_encoding_bytes(argv[0], 0, &bytes, &length) < 0)
        return JS_ThrowTypeError(ctx, "Invalid buffer");
    return aster_qjs_decode(ctx, d, bytes, length, stream);
}

static JSValue encoder_encoding(JSContext *ctx, JSValueConst self)
{
    if (JS_GetClassID(self) != encoder_id) return JS_ThrowTypeError(ctx, "Invalid TextEncoder receiver");
    return JS_NewString(ctx, "utf-8");
}

static JSValue encode(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv, int into)
{
    if (JS_GetClassID(self) != encoder_id) return JS_ThrowTypeError(ctx, "Invalid TextEncoder receiver");
    if (into && argc < 2) return JS_ThrowTypeError(ctx, "Expected source and destination");
    JSValue string = !into && (!argc || JS_IsUndefined(argv[0])) ? JS_NewString(ctx, "") : JS_ToString(ctx, argv[0]);
    if (JS_IsException(string)) return string;
    AsterQJSStringView input = aster_qjs_string_view(string);
    uint8_t *bytes;
    size_t capacity, read = 0;
    JSValue result;
    if (into) {
        if (aster_qjs_encoding_bytes(argv[1], 1, &bytes, &capacity) < 0) {
            result = JS_ThrowTypeError(ctx, "Expected a fixed Uint8Array");
        } else {
            size_t written = aster_qjs_encode(input, bytes, capacity, &read);
            result = JS_NewObject(ctx);
            if (!JS_IsException(result) &&
                (JS_DefinePropertyValueStr(ctx, result, "read", JS_NewInt64(ctx, read), JS_PROP_C_W_E) < 0 ||
                 JS_DefinePropertyValueStr(ctx, result, "written", JS_NewInt64(ctx, written), JS_PROP_C_W_E) < 0)) {
                JS_FreeValue(ctx, result);
                result = JS_EXCEPTION;
            }
        }
    } else {
        size_t length = aster_qjs_encode(input, NULL, SIZE_MAX, &read);
        JSValue size = JS_NewInt64(ctx, length);
        result = JS_NewTypedArray(ctx, 1, &size, JS_TYPED_ARRAY_UINT8);
        JS_FreeValue(ctx, size);
        if (!JS_IsException(result) && aster_qjs_encoding_bytes(result, 1, &bytes, &capacity) == 0)
            aster_qjs_encode(input, bytes, capacity, &read);
    }
    JS_FreeValue(ctx, string);
    return result;
}

#define GETTER_FLAGS (JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE)
#define DECODER_GET(name, field) {name, GETTER_FLAGS, JS_DEF_CGETSET_MAGIC, field, .u.getset={.get.getter_magic=decoder_property}}
#define ENCODE_METHOD(name, arity, mode) {name, JS_PROP_C_W_E, JS_DEF_CFUNC, mode, .u.func={arity, JS_CFUNC_generic_magic, {.generic_magic=encode}}}

int script_encoding_init(JSContext *ctx)
{
    static const JSCFunctionListEntry decoder_props[] = {
        DECODER_GET("encoding", 0), DECODER_GET("fatal", 1), DECODER_GET("ignoreBOM", 2),
        {"decode", JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func={0, JS_CFUNC_generic, {.generic=decode}}},
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "TextDecoder", JS_PROP_CONFIGURABLE)
    };
    static const JSCFunctionListEntry encoder_props[] = {
        {"encoding", GETTER_FLAGS, JS_DEF_CGETSET, 0, .u.getset={.get.getter=encoder_encoding}},
        ENCODE_METHOD("encode", 0, 0), ENCODE_METHOD("encodeInto", 2, 1),
        JS_PROP_STRING_DEF("[Symbol.toStringTag]", "TextEncoder", JS_PROP_CONFIGURABLE)
    };
    JSValue global = JS_GetGlobalObject(ctx);
    int status = 0;
    for (int decoder = 0; decoder <= 1 && status == 0; ++decoder) {
        JSClassID id = JS_NewClassID(decoder ? &decoder_id : &encoder_id);
        const char *name = decoder ? "TextDecoder" : "TextEncoder";
        JSClassDef cls = {.class_name=name, .finalizer=decoder ? finalize_decoder : NULL};
        if (script_ensure_class(JS_GetRuntime(ctx), id, &cls) < 0) { status = -1; break; }
        JSValue proto = JS_NewObject(ctx);
        JSValue ctor = JS_NewCFunctionMagic(ctx, construct, name, 0, JS_CFUNC_constructor_magic, decoder);
        if (JS_IsException(proto) || JS_IsException(ctor) ||
            JS_SetPropertyFunctionList(ctx, proto, decoder ? decoder_props : encoder_props,
                                       decoder ? sizeof decoder_props/sizeof *decoder_props : sizeof encoder_props/sizeof *encoder_props) < 0 ||
            JS_SetConstructor(ctx, ctor, proto) < 0 ||
            JS_DefinePropertyValueStr(ctx, global, name, JS_DupValue(ctx, ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0)
            status = -1;
        if (!status) JS_SetClassProto(ctx, id, JS_DupValue(ctx, proto));
        JS_FreeValue(ctx, ctor);
        JS_FreeValue(ctx, proto);
    }
    JS_FreeValue(ctx, global);
    return status;
}
