/* Aster | A S T E R | Desktop QuickJS memory & safe stack budget test | 2026-12-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "aster/script.h"
#include "posix.h"
#include "../src/script/script_stack_budget.h"
#if ASTER_DESKTOP_ENABLE && !MCU_OPTIMIZE && (defined(__APPLE__) || defined(__linux__))
#include <pthread.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ASTER_BUDGET_TEST_ASAN 1
#endif
#endif

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
#define OK(c) CHECK((c) == ASTER_OK)

typedef struct {
    size_t errors;
    char last_error[256];
} LogState;

static void capture_log(void *ctx, bool error, const char *text, size_t len)
{
    LogState *ls = ctx;
    if (error) {
        ++ls->errors;
        size_t copy = len < sizeof(ls->last_error) - 1u ? len : sizeof(ls->last_error) - 1u;
        memcpy(ls->last_error, text, copy);
        ls->last_error[copy] = '\0';
    }
}

static void check_tier_defaults(void)
{
    const bool desktop_compiled = (ASTER_DESKTOP_ENABLE != 0) && (MCU_OPTIMIZE == 0);
    const size_t KiB = 1024u, MiB = 1024u * 1024u;

    /* 1. Finite 8 MiB (CONSTRAINED) & 16 MiB (STANDARD) remain strictly unchanged. */
    struct {
        size_t mem_limit;
        size_t expected_gc;
    } finite_cases[] = {
        { 8u * MiB, 256u * KiB },
        { 16u * MiB, 512u * KiB }
    };
    for (size_t i = 0; i < sizeof(finite_cases) / sizeof(finite_cases[0]); ++i) {
        AsterConfig cfg;
        aster_config_init(&cfg);
        cfg.platform = aster_posix_platform();
        cfg.memory_limit = finite_cases[i].mem_limit;
        Aster *a = NULL; AsterDocument *d = NULL; AsterScript *s = NULL;
        OK(aster_create(&cfg, &a));
        OK(aster_document_create(a, &d));
        AsterScriptConfig jcfg = {0};
        OK(aster_script_create(d, &jcfg, &s));
        AsterScriptLimits lim = aster_script_limits(s);
        CHECK(lim.stack_limit == 256u * KiB);
        CHECK(lim.gc_threshold == finite_cases[i].expected_gc);
        CHECK(!lim.stack_clamped);
        OK(aster_script_destroy(s));
        OK(aster_document_destroy(d));
        OK(aster_destroy(a));
    }

    /* 2. Desktop tier (SIZE_MAX, 64 MiB, 32 MiB) vs non-desktop compile tiers. */
    struct {
        size_t mem_limit;
        size_t desktop_gc;
        size_t non_desktop_gc;
    } high_cases[] = {
        { 32u * MiB, 8u * MiB, 1u * MiB },
        { 64u * MiB, 16u * MiB, 2u * MiB },
        { SIZE_MAX, 16u * MiB, 2u * MiB }
    };
    for (size_t i = 0; i < sizeof(high_cases) / sizeof(high_cases[0]); ++i) {
        AsterConfig cfg;
        aster_config_init(&cfg);
        cfg.platform = aster_posix_platform();
        cfg.memory_limit = high_cases[i].mem_limit;
        Aster *a = NULL; AsterDocument *d = NULL; AsterScript *s = NULL;
        OK(aster_create(&cfg, &a));
        OK(aster_document_create(a, &d));
        AsterScriptConfig jcfg = {0};
        OK(aster_script_create(d, &jcfg, &s));
        AsterScriptLimits lim = aster_script_limits(s);
        if (desktop_compiled) {
            CHECK(lim.gc_threshold == high_cases[i].desktop_gc);
            if (!lim.native_stack_available) {
                CHECK(lim.stack_limit == 256u * KiB && lim.stack_clamped);
            } else if (lim.native_stack_available >= 9u * MiB) {
                CHECK(lim.stack_limit == 8u * MiB);
                CHECK(!lim.stack_clamped);
            } else {
                /* Safe degradation when OS thread stack is < 9 MiB (e.g. Linux 8 MiB RLIMIT_STACK). */
                CHECK(lim.stack_limit < lim.native_stack_available);
                CHECK(lim.stack_limit <= 8u * MiB);
                CHECK(lim.stack_clamped);
            }
        } else {
            CHECK(lim.gc_threshold == high_cases[i].non_desktop_gc);
            CHECK(lim.stack_limit == 256u * KiB);
            CHECK(!lim.stack_clamped);
        }
        /* Verify memory_limit was NOT lowered to 16 MiB. */
        CHECK(aster_memory_stats(a).limit_bytes == high_cases[i].mem_limit);
        OK(aster_script_destroy(s));
        OK(aster_document_destroy(d));
        OK(aster_destroy(a));
    }

    /* 3. Explicit stack_limit is preserved (never inflated on Desktop). */
    {
        AsterConfig cfg;
        aster_config_init(&cfg);
        cfg.platform = aster_posix_platform();
        cfg.memory_limit = SIZE_MAX;
        Aster *a = NULL; AsterDocument *d = NULL; AsterScript *s = NULL;
        OK(aster_create(&cfg, &a));
        OK(aster_document_create(a, &d));
        AsterScriptConfig jcfg = { .stack_limit = 512u * KiB };
        OK(aster_script_create(d, &jcfg, &s));
        AsterScriptLimits lim = aster_script_limits(s);
        CHECK(lim.stack_limit == 512u * KiB);
        CHECK(!lim.stack_clamped);
        OK(aster_script_destroy(s));
        OK(aster_document_destroy(d));
        OK(aster_destroy(a));
    }

    /* Exercise the same pure policy without replacing the public platform ABI. */
    AsterScriptLimits unknown = script_stack_budget(true, 0, 0);
    CHECK(unknown.stack_limit == 256u * KiB && unknown.stack_clamped);
    AsterScriptLimits small = script_stack_budget(true, 8u * MiB, 2u * MiB);
    CHECK(small.stack_limit == MiB && small.stack_clamped);
    CHECK(script_stack_budget(false, 0, 2u * MiB).stack_limit == 256u * KiB);

}

