/* Aster | PBT (Prebuilt Binary Turbo) Public C11 Wire Format & Validation ABI | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_PBT_H
#define ASTER_PBT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PBT_MAGIC_CSSB   UINT32_C(0x42535343) /* "CSSB" */
#define PBT_MAGIC_JSB    UINT32_C(0x0042534A) /* "JSB\0" */
#define PBT_MAGIC_BUNDLE UINT32_C(0x42544250) /* "PBTB" */
#define PBT_FORMAT_VER   UINT16_C(1)
#define PBT_PAGE_ALIGN   UINT32_C(4096)

typedef enum {
    PBT_ARCH_NONE    = 0,
    PBT_ARCH_ARM32   = 1,
    PBT_ARCH_THUMB2  = 2,
    PBT_ARCH_ARM64   = 3,
    PBT_ARCH_X86_64  = 4,
    PBT_ARCH_RISCV64 = 5,
    PBT_ARCH_RISCV32 = 6
} PbtArch;

static inline PbtArch pbt_host_arch(void)
{
#if defined(__aarch64__) || defined(_M_ARM64)
    return PBT_ARCH_ARM64;
#elif defined(__arm__) || defined(_M_ARM)
#if defined(__thumb2__)
    return PBT_ARCH_THUMB2;
#else
    return PBT_ARCH_ARM32;
#endif
#elif defined(__x86_64__) || defined(_M_X64)
    return PBT_ARCH_X86_64;
#elif defined(__riscv) && (__riscv_xlen == 64)
    return PBT_ARCH_RISCV64;
#elif defined(__riscv) && (__riscv_xlen == 32)
    return PBT_ARCH_RISCV32;
#else
    return PBT_ARCH_NONE;
#endif
}

static inline const char *pbt_arch_name(PbtArch arch)
{
    switch (arch) {
    case PBT_ARCH_NONE:    return "portable";
    case PBT_ARCH_ARM32:   return "arm32";
    case PBT_ARCH_THUMB2:  return "thumb2";
    case PBT_ARCH_ARM64:   return "arm64";
    case PBT_ARCH_X86_64:  return "x86_64";
    case PBT_ARCH_RISCV64: return "riscv64";
    case PBT_ARCH_RISCV32: return "riscv32";
    default:               return "unknown";
    }
}

typedef enum {
    PBT_SEC_CSS_STRINGS      = 0x0101,
    PBT_SEC_CSS_SELECTORS    = 0x0102,
    PBT_SEC_CSS_RULES        = 0x0103,
    PBT_SEC_CSS_INVALIDATION = 0x0104,
    PBT_SEC_CSS_CONDITIONS   = 0x0105,
    PBT_SEC_CSS_DECL_STATIC  = 0x0106,
    PBT_SEC_CSS_DECL_DYNAMIC = 0x0107,
    PBT_SEC_CSS_ATRULES      = 0x0108,
    PBT_SEC_CSS_SHEET        = 0x0109,

    PBT_SEC_JS_ATOMS         = 0x0201,
    PBT_SEC_JS_BC            = 0x0202,
    PBT_SEC_JS_FUNC_DIR      = 0x0203,
    PBT_SEC_JS_HINTS         = 0x0204,
    PBT_SEC_JS_NATV          = 0x0210,

    PBT_SEC_SIG_ED25519      = 0x0F01
} PbtSectionKind;

typedef struct {
    uint16_t kind;      /* PbtSectionKind */
    uint16_t arch;      /* PbtArch (0 for portable) */
    uint32_t flags;
    uint32_t offset;    /* Byte offset from start of CSSB/JSB image */
    uint32_t size;      /* Byte length */
    uint32_t count;     /* Element count (section-specific) */
    uint32_t reserved;
} PbtSectionEntry;

/* ---- CSSB (1-to-1 Compiled Stylesheet Binary) ---- */

