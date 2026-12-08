/* Aster | Unified Binary Wire Validation, SHA-256, PBTB Packer, ASBC & ASTB Core | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/pbt.h"
#include "aster/astbc.h"
#include "aster/astf.h"
#include "aster/slot_abi.h"
#include <string.h>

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

void pbt_sha256_init(PbtSha256Ctx *ctx)
{
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
    ctx->total_bytes = 0;
    ctx->block_len = 0;
}

void pbt_sha256_update(PbtSha256Ctx *ctx, const void *data, size_t len)
{
    if (!len || !data) return;
    const uint8_t *p = (const uint8_t *)data;
    ctx->total_bytes += (uint64_t)len;
    if (ctx->block_len > 0) {
        size_t take = 64u - ctx->block_len;
        if (take > len) take = len;
        memcpy(ctx->block + ctx->block_len, p, take);
        ctx->block_len += take;
        p += take;
        len -= take;
        if (ctx->block_len == 64u) {
            sha256_transform(ctx->state, ctx->block);
            ctx->block_len = 0;
        }
    }
    while (len >= 64u) {
        sha256_transform(ctx->state, p);
        p += 64u;
        len -= 64u;
    }
    if (len > 0) {
        memcpy(ctx->block, p, len);
        ctx->block_len = len;
    }
}

void pbt_sha256_final(PbtSha256Ctx *ctx, uint8_t out[32])
{
    uint8_t tail[128];
    memset(tail, 0, sizeof(tail));
    if (ctx->block_len) memcpy(tail, ctx->block, ctx->block_len);
    tail[ctx->block_len] = 0x80u;
    size_t total_blk = (ctx->block_len < 56u) ? 64u : 128u;
    uint64_t bits = ctx->total_bytes * 8u;
    for (int i = 0; i < 8; ++i)
        tail[total_blk - 1 - i] = (uint8_t)(bits >> (i * 8));
    sha256_transform(ctx->state, tail);
    if (total_blk == 128u) sha256_transform(ctx->state, tail + 64);
    for (int i = 0; i < 8; ++i) {
        out[i * 4 + 0] = (uint8_t)(ctx->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(ctx->state[i]);
    }
}

void pbt_sha256(const void *data, size_t len, uint8_t out[32])
{
    PbtSha256Ctx ctx;
    pbt_sha256_init(&ctx);
    pbt_sha256_update(&ctx, data, len);
    pbt_sha256_final(&ctx, out);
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

bool pbt_arch_from_name(const char *name, PbtArch *out)
{
    if (!name || !out) return false;
    if (strcmp(name, "portable") == 0 || strcmp(name, "none") == 0) { *out = PBT_ARCH_NONE; return true; }
    if (strcmp(name, "arm32") == 0 || strcmp(name, "armv7") == 0 || strcmp(name, "armhf") == 0) { *out = PBT_ARCH_ARM32; return true; }
    if (strcmp(name, "thumb2") == 0) { *out = PBT_ARCH_THUMB2; return true; }
    if (strcmp(name, "arm64") == 0 || strcmp(name, "aarch64") == 0) { *out = PBT_ARCH_ARM64; return true; }
    if (strcmp(name, "x86_64") == 0 || strcmp(name, "amd64") == 0 || strcmp(name, "x64") == 0) { *out = PBT_ARCH_X86_64; return true; }
    if (strcmp(name, "riscv64") == 0 || strcmp(name, "rv64") == 0) { *out = PBT_ARCH_RISCV64; return true; }
    if (strcmp(name, "riscv32") == 0 || strcmp(name, "rv32") == 0) { *out = PBT_ARCH_RISCV32; return true; }
    if (strcmp(name, "host") == 0) { *out = pbt_host_arch(); return true; }
    return false;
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

const PbtSectionEntry *pbt_find_section_arch_or_portable(const PbtSectionEntry *secs, uint16_t count,
                                                         PbtSectionKind kind, PbtArch arch)
{
    if (arch != PBT_ARCH_NONE) {
        for (uint16_t i = 0; i < count; ++i) {
            if (secs[i].kind == (uint16_t)kind && secs[i].arch == (uint16_t)arch)
                return &secs[i];
        }
    }
    for (uint16_t i = 0; i < count; ++i) {
        if (secs[i].kind == (uint16_t)kind && secs[i].arch == (uint16_t)PBT_ARCH_NONE)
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

static bool align_up_checked(size_t v, size_t a, size_t *out)
{
    if (v > SIZE_MAX - (a - 1u)) return false;
    *out = (v + a - 1u) & ~(a - 1u);
    return true;
}

bool pbt_bundle_size(const PbtBundleInput *inputs, uint32_t count, size_t *out_size)
{
    if (!out_size || (count && !inputs)) return false;
    size_t key_pool_size = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (!inputs[i].key || (inputs[i].payload_size && !inputs[i].payload)) return false;
        size_t klen = strlen(inputs[i].key) + 1u;
        if (klen > SIZE_MAX - key_pool_size) return false;
        key_pool_size += klen;
    }
    size_t entries_bytes = (size_t)count * sizeof(PbtBundleEntry);
    if (entries_bytes > SIZE_MAX - sizeof(PbtBundleHeader)) return false;
    size_t key_pool_off = sizeof(PbtBundleHeader) + entries_bytes;
    if (key_pool_size > SIZE_MAX - key_pool_off) return false;
    size_t cursor = 0;
    if (!align_up_checked(key_pool_off + key_pool_size, PBT_PAGE_ALIGN, &cursor)) return false;
    for (uint32_t i = 0; i < count; ++i) {
        if (inputs[i].payload_size > SIZE_MAX - cursor) return false;
        if (!align_up_checked(cursor + inputs[i].payload_size, PBT_PAGE_ALIGN, &cursor)) return false;
    }
    if (cursor > UINT32_MAX) return false;
    *out_size = cursor;
    return true;
}

bool pbt_bundle_write(const PbtBundleInput *inputs, uint32_t count,
                      uint64_t css_schema_hash, uint64_t js_abi_hash,
                      uint8_t *out_buf, size_t out_cap, size_t *out_size)
{
    size_t needed = 0;
    if (!pbt_bundle_size(inputs, count, &needed)) return false;
    if (out_size) *out_size = needed;
    if (!out_buf || out_cap < needed) return false;
    memset(out_buf, 0, needed);

    size_t key_pool_size = 0;
    for (uint32_t i = 0; i < count; ++i) key_pool_size += strlen(inputs[i].key) + 1u;
    size_t key_pool_off = sizeof(PbtBundleHeader) + (size_t)count * sizeof(PbtBundleEntry);
    size_t cursor = (key_pool_off + key_pool_size + PBT_PAGE_ALIGN - 1u) & ~(size_t)(PBT_PAGE_ALIGN - 1u);

    PbtBundleHeader h = {
        .magic = PBT_MAGIC_BUNDLE,
        .version = PBT_FORMAT_VER,
        .entry_count = count,
        .total_size = (uint32_t)needed,
        .css_schema_hash = css_schema_hash,
        .js_abi_hash = js_abi_hash,
        .key_pool_offset = (uint32_t)key_pool_off,
        .key_pool_size = (uint32_t)key_pool_size
    };
    memcpy(out_buf, &h, sizeof(h));

    size_t kcur = 0;
    PbtBundleEntry *entries = (PbtBundleEntry *)(out_buf + sizeof(h));
    for (uint32_t i = 0; i < count; ++i) {
        size_t klen = strlen(inputs[i].key);
        entries[i] = (PbtBundleEntry){
            .kind = (uint16_t)inputs[i].kind,
            .arch_mask = inputs[i].arch_mask,
            .key_hash = pbt_fnv1a64(inputs[i].key, klen),
            .key_offset = (uint32_t)kcur,
            .key_len = (uint32_t)klen,
            .payload_offset = (uint32_t)cursor,
            .payload_size = inputs[i].payload_size
        };
        memcpy(entries[i].source_sha256, inputs[i].source_sha256, 32);
        memcpy(out_buf + key_pool_off + kcur, inputs[i].key, klen + 1u);
        kcur += klen + 1u;
        if (inputs[i].payload_size)
            memcpy(out_buf + cursor, inputs[i].payload, inputs[i].payload_size);
        cursor = (cursor + inputs[i].payload_size + PBT_PAGE_ALIGN - 1u) & ~(size_t)(PBT_PAGE_ALIGN - 1u);
    }
    return true;
}

/* ---- .astbc (ASBC v1) Verification & Encoding ---- */

