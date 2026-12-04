/* Aster | Module response integrity verification | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../core/base64.h"
#if ASTER_MODULE_DIGEST
#include "../core/digest.h"
#endif

/* Return the digest length, excluding unrecognized algorithms from the set. */
static unsigned algorithm(AsterStringView token, AsterStringView *value)
{
    size_t end = 0;
    while (end < token.length && token.data[end] != '?') ++end;
    size_t split = 0;
    while (split < end && token.data[split] != '-') ++split;
    if (split != 6) return 0;
    size_t start = split < end ? split + 1 : end;
    *value = (AsterStringView){token.data + start, end - start};
    if (!memcmp(token.data, "sha256", 6)) return 32;
    if (!memcmp(token.data, "sha384", 6)) return 48;
    if (!memcmp(token.data, "sha512", 6)) return 64;
    return 0;
}

static bool next_token(AsterStringView text, size_t *cursor, AsterStringView *token)
{
    while (*cursor < text.length && html_space((unsigned char)text.data[*cursor])) ++*cursor;
    size_t start = *cursor;
    while (*cursor < text.length && !html_space((unsigned char)text.data[*cursor])) ++*cursor;
    *token = (AsterStringView){text.data + start, *cursor - start};
    return token->length != 0;
}

AsterStatus script_verify_integrity(AsterStringView metadata, const unsigned char *bytes, size_t size)
{
    AsterStringView token, value;
    unsigned strongest = 0;
    size_t cursor = 0;
    while (next_token(metadata, &cursor, &token)) {
        unsigned length = algorithm(token, &value);
        if (length > strongest) strongest = length;
    }
    if (!strongest) return ASTER_OK;
#if ASTER_MODULE_DIGEST
    uint8_t digest[64], encoded[88];
    if (!aster_digest(strongest, bytes, size, digest)) return ASTER_IO;
    size_t length = (strongest + 2) / 3 * 4;
    aster_base64_encode(digest, strongest, encoded);
    cursor = 0;
    while (next_token(metadata, &cursor, &token)) {
        if (algorithm(token, &value) == strongest && value.length == length &&
            !memcmp(value.data, encoded, length)) return ASTER_OK;
    }
    return ASTER_DENIED;
#else
    (void)bytes; (void)size;
    return ASTER_UNSUPPORTED;
#endif
}
