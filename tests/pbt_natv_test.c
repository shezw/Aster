/* Aster | Multi-Arch PBT NATV Differential & Cross-Emission Test Suite | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/pbt.h"
#include "pbt_natv.h"
#include "json_runtime.h"
#include <quickjs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return 1; \
    } \
} while (0)

typedef struct {
    const char *name;
    const char *source;
} JsCase;

static const JsCase k_cases[] = {
    {
        "int32_loop",
        "function run(n) {\n"
        "  let s = 0, a = 1, b = 2, c = 3;\n"
        "  for (let i = 0; i < n; i++) {\n"
        "    s = (s + i + a + b + c) | 0;\n"
        "    if ((i & 3) === 0) s = (s - 1) | 0;\n"
        "  }\n"
        "  return s;\n"
        "}\n"
        "String(run(500));\n"
    },
    {
        "fib20",
        "function fib(n) {\n"
        "  if (n <= 1) return n;\n"
        "  return fib(n - 1) + fib(n - 2);\n"
        "}\n"
        "String(fib(20));\n"
    },
    {
        "prop_ic_mono_poly",
        "function sumObjs(arr) {\n"
        "  let acc = 0;\n"
        "  for (let i = 0; i < arr.length; i++) {\n"
        "    const o = arr[i];\n"
        "    o.v = o.x + o.y;\n"
        "    acc += o.v;\n"
        "  }\n"
        "  return acc;\n"
        "}\n"
        "const a = [];\n"
        "for (let i = 0; i < 40; i++) a.push({ x: i, y: i * 2, v: 0 });\n"
        "const r1 = sumObjs(a);\n"
        "const b = [{ z: 9, x: 5, y: 7, v: 0 }, { x: 1, y: 2, v: 0 }];\n"
        "const r2 = sumObjs(b);\n"
        "r1 + ':' + r2;\n"
    },
    {
        "closures_varref",
        "function makeCounter(start) {\n"
        "  let count = start;\n"
        "  function step(n) {\n"
        "    let total = 0;\n"
        "    for (let i = 0; i < n; i++) {\n"
        "      count = count + 2;\n"
        "      total += count;\n"
        "    }\n"
        "    return total;\n"
        "  }\n"
        "  return step;\n"
        "}\n"
        "const c = makeCounter(10);\n"
        "c(15) + ':' + c(5);\n"
    },
    {
        "array_and_try",
        "function work(n) {\n"
        "  const arr = [1, 2, 3, 4];\n"
        "  let sum = 0;\n"
        "  for (let i = 0; i < n; i++) {\n"
        "    arr[i & 3] = (arr[i & 3] + i) | 0;\n"
        "    sum += arr[i & 3];\n"
        "  }\n"
        "  try {\n"
        "    if (sum > 0) throw new Error('boom:' + sum);\n"
        "  } catch (e) {\n"
        "    return e.message;\n"
        "  }\n"
        "  return 'none';\n"
        "}\n"
        "work(30);\n"
    },
    {
        "bitwise_shifts",
        "function mix(seed, n) {\n"
        "  let x = seed | 0;\n"
        "  for (let i = 1; i <= n; i++) {\n"
        "    x = ((x << 3) ^ (x >> 2) ^ (x >>> 1) ^ (~i)) | 0;\n"
        "    x = (x & 0x7fffffff) | (i & 7);\n"
        "    x = -x;\n"
        "  }\n"
        "  return x + ':' + typeof x + ':' + (!x) + ':' + (x === x) + ':' + (x !== 0);\n"
        "}\n"
        "mix(12345, 50);\n"
    },
    {
        "overflow_and_negzero",
        "function edge(n) {\n"
        "  let a = 2147483640, b = -2147483640;\n"
        "  for (let i = 0; i < n; i++) {\n"
        "    a = a + 3;\n"
        "    b = b - 3;\n"
        "  }\n"
        "  let z = 0;\n"
        "  for (let i = 0; i < 4; i++) z = z * -1;\n"
        "  let m = 65536;\n"
        "  for (let i = 0; i < 2; i++) m = m * 65536;\n"
        "  let nz = 0 * -1;\n"
        "  return a + ',' + b + ',' + Object.is(nz, -0) + ',' + Object.is(z, -0) + ',' + m;\n"
        "}\n"
        "edge(10);\n"
    },
    {
        "tdz_and_stack_ops",
        "function stackOps(n) {\n"
        "  const o = { a: 1, b: 2 };\n"
        "  let total = 0;\n"
        "  for (let i = 0; i < n; i++) {\n"
        "    o.a += i;\n"
        "    o.b = o.a + 1;\n"
        "    let t = o.a; o.a = o.b; o.b = t;\n"
        "    total += o.a - o.b;\n"
        "  }\n"
        "  let caught = false;\n"
        "  try {\n"
        "    (function() { return x; let x = 1; })();\n"
        "  } catch (e) {\n"
        "    caught = e instanceof ReferenceError;\n"
        "  }\n"
        "  return total + ':' + caught;\n"
        "}\n"
        "stackOps(40);\n"
    }
};

static char *eval_to_string(JSContext *ctx, JSValue val)
{
    if (JS_IsException(val)) {
        JSValue ex = JS_GetException(ctx);
        const char *s = JS_ToCString(ctx, ex);
        fprintf(stderr, "JS exception: %s\n", s ? s : "(null)");
        if (s) JS_FreeCString(ctx, s);
        JS_FreeValue(ctx, ex);
        return NULL;
    }
    const char *s = JS_ToCString(ctx, val);
    JS_FreeValue(ctx, val);
    if (!s) return NULL;
    char *copy = (char *)malloc(strlen(s) + 1u);
    if (copy) strcpy(copy, s);
    JS_FreeCString(ctx, s);
    return copy;
}

static char *run_interpreter(const char *name, const char *src)
{
    JSRuntime *rt = json_runtime();
    JSContext *ctx = rt ? JS_NewContext(rt) : NULL;
    if (!ctx) { if (rt) JS_FreeRuntime(rt); return NULL; }
    JSValue val = JS_Eval(ctx, src, strlen(src), name, JS_EVAL_TYPE_GLOBAL);
    char *res = eval_to_string(ctx, val);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    return res;
}

static char *run_natv_jsb(const char *name, const char *src, bool via_bundle, bool *out_bound)
{
    if (out_bound) *out_bound = false;
    JSRuntime *rt = json_runtime();
    JSContext *ctx = rt ? JS_NewContext(rt) : NULL;
    if (!ctx) { if (rt) JS_FreeRuntime(rt); return NULL; }

    uint8_t *jsb = NULL;
    size_t jsb_len = 0;
    PbtArch host = pbt_host_arch();
    bool built = pbt_script_build_jsb(ctx, src, strlen(src), name, false, host, true, &jsb, &jsb_len);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    if (!built || !jsb) { free(jsb); return NULL; }

    uint8_t sha[32];
    pbt_sha256(src, strlen(src), sha);

    /* Fresh runtime for clean load + execute */
    rt = json_runtime();
    ctx = rt ? JS_NewContext(rt) : NULL;
    if (!ctx) { free(jsb); if (rt) JS_FreeRuntime(rt); return NULL; }

    JSValue unit = JS_UNDEFINED;
    bool bound = false;
    if (via_bundle) {
        PbtJsbHeader jh;
        memcpy(&jh, jsb, sizeof(jh));
        PbtBundleInput in;
        memset(&in, 0, sizeof(in));
        in.kind = PBT_ENTRY_JSB;
        in.arch_mask = (uint16_t)(1u << host);
        in.key = name;
        memcpy(in.source_sha256, sha, 32);
        in.payload = jsb;
        in.payload_size = (uint32_t)jsb_len;
        size_t need = 0;
        uint8_t *bundle = NULL;
        if (pbt_bundle_size(&in, 1, &need)) {
            bundle = (uint8_t *)malloc(need);
            size_t got = 0;
            if (bundle && pbt_bundle_write(&in, 1, 0, jh.js_abi_hash, bundle, need, &got) &&
                pbt_validate_bundle(bundle, got)) {
                unit = pbt_script_load_from_bundle(ctx, bundle, got, sha, &bound);
            }
        }
        free(bundle);
    } else {
        unit = pbt_script_load_jsb(ctx, jsb, jsb_len, sha, &bound);
    }
    free(jsb);

    char *res = NULL;
    if (!JS_IsUndefined(unit) && !JS_IsException(unit)) {
        JSValue val = JS_EvalFunction(ctx, unit);
        res = eval_to_string(ctx, val);
    } else {
        JS_FreeValue(ctx, unit);
    }
    if (out_bound) *out_bound = bound;
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    return res;
}