static uint16_t read_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t read_u64_le(const uint8_t *p)
{
    return (uint64_t)read_u32_le(p) | ((uint64_t)read_u32_le(p + 4) << 32);
}

static void write_u32_le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v); p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void write_u64_le(uint8_t *p, uint64_t v)
{
    write_u32_le(p, (uint32_t)v);
    write_u32_le(p + 4, (uint32_t)(v >> 32));
}

static bool host_is_little_endian(void)
{
#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return false;
#else
    return true;
#endif
}

bool aster_astbc_parse(const uint8_t *buf, size_t len, AsterAstbcInfo *out)
{
    if (!buf || len < ASTER_ASTBC_HEADER_SIZE) return false;
    if (buf[0] != ASTER_ASTBC_MAGIC0 || buf[1] != ASTER_ASTBC_MAGIC1 ||
        buf[2] != ASTER_ASTBC_MAGIC2 || buf[3] != ASTER_ASTBC_MAGIC3)
        return false;
    uint32_t ver = read_u32_le(buf + 4);
    uint32_t flags = read_u32_le(buf + 8);
    uint32_t payload_sz = read_u32_le(buf + 12);
    uint64_t source_sz = read_u64_le(buf + 16);
    if (ver != ASTER_ASTBC_VERSION) return false;
    if (((flags & ASTER_ASTBC_FLAG_LITTLE_ENDIAN) != 0) != host_is_little_endian()) return false;
    if (memcmp(buf + 56, ASTER_ASTBC_QJS_VERSION, 8) != 0) return false;
    if (payload_sz == 0 || (uint64_t)payload_sz + ASTER_ASTBC_HEADER_SIZE != (uint64_t)len)
        return false;
    if (out) {
        out->version = ver;
        out->flags = flags;
        out->profile = (flags >> 1) & 0x7u;
        out->payload_size = payload_sz;
        out->source_size = source_sz;
        memcpy(out->source_sha256, buf + 24, 32);
        memcpy(out->qjs_version, buf + 56, 8);
        out->qjs_version[8] = '\0';
        out->payload = buf + ASTER_ASTBC_HEADER_SIZE;
    }
    return true;
}

