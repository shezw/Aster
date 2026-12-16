/* Aster | Desktop Optional JS Engine Evaluation: QuickJS vs QuickJS+PBT vs macOS JavaScriptCore | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/aster.h"
#include "internal.h"
#include "posix.h"
#include "qjs_modules.h"
#include "pbt_natv.h"
#include <JavaScriptCore/JavaScript.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static uint64_t current_rss_bytes(void)
{
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS)
        return (uint64_t)info.resident_size;
    return 0;
}

static uint64_t peak_rss_bytes(void)
{
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) == 0)
        return (uint64_t)ru.ru_maxrss; /* macOS reports bytes */
    return 0;
}

/* ---- QuickJS allocator bridged to Aster instance ---- */
static size_t qjs_usable(const void *ptr)
{
    return ptr ? ((const AsterAllocation *)ptr - 1)->data.size : 0;
}
static void *qjs_alloc(JSMallocState *m, size_t size)
{
    if (!size) return NULL;
    void *p = aster_allocate(m->opaque, size);
    if (p) { m->malloc_size += size; ++m->malloc_count; }
    return p;
}
static void qjs_free(JSMallocState *m, void *ptr)
{
    if (!ptr) return;
    m->malloc_size -= qjs_usable(ptr);
    --m->malloc_count;
    aster_free(m->opaque, ptr);
}
static void *qjs_realloc(JSMallocState *m, void *ptr, size_t size)
{
    if (!ptr) return qjs_alloc(m, size);
    if (!size) { qjs_free(m, ptr); return NULL; }
    size_t old = qjs_usable(ptr);
    void *p = aster_reallocate(m->opaque, ptr, size);
    if (p) m->malloc_size = m->malloc_size - old + qjs_usable(p);
    return p;
}
static const JSMallocFunctions qjs_mf = {qjs_alloc, qjs_free, qjs_realloc, qjs_usable};

/* Native callback for JS->C crossing microbenchmark */
static JSValue qjs_native_noop(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    int32_t x = 0;
    if (argc > 0) JS_ToInt32(ctx, &x, argv[0]);
    return JS_NewInt32(ctx, x + 1);
}

static JSValueRef jsc_native_noop(JSContextRef ctx, JSObjectRef fn, JSObjectRef self,
                                  size_t argc, const JSValueRef argv[], JSValueRef *exc)
{
    (void)fn; (void)self;
    double x = (argc > 0) ? JSValueToNumber(ctx, argv[0], exc) : 0.0;
    return JSValueMakeNumber(ctx, x + 1.0);
}

static const char *WORKLOAD_VDOM =
    "function run(){"
    "  function h(type, props, children){ return { type, props, children, key: props ? props.key : 0 }; }"
    "  function makeTree(n, salt){"
    "    const rows = new Array(n);"
    "    for (let i = 0; i < n; i++) {"
    "      rows[i] = h('div', { key: i, className: (i & 1) ? 'odd' : 'even', idx: i + salt }, ["
    "        h('span', { key: 1 }, 'item-' + (i + salt)),"
    "        h('button', { key: 2, disabled: (i % 7 === 0) }, 'act')"
    "      ]);"
    "    }"
    "    return h('section', { id: 'root' }, rows);"
    "  }"
    "  function diff(a, b){"
    "    if (typeof a === 'string' || typeof b === 'string') return a === b ? 0 : 1;"
    "    let patches = (a.type !== b.type ? 1 : 0);"
    "    if (a.props && b.props) {"
    "      if (a.props.className !== b.props.className) patches++;"
    "      if (a.props.idx !== b.props.idx) patches++;"
    "      if (a.props.disabled !== b.props.disabled) patches++;"
    "    }"
    "    const ac = a.children, bc = b.children;"
    "    if (Array.isArray(ac) && Array.isArray(bc)) {"
    "      const len = ac.length < bc.length ? ac.length : bc.length;"
    "      for (let i = 0; i < len; i++) patches += diff(ac[i], bc[i]);"
    "    } else if (ac !== bc) patches++;"
    "    return patches;"
    "  }"
    "  let total = 0;"
    "  let prev = makeTree(4000, 0);"
    "  for (let r = 1; r <= 5; r++) { const next = makeTree(4000, r); total += diff(prev, next); prev = next; }"
    "  return total;"
    "} run;";

