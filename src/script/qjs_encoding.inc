/* Aster | Encoding Standard Unicode codecs using the engine string builder | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "qjs_encoding.h"

int aster_qjs_encoding_bytes(JSValueConst value, int uint8_only, uint8_t **bytes, size_t *length)
{
    if (!JS_IsObject(value)) return -1;
    JSObject *obj = JS_VALUE_GET_OBJ(value);
    if (uint8_only && obj->class_id != JS_CLASS_UINT8_ARRAY) return -1;
    JSArrayBuffer *buffer;
    size_t offset = 0, count;
    if (obj->class_id == JS_CLASS_ARRAY_BUFFER || obj->class_id == JS_CLASS_SHARED_ARRAY_BUFFER) {
        buffer = obj->u.array_buffer;
        count = buffer->byte_length;
    } else if (obj->class_id >= JS_CLASS_UINT8C_ARRAY && obj->class_id <= JS_CLASS_DATAVIEW) {
        JSTypedArray *view = obj->u.typed_array;
        buffer = view->buffer->u.array_buffer;
        offset = view->offset;
        count = view->length;
    } else {
        return -1;
    }
    if (buffer->max_byte_length >= 0) return -1; /* Web IDL omits [AllowResizable]. */
    *length = buffer->detached ? 0 : count;
    *bytes = *length ? buffer->data + offset : NULL;
    return 0;
}

int aster_qjs_buffer_source(JSValueConst value, const uint8_t **bytes, size_t *length)
{
    if (!JS_IsObject(value)) return -1;
    JSObject *obj = JS_VALUE_GET_OBJ(value);
    JSArrayBuffer *buffer;
    size_t offset = 0, count;
    if (obj->class_id == JS_CLASS_ARRAY_BUFFER) {
        buffer = obj->u.array_buffer;
        count = buffer->byte_length;
    } else if (obj->class_id >= JS_CLASS_UINT8C_ARRAY && obj->class_id <= JS_CLASS_DATAVIEW) {
        JSTypedArray *view = obj->u.typed_array;
        buffer = view->buffer->u.array_buffer;
        offset = view->offset;
        count = view->length;
    } else {
        return -1;
    }
    if (buffer->shared || buffer->max_byte_length >= 0) return -1;
    if (buffer->detached) {
        *length = 0;
        *bytes = NULL;
        return 0;
    }
    if (offset > buffer->byte_length || count > buffer->byte_length - offset) return -1;
    *length = count;
    *bytes = count ? buffer->data + offset : NULL;
    return 0;
}

JSValue aster_qjs_own_string_name(JSContext *ctx, JSValueConst value)
{
    if (!JS_IsObject(value)) return JS_UNDEFINED;
    JSObject *obj = JS_VALUE_GET_OBJ(value);
    if (obj->is_exotic || obj->class_id != JS_CLASS_OBJECT) return JS_UNDEFINED;
    JSProperty *prop;
    JSShapeProperty *sp = find_own_property(&prop, obj, JS_ATOM_name);
    if (!sp || (sp->flags & JS_PROP_TMASK) || !JS_IsString(prop->u.value))
        return JS_UNDEFINED;
    return JS_DupValue(ctx, prop->u.value);
}

enum { ASTER_ENCODING_PENDING = 0x110000, ASTER_ENCODING_ERROR };

static uint32_t aster_decode_utf8(AsterDecodeState *s, uint8_t byte, int *consumed)
{
    if (!s->remaining) {
        if (byte < 0x80) return byte;
        if (byte < 0xc2 || byte > 0xf4) return ASTER_ENCODING_ERROR;
        s->remaining = byte < 0xe0 ? 1 : byte < 0xf0 ? 2 : 3;
        s->scalar = byte & (0x7f >> (s->remaining + 1));
        s->lower = byte == 0xe0 ? 0xa0 : byte == 0xf0 ? 0x90 : 0x80;
        s->upper = byte == 0xed ? 0x9f : byte == 0xf4 ? 0x8f : 0xbf;
        return ASTER_ENCODING_PENDING;
    }
    if (byte < s->lower || byte > s->upper) {
        s->remaining = 0;
        *consumed = 0;
        return ASTER_ENCODING_ERROR;
    }
    s->lower = 0x80;
    s->upper = 0xbf;
    s->scalar = (s->scalar << 6) | (byte & 63);
    return --s->remaining ? ASTER_ENCODING_PENDING : s->scalar;
}