bool aster_astbc_verify(const uint8_t *buf, size_t len,
                        const uint8_t *source, size_t source_len,
                        AsterAstbcInfo *out)
{
    AsterAstbcInfo info;
    if (!aster_astbc_parse(buf, len, &info)) return false;
    if (!source && source_len) return false;
    if (info.source_size != (uint64_t)source_len) return false;
    uint8_t digest[32];
    pbt_sha256(source, source_len, digest);
    if (memcmp(digest, info.source_sha256, 32) != 0) return false;
    if (out) *out = info;
    return true;
}

bool aster_astbc_encode_header(uint8_t out_hdr[ASTER_ASTBC_HEADER_SIZE],
                               AsterAstbcProfile profile, uint32_t payload_size,
                               const uint8_t *source, size_t source_len)
{
    if (!out_hdr || !payload_size || (!source && source_len)) return false;
    memset(out_hdr, 0, ASTER_ASTBC_HEADER_SIZE);
    out_hdr[0] = ASTER_ASTBC_MAGIC0;
    out_hdr[1] = ASTER_ASTBC_MAGIC1;
    out_hdr[2] = ASTER_ASTBC_MAGIC2;
    out_hdr[3] = ASTER_ASTBC_MAGIC3;
    write_u32_le(out_hdr + 4, ASTER_ASTBC_VERSION);
    uint32_t flags = (host_is_little_endian() ? ASTER_ASTBC_FLAG_LITTLE_ENDIAN : 0u) |
                     (((uint32_t)profile & 0x7u) << 1);
    write_u32_le(out_hdr + 8, flags);
    write_u32_le(out_hdr + 12, payload_size);
    write_u64_le(out_hdr + 16, (uint64_t)source_len);
    pbt_sha256(source, source_len, out_hdr + 24);
    memcpy(out_hdr + 56, ASTER_ASTBC_QJS_VERSION, 8);
    return true;
}

/* ---- .astb (Kernel SLOT ABI v1) Structural Validator ---- */

