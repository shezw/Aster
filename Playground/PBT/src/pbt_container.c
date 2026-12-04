/* Aster | PBT Single-File Bundle Packer & File I/O Helpers | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "pbt_bundle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t align_up(size_t v, size_t a) { return (v + a - 1u) & ~(a - 1u); }

bool pbt_bundle_build(const PbtBundleInput *inputs, uint32_t count,
                      uint64_t css_schema_hash, uint64_t js_abi_hash,
                      uint8_t **out_buf, size_t *out_size)
{
    *out_buf = NULL;
    *out_size = 0;
    size_t key_pool_size = 0;
    for (uint32_t i = 0; i < count; ++i)
        key_pool_size += strlen(inputs[i].key) + 1;
    size_t key_pool_off = sizeof(PbtBundleHeader) + (size_t)count * sizeof(PbtBundleEntry);
    size_t cursor = align_up(key_pool_off + key_pool_size, PBT_PAGE_ALIGN);
    size_t *offsets = count ? calloc(count, sizeof(size_t)) : NULL;
    if (count && !offsets) return false;
    for (uint32_t i = 0; i < count; ++i) {
        offsets[i] = cursor;
        cursor = align_up(cursor + inputs[i].payload_size, PBT_PAGE_ALIGN);
    }
    uint8_t *buf = calloc(1, cursor);
    if (!buf) { free(offsets); return false; }

    PbtBundleHeader h = {
        .magic = PBT_MAGIC_BUNDLE,
        .version = PBT_FORMAT_VER,
        .entry_count = count,
        .total_size = (uint32_t)cursor,
        .css_schema_hash = css_schema_hash,
        .js_abi_hash = js_abi_hash,
        .key_pool_offset = (uint32_t)key_pool_off,
        .key_pool_size = (uint32_t)key_pool_size
    };
    memcpy(buf, &h, sizeof(h));

    size_t kcur = 0;
    PbtBundleEntry *entries = (PbtBundleEntry *)(buf + sizeof(h));
    for (uint32_t i = 0; i < count; ++i) {
        size_t klen = strlen(inputs[i].key);
        entries[i] = (PbtBundleEntry){
            .kind = (uint16_t)inputs[i].kind,
            .arch_mask = inputs[i].arch_mask,
            .key_hash = pbt_fnv1a64(inputs[i].key, klen),
            .key_offset = (uint32_t)kcur,
            .key_len = (uint32_t)klen,
            .payload_offset = (uint32_t)offsets[i],
            .payload_size = inputs[i].payload_size
        };
        memcpy(entries[i].source_sha256, inputs[i].source_sha256, 32);
        memcpy(buf + key_pool_off + kcur, inputs[i].key, klen + 1);
        kcur += klen + 1;
        if (inputs[i].payload_size)
            memcpy(buf + offsets[i], inputs[i].payload, inputs[i].payload_size);
    }
    free(offsets);
    *out_buf = buf;
    *out_size = cursor;
    return true;
}

bool pbt_write_file(const char *path, const uint8_t *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = !size || fwrite(data, 1, size, f) == size;
    return fclose(f) == 0 && ok;
}

uint8_t *pbt_read_file(const char *path, size_t *out_size)
{
    *out_size = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    uint8_t *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t n = sz ? fread(buf, 1, (size_t)sz, f) : 0;
    fclose(f);
    if (n != (size_t)sz) { free(buf); return NULL; }
    buf[n] = 0;
    *out_size = n;
    return buf;
}