static void check_deep_recursion_and_overflow_guard(void)
{
    const bool desktop_compiled = (ASTER_DESKTOP_ENABLE != 0) && (MCU_OPTIMIZE == 0);
    if (!desktop_compiled) return;

    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = SIZE_MAX;
    Aster *a = NULL; AsterDocument *d = NULL; AsterScript *s = NULL;
    LogState log = {0};
    OK(aster_create(&cfg, &a));
    OK(aster_document_create(a, &d));
    AsterScriptConfig jcfg = { .context = &log, .log = capture_log };
    OK(aster_script_create(d, &jcfg, &s));
    AsterScriptLimits lim = aster_script_limits(s);

    /* Sanitizer instrumentation needs more native stack per JS frame. */
    if (lim.stack_limit >= 4u * 1024u * 1024u) {
        const char deep_ok[] =
            "function rec(n){ return n <= 0 ? 1 : rec(n - 1) + 1; }"
#if defined(__SANITIZE_ADDRESS__) || defined(ASTER_BUDGET_TEST_ASAN)
            "if (rec(1000) !== 1001) throw Error('bad sum');";
#else
            "if (rec(4000) !== 4001) throw Error('bad sum');";
#endif
        OK(aster_script_evaluate(s, deep_ok, sizeof(deep_ok) - 1u, "deep_ok.js", false));
        CHECK(log.errors == 0);
    }

    /* Recursion beyond the guard must raise a catchable script error. */
    const char inf_rec[] = "function boom(){ return boom() + 1; } boom();";
    AsterStatus st = aster_script_evaluate(s, inf_rec, sizeof(inf_rec) - 1u, "inf_rec.js", false);
    CHECK(st == ASTER_INVALID);
    CHECK(log.errors == 1);
    CHECK(strstr(log.last_error, "stack") != NULL || strstr(log.last_error, "RangeError") != NULL);

    printf("MAIN_THREAD desktop=%d native_avail=%zu effective_stack=%zu gc_threshold=%zu clamped=%d overflow_err=%s\n",
           desktop_compiled ? 1 : 0, lim.native_stack_available, lim.stack_limit,
           lim.gc_threshold, lim.stack_clamped ? 1 : 0, log.last_error);

    OK(aster_script_destroy(s));
    OK(aster_document_destroy(d));
    OK(aster_destroy(a));
}