typedef struct {
    uint32_t magic;            /* PBT_MAGIC_CSSB */
    uint16_t version;          /* PBT_FORMAT_VER */
    uint16_t section_count;
    uint32_t flags;
    uint32_t total_size;
    uint64_t schema_hash;      /* Aster CSS property/value schema hash */
    uint8_t  source_sha256[32];
    uint32_t rule_count;
    uint32_t static_decl_count;
    uint32_t dynamic_decl_count;
    uint32_t reserved;
} PbtCssbHeader;

typedef enum {
    PBT_CSS_VAL_KEYWORD   = 1, /* u32[0] = keyword ordinal */
    PBT_CSS_VAL_PX        = 2, /* f32[0] = pixels */
    PBT_CSS_VAL_NUMBER    = 3, /* f32[0] = unitless number */
    PBT_CSS_VAL_PERCENT   = 4, /* f32[0] = percent (0..100) */
    PBT_CSS_VAL_COLOR     = 5, /* u32[0] = packed RGBA8 */
    PBT_CSS_VAL_PAIR_PX   = 6, /* f32[0], f32[1] = x, y px (e.g. border-radius) */
    PBT_CSS_VAL_SPECIAL   = 7  /* inherit/initial/unset/revert/revert-layer */
} PbtCssStaticKind;

typedef struct {
    uint16_t property;   /* CssProperty longhand ordinal */
    uint8_t  val_kind;   /* PbtCssStaticKind */
    uint8_t  flags;      /* bit 0: important */
    union {
        uint32_t u32[2];
        float    f32[2];
    } v;
} PbtCssStaticDecl;      /* 12 bytes fixed */

typedef struct {
    uint16_t property;   /* CssProperty (or CSS_CUSTOM_PROPERTY) */
    uint8_t  flags;      /* bit 0: important, bit 1: custom */
    uint8_t  reserved;
    uint32_t name_off;   /* Custom property name offset in SEC_CSS_STRINGS */
    uint32_t name_len;
    uint32_t val_off;    /* Raw value slice offset in SEC_CSS_STRINGS */
    uint32_t val_len;
} PbtCssDynamicDecl;     /* 20 bytes fixed */

typedef struct {
    uint32_t sel_off;    /* Selector text/IR offset in SEC_CSS_STRINGS / SELECTORS */
    uint32_t sel_len;
    uint32_t static_begin;
    uint16_t static_count;
    uint16_t dynamic_count;
    uint32_t dynamic_begin;
    uint32_t specificity;
    uint32_t condition_id; /* 0 = unconditional */
} PbtCssRuleRec;         /* 28 bytes fixed */

/* ---- JSB (1-to-1 JS Accelerated Binary) ---- */

enum {
    PBT_JS_FLAG_MODULE     = 1u << 0,
    PBT_JS_FLAG_STRICT     = 1u << 1,
    PBT_JS_FLAG_HAS_NATV   = 1u << 2,
    PBT_JS_FLAG_SIGNED     = 1u << 3
};

typedef struct {
    uint32_t magic;            /* PBT_MAGIC_JSB */
    uint16_t version;          /* PBT_FORMAT_VER */
    uint16_t section_count;
    uint32_t flags;
    uint32_t total_size;
    uint64_t js_abi_hash;      /* QuickJS bytecode + AbiTable schema hash */
    uint8_t  source_sha256[32];
    uint32_t func_count;
    uint32_t arch_mask;        /* Bitmask of (1u << PbtArch) present */
    uint32_t entry_func_id;
    uint32_t reserved;
} PbtJsbHeader;

typedef enum {
    PBT_FN_TIER_NATIVE   = 1, /* All opcodes native or single-op AbiTable helper */
    PBT_FN_TIER_FALLBACK = 2  /* Runs on portable BC interpreter (eval/with/async/etc.) */
} PbtFuncTier;

typedef struct {
    uint32_t func_id;
    uint32_t bc_offset;        /* Byte offset in SEC_JS_BC */
    uint32_t bc_len;
    uint32_t natv_offset;      /* Byte offset in SEC_JS_NATV (0 if fallback) */
    uint32_t natv_len;
    uint16_t arg_count;
    uint16_t var_count;
    uint16_t stack_size;
    uint8_t  tier;             /* PbtFuncTier */
    uint8_t  flags;            /* bit0: has_eval, bit1: is_generator, bit2: is_async, bit3: has_try */
} PbtJsFuncEntry;

