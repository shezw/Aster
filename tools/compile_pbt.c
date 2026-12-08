/* Aster | A S T E R | Offline PBT/JSB/Bundle Compiler & Binary Inspector | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/pbt.h"
#include "aster/astbc.h"
#include "aster/astf.h"
#include "aster/slot_abi.h"
#include "pbt_natv.h"
#include <quickjs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *read_file_all(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return NULL; }
    size_t got = sz ? fread(buf, 1, (size_t)sz, f) : 0;
    fclose(f);
    if (got != (size_t)sz) { free(buf); return NULL; }
    buf[got] = 0;
    if (out_len) *out_len = got;
    return buf;
}

static bool write_file_all(const char *path, const uint8_t *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = (len == 0 || fwrite(data, 1, len, f) == len);
    if (fclose(f) != 0) ok = false;
    return ok;
}

static void print_hex(const uint8_t *bytes, size_t len)
{
    for (size_t i = 0; i < len; ++i)
        printf("%02x", (unsigned)bytes[i]);
}

typedef union { max_align_t align; size_t size; } PbtToolMemBlk;
static size_t pbt_tool_usable(const void *ptr) { return ptr ? ((const PbtToolMemBlk *)ptr - 1)->size : 0; }
static void *pbt_tool_alloc(JSMallocState *m, size_t size)
{
    if (size > SIZE_MAX - sizeof(PbtToolMemBlk) || size > m->malloc_limit || m->malloc_size > m->malloc_limit - size)
        return NULL;
    PbtToolMemBlk *b = (PbtToolMemBlk *)malloc(sizeof(*b) + size);
    if (!b) return NULL;
    b->size = size;
    ++m->malloc_count;
    m->malloc_size += size;
    return b + 1;
}
static void pbt_tool_free(JSMallocState *m, void *ptr)
{
    if (!ptr) return;
    m->malloc_size -= pbt_tool_usable(ptr);
    --m->malloc_count;
    free((PbtToolMemBlk *)ptr - 1);
}
static void *pbt_tool_realloc(JSMallocState *m, void *ptr, size_t size)
{
    if (!size) { pbt_tool_free(m, ptr); return NULL; }
    void *next = pbt_tool_alloc(m, size);
    if (!next) return NULL;
    size_t old = pbt_tool_usable(ptr);
    if (old) memcpy(next, ptr, old < size ? old : size);
    pbt_tool_free(m, ptr);
    return next;
}
static JSRuntime *pbt_tool_new_runtime(void)
{
    static const JSMallocFunctions mf = { pbt_tool_alloc, pbt_tool_free, pbt_tool_realloc, pbt_tool_usable };
    return JS_NewRuntime2(&mf, NULL);
}

static const char *sec_kind_name(uint32_t kind)
{
    switch (kind) {
    case PBT_SEC_CSS_STRINGS:      return "CSS_STRINGS";
    case PBT_SEC_CSS_SELECTORS:    return "CSS_SELECTORS";
    case PBT_SEC_CSS_RULES:        return "CSS_RULES";
    case PBT_SEC_CSS_INVALIDATION: return "CSS_INVALIDATION";
    case PBT_SEC_CSS_CONDITIONS:   return "CSS_CONDITIONS";
    case PBT_SEC_CSS_DECL_STATIC:  return "CSS_DECL_STATIC";
    case PBT_SEC_CSS_DECL_DYNAMIC: return "CSS_DECL_DYNAMIC";
    case PBT_SEC_CSS_ATRULES:      return "CSS_ATRULES";
    case PBT_SEC_CSS_SHEET:        return "CSS_SHEET";
    case PBT_SEC_JS_ATOMS:         return "JS_ATOMS";
    case PBT_SEC_JS_BC:            return "JS_BC";
    case PBT_SEC_JS_FUNC_DIR:      return "JS_FUNC_DIR";
    case PBT_SEC_JS_HINTS:         return "JS_HINTS";
    case PBT_SEC_JS_NATV:          return "JS_NATV";
    case PBT_SEC_SIG_ED25519:      return "SIG_ED25519";
    default:                       return "UNKNOWN";
    }
}

static int cmd_compile_jsb(int argc, char **argv)
{
    const char *in_path = NULL;
    const char *out_path = NULL;
    const char *logical_name = NULL;
    const char *arch_name = "host";
    bool is_module = false;
    bool force_jit = false;

    for (int i = 0; i < argc; ++i) {
        if (strcmp(argv[i], "--in") == 0 && i + 1 < argc) in_path = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (strcmp(argv[i], "--name") == 0 && i + 1 < argc) logical_name = argv[++i];
        else if (strcmp(argv[i], "--arch") == 0 && i + 1 < argc) arch_name = argv[++i];
        else if (strcmp(argv[i], "--module") == 0) is_module = true;
        else if (strcmp(argv[i], "--force-jit") == 0) force_jit = true;
        else {
            fprintf(stderr, "aster-compile-pbt compile-jsb: unknown option '%s'\n", argv[i]);
            return 2;
        }
    }
    if (!in_path || !out_path) {
        fprintf(stderr, "usage: aster-compile-pbt compile-jsb --in <file.js> --out <file.jsb> "
                        "[--arch host|arm64|arm32|x86_64|riscv64|riscv32|none] [--name <logical>] "
                        "[--module] [--force-jit]\n");
        return 2;
    }

    PbtArch target = PBT_ARCH_NONE;
    if (strcmp(arch_name, "host") == 0) {
        target = pbt_host_arch();
    } else if (!pbt_arch_from_name(arch_name, &target)) {
        fprintf(stderr, "aster-compile-pbt: unsupported arch '%s'\n", arch_name);
        return 2;
    }

    size_t src_len = 0;
    uint8_t *src = read_file_all(in_path, &src_len);
    if (!src) {
        fprintf(stderr, "aster-compile-pbt: cannot read '%s'\n", in_path);
        return 1;
    }

    JSRuntime *rt = pbt_tool_new_runtime();
    JSContext *ctx = rt ? JS_NewContext(rt) : NULL;
    if (!ctx) {
        fprintf(stderr, "aster-compile-pbt: failed to initialize QuickJS\n");
        if (rt) JS_FreeRuntime(rt);
        free(src);
        return 1;
    }

    uint8_t *jsb = NULL;
    size_t jsb_len = 0;
    bool ok = pbt_script_build_jsb(ctx, (const char *)src, src_len,
                                   logical_name ? logical_name : in_path,
                                   is_module, target, force_jit,
                                   &jsb, &jsb_len);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    free(src);

    if (!ok || !jsb) {
        fprintf(stderr, "aster-compile-pbt: failed to compile JSB for '%s' (arch=%s)\n",
                in_path, pbt_arch_name(target));
        free(jsb);
        return 1;
    }

    if (!write_file_all(out_path, jsb, jsb_len)) {
        fprintf(stderr, "aster-compile-pbt: failed to write '%s'\n", out_path);
        free(jsb);
        return 1;
    }

    PbtJsbHeader h;
    memcpy(&h, jsb, sizeof(h));
    const PbtSectionEntry *secs = (const PbtSectionEntry *)(jsb + sizeof(h));
    const PbtSectionEntry *natv = pbt_find_section(secs, h.section_count, PBT_SEC_JS_NATV, target);
    printf("[compile-jsb] %s (%s): %zu B -> %zu B (natv=%u B, funcs=%u, abi=0x%016llx) => %s\n",
           logical_name ? logical_name : in_path,
           pbt_arch_name(target),
           src_len, jsb_len,
           natv ? natv->size : 0u,
           (unsigned)h.func_count,
           (unsigned long long)h.js_abi_hash,
           out_path);
    free(jsb);
    return 0;
}

typedef struct {
    PbtBundleInput input;
    char *key_owned;
    uint8_t *buf_owned;
} OwnedBundleItem;

static int cmd_bundle(int argc, char **argv)
{
    const char *out_path = NULL;
    OwnedBundleItem *items = NULL;
    uint32_t count = 0, cap = 0;
    uint64_t css_schema = 0;
    uint64_t js_abi = 0;
    int rc = 0;

    for (int i = 0; i < argc; ++i) {
        if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if ((strcmp(argv[i], "--cssb") == 0 || strcmp(argv[i], "--jsb") == 0) && i + 1 < argc) {
            PbtBundleEntryKind kind = (strcmp(argv[i], "--cssb") == 0) ? PBT_ENTRY_CSSB : PBT_ENTRY_JSB;
            const char *spec = argv[++i];
            const char *eq = strchr(spec, '=');
            const char *key = NULL;
            const char *path = NULL;
            char *key_copy = NULL;
            if (eq && eq > spec && eq[1] != '\0') {
                size_t klen = (size_t)(eq - spec);
                key_copy = (char *)malloc(klen + 1u);
                if (!key_copy) { rc = 1; break; }
                memcpy(key_copy, spec, klen);
                key_copy[klen] = '\0';
                key = key_copy;
                path = eq + 1;
            } else {
                path = spec;
                key_copy = (char *)malloc(strlen(path) + 1u);
                if (!key_copy) { rc = 1; break; }
                strcpy(key_copy, path);
                key = key_copy;
            }

            size_t flen = 0;
            uint8_t *fbuf = read_file_all(path, &flen);
            if (!fbuf || flen == 0 || flen > UINT32_MAX) {
                fprintf(stderr, "aster-compile-pbt bundle: cannot read '%s'\n", path);
                free(key_copy);
                free(fbuf);
                rc = 1;
                break;
            }

            uint8_t sha[32];
            uint16_t arch_mask = 0;
            if (kind == PBT_ENTRY_CSSB) {
                if (!pbt_validate_cssb(fbuf, flen, 0)) {
                    fprintf(stderr, "aster-compile-pbt bundle: invalid CSSB '%s'\n", path);
                    free(key_copy);
                    free(fbuf);
                    rc = 1;
                    break;
                }
                PbtCssbHeader ch;
                memcpy(&ch, fbuf, sizeof(ch));
                memcpy(sha, ch.source_sha256, 32);
                if (css_schema == 0) css_schema = ch.schema_hash;
                else if (ch.schema_hash != 0 && css_schema != ch.schema_hash) {
                    fprintf(stderr, "aster-compile-pbt bundle: mismatched CSS schema hash in '%s'\n", path);
                    free(key_copy);
                    free(fbuf);
                    rc = 1;
                    break;
                }
            } else {
                if (!pbt_validate_jsb(fbuf, flen, 0)) {
                    fprintf(stderr, "aster-compile-pbt bundle: invalid JSB '%s'\n", path);
                    free(key_copy);
                    free(fbuf);
                    rc = 1;
                    break;
                }
                PbtJsbHeader jh;
                memcpy(&jh, fbuf, sizeof(jh));
                memcpy(sha, jh.source_sha256, 32);
                if (js_abi == 0) js_abi = jh.js_abi_hash;
                else if (jh.js_abi_hash != 0 && js_abi != jh.js_abi_hash) {
                    fprintf(stderr, "aster-compile-pbt bundle: mismatched JS ABI hash in '%s'\n", path);
                    free(key_copy);
                    free(fbuf);
                    rc = 1;
                    break;
                }
                const PbtSectionEntry *secs = (const PbtSectionEntry *)(fbuf + sizeof(jh));
                for (uint32_t s = 0; s < jh.section_count; ++s) {
                    if (secs[s].kind == PBT_SEC_JS_NATV && secs[s].arch > 0 && secs[s].arch < 16u)
                        arch_mask |= (uint16_t)(1u << secs[s].arch);
                }
            }

            if (count == cap) {
                uint32_t ncap = cap ? cap * 2u : 8u;
                OwnedBundleItem *ni = (OwnedBundleItem *)realloc(items, (size_t)ncap * sizeof(*ni));
                if (!ni) { free(key_copy); free(fbuf); rc = 1; break; }
                items = ni;
                cap = ncap;
            }
            OwnedBundleItem *it = &items[count++];
            memset(it, 0, sizeof(*it));
            it->key_owned = key_copy;
            it->buf_owned = fbuf;
            it->input.kind = kind;
            it->input.arch_mask = arch_mask;
            it->input.key = key;
            memcpy(it->input.source_sha256, sha, 32);
            it->input.payload = fbuf;
            it->input.payload_size = (uint32_t)flen;
        } else {
            fprintf(stderr, "aster-compile-pbt bundle: unknown option '%s'\n", argv[i]);
            rc = 2;
            break;
        }
    }

    if (rc == 0 && (!out_path || count == 0)) {
        fprintf(stderr, "usage: aster-compile-pbt bundle --out <app.pbt> "
                        "[--cssb <key>=<file.cssb>]... [--jsb <key>=<file.jsb>]...\n");
        rc = 2;
    }

    if (rc == 0) {
        PbtBundleInput *inputs = (PbtBundleInput *)malloc((size_t)count * sizeof(*inputs));
        if (!inputs) {
            rc = 1;
        } else {
            for (uint32_t i = 0; i < count; ++i) inputs[i] = items[i].input;
            size_t total = 0;
            uint8_t *out_buf = NULL;
            if (!pbt_bundle_size(inputs, count, &total)) {
                fprintf(stderr, "aster-compile-pbt bundle: bundle size overflow\n");
                rc = 1;
            } else {
                out_buf = (uint8_t *)malloc(total);
                if (!out_buf || !pbt_bundle_write(inputs, count, css_schema, js_abi, out_buf, total, &total) ||
                    !pbt_validate_bundle(out_buf, total)) {
                    fprintf(stderr, "aster-compile-pbt bundle: failed to serialize/validate bundle\n");
                    rc = 1;
                } else if (!write_file_all(out_path, out_buf, total)) {
                    fprintf(stderr, "aster-compile-pbt bundle: failed to write '%s'\n", out_path);
                    rc = 1;
                } else {
                    printf("[bundle-pbt] %u entry(ies) -> %zu B (css_schema=0x%016llx, js_abi=0x%016llx) => %s\n",
                           (unsigned)count, total,
                           (unsigned long long)css_schema,
                           (unsigned long long)js_abi,
                           out_path);
                }
            }
            free(out_buf);
            free(inputs);
        }
    }

    for (uint32_t i = 0; i < count; ++i) {
        free(items[i].key_owned);
        free(items[i].buf_owned);
    }
    free(items);
    return rc;
}

static int inspect_pbtb(const uint8_t *buf, size_t len)
{
    bool valid = pbt_validate_bundle(buf, len);
    printf("format: PBTB (Aster Precompiled Binary Tree Bundle)\n");
    printf("size:   %zu bytes\n", len);
    printf("valid:  %s\n", valid ? "YES" : "NO");
    if (!valid) return 1;
    PbtBundleHeader h;
    memcpy(&h, buf, sizeof(h));
    printf("version:         %u\n", (unsigned)h.version);
    printf("entries:         %u\n", (unsigned)h.entry_count);
    printf("css_schema_hash: 0x%016llx\n", (unsigned long long)h.css_schema_hash);
    printf("js_abi_hash:     0x%016llx\n", (unsigned long long)h.js_abi_hash);
    const PbtBundleEntry *entries = (const PbtBundleEntry *)(buf + sizeof(h));
    for (uint32_t i = 0; i < h.entry_count; ++i) {
        const char *k = (const char *)(buf + h.key_pool_offset + entries[i].key_offset);
        printf("  [%u] kind=%s key=%.*s offset=%u size=%u arch_mask=0x%04x sha256=",
               (unsigned)i,
               entries[i].kind == PBT_ENTRY_CSSB ? "CSSB" :
               entries[i].kind == PBT_ENTRY_JSB ? "JSB" : "UNKNOWN",
               (int)entries[i].key_len, k,
               (unsigned)entries[i].payload_offset,
               (unsigned)entries[i].payload_size,
               (unsigned)entries[i].arch_mask);
        print_hex(entries[i].source_sha256, 8);
        printf("..\n");
    }
    return 0;
}

static int inspect_cssb(const uint8_t *buf, size_t len)
{
    bool valid = pbt_validate_cssb(buf, len, 0);
    printf("format: CSSB (Aster Precompiled CSS Binary)\n");
    printf("size:   %zu bytes\n", len);
    printf("valid:  %s\n", valid ? "YES" : "NO");
    if (!valid) return 1;
    PbtCssbHeader h;
    memcpy(&h, buf, sizeof(h));
    printf("version:     %u\n", (unsigned)h.version);
    printf("schema_hash: 0x%016llx\n", (unsigned long long)h.schema_hash);
    printf("sha256:      ");
    print_hex(h.source_sha256, 32);
    printf("\nsections:    %u\n", (unsigned)h.section_count);
    const PbtSectionEntry *secs = (const PbtSectionEntry *)(buf + sizeof(h));
    for (uint32_t i = 0; i < h.section_count; ++i) {
        printf("  [%u] %s arch=%s offset=%u size=%u count=%u\n",
               (unsigned)i, sec_kind_name(secs[i].kind), pbt_arch_name((PbtArch)secs[i].arch),
               (unsigned)secs[i].offset, (unsigned)secs[i].size, (unsigned)secs[i].count);
    }
    return 0;
}

static int inspect_jsb(const uint8_t *buf, size_t len)
{
    bool valid = pbt_validate_jsb(buf, len, 0);
    printf("format: JSB (Aster Precompiled JS + NATV Binary)\n");
    printf("size:   %zu bytes\n", len);
    printf("valid:  %s\n", valid ? "YES" : "NO");
    if (!valid) return 1;
    PbtJsbHeader h;
    memcpy(&h, buf, sizeof(h));
    printf("version:     %u\n", (unsigned)h.version);
    printf("func_count:  %u\n", (unsigned)h.func_count);
    printf("js_abi_hash: 0x%016llx\n", (unsigned long long)h.js_abi_hash);
    printf("sha256:      ");
    print_hex(h.source_sha256, 32);
    printf("\nsections:    %u\n", (unsigned)h.section_count);
    const PbtSectionEntry *secs = (const PbtSectionEntry *)(buf + sizeof(h));
    for (uint32_t i = 0; i < h.section_count; ++i) {
        printf("  [%u] %s arch=%s offset=%u size=%u count=%u\n",
               (unsigned)i, sec_kind_name(secs[i].kind), pbt_arch_name((PbtArch)secs[i].arch),
               (unsigned)secs[i].offset, (unsigned)secs[i].size, (unsigned)secs[i].count);
    }
    return 0;
}

static int inspect_astbc(const uint8_t *buf, size_t len)
{
    AsterAstbcInfo info;
    bool valid = aster_astbc_parse(buf, len, &info);
    printf("format: ASBC (.astbc QuickJS Bytecode Sidecar)\n");
    printf("size:   %zu bytes\n", len);
    printf("valid:  %s\n", valid ? "YES" : "NO");
    if (!valid) return 1;
    printf("version:     %u\n", (unsigned)info.version);
    printf("profile:     %u\n", (unsigned)info.profile);
    printf("qjs_version: %.8s\n", info.qjs_version);
    printf("source_size: %llu bytes\n", (unsigned long long)info.source_size);
    printf("payload:     %u bytes\n", (unsigned)info.payload_size);
    printf("sha256:      ");
    print_hex(info.source_sha256, 32);
    printf("\n");
    return 0;
}

static int inspect_astb(const uint8_t *buf, size_t len)
{
    AsterSlotAstbInfo info;
    bool valid = aster_slot_astb_validate(buf, len, &info);
    printf("format: ASTB (Kernel SLOT ABI v1 Binary Template)\n");
    printf("size:   %zu bytes\n", len);
    printf("valid:  %s\n", valid ? "YES" : "NO");
    if (!valid) return 1;
    printf("version:     %u\n", (unsigned)info.version);
    printf("flags:       0x%04x\n", (unsigned)info.flags);
    printf("node_count:  %u\n", (unsigned)info.node_count);
    printf("slot_count:  %u\n", (unsigned)info.slot_count);
    printf("str_count:   %u\n", (unsigned)info.str_count);
    printf("str_bytes:   %u bytes\n", (unsigned)info.str_bytes);
    return 0;
}

static int inspect_astf(const uint8_t *buf, size_t len)
{
    bool valid = aster_astf_validate_bytes(buf, len);
    printf("format: ASTF (.astf Static Bitmap Font)\n");
    printf("size:   %zu bytes\n", len);
    printf("valid:  %s\n", valid ? "YES" : "NO");
    if (!valid) return 1;
    const AstfHeader *h = (const AstfHeader *)buf;
    printf("version:      %u\n", (unsigned)h->version);
    printf("faces:        %u\n", (unsigned)h->face_count);
    printf("flags:        0x%04x (no_kerning=%u bold_face=%u has_sha256=%u)\n",
           (unsigned)h->flags,
           (h->flags & ASTF_FLAG_NO_KERNING) ? 1u : 0u,
           (h->flags & ASTF_FLAG_BOLD_FACE) ? 1u : 0u,
           (h->flags & ASTF_FLAG_HAS_SHA256) ? 1u : 0u);
    printf("units_per_em: %u\n", (unsigned)h->units_per_em);
    printf("max_glyph_id: %u\n", (unsigned)h->max_glyph_id);
    const uint8_t *sha = astf_source_sha256(buf, h);
    if (sha) {
        printf("source_sha256: ");
        print_hex(sha, 32);
        printf("\n");
    }
    const AstfFace *faces = (const AstfFace *)(buf + h->faces_off);
    printf("face_sizes:  ");
    for (uint32_t i = 0; i < h->face_count; ++i) {
        printf(" %.4g%s", faces[i].size_px, faces[i].bold ? "b" : "");
    }
    printf("\n");
    return 0;
}

static int cmd_inspect(int argc, char **argv)
{
    if (argc < 1) {
        fprintf(stderr, "usage: aster-compile-pbt inspect <artifact-file>\n");
        return 2;
    }
    const char *path = argv[0];
    size_t len = 0;
    uint8_t *buf = read_file_all(path, &len);
    if (!buf) {
        fprintf(stderr, "aster-compile-pbt inspect: cannot read '%s'\n", path);
        return 1;
    }
    printf("file:   %s\n", path);
    int rc = 1;
    if (len >= 4u) {
        uint32_t magic = 0;
        memcpy(&magic, buf, 4u);
        if (magic == PBT_MAGIC_BUNDLE) rc = inspect_pbtb(buf, len);
        else if (magic == PBT_MAGIC_CSSB) rc = inspect_cssb(buf, len);
        else if (magic == PBT_MAGIC_JSB) rc = inspect_jsb(buf, len);
        else if (buf[0] == ASTER_ASTBC_MAGIC0 && buf[1] == ASTER_ASTBC_MAGIC1 &&
                 buf[2] == ASTER_ASTBC_MAGIC2 && buf[3] == ASTER_ASTBC_MAGIC3) rc = inspect_astbc(buf, len);
        else if (magic == ASTER_SLOT_ASTB_MAGIC) rc = inspect_astb(buf, len);
        else if (magic == ASTF_MAGIC) rc = inspect_astf(buf, len);
        else {
            printf("format: UNKNOWN (magic=0x%08x)\n", (unsigned)magic);
            printf("valid:  NO\n");
            rc = 1;
        }
    } else {
        printf("format: TOO_SHORT (%zu bytes)\nvalid:  NO\n", len);
    }
    free(buf);
    return rc;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr,
                "usage: aster-compile-pbt <command> [args...]\n"
                "commands:\n"
                "  compile-jsb  Compile JS source into validated .jsb (+ optional NATV)\n"
                "  bundle       Pack CSSB/JSB artifacts into a 4KB-aligned .pbt (PBTB)\n"
                "  inspect      Validate & inspect PBTB/CSSB/JSB/ASBC/ASTB/ASTF files\n");
        return 2;
    }
    if (strcmp(argv[1], "compile-jsb") == 0) return cmd_compile_jsb(argc - 2, argv + 2);
    if (strcmp(argv[1], "bundle") == 0)      return cmd_bundle(argc - 2, argv + 2);
    if (strcmp(argv[1], "inspect") == 0)     return cmd_inspect(argc - 2, argv + 2);
    fprintf(stderr, "aster-compile-pbt: unknown command '%s'\n", argv[1]);
    return 2;
}