#if ASTER_DESKTOP_ENABLE && !MCU_OPTIMIZE && (defined(__APPLE__) || defined(__linux__))
typedef struct {
    size_t measured_avail;
    size_t effective_stack;
    bool clamped;
    bool overflow_caught;
} SmallThreadResult;

static void *small_thread_entry(void *arg)
{
    SmallThreadResult *res = arg;
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = SIZE_MAX;
    Aster *a = NULL; AsterDocument *d = NULL; AsterScript *s = NULL;
    LogState log = {0};
    OK(aster_create(&cfg, &a));
    OK(aster_document_create(a, &d));
    AsterScriptConfig jcfg = { .context = &log, .log = capture_log };
    OK(aster_script_create(d, &jcfg, &s));
    AsterScriptLimits lim = aster_script_limits(s);
    res->measured_avail = lim.native_stack_available;
    res->effective_stack = lim.stack_limit;
    res->clamped = lim.stack_clamped;

    /* Unbounded recursion on a small 512 KiB pthread MUST still throw RangeError cleanly. */
    const char inf_rec[] = "function boom(){ return boom() + 1; } boom();";
    AsterStatus st = aster_script_evaluate(s, inf_rec, sizeof(inf_rec) - 1u, "small_thread.js", false);
    res->overflow_caught = (st == ASTER_INVALID && log.errors == 1 &&
                            (strstr(log.last_error, "stack") != NULL || strstr(log.last_error, "RangeError") != NULL));
    OK(aster_script_destroy(s));
    OK(aster_document_destroy(d));
    OK(aster_destroy(a));
    return NULL;
}

static void check_small_pthread_clamping(void)
{
    pthread_t th;
    pthread_attr_t attr;
    CHECK(pthread_attr_init(&attr) == 0);
    CHECK(pthread_attr_setstacksize(&attr, 512u * 1024u) == 0);
    SmallThreadResult res = {0};
    CHECK(pthread_create(&th, &attr, small_thread_entry, &res) == 0);
    CHECK(pthread_join(th, NULL) == 0);
    pthread_attr_destroy(&attr);

    CHECK(res.measured_avail > 0 && res.measured_avail <= 600u * 1024u);
    CHECK(res.effective_stack < res.measured_avail);
    CHECK(res.effective_stack <= 300u * 1024u);
    if (ASTER_DESKTOP_ENABLE && !MCU_OPTIMIZE) {
        CHECK(res.clamped);
    }
    CHECK(res.overflow_caught);
    printf("SMALL_PTHREAD native_avail=%zu effective_stack=%zu clamped=%d overflow_caught=%d\n",
           res.measured_avail, res.effective_stack, res.clamped ? 1 : 0, res.overflow_caught ? 1 : 0);
}
#endif