/* ---- PBTB (Single-File Bundle Aggregating CSSB + JSB) ---- */

typedef enum {
    PBT_ENTRY_CSSB = 1,
    PBT_ENTRY_JSB  = 2
} PbtBundleEntryKind;

typedef struct {
    uint32_t magic;            /* PBT_MAGIC_BUNDLE */
    uint16_t version;          /* PBT_FORMAT_VER */
    uint16_t flags;
    uint32_t entry_count;
    uint32_t total_size;
    uint64_t css_schema_hash;
    uint64_t js_abi_hash;
    uint32_t key_pool_offset;
    uint32_t key_pool_size;
    uint32_t sig_offset;
    uint32_t sig_size;
    uint32_t reserved[2];
} PbtBundleHeader;

typedef struct {
    uint16_t kind;             /* PbtBundleEntryKind */
    uint16_t reserved;
    uint32_t arch_mask;
    uint64_t key_hash;         /* FNV-1a 64-bit of key string */
    uint8_t  source_sha256[32];
    uint32_t key_offset;       /* Relative to key_pool_offset */
    uint32_t key_len;
    uint32_t payload_offset;   /* 4096-byte aligned from bundle start */
    uint32_t payload_size;
} PbtBundleEntry;

typedef struct {
    PbtBundleEntryKind kind;
    const char        *key;
    uint32_t           arch_mask;
    uint8_t            source_sha256[32];
    const uint8_t     *payload;
    uint32_t           payload_size;
} PbtBundleInput;

/* OS-backed read-only mapping (mmap when backed by a local file, or single owned buffer). */
typedef struct PbtMappedFile {
    int            fd;       /* >= 0 if file-backed (usable for direct PROT_EXEC mmap of NATV) */
    const uint8_t *base;
    size_t         size;
    void          *handle;   /* Optional platform unmap token. */
    bool           is_mmap;
} PbtMappedFile;

/* Streaming SHA-256 state for chunked verification (e.g. .astf source TTF hashing). */
typedef struct {
    uint32_t state[8];
    uint64_t total_bytes;
    uint8_t  block[64];
    size_t   block_len;
} PbtSha256Ctx;

void     pbt_sha256_init(PbtSha256Ctx *ctx);
void     pbt_sha256_update(PbtSha256Ctx *ctx, const void *data, size_t len);
void     pbt_sha256_final(PbtSha256Ctx *ctx, uint8_t out[32]);
void     pbt_sha256(const void *data, size_t len, uint8_t out[32]);
uint64_t pbt_fnv1a64(const void *data, size_t len);

/* Architecture name parsing ("portable"|"none"|"arm32"|"thumb2"|"arm64"|"x86_64"|"riscv64"|"riscv32"). */
bool     pbt_arch_from_name(const char *name, PbtArch *out);

/* Container validation, section lookup, and two-phase allocator-free bundle packing. */
bool     pbt_validate_cssb(const uint8_t *buf, size_t len, uint64_t expected_schema);
bool     pbt_validate_jsb(const uint8_t *buf, size_t len, uint64_t expected_abi);
bool     pbt_validate_bundle(const uint8_t *buf, size_t len);
const PbtSectionEntry *pbt_find_section(const PbtSectionEntry *secs, uint16_t count,
                                        PbtSectionKind kind, PbtArch arch);
const PbtSectionEntry *pbt_find_section_arch_or_portable(const PbtSectionEntry *secs, uint16_t count,
                                                         PbtSectionKind kind, PbtArch arch);
const PbtBundleEntry  *pbt_bundle_find(const uint8_t *bundle, size_t len,
                                       const char *key, const uint8_t *source_sha256);
bool     pbt_bundle_size(const PbtBundleInput *inputs, uint32_t count, size_t *out_size);
bool     pbt_bundle_write(const PbtBundleInput *inputs, uint32_t count,
                          uint64_t css_schema_hash, uint64_t js_abi_hash,
                          uint8_t *out_buf, size_t out_cap, size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_PBT_H */