static const char *WORKLOAD_JSON =
    "function run(){"
    "  const items = [];"
    "  for (let i = 0; i < 3000; i++) {"
    "    items.push({ id: 30000 + i, title: 'Issue #' + i + ' reconciler scheduling latency check', "
    "      state: i % 3 ? 'open' : 'closed', labels: ['bug', 'perf', 'desktop-' + (i % 5)], "
    "      user: { login: 'dev' + (i % 50), id: 1000 + i }, comments: i % 17, body: 'Reproduction steps for case ' + i });"
    "  }"
    "  const raw = JSON.stringify({ repo: 'facebook/react', total: items.length, items });"
    "  let sum = 0;"
    "  for (let k = 0; k < 5; k++) {"
    "    const parsed = JSON.parse(raw);"
    "    for (let i = 0; i < parsed.items.length; i++) sum += parsed.items[i].comments;"
    "    sum += JSON.stringify(parsed).length;"
    "  }"
    "  return sum;"
    "} run;";

static const char *WORKLOAD_REGEXP =
    "function run(){"
    "  const chunk = 'const fn = (a, b) => { return a.prop_123 + \"hello world\" + /* comment */ 42; };\\n';"
    "  let src = ''; for (let i = 0; i < 3000; i++) src += chunk;"
    "  const re = /[A-Za-z_$][A-Za-z0-9_$]*|\\d+(?:\\.\\d+)?|\"[^\"]*\"|\\/\\*[^*]*\\*\\//g;"
    "  let count = 0, m;"
    "  while ((m = re.exec(src)) !== null) count += m[0].length;"
    "  return count;"
    "} run;";

static const char *WORKLOAD_NUMERIC =
    "function run(){"
    "  let acc = 0.0;"
    "  for (let i = 0; i < 200000; i++) {"
    "    const x = (i & 1023) * 0.5 + 1.25;"
    "    const y = (i >> 10) * 0.75 + 0.5;"
    "    const m00 = 0.9961947, m01 = -0.0871557, m10 = 0.0871557, m11 = 0.9961947;"
    "    const tx = m00 * x + m01 * y + 12.5;"
    "    const ty = m10 * x + m11 * y + 8.25;"
    "    acc += (tx * 0.5 + ty * 0.25) - (i & 7);"
    "  }"
    "  return Math.round(acc);"
    "} run;";

static const char *WORKLOAD_BRIDGE =
    "function run(){"
    "  let acc = 0;"
    "  for (let i = 0; i < 200000; i++) acc = __native_inc(acc);"
    "  return acc;"
    "} run;";

static char *read_entire_file(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t n = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[n] = '\0';
    *out_len = n;
    return buf;
}

