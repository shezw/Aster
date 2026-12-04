/* Aster | Unicode Encoding API and QuickJS string adapter | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_QJS_ENCODING_H
#define ASTER_QJS_ENCODING_H
#include "qjs_modules.h"

typedef enum { ASTER_UTF8, ASTER_UTF16LE, ASTER_UTF16BE } AsterEncoding;
typedef struct {
    uint32_t scalar;
    uint16_t lead;
    uint8_t remaining, lower, upper, first, has_first, bom_seen;
} AsterDecodeState;
typedef struct {
    AsterEncoding encoding;
    uint8_t fatal, ignore_bom, streaming;
    AsterDecodeState state;
} AsterTextDecoder;
/* Borrowed until control returns to JS. A detached buffer has zero bytes. */
int aster_qjs_encoding_bytes(JSValueConst input, int uint8_only, uint8_t **bytes, size_t *length);
JSValue aster_qjs_decode(JSContext *, AsterTextDecoder *, const uint8_t *, size_t, int stream);
size_t aster_qjs_encode(AsterQJSStringView, uint8_t *out, size_t capacity, size_t *read);
#endif
