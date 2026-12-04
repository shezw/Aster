/* Aster | Binary strings and forgiving Base64 | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CORE_BASE64_H
#define ASTER_CORE_BASE64_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    unsigned accumulator, bits, padding;
} AsterBase64Decoder;

enum { ASTER_BASE64_INVALID = -2, ASTER_BASE64_PENDING = -1 };

/* Feed one code unit. Each step emits at most one byte. Padding is checked
 * against the final quantum after skipping Infra ASCII whitespace. */
static inline int aster_base64_feed(AsterBase64Decoder *s, unsigned c)
{
    unsigned digit;
    if (c >= 'A' && c <= 'Z') digit = c - 'A';
    else if (c >= 'a' && c <= 'z') digit = c - 'a' + 26;
    else if (c >= '0' && c <= '9') digit = c - '0' + 52;
    else if (c == '+') digit = 62;
    else if (c == '/') digit = 63;
    else if (c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r')
        return ASTER_BASE64_PENDING;
    else if (c == '=') {
        ++s->padding;
        return s->padding <= 2 ? ASTER_BASE64_PENDING : ASTER_BASE64_INVALID;
    }
    else return ASTER_BASE64_INVALID;
    if (s->padding) return ASTER_BASE64_INVALID;
    s->accumulator = (s->accumulator << 6) | digit;
    s->bits += 6;
    if (s->bits < 8) return ASTER_BASE64_PENDING;
    s->bits -= 8;
    return (int)((s->accumulator >> s->bits) & 255);
}

static inline bool aster_base64_finished(const AsterBase64Decoder *s)
{
    return s->bits != 6 && (!s->padding || s->padding == s->bits / 2);
}

/* The caller reserves four bytes per (possibly partial) group of three. */
static inline void aster_base64_encode(const uint8_t *bytes, size_t n, uint8_t *out)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    while (n) {
        size_t count = n < 3 ? n : 3;
        uint32_t value = (uint32_t)bytes[0] << 16;
        if (count > 1) value |= (uint32_t)bytes[1] << 8;
        if (count > 2) value |= bytes[2];
        *out++ = alphabet[value >> 18];
        *out++ = alphabet[(value >> 12) & 63];
        *out++ = count > 1 ? alphabet[(value >> 6) & 63] : '=';
        *out++ = count > 2 ? alphabet[value & 63] : '=';
        bytes += count;
        n -= count;
    }
}
#endif