static void bench_qjs_fn(JSContext *ctx, const char *name, const char *code, bool use_pbt,
                         double *cold_ms, double *warm_ms, double *out_val)
{
    JSValue fn;
    double t0 = now_ms();
    if (use_pbt) {
        JSValue unit = JS_Eval(ctx, code, strlen(code), name, JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
        if (JS_IsException(unit)) { *cold_ms = *warm_ms = -1.0; return; }
        (void)pbt_natv_compile_and_bind_host(ctx, unit);
        fn = JS_EvalFunction(ctx, unit);
    } else {
        fn = JS_Eval(ctx, code, strlen(code), name, JS_EVAL_TYPE_GLOBAL);
    }
    if (JS_IsException(fn)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        *cold_ms = *warm_ms = -1.0;
        return;
    }
    JSValue res = JS_Call(ctx, fn, JS_UNDEFINED, 0, NULL);
    *cold_ms = now_ms() - t0;
    if (JS_IsException(res)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, fn);
        *cold_ms = *warm_ms = -1.0;
        return;
    }
    double val = 0;
    JS_ToFloat64(ctx, &val, res);
    if (out_val) *out_val = val;
    JS_FreeValue(ctx, res);
    double best = *cold_ms;
    for (int r = 0; r < 6; ++r) {
        double tw = now_ms();
        JSValue r2 = JS_Call(ctx, fn, JS_UNDEFINED, 0, NULL);
        double d = now_ms() - tw;
        if (!JS_IsException(r2)) {
            if (d < best) best = d;
            JS_FreeValue(ctx, r2);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }
    *warm_ms = best;
    JS_FreeValue(ctx, fn);
}

static void bench_jsc_fn(JSGlobalContextRef ctx, const char *name, const char *code,
                         double *cold_ms, double *warm_ms, double *out_val)
{
    JSStringRef src = JSStringCreateWithUTF8CString(code);
    JSStringRef url = JSStringCreateWithUTF8CString(name);
    JSValueRef exc = NULL;
    double t0 = now_ms();
    JSValueRef fn_val = JSEvaluateScript(ctx, src, NULL, url, 1, &exc);
    JSStringRelease(src);
    JSStringRelease(url);
    if (exc || !JSValueIsObject(ctx, fn_val)) { *cold_ms = *warm_ms = -1.0; return; }
    JSObjectRef fn = JSValueToObject(ctx, fn_val, &exc);
    JSValueRef res = JSObjectCallAsFunction(ctx, fn, NULL, 0, NULL, &exc);
    *cold_ms = now_ms() - t0;
    if (exc) { *cold_ms = *warm_ms = -1.0; return; }
    if (out_val) *out_val = JSValueToNumber(ctx, res, NULL);
    double best = *cold_ms;
    for (int r = 0; r < 6; ++r) {
        double tw = now_ms();
        (void)JSObjectCallAsFunction(ctx, fn, NULL, 0, NULL, &exc);
        double d = now_ms() - tw;
        if (!exc && d < best) best = d;
    }
    *warm_ms = best;
}

static void run_qjs_suite(bool use_pbt, int argc, char **argv)
{
    const char *label = use_pbt ? "quickjs_pbt" : "quickjs_interp";
    AsterConfig cfg = {.platform = aster_posix_platform(), .memory_limit = SIZE_MAX};
    Aster *a = NULL;
    if (aster_create(&cfg, &a) != ASTER_OK) { fprintf(stderr, "aster_create failed\n"); exit(1); }

    double t_ctx0 = now_ms();
    for (int i = 0; i < 20; ++i) {
        JSRuntime *rt = JS_NewRuntime2(&qjs_mf, a);
        JSContext *ctx = JS_NewContext(rt);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
    double ctx_ms = (now_ms() - t_ctx0) / 20.0;

    uint64_t rss_before = current_rss_bytes();
    JSRuntime *rt = JS_NewRuntime2(&qjs_mf, a);
    JS_SetMaxStackSize(rt, 2 * 1024 * 1024);
    JSContext *ctx = JS_NewContext(rt);
    JSMemoryUsage idle_mem;
    JS_ComputeMemoryUsage(rt, &idle_mem);

    JSValue global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "__native_inc", JS_NewCFunction(ctx, qjs_native_noop, "__native_inc", 1));
    JS_FreeValue(ctx, global);

    struct { const char *name; const char *code; } cases[] = {
        {"vdom_diff", WORKLOAD_VDOM},
        {"json_codec", WORKLOAD_JSON},
        {"regexp_tok", WORKLOAD_REGEXP},
        {"numeric_layout", WORKLOAD_NUMERIC},
        {"bridge_200k", WORKLOAD_BRIDGE},
    };
    printf("{\"engine\":\"%s\",\"ctx_create_ms\":%.3f,\"idle_heap_bytes\":%lld,\"rss_before\":%llu,\"workloads\":{",
           label, ctx_ms, (long long)idle_mem.malloc_size, (unsigned long long)rss_before);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        double v = 0, cold_ms = 0, warm_best = 0;
        bench_qjs_fn(ctx, cases[i].name, cases[i].code, use_pbt, &cold_ms, &warm_best, &v);
        printf("%s\"%s\":{\"cold_ms\":%.2f,\"warm_ms\":%.2f,\"result\":%.0f}", i ? "," : "", cases[i].name, cold_ms, warm_best, v);
    }
    printf("},\"bundles\":[");
    for (int i = 0; i < argc; ++i) {
        size_t len = 0;
        char *src = read_entire_file(argv[i], &len);
        if (!src) continue;
        double t0 = now_ms();
        JSValue unit = JS_Eval(ctx, src, len, argv[i], JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
        double compile_ms = now_ms() - t0;
        double pbt_ms = 0.0;
        bool ok = !JS_IsException(unit);
        if (ok && use_pbt) {
            double tp = now_ms();
            (void)pbt_natv_compile_and_bind_host(ctx, unit);
            pbt_ms = now_ms() - tp;
        }
        JSMemoryUsage bm;
        JS_ComputeMemoryUsage(rt, &bm);
        if (!ok) JS_FreeValue(ctx, JS_GetException(ctx));
        else JS_FreeValue(ctx, unit);
        free(src);
        printf("%s{\"file\":\"%s\",\"bytes\":%zu,\"ok\":%s,\"compile_ms\":%.2f,\"pbt_ms\":%.2f,\"heap_bytes\":%lld}",
               i ? "," : "", strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i],
               len, ok ? "true" : "false", compile_ms, pbt_ms, (long long)bm.malloc_size);
    }
    JS_RunGC(rt);
    JSMemoryUsage end_mem;
    JS_ComputeMemoryUsage(rt, &end_mem);
    uint64_t rss_after = current_rss_bytes();
    uint64_t rss_peak = peak_rss_bytes();
    AsterMemoryStats ast = aster_memory_stats(a);
    printf("],\"end_heap_bytes\":%lld,\"aster_peak_bytes\":%zu,\"rss_after\":%llu,\"rss_peak\":%llu}\n",
           (long long)end_mem.malloc_size, ast.peak_bytes,
           (unsigned long long)rss_after, (unsigned long long)rss_peak);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    aster_close(a);
    aster_destroy(a);
}