static void check_lazy_tier_semantics(void)
{
    const size_t MiB = 1024u * 1024u;
    const size_t limits[] = { 8u * MiB, 16u * MiB, 32u * MiB, SIZE_MAX };
    /* >=160B script exercising lazy closure capture, class #priv, UTF-8, and early SyntaxError */
    const char valid_script[] =
        "/* 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef */\n"
        "const 基值 = 20;\n"
        "class Box { #v = 22; getVal(x){ return this.#v + 基值 + x; } }\n"
        "function run(x){ const b = new Box(); return b.getVal(x); }\n"
        "if (run(0) !== 42) throw new Error('bad result');\n";
    /* >=160B script exercising nested lazy arrow pseudo-var closures (zero-ref & with-ref,
     * this/super/new.target/arguments, shadowed arguments, derived ctor TDZ) across all tiers. */
    const char nested_arrow_script[] =
        "/* 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef */\n"
        "const obj = { tag: 'OBJ', m(k) {\n"
        "  const f = () => { const g = () => { return this.tag; }; const h = () => { return this.tag + ':' + k; }; return g() + '|' + h(); };\n"
        "  return f();\n"
        "} };\n"
        "if (obj.m(9) !== 'OBJ|OBJ:9') throw new Error('nested this');\n"
        "function Ctor(k) {\n"
        "  const f = () => { const g = () => { return new.target === Ctor ? 'N' : 'C'; }; const h = () => { return (new.target ? new.target.name : '-') + ':' + k; }; return g() + '|' + h(); };\n"
        "  return { r: f() };\n"
        "}\n"
        "if (new Ctor(1).r !== 'N|Ctor:1' || Ctor(2).r !== 'C|-:2') throw new Error('nested new.target');\n"
        "class Base { constructor(v) { this.v = v; } say() { return 'B:' + this.v; } }\n"
        "class Sub extends Base {\n"
        "  extra = 100;\n"
        "  constructor(k) { const f = () => { const g = () => { super(k); }; g(); }; f(); }\n"
        "  m(p) {\n"
        "    const f = () => { const g = () => { return super.say(); }; const h = () => { return [this.v, super.say(), new.target === undefined, arguments[0], p].join(','); }; return g() + '/' + h(); };\n"
        "    return f();\n"
        "  }\n"
        "}\n"
        "const sub = new Sub(7);\n"
        "if (sub.v + sub.extra !== 107 || sub.m('P') !== 'B:7/7,B:7,true,P,P') throw new Error('nested super/args');\n"
        "function argsZero() { const f = () => { const g = () => { return arguments.length + ':' + arguments[0]; }; return g(); }; return f(); }\n"
        "function argsShadowLet() { { let arguments = 'LET'; const f = () => { const g = () => { return arguments; }; return g(); }; return f(); } }\n"
        "function argsShadowParam(arguments) { const f = () => { const g = () => { return arguments; }; return g(); }; return f(); }\n"
        "if (argsZero('a', 'b') !== '2:a' || argsShadowLet(1) !== 'LET' || argsShadowParam('P') !== 'P') throw new Error('nested arguments');\n"
        "class TdzSub extends Base {\n"
        "  constructor() {\n"
        "    const f = () => { const g = () => { return this; }; return g(); };\n"
        "    let ok = false; try { f(); } catch (e) { ok = (e instanceof ReferenceError); }\n"
        "    super(0); this.tdzOk = ok;\n"
        "  }\n"
        "}\n"
        "if (!new TdzSub().tdzOk) throw new Error('derived tdz');\n";
    const char invalid_script[] =
        "/* 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef */\n"
        "'use strict';\n"
        "function uncalled(){ eval = 1; }\n";
    const char invalid_nested_super[] =
        "/* 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef */\n"
        "class Base {} class Sub extends Base { m() { const f = () => { const g = () => { super(); }; return g; }; return f; } }\n";

    for (size_t i = 0; i < sizeof(limits) / sizeof(limits[0]); ++i) {
        AsterConfig cfg;
        aster_config_init(&cfg);
        cfg.platform = aster_posix_platform();
        cfg.memory_limit = limits[i];
        Aster *a = NULL; AsterDocument *d = NULL; AsterScript *s = NULL;
        LogState log = {0};
        OK(aster_create(&cfg, &a));
        OK(aster_document_create(a, &d));
        AsterScriptConfig jcfg = { .context = &log, .log = capture_log };
        OK(aster_script_create(d, &jcfg, &s));

        OK(aster_script_evaluate(s, valid_script, sizeof(valid_script) - 1u, "tier_valid.js", false));
        CHECK(log.errors == 0);

        OK(aster_script_evaluate(s, nested_arrow_script, sizeof(nested_arrow_script) - 1u, "tier_nested_arrow.js", false));
        CHECK(log.errors == 0);

        AsterStatus st = aster_script_evaluate(s, invalid_script, sizeof(invalid_script) - 1u, "tier_invalid.js", false);
        CHECK(st == ASTER_INVALID);
        CHECK(log.errors == 1);

        st = aster_script_evaluate(s, invalid_nested_super, sizeof(invalid_nested_super) - 1u, "tier_invalid_super.js", false);
        CHECK(st == ASTER_INVALID);
        CHECK(log.errors == 2);

        OK(aster_script_destroy(s));
        OK(aster_document_destroy(d));
        OK(aster_destroy(a));
    }
}

int main(void)
{
    check_tier_defaults();
    check_lazy_tier_semantics();
    check_deep_recursion_and_overflow_guard();
#if ASTER_DESKTOP_ENABLE && !MCU_OPTIMIZE && (defined(__APPLE__) || defined(__linux__))
    check_small_pthread_clamping();
#endif
    puts("PASS: QuickJS desktop memory/stack budgets, finite/non-desktop preservation, and native stack guard");
    return 0;
}