static uint32_t aster_decode_utf16(AsterDecodeState *s, uint8_t byte, int little, int *consumed)
{
    if (!s->has_first) {
        s->first = byte;
        s->has_first = 1;
        return ASTER_ENCODING_PENDING;
    }
    uint16_t unit = little ? s->first | (byte << 8) : (s->first << 8) | byte;
    if (s->lead) {
        uint16_t lead = s->lead;
        s->lead = 0;
        if (unit < 0xdc00 || unit > 0xdfff) {
            *consumed = 0; /* Replay this unit, retaining its first byte. */
            return ASTER_ENCODING_ERROR;
        }
        s->has_first = 0;
        return 0x10000u + ((uint32_t)(lead - 0xd800) << 10) + (unit - 0xdc00);
    }
    s->has_first = 0;
    if (unit < 0xd800 || unit > 0xdfff) return unit;
    if (unit >= 0xdc00) return ASTER_ENCODING_ERROR;
    s->lead = unit;
    return ASTER_ENCODING_PENDING;
}

JSValue aster_qjs_decode(JSContext *ctx, AsterTextDecoder *d, const uint8_t *bytes,
                         size_t length, int stream)
{
    if (!d->streaming) memset(&d->state, 0, sizeof d->state);
    d->streaming = stream;
    AsterDecodeState *s = &d->state;
    int bom_seen = s->bom_seen;
    StringBuffer out;
    /* Small initial allocation for inputs which may fail on their first byte.
       QuickJS grows one result buffer and widens it only when necessary. */
    if (string_buffer_init(ctx, &out, length < 256 ? (int)length : 256) < 0) return JS_EXCEPTION;
    for (size_t i = 0;;) {
        uint32_t scalar;
        if (i == length) {
            if (stream || !(s->remaining || s->lead || s->has_first)) break;
            s->remaining = s->lead = s->has_first = 0;
            scalar = ASTER_ENCODING_ERROR;
        } else {
            int consumed = 1;
            scalar = d->encoding == ASTER_UTF8 ? aster_decode_utf8(s, bytes[i], &consumed)
                        : aster_decode_utf16(s, bytes[i], d->encoding == ASTER_UTF16LE, &consumed);
            i += consumed;
        }
        if (scalar == ASTER_ENCODING_PENDING) continue;
        if (scalar == ASTER_ENCODING_ERROR) {
            if (d->fatal) {
                /* An aborted call returns no output. Discard the unfinished
                   unit and retain the BOM state of the last successful call. */
                s->has_first = 0;
                string_buffer_free(&out);
                return JS_ThrowTypeError(ctx, "Invalid encoded text");
            }
            scalar = 0xfffd;
        }
        if (!bom_seen) {
            bom_seen = 1;
            if (!d->ignore_bom && scalar == 0xfeff) continue;
        }
        if (string_buffer_putc(&out, scalar) < 0) return JS_EXCEPTION;
    }
    s->bom_seen = bom_seen;
    return string_buffer_end(&out);
}

size_t aster_qjs_encode(AsterQJSStringView input, uint8_t *out, size_t capacity, size_t *read)
{
    size_t i = 0, written = 0;
    while (i < input.length) {
        uint32_t scalar = input.bytes ? input.bytes[i] : input.wide[i];
        unsigned units = 1;
        if (scalar >= 0xd800 && scalar <= 0xdfff) {
            uint32_t next = i + 1 < input.length ? input.wide[i+1] : 0;
            if (scalar < 0xdc00 && next >= 0xdc00 && next <= 0xdfff) {
                scalar = 0x10000 + ((scalar - 0xd800) << 10) + next - 0xdc00;
                units = 2;
            } else scalar = 0xfffd;
        }
        unsigned count = scalar < 0x80 ? 1 : scalar < 0x800 ? 2 : scalar < 0x10000 ? 3 : 4;
        if (capacity - written < count) break;
        if (out) unicode_to_utf8(out + written, scalar);
        written += count;
        i += units;
    }
    *read = i;
    return written;
}
