/* Aster | PBT Container Validation & SHA-256 Core | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "pbt_format.h"
#include <stdlib.h>
#include <string.h>
#if defined(__APPLE__) || defined(__linux__) || defined(__unix__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static uint32_t rotr32(uint32_t x, unsigned n) { return (x >> n) | (x << (32u - n)); }

static void sha256_transform(uint32_t st[8], const uint8_t blk[64])
{
    static const uint32_t k[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = st[0], b = st[1], c = st[2], d = st[3], e = st[4], f = st[5], g = st[6], h = st[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d;
    st[4] += e; st[5] += f; st[6] += g; st[7] += h;
}

void pbt_sha256(const void *data, size_t len, uint8_t out[32])
{
    uint32_t st[8] = {
        0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
        0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u
    };
    const uint8_t *p = (const uint8_t *)data;
    size_t rem = len;
    while (rem >= 64) { sha256_transform(st, p); p += 64; rem -= 64; }
    uint8_t tail[128];
    memset(tail, 0, sizeof(tail));
    if (rem) memcpy(tail, p, rem);
    tail[rem] = 0x80u;
    size_t total_blk = (rem < 56) ? 64 : 128;
    uint64_t bits = (uint64_t)len * 8u;
    for (int i = 0; i < 8; ++i)
        tail[total_blk - 1 - i] = (uint8_t)(bits >> (i * 8));
    sha256_transform(st, tail);
    if (total_blk == 128) sha256_transform(st, tail + 64);
    for (int i = 0; i < 8; ++i) {
        out[i * 4 + 0] = (uint8_t)(st[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(st[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(st[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(st[i]);
    }
}

uint64_t pbt_fnv1a64(const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < len; ++i) {
        h ^= p[i];
        h *= UINT64_C(1099511628211);
    }
    return h;
}

static bool validate_sections(const PbtSectionEntry *secs, uint16_t count, size_t header_end, size_t total)
{
    for (uint16_t i = 0; i < count; ++i) {
        if (secs[i].offset < header_end || secs[i].offset > total) return false;
        if (secs[i].size > total - secs[i].offset) return false;
        if (secs[i].kind == PBT_SEC_JS_NATV && (secs[i].offset & (PBT_PAGE_ALIGN - 1u)) != 0)
            return false;
    }
    return true;
}

bool pbt_validate_cssb(const uint8_t *buf, size_t len, uint64_t expected_schema)
{
    if (!buf || len < sizeof(PbtCssbHeader)) return false;
    PbtCssbHeader h;
    memcpy(&h, buf, sizeof(h));
    if (h.magic != PBT_MAGIC_CSSB || h.version != PBT_FORMAT_VER) return false;
    if (expected_schema && h.schema_hash != expected_schema) return false;
    if (h.total_size != len) return false;
    size_t dir_bytes = (size_t)h.section_count * sizeof(PbtSectionEntry);
    if (sizeof(h) + dir_bytes > len) return false;
    const PbtSectionEntry *secs = (const PbtSectionEntry *)(buf + sizeof(h));
    return validate_sections(secs, h.section_count, sizeof(h) + dir_bytes, len);
}

bool pbt_validate_jsb(const uint8_t *buf, size_t len, uint64_t expected_abi)
{
    if (!buf || len < sizeof(PbtJsbHeader)) return false;
    PbtJsbHeader h;
    memcpy(&h, buf, sizeof(h));
    if (h.magic != PBT_MAGIC_JSB || h.version != PBT_FORMAT_VER) return false;
    if (expected_abi && h.js_abi_hash != expected_abi) return false;
    if (h.total_size != len) return false;
    size_t dir_bytes = (size_t)h.section_count * sizeof(PbtSectionEntry);
    if (sizeof(h) + dir_bytes > len) return false;
    const PbtSectionEntry *secs = (const PbtSectionEntry *)(buf + sizeof(h));
    return validate_sections(secs, h.section_count, sizeof(h) + dir_bytes, len);
}

bool pbt_validate_bundle(const uint8_t *buf, size_t len)
{
    if (!buf || len < sizeof(PbtBundleHeader)) return false;
    PbtBundleHeader h;
    memcpy(&h, buf, sizeof(h));
    if (h.magic != PBT_MAGIC_BUNDLE || h.version != PBT_FORMAT_VER) return false;
    if (h.total_size != len) return false;
    size_t entries_end = sizeof(h) + (size_t)h.entry_count * sizeof(PbtBundleEntry);
    if (entries_end > len) return false;
    if (h.key_pool_offset < entries_end || h.key_pool_offset > len) return false;
    if (h.key_pool_size > len - h.key_pool_offset) return false;
    if (h.sig_size && (h.sig_offset > len || h.sig_size > len - h.sig_offset)) return false;
    const PbtBundleEntry *entries = (const PbtBundleEntry *)(buf + sizeof(h));
    for (uint32_t i = 0; i < h.entry_count; ++i) {
        if (entries[i].key_offset > h.key_pool_size ||
            entries[i].key_len > h.key_pool_size - entries[i].key_offset)
            return false;
        if ((entries[i].payload_offset & (PBT_PAGE_ALIGN - 1u)) != 0) return false;
        if (entries[i].payload_offset > len || entries[i].payload_size > len - entries[i].payload_offset)
            return false;
        const uint8_t *payload = buf + entries[i].payload_offset;
        if (entries[i].kind == PBT_ENTRY_CSSB) {
            if (!pbt_validate_cssb(payload, entries[i].payload_size, h.css_schema_hash)) return false;
        } else if (entries[i].kind == PBT_ENTRY_JSB) {
            if (!pbt_validate_jsb(payload, entries[i].payload_size, h.js_abi_hash)) return false;
        } else {
            return false;
        }
    }
    return true;
}

const PbtSectionEntry *pbt_find_section(const PbtSectionEntry *secs, uint16_t count,
                                        PbtSectionKind kind, PbtArch arch)
{
    for (uint16_t i = 0; i < count; ++i) {
        if (secs[i].kind == (uint16_t)kind && (arch == PBT_ARCH_NONE || secs[i].arch == (uint16_t)arch))
            return &secs[i];
    }
    return NULL;
}

const PbtBundleEntry *pbt_bundle_find(const uint8_t *bundle, size_t len,
                                      const char *key, const uint8_t *source_sha256)
{
    if (!bundle || len < sizeof(PbtBundleHeader)) return NULL;
    PbtBundleHeader h;
    memcpy(&h, bundle, sizeof(h));
    const PbtBundleEntry *entries = (const PbtBundleEntry *)(bundle + sizeof(h));
    size_t klen = key ? strlen(key) : 0;
    uint64_t khash = key ? pbt_fnv1a64(key, klen) : 0;
    for (uint32_t i = 0; i < h.entry_count; ++i) {
        if (key) {
            if (entries[i].key_hash != khash || entries[i].key_len != klen) continue;
            if (klen && memcmp(bundle + h.key_pool_offset + entries[i].key_offset, key, klen) != 0)
                continue;
        }
        if (source_sha256 && memcmp(entries[i].source_sha256, source_sha256, 32) != 0)
            continue;
        return &entries[i];
    }
    return NULL;
}

bool pbt_map_file(const char *path, PbtMappedFile *out)
{
    if (!out) return false;
    *out = (PbtMappedFile){ .fd = -1, .base = NULL, .size = 0, .is_mmap = false };
    if (!path || !*path) return false;
#if defined(__APPLE__) || defined(__linux__) || defined(__unix__)
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) {
        close(fd);
        return false;
    }
    size_t sz = (size_t)st.st_size;
    void *m = mmap(NULL, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    if (m == MAP_FAILED) {
        close(fd);
        return false;
    }
    out->fd = fd;
    out->base = (const uint8_t *)m;
    out->size = sz;
    out->is_mmap = true;
    return true;
#else
    (void)path;
    return false;
#endif
}

void pbt_unmap_file(PbtMappedFile *f)
{
    if (!f) return;
#if defined(__APPLE__) || defined(__linux__) || defined(__unix__)
    if (f->base && f->size) {
        if (f->is_mmap)
            munmap((void *)f->base, f->size);
        else
            free((void *)f->base);
    }
    if (f->fd >= 0) close(f->fd);
#else
    if (f->base && !f->is_mmap) free((void *)f->base);
#endif
    *f = (PbtMappedFile){ .fd = -1, .base = NULL, .size = 0, .is_mmap = false };
}