static void run_jsc_suite(int argc, char **argv)
{
    double t_ctx0 = now_ms();
    for (int i = 0; i < 20; ++i) {
        JSContextGroupRef g = JSContextGroupCreate();
        JSGlobalContextRef c = JSGlobalContextCreateInGroup(g, NULL);
        JSGlobalContextRelease(c);
        JSContextGroupRelease(g);
    }
    double ctx_ms = (now_ms() - t_ctx0) / 20.0;

    uint64_t rss_before = current_rss_bytes();
    JSContextGroupRef group = JSContextGroupCreate();
    JSGlobalContextRef ctx = JSGlobalContextCreateInGroup(group, NULL);
    uint64_t rss_idle = current_rss_bytes();

    JSObjectRef global = JSContextGetGlobalObject(ctx);
    JSStringRef fn_name = JSStringCreateWithUTF8CString("__native_inc");
    JSObjectRef fn = JSObjectMakeFunctionWithCallback(ctx, fn_name, jsc_native_noop);
    JSObjectSetProperty(ctx, global, fn_name, fn, kJSPropertyAttributeNone, NULL);
    JSStringRelease(fn_name);

    struct { const char *name; const char *code; } cases[] = {
        {"vdom_diff", WORKLOAD_VDOM},
        {"json_codec", WORKLOAD_JSON},
        {"regexp_tok", WORKLOAD_REGEXP},
        {"numeric_layout", WORKLOAD_NUMERIC},
        {"bridge_200k", WORKLOAD_BRIDGE},
    };
    printf("{\"engine\":\"macos_jsc\",\"ctx_create_ms\":%.3f,\"rss_before\":%llu,\"rss_idle\":%llu,\"workloads\":{",
           ctx_ms, (unsigned long long)rss_before, (unsigned long long)rss_idle);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        double v = 0, cold_ms = 0, warm_best = 0;
        bench_jsc_fn(ctx, cases[i].name, cases[i].code, &cold_ms, &warm_best, &v);
        printf("%s\"%s\":{\"cold_ms\":%.2f,\"warm_ms\":%.2f,\"result\":%.0f}", i ? "," : "", cases[i].name, cold_ms, warm_best, v);
    }
    printf("},\"bundles\":[");
    for (int i = 0; i < argc; ++i) {
        size_t len = 0;
        char *src = read_entire_file(argv[i], &len);
        if (!src) continue;
        JSStringRef jsrc = JSStringCreateWithUTF8CString(src);
        JSStringRef jurl = JSStringCreateWithUTF8CString(argv[i]);
        JSValueRef exc = NULL;
        double t0 = now_ms();
        /* JSObjectMakeFunction parses + compiles script body into a callable JSC function without executing top-level side effects. */
        JSObjectRef compiled = JSObjectMakeFunction(ctx, NULL, 0, NULL, jsrc, jurl, 1, &exc);
        double compile_ms = now_ms() - t0;
        bool ok = (compiled != NULL && exc == NULL);
        JSStringRelease(jsrc);
        JSStringRelease(jurl);
        free(src);
        printf("%s{\"file\":\"%s\",\"bytes\":%zu,\"ok\":%s,\"compile_ms\":%.2f,\"rss_now\":%llu}",
               i ? "," : "", strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i],
               len, ok ? "true" : "false", compile_ms, (unsigned long long)current_rss_bytes());
    }
    JSGarbageCollect(ctx);
    uint64_t rss_after = current_rss_bytes();
    uint64_t rss_peak = peak_rss_bytes();
    printf("],\"rss_after\":%llu,\"rss_peak\":%llu}\n",
           (unsigned long long)rss_after, (unsigned long long)rss_peak);

    JSGlobalContextRelease(ctx);
    JSContextGroupRelease(group);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s qjs|pbt|jsc [bundle1.js ...]\n", argv[0]);
        return 2;
    }
    if (!strcmp(argv[1], "qjs")) run_qjs_suite(false, argc - 2, argv + 2);
    else if (!strcmp(argv[1], "pbt")) run_qjs_suite(true, argc - 2, argv + 2);
    else if (!strcmp(argv[1], "jsc")) run_jsc_suite(argc - 2, argv + 2);
    else { fprintf(stderr, "unknown engine: %s\n", argv[1]); return 2; }
    return 0;
}
