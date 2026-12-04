/* Aster | PBT Container Validation, SHA-256 & Single-File Bundle Packer | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_PBT_BUNDLE_H
#define ASTER_PBT_BUNDLE_H

#include "pbt_format.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    PbtBundleEntryKind kind;
    uint32_t arch_mask;
    const char *key;
    uint8_t source_sha256[32];
    const uint8_t *payload;
    uint32_t payload_size;
} PbtBundleInput;

/* Builds a 4 KB page-aligned PBTB bundle containing CSSB and/or JSB entries.
 * Caller frees *out_buf with free(). Returns true on success. */
bool pbt_bundle_build(const PbtBundleInput *inputs, uint32_t count,
                      uint64_t css_schema_hash, uint64_t js_abi_hash,
                      uint8_t **out_buf, size_t *out_size);

/* Generic helper to write a buffer to disk. */
bool pbt_write_file(const char *path, const uint8_t *data, size_t size);
uint8_t *pbt_read_file(const char *path, size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_PBT_BUNDLE_H */
