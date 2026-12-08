/* Aster | Precompiled Classic Script Bytecode (.astbc / ASBC v1) Public ABI | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_ASTBC_H
#define ASTER_ASTBC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 64-byte little-endian header preceding raw QuickJS JS_WriteObject bytecode:
 *   0..3   : magic[4]       = "ASBC"
 *   4..7   : u32 version    = ASTER_ASTBC_VERSION (1)
 *   8..11  : u32 flags      = bit0: little-endian, bits[3:1]: profile (1=LINES, 2=FULL, 3=NONE)
 *   12..15 : u32 payload_sz = byte length of QuickJS bytecode immediately following header
 *   16..23 : u64 source_sz  = original un-optimized JS source byte length
 *   24..55 : u8  sha256[32] = SHA-256 digest of original JS source bytes
 *   56..63 : char qjs_ver[8]= QuickJS bytecode format build stamp (ASTER_ASTBC_QJS_VERSION)
 */
#define ASTER_ASTBC_MAGIC0             'A'
#define ASTER_ASTBC_MAGIC1             'S'
#define ASTER_ASTBC_MAGIC2             'B'
#define ASTER_ASTBC_MAGIC3             'C'
#define ASTER_ASTBC_VERSION            UINT32_C(1)
#define ASTER_ASTBC_HEADER_SIZE        64u
#define ASTER_ASTBC_FLAG_LITTLE_ENDIAN UINT32_C(1)
#define ASTER_ASTBC_QJS_VERSION        "20260604"

typedef enum AsterAstbcProfile {
    ASTER_ASTBC_PROFILE_LINES = 1,
    ASTER_ASTBC_PROFILE_FULL  = 2,
    ASTER_ASTBC_PROFILE_NONE  = 3
} AsterAstbcProfile;

typedef struct AsterAstbcInfo {
    uint32_t       version;
    uint32_t       flags;
    uint32_t       profile;
    uint32_t       payload_size;
    uint64_t       source_size;
    uint8_t        source_sha256[32];
    char           qjs_version[9];
    const uint8_t *payload;
} AsterAstbcInfo;

/* Parse and validate structural framing, endianness, and QuickJS version stamp. */
bool aster_astbc_parse(const uint8_t *buf, size_t len, AsterAstbcInfo *out);

/* Full trust-boundary check: aster_astbc_parse() + exact source length & SHA-256 match. */
bool aster_astbc_verify(const uint8_t *buf, size_t len,
                        const uint8_t *source, size_t source_len,
                        AsterAstbcInfo *out);

/* Encode a 64-byte ASBC v1 header for a precompiled payload and its original JS source. */
bool aster_astbc_encode_header(uint8_t out_hdr[ASTER_ASTBC_HEADER_SIZE],
                               AsterAstbcProfile profile, uint32_t payload_size,
                               const uint8_t *source, size_t source_len);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_ASTBC_H */