static int verify_cross_arch(PbtArch arch, const char *dump_path)
{
    /* Concatenate a rich multi-feature JS script covering arithmetic, loops, ICs, var_refs, try/catch */
    const char *corpus =
        "function bench(n, arr) {\n"
        "  let s = 0, c = 1;\n"
        "  function inc(d) { c = (c + d) | 0; return c; }\n"
        "  for (let i = 0; i < n; i++) {\n"
        "    const o = arr[i & 3];\n"
        "    o.v = (o.x + o.y * 3 - (i >> 1) + (i << 2)) | 0;\n"
        "    s = (s + o.v + inc(1)) | 0;\n"
        "  }\n"
        "  return s;\n"
        "}\n"
        "bench(10, [{x:1,y:2,v:0},{x:3,y:4,v:0},{x:5,y:6,v:0},{x:7,y:8,v:0}]);\n";

    JSRuntime *rt = json_runtime();
    JSContext *ctx = rt ? JS_NewContext(rt) : NULL;
    CHECK(ctx != NULL);

    uint8_t *jsb = NULL;
    size_t jsb_len = 0;
    bool ok = pbt_script_build_jsb(ctx, corpus, strlen(corpus), "corpus.js", false, arch, true, &jsb, &jsb_len);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);

    CHECK(ok && jsb != NULL && jsb_len > sizeof(PbtJsbHeader));
    CHECK(pbt_validate_jsb(jsb, jsb_len, 0));

    PbtJsbHeader h;
    memcpy(&h, jsb, sizeof(h));
    const PbtSectionEntry *secs = (const PbtSectionEntry *)(jsb + sizeof(h));
    const PbtSectionEntry *sec_bc   = pbt_find_section(secs, h.section_count, PBT_SEC_JS_BC, PBT_ARCH_NONE);
    const PbtSectionEntry *sec_fdir = pbt_find_section_arch_or_portable(secs, h.section_count, PBT_SEC_JS_FUNC_DIR, arch);
    const PbtSectionEntry *sec_natv = pbt_find_section(secs, h.section_count, PBT_SEC_JS_NATV, arch);

    CHECK(sec_bc != NULL && sec_bc->size > 0);
    CHECK(sec_fdir != NULL && sec_fdir->count >= 2u);
    CHECK(sec_natv != NULL && sec_natv->size >= 64u);
    CHECK((sec_natv->offset % PBT_PAGE_ALIGN) == 0);

    /* Validate every PbtJsFuncEntry lies cleanly inside NATV section */
    const PbtJsFuncEntry *fdir = (const PbtJsFuncEntry *)(jsb + sec_fdir->offset);
    uint32_t compiled = 0;
    for (uint32_t i = 0; i < sec_fdir->count; ++i) {
        if (fdir[i].natv_len > 0) {
            CHECK(fdir[i].natv_offset <= sec_natv->size);
            CHECK(fdir[i].natv_len <= sec_natv->size - fdir[i].natv_offset);
            ++compiled;
        }
    }
    CHECK(compiled >= 2u);

    if (dump_path) {
        FILE *f = fopen(dump_path, "wb");
        CHECK(f != NULL);
        CHECK(fwrite(jsb + sec_natv->offset, 1, sec_natv->size, f) == sec_natv->size);
        CHECK(fclose(f) == 0);
    }

    printf("[natv-cross] %-8s PASS (jsb=%zu B, natv=%u B, compiled=%u/%u, abi=0x%016llx)\n",
           pbt_arch_name(arch), jsb_len, (unsigned)sec_natv->size,
           (unsigned)compiled, (unsigned)sec_fdir->count,
           (unsigned long long)h.js_abi_hash);
    free(jsb);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 4 && strcmp(argv[1], "--dump-natv") == 0) {
        PbtArch arch = PBT_ARCH_NONE;
        if (!pbt_arch_from_name(argv[2], &arch) || arch == PBT_ARCH_NONE) {
            fprintf(stderr, "invalid arch: %s\n", argv[2]);
            return 2;
        }
        return verify_cross_arch(arch, argv[3]);
    }

    /* 1. Host differential execution suite (direct JSB + PBTB bundle) */
    PbtArch host = pbt_host_arch();
    const size_t ncases = sizeof(k_cases) / sizeof(k_cases[0]);
    for (size_t i = 0; i < ncases; ++i) {
        char *exp = run_interpreter(k_cases[i].name, k_cases[i].source);
        CHECK(exp != NULL);

        bool bound = false;
        char *got = run_natv_jsb(k_cases[i].name, k_cases[i].source, (i == ncases - 1u), &bound);
        CHECK(got != NULL);
        if (strcmp(exp, got) != 0) {
            fprintf(stderr, "DIFF MISMATCH in %s: expected='%s' got='%s'\n", k_cases[i].name, exp, got);
            free(exp);
            free(got);
            return 1;
        }
        if (pbt_natv_backend(host) != NULL) {
            CHECK(bound);
        }
        printf("[natv-host:%s] %-22s PASS (%s -> %s)\n",
               pbt_arch_name(host), k_cases[i].name,
               (i == ncases - 1u) ? "PBTB+NATV" : "JSB+NATV", got);
        free(exp);
        free(got);
    }

    /* 2. Cross-emission structural verification across ALL 5 NATV backends */
    static const PbtArch all_archs[] = {
        PBT_ARCH_ARM64,
        PBT_ARCH_ARM32,
        PBT_ARCH_X86_64,
        PBT_ARCH_RISCV64,
        PBT_ARCH_RISCV32
    };
    for (size_t i = 0; i < sizeof(all_archs) / sizeof(all_archs[0]); ++i) {
        if (verify_cross_arch(all_archs[i], NULL) != 0) return 1;
    }

    printf("[pbt_natv_test] ALL host differential (%zu) + 5-arch cross-emission suites PASSED\n", ncases);
    return 0;
}