bool aster_slot_astb_validate(const uint8_t *buf, size_t len, AsterSlotAstbInfo *out)
{
    if (!buf || len < ASTER_SLOT_ASTB_HEADER_SIZE) return false;
    if (buf[0] != ASTER_SLOT_ASTB_MAGIC0 || buf[1] != ASTER_SLOT_ASTB_MAGIC1 ||
        buf[2] != ASTER_SLOT_ASTB_MAGIC2 || buf[3] != ASTER_SLOT_ASTB_MAGIC3)
        return false;
    uint16_t ver = read_u16_le(buf + 4);
    uint16_t flags = read_u16_le(buf + 6);
    uint16_t node_count = read_u16_le(buf + 8);
    uint16_t slot_count = read_u16_le(buf + 10);
    uint16_t str_count = read_u16_le(buf + 12);
    uint32_t str_bytes = read_u32_le(buf + 14);
    if (ver != ASTER_SLOT_ABI_VERSION) return false;

    size_t pos = ASTER_SLOT_ASTB_HEADER_SIZE;
    size_t offs_bytes = ((size_t)str_count + 1u) * 4u;
    if (offs_bytes > len - pos) return false;
    uint32_t prev_off = 0;
    for (size_t i = 0; i <= str_count; ++i) {
        uint32_t off = read_u32_le(buf + pos + i * 4u);
        if (i == 0 && off != 0) return false;
        if (off < prev_off || off > str_bytes) return false;
        prev_off = off;
    }
    if (prev_off != str_bytes) return false;
    pos += offs_bytes;
    if (str_bytes > len - pos) return false;
    pos += str_bytes;

    for (uint16_t i = 0; i < node_count; ++i) {
        if (ASTER_SLOT_ASTB_NODE_HDR_SIZE > len - pos) return false;
        uint8_t kind = buf[pos];
        uint8_t attr_count = buf[pos + 1];
        uint16_t parent_idx = read_u16_le(buf + pos + 2);
        uint16_t name_str = read_u16_le(buf + pos + 4);
        uint16_t class_str = read_u16_le(buf + pos + 6);
        if (kind > ASTER_SLOT_NODE_COMMENT) return false;
        if (parent_idx != ASTER_SLOT_ASTB_NO_PARENT && parent_idx >= i) return false;
        if (name_str >= str_count) return false;
        if (class_str != ASTER_SLOT_ASTB_NO_STR && class_str >= str_count) return false;
        pos += ASTER_SLOT_ASTB_NODE_HDR_SIZE;
        size_t attrs_bytes = (size_t)attr_count * 4u;
        if (attrs_bytes > len - pos) return false;
        for (uint8_t a = 0; a < attr_count; ++a) {
            uint16_t an = read_u16_le(buf + pos + a * 4u);
            uint16_t av = read_u16_le(buf + pos + a * 4u + 2u);
            if (an >= str_count || av >= str_count) return false;
        }
        pos += attrs_bytes;
    }

    size_t slot_map_bytes = (size_t)slot_count * 2u;
    if (slot_map_bytes > len - pos) return false;
    for (uint16_t s = 0; s < slot_count; ++s) {
        uint16_t nidx = read_u16_le(buf + pos + s * 2u);
        if (nidx >= node_count) return false;
    }
    pos += slot_map_bytes;
    if (pos != len) return false;

    if (out) {
        out->version = ver;
        out->flags = flags;
        out->node_count = node_count;
        out->slot_count = slot_count;
        out->str_count = str_count;
        out->str_bytes = str_bytes;
        out->total_size = (uint32_t)pos;
    }
    return true;
}

bool aster_astf_validate_bytes(const uint8_t *data, size_t size)
{
    if (!data || size < sizeof(AstfHeader)) return false;
    if (((uintptr_t)data & 3u) != 0) return false;
    const AstfHeader *h = (const AstfHeader *)data;
    if (h->magic != ASTF_MAGIC || h->version != ASTF_VERSION) return false;
    if (!h->face_count || h->total_bytes > size || h->total_bytes < sizeof(AstfHeader)) return false;
    if (!h->units_per_em) return false;

    size_t payload_end = h->total_bytes;
    if ((h->flags & ASTF_FLAG_HAS_SHA256) != 0) {
        if (payload_end < sizeof(AstfHeader) + ASTF_SHA256_SIZE) return false;
        payload_end -= ASTF_SHA256_SIZE;
    }

    size_t map_len = (size_t)h->max_glyph_id + 1u;
    if (h->glyph_map_off < sizeof(AstfHeader) || h->glyph_map_off > payload_end ||
        map_len > payload_end - h->glyph_map_off)
        return false;

    if ((h->faces_off & 3u) != 0 || h->faces_off < sizeof(AstfHeader) || h->faces_off > payload_end)
        return false;
    size_t faces_bytes = (size_t)h->face_count * sizeof(AstfFace);
    if (faces_bytes > payload_end - h->faces_off) return false;

    const AstfFace *faces = (const AstfFace *)(data + h->faces_off);
    for (uint16_t i = 0; i < h->face_count; ++i) {
        const AstfFace *f = &faces[i];
        if (i > 0) {
            const AstfFace *prev = &faces[i - 1u];
            if (prev->size_26_6 > f->size_26_6 ||
                (prev->size_26_6 == f->size_26_6 && prev->bold >= f->bold))
                return false;
        }
        for (unsigned c = 0; c < ASTF_ASCII_COUNT; ++c) {
            const AstfGlyph *g = &f->glyphs[c];
            if (g->width && g->height) {
                size_t stride = ((size_t)g->width + 3u) & ~(size_t)3u;
                size_t bytes = stride * (size_t)g->height;
                if (!g->bitmap_off || (g->bitmap_off & 3u) != 0 ||
                    g->bitmap_off > payload_end || bytes > payload_end - g->bitmap_off)
                    return false;
            }
        }
    }
    return true;
}
