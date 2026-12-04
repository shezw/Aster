/* Aster | PBT JSB Builder, Multi-Arch NATV Compiler & Execution Benchmark | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "pbt_bundle.h"
#include "pbt_natv.h"
#include "quickjs.h"
#include "qjs_modules.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

static size_t align_up(size_t v, size_t a) { return (v + a - 1u) & ~(a - 1u); }

static void *pbt_qjs_malloc(JSMallocState *s, size_t size) { (void)s; return malloc(size); }
static void pbt_qjs_free(JSMallocState *s, void *ptr) { (void)s; free(ptr); }
static void *pbt_qjs_realloc(JSMallocState *s, void *ptr, size_t size) { (void)s; return realloc(ptr, size); }
static size_t pbt_qjs_usable(const void *ptr) { (void)ptr; return 0; }

static bool run_natv_selftest(JSContext *ctx)
{
    static const struct {
        const char *name;
        const char *code;
    } cases[] = {
        {
            "int32-loop",
            "(function(){"
            "  let s = 0;"
            "  for (let i = 0; i < 200000; i++) {"
            "    s = (s + ((i * 3) | 0) - (i >> 1) ^ (i & 7)) | 0;"
            "  }"
            "  return s;"
            "})()"
        },
        {
            "fib25-recursion",
            "(function(){"
            "  function fib(n) { return n <= 1 ? n : fib(n - 1) + fib(n - 2); }"
            "  return fib(25);"
            "})()"
        },
        {
            "prop-ic-mono",
            "(function(){"
            "  const o = { a: 1, b: 2, c: 3, d: 4 };"
            "  let acc = 0;"
            "  for (let i = 0; i < 150000; i++) {"
            "    o.a = (o.a + 1) | 0;"
            "    acc = (acc + o.a + o.b + o.c - o.d) | 0;"
            "  }"
            "  return acc;"
            "})()"
        },
        {
            "closures-varref",
            "(function(){"
            "  function make(base) {"
            "    let x = base;"
            "    return function(d) { x = (x + d) | 0; return x; };"
            "  }"
            "  const f = make(10);"
            "  let r = 0;"
            "  for (let i = 0; i < 50000; i++) r = f(i & 3);"
            "  return r;"
            "})()"
        },
        {
            "array-and-try-catch",
            "(function(){"
            "  const a = [1, 2, 3, 4, 5, 6, 7, 8];"
            "  let s = 0;"
            "  for (let i = 0; i < 50000; i++) {"
            "    const idx = i & 7;"
            "    a[idx] = (a[idx] + 1) | 0;"
            "    s = (s + a[idx] + a.length) | 0;"
            "  }"
            "  let caught = 0;"
            "  try { throw new Error('boom'); } catch (e) { caught = e.message === 'boom' ? 42 : -1; }"
            "  return (s + caught) | 0;"
            "})()"
        },
        {
            "vdom-diff-sim",
            "(function(){"
            "  function mk(tag, cls, txt, kids) { return { tag, cls, txt, kids }; }"
            "  function diff(a, b) {"
            "    if (!a || !b) return 1;"
            "    let c = (a.tag !== b.tag ? 1 : 0) + (a.cls !== b.cls ? 1 : 0) + (a.txt !== b.txt ? 1 : 0);"
            "    const ak = a.kids, bk = b.kids;"
            "    const n = ak.length < bk.length ? ak.length : bk.length;"
            "    for (let i = 0; i < n; i++) c += diff(ak[i], bk[i]);"
            "    return c + (ak.length !== bk.length ? 1 : 0);"
            "  }"
            "  function tree(v) {"
            "    const kids = [];"
            "    for (let i = 0; i < 16; i++)"
            "      kids.push(mk('div', i === (v & 15) ? 'item active' : 'item', 'cup', [mk('span', 'lbl', 'ok', [])]));"
            "    return mk('section', 'ring', '', kids);"
            "  }"
            "  let total = 0, prev = tree(0);"
            "  for (let f = 1; f <= 400; f++) { const cur = tree(f); total += diff(prev, cur); prev = cur; }"
            "  return total;"
            "})()"
        }
    };

    printf("--- NATV (%s) Differential & Speedup Self-Test ---\n", pbt_arch_name(pbt_host_arch()));
    bool all_ok = true;
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        const char *src = cases[i].code;
        size_t slen = strlen(src);

        /* 1. Interpreter run */
        JSValue u_int = JS_Eval(ctx, src, slen, cases[i].name, JS_EVAL_FLAG_COMPILE_ONLY | JS_EVAL_TYPE_GLOBAL);
        uint64_t ti0 = now_ns();
        JSValue r_int = JS_EvalFunction(ctx, u_int);
        uint64_t t_int = now_ns() - ti0;
        int32_t v_int = 0;
        bool ok_int = !JS_IsException(r_int) && JS_ToInt32(ctx, &v_int, r_int) == 0;
        JS_FreeValue(ctx, r_int);

        /* 2. NATV run */
        JSValue u_nat = JS_Eval(ctx, src, slen, cases[i].name, JS_EVAL_FLAG_COMPILE_ONLY | JS_EVAL_TYPE_GLOBAL);
        bool bound = pbt_natv_compile_and_bind_host(ctx, u_nat);
        uint64_t tn0 = now_ns();
        JSValue r_nat = JS_EvalFunction(ctx, u_nat);
        uint64_t t_nat = now_ns() - tn0;
        int32_t v_nat = 0;
        bool ok_nat = !JS_IsException(r_nat) && JS_ToInt32(ctx, &v_nat, r_nat) == 0;
        if (JS_IsException(r_nat)) {
            JSValue exc = JS_GetException(ctx);
            const char *es = JS_ToCString(ctx, exc);
            fprintf(stderr, "  [%s] NATV EXCEPTION: %s\n", cases[i].name, es ? es : "?");
            JS_FreeCString(ctx, es);
            JS_FreeValue(ctx, exc);
        }
        JS_FreeValue(ctx, r_nat);

        bool match = ok_int && ok_nat && bound && (v_int == v_nat);
        if (!match) all_ok = false;
        printf("  %-20s : interp=%6.2f ms | natv=%6.2f ms (%.2fx) | val=%d vs %d [%s]\n",
               cases[i].name, t_int / 1e6, t_nat / 1e6,
               t_nat ? (double)t_int / (double)t_nat : 0.0,
               v_int, v_nat, match ? "PASS" : "FAIL");
    }
    return all_ok;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <app.js> [out.jsb] [optional.cssb out.pbt]\n", argv[0]);
        return 1;
    }
    const char *js_path = argv[1];
    const char *out_jsb = argc >= 3 ? argv[2] : NULL;
    const char *in_cssb = argc >= 4 ? argv[3] : NULL;
    const char *out_pbt = argc >= 5 ? argv[4] : NULL;

    size_t src_len = 0;
    uint8_t *src = pbt_read_file(js_path, &src_len);
    if (!src) { fprintf(stderr, "cannot read %s\n", js_path); return 1; }

    static const JSMallocFunctions mf = { pbt_qjs_malloc, pbt_qjs_free, pbt_qjs_realloc, pbt_qjs_usable };
    JSRuntime *rt = JS_NewRuntime2(&mf, NULL);
    if (rt) JS_SetStripInfo(rt, JS_STRIP_DEBUG);
    JSContext *ctx = rt ? JS_NewContext(rt) : NULL;
    if (!rt || !ctx) { fprintf(stderr, "QuickJS init failed\n"); return 1; }

    AsterQJSLayout lay;
    aster_qjs_get_layout(&lay);
    uint64_t abi_hash = aster_qjs_layout_hash(&lay);
    PbtArch host_arch = pbt_host_arch();

    bool selftest_ok = run_natv_selftest(ctx);

    uint64_t t0 = now_ns();
    int eval_flags = JS_EVAL_FLAG_COMPILE_ONLY | JS_EVAL_TYPE_GLOBAL;
    JSValue compiled = JS_Eval(ctx, (const char *)src, src_len, js_path, eval_flags);
    bool is_module = false;
    if (JS_IsException(compiled)) {
        JSValue exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        eval_flags = JS_EVAL_FLAG_COMPILE_ONLY | JS_EVAL_TYPE_MODULE;
        compiled = JS_Eval(ctx, (const char *)src, src_len, js_path, eval_flags);
        is_module = true;
    }
    uint64_t parse_ns = now_ns() - t0;
    if (JS_IsException(compiled)) {
        fprintf(stderr, "JS_Eval compile failed\n");
        return 1;
    }

    AsterQJSBcStats stats;
    if (aster_qjs_inspect_bytecode(ctx, compiled, &stats, NULL, NULL) != 0) {
        fprintf(stderr, "aster_qjs_inspect_bytecode failed\n");
        return 1;
    }

    /* Emit real NATV.<host_arch> machine code for every function in app.js! */
    uint64_t tc0 = now_ns();
    uint8_t *natv_code = NULL;
    size_t natv_len = 0;
    PbtJsFuncEntry *fdir = NULL;
    uint32_t fcount = 0;
    bool natv_ok = pbt_natv_compile_tree(ctx, compiled, host_arch, &lay,
                                         &natv_code, &natv_len, &fdir, &fcount);
    uint64_t natv_compile_ns = now_ns() - tc0;

    uint32_t natv_fn_compiled = 0;
    for (uint32_t i = 0; i < fcount; ++i)
        if (fdir[i].tier == PBT_FN_TIER_NATIVE && fdir[i].natv_len > 0) ++natv_fn_compiled;

    /* Emit compact sparse FUNC_DIR containing only native functions (header still stores total func_count). */
    PbtJsFuncEntry *sparse_fdir = natv_fn_compiled ? (PbtJsFuncEntry *)malloc((size_t)natv_fn_compiled * sizeof(*sparse_fdir)) : NULL;
    uint32_t sf_idx = 0;
    for (uint32_t i = 0; i < fcount && sparse_fdir; ++i)
        if (fdir[i].tier == PBT_FN_TIER_NATIVE && fdir[i].natv_len > 0) sparse_fdir[sf_idx++] = fdir[i];

    size_t bc_len = 0;
    uint8_t *bc = JS_WriteObject(ctx, &bc_len, compiled, JS_WRITE_OBJ_BYTECODE);
    if (!bc) { fprintf(stderr, "JS_WriteObject failed\n"); return 1; }

    /* Build JSB container: compact sparse FUNC_DIR + BC + page-aligned NATV.<host_arch>. */
    bool has_natv = natv_ok && natv_code && natv_len > 0 && natv_fn_compiled > 0;
    uint16_t sec_count = has_natv ? 3 : 2;
    PbtSectionEntry secs[3];
    uint32_t fdir_bytes = has_natv ? (natv_fn_compiled * (uint32_t)sizeof(PbtJsFuncEntry)) : 0u;
    uint32_t off = (uint32_t)(sizeof(PbtJsbHeader) + (size_t)sec_count * sizeof(PbtSectionEntry));
    secs[0] = (PbtSectionEntry){ PBT_SEC_JS_FUNC_DIR, PBT_ARCH_NONE, 0, off, fdir_bytes, has_natv ? natv_fn_compiled : 0u, 0 };
    off += fdir_bytes;
    secs[1] = (PbtSectionEntry){ PBT_SEC_JS_BC, PBT_ARCH_NONE, 0, off, (uint32_t)bc_len, 1, 0 };
    off += (uint32_t)bc_len;
    if (has_natv) {
        off = (uint32_t)align_up(off, PBT_PAGE_ALIGN);
        secs[2] = (PbtSectionEntry){ PBT_SEC_JS_NATV, (uint16_t)host_arch, 0, off, (uint32_t)natv_len, natv_fn_compiled, 0 };
        off += (uint32_t)natv_len;
    }

    PbtJsbHeader hdr = {
        .magic = PBT_MAGIC_JSB,
        .version = PBT_FORMAT_VER,
        .section_count = sec_count,
        .flags = (is_module ? PBT_JS_FLAG_MODULE : 0u) | (has_natv ? PBT_JS_FLAG_HAS_NATV : 0u),
        .total_size = off,
        .js_abi_hash = abi_hash,
        .func_count = fcount,
        .arch_mask = has_natv ? (1u << (unsigned)host_arch) : 0u,
        .entry_func_id = 0u
    };
    pbt_sha256(src, src_len, hdr.source_sha256);

    uint8_t *jsb = calloc(1, off);
    memcpy(jsb, &hdr, sizeof(hdr));
    memcpy(jsb + sizeof(hdr), secs, (size_t)sec_count * sizeof(PbtSectionEntry));
    if (fdir_bytes && sparse_fdir) memcpy(jsb + secs[0].offset, sparse_fdir, fdir_bytes);
    memcpy(jsb + secs[1].offset, bc, bc_len);
    if (has_natv) memcpy(jsb + secs[2].offset, natv_code, natv_len);
    free(sparse_fdir);

    bool valid = pbt_validate_jsb(jsb, off, abi_hash);
    if (out_jsb && valid) pbt_write_file(out_jsb, jsb, off);

    /* Measure full JSB reload + NATV executable mmap & bind time! */
    uint64_t tr0 = now_ns();
    bool reload_natv_bound = false;
    JSValue reloaded = pbt_script_load_jsb(ctx, jsb, off, hdr.source_sha256, &reload_natv_bound);
    uint64_t reload_ns = now_ns() - tr0;
    bool reload_ok = !JS_IsUndefined(reloaded) && !JS_IsException(reloaded) && (!has_natv || reload_natv_bound);
    JS_FreeValue(ctx, reloaded);

    printf("\n=== PBT JSB + NATV Build & Verify (%s, arch=%s) ===\n", js_path, pbt_arch_name(host_arch));
    printf("Source JS       : %zu B (%s, parse=%.2f ms)\n", src_len, is_module ? "module" : "classic", parse_ns / 1e6);
    printf("JSB Binary      : %u B (BC=%zu B, func_dir=%u B, NATV.%s=%zu B; valid=%s)\n",
           off, bc_len, fdir_bytes, pbt_arch_name(host_arch), natv_len, valid ? "OK" : "FAIL");
    printf("NATV Compile    : %u / %u functions compiled (%.1f%%) in %.2f ms\n",
           natv_fn_compiled, fcount, fcount ? 100.0 * natv_fn_compiled / fcount : 0.0, natv_compile_ns / 1e6);
    printf("JSB Load+Bind   : %.2f ms (reload=%s, natv_bound=%s, abi_hash=0x%016llx)\n",
           reload_ns / 1e6, reload_ok ? "OK" : "FAIL", reload_natv_bound ? "YES" : "NO",
           (unsigned long long)abi_hash);

    bool bundle_ok = true;
    if (in_cssb && out_pbt) {
        size_t cssb_len = 0;
        uint8_t *cssb = pbt_read_file(in_cssb, &cssb_len);
        if (cssb && cssb_len >= sizeof(PbtCssbHeader)) {
            PbtCssbHeader ch;
            memcpy(&ch, cssb, sizeof(ch));
            PbtBundleInput inputs[2] = {
                { .kind = PBT_ENTRY_CSSB, .arch_mask = 0, .key = "inline:style:0", .payload = cssb, .payload_size = (uint32_t)cssb_len },
                { .kind = PBT_ENTRY_JSB,  .arch_mask = hdr.arch_mask, .key = "app.js", .payload = jsb, .payload_size = off }
            };
            memcpy(inputs[0].source_sha256, ch.source_sha256, 32);
            memcpy(inputs[1].source_sha256, hdr.source_sha256, 32);
            uint8_t *bundle = NULL;
            size_t bundle_len = 0;
            bundle_ok = pbt_bundle_build(inputs, 2, ch.schema_hash, abi_hash, &bundle, &bundle_len) &&
                        pbt_validate_bundle(bundle, bundle_len) &&
                        pbt_bundle_find(bundle, bundle_len, "inline:style:0", ch.source_sha256) != NULL &&
                        pbt_bundle_find(bundle, bundle_len, "app.js", hdr.source_sha256) != NULL;
            if (bundle_ok) pbt_write_file(out_pbt, bundle, bundle_len);
            printf("PBTB Bundle     : %zu B (CSSB + JSB+NATV.%s, 4KB-aligned; validate=%s -> %s)\n",
                   bundle_len, pbt_arch_name(host_arch), bundle_ok ? "OK" : "FAIL", out_pbt);
            free(bundle);
        }
        free(cssb);
    }

    free(natv_code);
    free(fdir);
    js_free(ctx, bc);
    JS_FreeValue(ctx, compiled);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    free(jsb);
    free(src);
    return (selftest_ok && valid && reload_ok && bundle_ok) ? 0 : 1;
}
