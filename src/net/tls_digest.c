/* Aster | Digest provider using the configured TLS algorithms | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../core/digest.h"
#define MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS
#include "mbedtls/private/sha256.h"
#include "mbedtls/private/sha512.h"

bool aster_digest(unsigned digest_bytes, const unsigned char *data, size_t size, unsigned char out[64])
{
    switch (digest_bytes) {
    case 32: return mbedtls_sha256(data, size, out, 0) == 0;
    case 48: return mbedtls_sha512(data, size, out, 1) == 0;
    case 64: return mbedtls_sha512(data, size, out, 0) == 0;
    default: return false;
    }
}
