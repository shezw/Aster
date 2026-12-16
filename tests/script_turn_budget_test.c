/* Aster | A S T E R | Per-turn script scheduling budget verification | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/aster.h"
#include "aster/document.h"
#include "aster/input.h"
#include "aster/script.h"
#include "posix.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
#define OK(x) do { AsterStatus test_s = (x); if (test_s != ASTER_OK) { fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, #x, aster_status_string(test_s)); exit(1); } } while (0)

typedef union { max_align_t alignment; size_t bytes; } TestBlock;
typedef struct { size_t calls, bytes, blocks; } TestMemory;

typedef struct {
    TestMemory memory;
    Aster *owner;
    AsterDocument *document;
    AsterScript *script;
    bool use_virtual_clock;
    uint64_t now_ns;
    uint64_t log_step_ns;
    size_t logs;
    size_t errors;
    uint64_t log_hash;
    size_t close_at_log;
    size_t reentry_at_log;
    bool saw_reentry_busy;
    bool expect_errors;
    char last_log[128];
} TestEnv;

static uint64_t fnv_update(uint64_t h, const char *data, size_t len)
{
    for (size_t i = 0; i < len; ++i) {
        h ^= (unsigned char)data[i];
        h *= UINT64_C(1099511628211);
    }
    h ^= 0x0au;
    h *= UINT64_C(1099511628211);
    return h;
}

static uint64_t env_now_ns(void *opaque)
{
    TestEnv *e = opaque;
    if (e->use_virtual_clock) return e->now_ns;
    return aster_posix_platform().now_ns(NULL);
}

static void *env_allocate(void *opaque, size_t bytes)
{
    TestEnv *e = opaque;
    ++e->memory.calls;
    TestBlock *b = malloc(sizeof(*b) + bytes);
    CHECK(b != NULL);
    b->bytes = bytes;
    e->memory.bytes += bytes;
    ++e->memory.blocks;
    return b + 1;
}

static void env_deallocate(void *opaque, void *ptr)
{
    if (!ptr) return;
    TestEnv *e = opaque;
    TestBlock *b = (TestBlock *)ptr - 1;
    CHECK(e->memory.blocks && e->memory.bytes >= b->bytes);
    e->memory.bytes -= b->bytes;
    --e->memory.blocks;
    free(b);
}

static void env_log(void *opaque, bool error, const char *text, size_t length)
{
    TestEnv *e = opaque;
    if (error) {
        ++e->errors;
        if (!e->expect_errors) {
            fprintf(stderr, "Unexpected JS error: %.*s\n", (int)length, text);
        }
        return;
    }
    ++e->logs;
    e->log_hash = fnv_update(e->log_hash, text, length);
    size_t copy = length < sizeof(e->last_log) - 1 ? length : sizeof(e->last_log) - 1;
    memcpy(e->last_log, text, copy);
    e->last_log[copy] = '\0';
    if (e->use_virtual_clock && e->log_step_ns) {
        e->now_ns += e->log_step_ns;
    }
    if (e->reentry_at_log && e->logs == e->reentry_at_log) {
        AsterTurnBudget b;
        aster_turn_budget_init(&b);
        AsterTurnReport nested = {0};
        AsterTurnState st = aster_pump_turn(e->owner, &b, &nested);
        CHECK(st == ASTER_TURN_BUSY && nested.status == ASTER_BUSY);
        e->saw_reentry_busy = true;
    }
    if (e->close_at_log && e->logs == e->close_at_log) {
        CHECK(aster_script_destroy(e->script) == ASTER_BUSY);
        aster_close(e->owner);
        CHECK(aster_destroy(e->owner) == ASTER_BUSY);
    }
}

static void env_init(TestEnv *e, bool virtual_clock, uint64_t execution_limit_ns)
{
    memset(e, 0, sizeof(*e));
    e->use_virtual_clock = virtual_clock;
    e->now_ns = UINT64_C(1000000);
    e->log_hash = UINT64_C(14695981039346656037);
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = e;
    cfg.platform.allocate = env_allocate;
    cfg.platform.deallocate = env_deallocate;
    cfg.platform.now_ns = env_now_ns;
    OK(aster_create(&cfg, &e->owner));
    OK(aster_document_create(e->owner, &e->document));
    AsterScriptConfig scfg = {
        .log = env_log,
        .context = e,
        .stack_limit = ASTER_TEST_STACK_LIMIT,
        .execution_limit_ns = execution_limit_ns
    };
    OK(aster_script_create(e->document, &scfg, &e->script));
    AsterHTMLParser *p = NULL;
    AsterHTMLOptions opts = {.scripting = true};
    OK(aster_html_parser_create(e->document, NULL, &opts, &p));
    static const char html[] = "<!doctype html><html><body><div id='app'></div></body></html>";
    OK(aster_html_parser_feed(p, html, sizeof(html) - 1, true));
    OK(aster_html_parser_destroy(p));
    /* Drain document startup load completion so tests begin from an idle document. */
    uint64_t startup_delay = 0;
    OK(aster_pump(e->owner, 16, &startup_delay));
    CHECK(startup_delay == UINT64_MAX && e->errors == 0);
}

static void env_eval(TestEnv *e, const char *code)
{
    OK(aster_script_evaluate(e->script, code, strlen(code), "budget-test.js", false));
}

static char *env_serialize_dom(TestEnv *e, size_t *out_len)
{
    char *html = NULL;
    size_t len = 0;
    OK(aster_node_serialize(aster_document_node(e->document), false, &html, &len));
    char *copy = malloc(len + 1);
    CHECK(copy != NULL);
    memcpy(copy, html, len);
    copy[len] = '\0';
    aster_free(e->owner, html);
    if (out_len) *out_len = len;
    return copy;
}

static void env_destroy(TestEnv *e)
{
    aster_close(e->owner);
    CHECK(aster_memory_stats(e->owner).live_blocks == 1);
    OK(aster_destroy(e->owner));
    CHECK(e->memory.bytes == 0 && e->memory.blocks == 0);
}

static void test_invalid_and_default_regression(void)
{
    AsterTurnBudget b;
    aster_turn_budget_init(&b);
    CHECK(b.max_tasks == 64 && b.max_microtasks == 0 && b.time_budget_ns == 0);
    CHECK(strcmp(aster_turn_state_string(ASTER_TURN_COMPLETE), "complete") == 0);
    CHECK(strcmp(aster_turn_state_string(ASTER_TURN_YIELDED), "yielded") == 0);
    CHECK(strcmp(aster_turn_state_string(ASTER_TURN_LIMIT), "limit exceeded") == 0);
    CHECK(strcmp(aster_turn_state_string(ASTER_TURN_CLOSED), "closed") == 0);
    CHECK(strcmp(aster_turn_state_string(ASTER_TURN_BUSY), "busy") == 0);
    CHECK(strcmp(aster_turn_state_string(ASTER_TURN_ERROR), "error") == 0);
    CHECK(strcmp(aster_turn_state_string((AsterTurnState)99), "unknown") == 0);

    TestEnv e;
    env_init(&e, true, UINT64_C(5000000000));
    AsterTurnReport r = {0};
    CHECK(aster_pump_turn(NULL, &b, &r) == ASTER_TURN_ERROR && r.status == ASTER_INVALID);
    CHECK(aster_pump_turn(e.owner, NULL, &r) == ASTER_TURN_ERROR && r.status == ASTER_INVALID);
    AsterTurnBudget zero_tasks = {.max_tasks = 0, .max_microtasks = 10};
    CHECK(aster_pump_turn(e.owner, &zero_tasks, &r) == ASTER_TURN_ERROR && r.status == ASTER_INVALID);

    /* Idle turn completes cleanly. */
    CHECK(aster_pump_turn(e.owner, &b, &r) == ASTER_TURN_COMPLETE);
    CHECK(r.status == ASTER_OK && r.pending == ASTER_TURN_PENDING_NONE);
    CHECK(r.next_delay_ns == UINT64_MAX && r.tasks_run == 0 && r.microtasks_run == 0);

    /* Legacy aster_pump_for(..., task_batch_ns=0, ...) still drains complete microtask checkpoints. */
    e.log_step_ns = UINT64_C(100000);
    env_eval(&e,
        "setTimeout(() => {"
        "  let p = Promise.resolve(0);"
        "  for (let i = 0; i < 200; i++) p = p.then(v => { console.log('m:' + v); return v + 1; });"
        "  p.then(v => console.log('done:' + v));"
        "}, 0);");
    uint64_t delay = 0;
    OK(aster_pump_for(e.owner, 64, 0, &delay));
    CHECK(delay == UINT64_MAX);
    CHECK(e.logs == 201 && strcmp(e.last_log, "done:200") == 0 && e.errors == 0);
    env_destroy(&e);
    puts("[PASS] invalid arguments, idle turn, and default aster_pump_for contract");
}

typedef struct {
    size_t turns;
    size_t yields;
    size_t total_microtasks;
    size_t max_turn_microtasks;
    uint64_t max_turn_ns;
    uint64_t total_ns;
    size_t logs;
    uint64_t log_hash;
    char *dom;
} ChainMetrics;

static void run_heavy_chain(int mode, ChainMetrics *out)
{
    static const char workload[] =
        "const app = document.getElementById('app');"
        "let obsCount = 0;"
        "const mo = new MutationObserver(recs => { obsCount += recs.length; });"
        "mo.observe(app, { childList: true, attributes: true });"
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 600; i++) {"
        "  p = p.then(v => {"
        "    if ((v % 20) === 0) {"
        "      const el = document.createElement('span');"
        "      el.textContent = 'row-' + v;"
        "      app.appendChild(el);"
        "    }"
        "    if ((v % 10) === 0) queueMicrotask(() => console.log('fan:' + v));"
        "    console.log('step:' + v);"
        "    return v + 1;"
        "  });"
        "}"
        "p.then(v => {"
        "  app.setAttribute('data-steps', String(v));"
        "  app.setAttribute('data-obs', String(obsCount));"
        "  console.log('final:' + v + ':obs=' + obsCount);"
        "});";

    memset(out, 0, sizeof(*out));
    TestEnv e;
    env_init(&e, true, UINT64_C(5000000000));
    e.log_step_ns = UINT64_C(500000); /* 0.5 ms deterministic virtual cost per log */
    env_eval(&e, workload);

    if (mode == 0) {
        /* Baseline: legacy aster_pump_for with 4 ms task_batch_ns cannot slice microtasks. */
        uint64_t t0 = e.now_ns;
        uint64_t delay = 0;
        OK(aster_pump_for(e.owner, 64, UINT64_C(4000000), &delay));
        uint64_t dt = e.now_ns - t0;
        CHECK(delay == UINT64_MAX);
        out->turns = 1;
        out->yields = 0;
        out->max_turn_ns = dt;
        out->total_ns = dt;
    } else {
        AsterTurnBudget b;
        aster_turn_budget_init(&b);
        b.max_tasks = 64;
        if (mode == 1) {
            b.max_microtasks = 40;
        } else {
            b.time_budget_ns = UINT64_C(4000000); /* 4 ms soft slice */
        }
        for (;;) {
            AsterTurnReport r = {0};
            AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
            ++out->turns;
            out->total_microtasks += r.microtasks_run;
            if (r.microtasks_run > out->max_turn_microtasks) out->max_turn_microtasks = r.microtasks_run;
            if (r.elapsed_ns > out->max_turn_ns) out->max_turn_ns = r.elapsed_ns;
            out->total_ns += r.elapsed_ns;
            if (st == ASTER_TURN_YIELDED) {
                ++out->yields;
                CHECK(r.status == ASTER_OK);
                CHECK(r.next_delay_ns == 0);
                CHECK(r.pending != ASTER_TURN_PENDING_NONE);
                if (mode == 1) CHECK(r.microtasks_run <= 40);
                if (mode == 2) CHECK(r.elapsed_ns <= UINT64_C(5500000));
                /* Simulate host doing 2 ms of work between turns without affecting script progress. */
                e.now_ns += UINT64_C(2000000);
                continue;
            }
            CHECK(st == ASTER_TURN_COMPLETE && r.status == ASTER_OK);
            CHECK(r.pending == ASTER_TURN_PENDING_NONE && r.next_delay_ns == UINT64_MAX);
            break;
        }
    }
    CHECK(e.errors == 0);
    CHECK(e.logs == 661);
    out->logs = e.logs;
    out->log_hash = e.log_hash;
    out->dom = env_serialize_dom(&e, NULL);
    env_destroy(&e);
}

static void test_heavy_chain_baseline_vs_budgeted(void)
{
    ChainMetrics base, by_count, by_time;
    run_heavy_chain(0, &base);
    run_heavy_chain(1, &by_count);
    run_heavy_chain(2, &by_time);

    CHECK(base.turns == 1 && base.max_turn_ns >= UINT64_C(300000000));
    CHECK(by_count.turns > 10 && by_count.yields == by_count.turns - 1);
    CHECK(by_count.max_turn_microtasks == 40);
    CHECK(by_count.max_turn_ns < base.max_turn_ns / 8);
    CHECK(by_time.turns > 50 && by_time.yields == by_time.turns - 1);
    CHECK(by_time.max_turn_ns <= UINT64_C(5500000));
    CHECK(by_time.max_turn_ns < base.max_turn_ns / 50);

    CHECK(by_count.logs == base.logs && by_count.log_hash == base.log_hash);
    CHECK(by_time.logs == base.logs && by_time.log_hash == base.log_hash);
    CHECK(strcmp(by_count.dom, base.dom) == 0);
    CHECK(strcmp(by_time.dom, base.dom) == 0);

    printf("[COMPARE virtual-clock 600-step Promise+DOM+MO chain]\n");
    printf("  baseline (aster_pump_for 4ms): turns=%zu yields=%zu max_turn=%.2fms total=%.2fms logs=%zu\n",
           base.turns, base.yields, (double)base.max_turn_ns / 1e6, (double)base.total_ns / 1e6, base.logs);
    printf("  budgeted (max_microtasks=40):  turns=%zu yields=%zu max_mt=%zu total_mt=%zu max_turn=%.2fms\n",
           by_count.turns, by_count.yields, by_count.max_turn_microtasks, by_count.total_microtasks,
           (double)by_count.max_turn_ns / 1e6);
    printf("  budgeted (time_budget=4ms):    turns=%zu yields=%zu max_mt=%zu total_mt=%zu max_turn=%.2fms\n",
           by_time.turns, by_time.yields, by_time.max_turn_microtasks, by_time.total_microtasks,
           (double)by_time.max_turn_ns / 1e6);

    free(base.dom);
    free(by_count.dom);
    free(by_time.dom);
    puts("[PASS] baseline vs budgeted heavy chain: bounded CPU burst & identical DOM/order");
}

typedef struct {
    TestEnv *env;
    int input_events;
    int native_timers;
    bool check_reentry;
    bool saw_busy;
} HostCallbacks;

static void host_input_cb(Aster *a, const AsterInput *ev, void *ctx)
{
    (void)a;
    (void)ev;
    HostCallbacks *hc = ctx;
    ++hc->input_events;
    static const char tag[] = "HOST:input";
    hc->env->log_hash = fnv_update(hc->env->log_hash, tag, sizeof(tag) - 1);
    ++hc->env->logs;
}

static void host_timer_cb(Aster *a, void *ctx)
{
    HostCallbacks *hc = ctx;
    ++hc->native_timers;
    static const char tag[] = "HOST:timer";
    hc->env->log_hash = fnv_update(hc->env->log_hash, tag, sizeof(tag) - 1);
    ++hc->env->logs;
    if (hc->check_reentry) {
        AsterTurnBudget b;
        aster_turn_budget_init(&b);
        AsterTurnReport nested = {0};
        CHECK(aster_pump_turn(a, &b, &nested) == ASTER_TURN_BUSY && nested.status == ASTER_BUSY);
        hc->saw_busy = true;
    }
}

static void run_interleaving_scenario(bool budgeted, bool with_raf,
                                      uint64_t *out_hash, size_t *out_logs)
{
    TestEnv e;
    env_init(&e, true, UINT64_C(5000000000));
    HostCallbacks hc = {.env = &e};
    OK(aster_input_handler(e.owner, host_input_cb, &hc));

    env_eval(&e,
        "let m1Done = false, t2Ran = false, raf1Done = false, rafBeforeT2 = false;"
        "setTimeout(() => {"
        "  console.log('T1:start');"
        "  let p = Promise.resolve(0);"
        "  for (let i = 0; i < 120; i++) p = p.then(v => { console.log('M1:' + v); return v + 1; });"
        "  p.then(() => { m1Done = true; console.log('M1:end'); });"
        "}, 0);"
        "setTimeout(() => {"
        "  if (!m1Done) throw Error('T2 overtook M1 microtasks');"
        "  t2Ran = true;"
        "  console.log('T2:run');"
        "}, 0);");
    if (with_raf) {
        env_eval(&e,
            "requestAnimationFrame(() => {"
            "  if (!m1Done) throw Error('RAF1 overtook M1 microtasks');"
            "  if (!t2Ran) rafBeforeT2 = true;"
            "  console.log('RAF1:start');"
            "  let p = Promise.resolve(0);"
            "  for (let i = 0; i < 80; i++) p = p.then(v => { console.log('RM1:' + v); return v + 1; });"
            "  p.then(() => { raf1Done = true; console.log('RM1:end'); });"
            "});"
            "requestAnimationFrame(() => {"
            "  if (!raf1Done) throw Error('RAF2 overtook RAF1 microtasks');"
            "  console.log('RAF2:run');"
            "});");
    }
    OK(aster_input_post(e.owner, &(AsterInput){.type = ASTER_FOCUS_IN}));
    uint64_t tid = 0;
    OK(aster_timer_start(e.owner, 0, 0, host_timer_cb, &hc, &tid));

    if (!budgeted) {
        uint64_t delay = 0;
        OK(aster_pump(e.owner, 64, &delay));
        CHECK(delay == UINT64_MAX);
    } else {
        AsterTurnBudget b = {.max_tasks = 8, .max_microtasks = 25, .time_budget_ns = 0};
        size_t yields = 0;
        bool saw_microtask_pending = false;
        for (;;) {
            AsterTurnReport r = {0};
            AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
            if (st == ASTER_TURN_YIELDED) {
                ++yields;
                CHECK(r.next_delay_ns == 0 && r.pending != ASTER_TURN_PENDING_NONE);
                if (r.pending & ASTER_TURN_PENDING_MICROTASKS) saw_microtask_pending = true;
                CHECK(r.microtasks_run <= 25);
                continue;
            }
            CHECK(st == ASTER_TURN_COMPLETE && r.next_delay_ns == UINT64_MAX);
            break;
        }
        CHECK(yields >= (with_raf ? 8u : 4u) && saw_microtask_pending);
        if (with_raf) {
            /* Due rAF must be serviced once M1 drains instead of being starved behind T2. */
            env_eval(&e, "if (!rafBeforeT2 || !raf1Done || !t2Ran) throw Error('render fairness broken');");
        }
    }
    CHECK(e.errors == 0 && hc.input_events == 1 && hc.native_timers == 1);
    *out_hash = e.log_hash;
    *out_logs = e.logs;
    env_destroy(&e);
}

static void test_ordering_invariants_tasks_input_raf(void)
{
    uint64_t base_hash = 0, bud_hash = 0;
    size_t base_logs = 0, bud_logs = 0;
    run_interleaving_scenario(false, false, &base_hash, &base_logs);
    run_interleaving_scenario(true, false, &bud_hash, &bud_logs);
    CHECK(base_logs == bud_logs && base_hash == bud_hash);

    run_interleaving_scenario(false, true, &base_hash, &base_logs);
    run_interleaving_scenario(true, true, &bud_hash, &bud_logs);
    CHECK(base_logs == bud_logs);
    puts("[PASS] task/input/rAF interleaving: never overtakes incomplete microtasks and avoids render starvation");
}

static void test_backlog_recovery_and_mixed_pump(void)
{
    static const char backlog_js[] =
        "let done = 0, ticks = 0;"
        "for (let t = 0; t < 20; t++) {"
        "  setTimeout(() => {"
        "    console.log('bt:' + t);"
        "    let p = Promise.resolve(0);"
        "    for (let m = 0; m < 15; m++) p = p.then(v => { console.log('bm:' + t + ':' + v); return v + 1; });"
        "    p.then(() => { ++done; });"
        "  }, 0);"
        "}"
        "const iv = setInterval(() => {"
        "  console.log('iv:' + ticks);"
        "  if (++ticks >= 3) clearInterval(iv);"
        "}, 0);";

    TestEnv base, bud;
    env_init(&base, true, UINT64_C(5000000000));
    env_eval(&base, backlog_js);
    uint64_t delay = 0;
    OK(aster_pump(base.owner, 256, &delay));
    CHECK(delay == UINT64_MAX && base.errors == 0);

    env_init(&bud, true, UINT64_C(5000000000));
    env_eval(&bud, backlog_js);
    AsterTurnBudget b = {.max_tasks = 2, .max_microtasks = 18, .time_budget_ns = 0};
    size_t turns = 0, yields = 0, total_tasks = 0, total_microtasks = 0;
    size_t max_turn_tasks = 0, max_turn_microtasks = 0;
    for (;;) {
        AsterTurnReport r = {0};
        AsterTurnState st = aster_pump_turn(bud.owner, &b, &r);
        ++turns;
        total_tasks += r.tasks_run;
        total_microtasks += r.microtasks_run;
        if (r.tasks_run > max_turn_tasks) max_turn_tasks = r.tasks_run;
        if (r.microtasks_run > max_turn_microtasks) max_turn_microtasks = r.microtasks_run;
        if (st == ASTER_TURN_YIELDED) {
            ++yields;
            CHECK(r.tasks_run <= 2 && r.microtasks_run <= 18);
            CHECK(r.pending != ASTER_TURN_PENDING_NONE && r.next_delay_ns == 0);
            continue;
        }
        CHECK(st == ASTER_TURN_COMPLETE && r.pending == ASTER_TURN_PENDING_NONE && r.next_delay_ns == UINT64_MAX);
        break;
    }
    CHECK(bud.errors == 0 && bud.logs == base.logs && bud.log_hash == base.log_hash);
    CHECK(yields > 0 && yields == turns - 1);
    CHECK(total_tasks == 23 && total_microtasks >= 320);
    CHECK(max_turn_tasks <= 2 && max_turn_microtasks <= 18 && turns >= 18);
    env_destroy(&base);
    env_destroy(&bud);

    /* Mixed-mode continuity: yield via aster_pump_turn, then finish via legacy aster_pump. */
    TestEnv mix;
    env_init(&mix, true, UINT64_C(5000000000));
    env_eval(&mix,
        "let finished = false;"
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 120; i++) p = p.then(v => { console.log('x:' + v); return v + 1; });"
        "p.then(() => { finished = true; console.log('x:done'); });"
        "setTimeout(() => { if (!finished) throw Error('timer beat microtasks'); console.log('x:timer'); }, 0);");
    AsterTurnBudget mb = {.max_tasks = 4, .max_microtasks = 30, .time_budget_ns = 0};
    AsterTurnReport mr = {0};
    CHECK(aster_pump_turn(mix.owner, &mb, &mr) == ASTER_TURN_YIELDED);
    CHECK((mr.pending & ASTER_TURN_PENDING_MICROTASKS) != 0 && mix.logs < 120);
    CHECK(aster_pump_turn(mix.owner, &mb, &mr) == ASTER_TURN_YIELDED);
    CHECK((mr.pending & ASTER_TURN_PENDING_MICROTASKS) != 0 && mix.logs < 120);
    OK(aster_pump(mix.owner, 64, &delay));
    CHECK(delay == UINT64_MAX && mix.errors == 0 && mix.logs == 122 && strcmp(mix.last_log, "x:timer") == 0);
    env_destroy(&mix);

    /* Mixed-mode continuity: yield via aster_pump_turn, then finish via direct aster_script_checkpoint. */
    TestEnv cp;
    env_init(&cp, true, UINT64_C(5000000000));
    env_eval(&cp,
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 80; i++) p = p.then(v => { console.log('c:' + v); return v + 1; });"
        "p.then(() => console.log('c:done'));");
    CHECK(aster_pump_turn(cp.owner, &mb, &mr) == ASTER_TURN_YIELDED);
    CHECK(cp.logs < 80);
    OK(aster_script_checkpoint(cp.script));
    CHECK(cp.errors == 0 && cp.logs == 81 && strcmp(cp.last_log, "c:done") == 0);
    CHECK(aster_pump_turn(cp.owner, &mb, &mr) == ASTER_TURN_COMPLETE);
    env_destroy(&cp);
    puts("[PASS] backlog recovery and mixed aster_pump_turn -> aster_pump/checkpoint continuity");
}

static void test_exceptions_and_promise_rejections(void)
{
    /* A: Uncaught exception inside queueMicrotask mid-chain is reported, never swallowed, and remaining steps finish. */
    TestEnv e;
    env_init(&e, true, UINT64_C(5000000000));
    e.expect_errors = true;
    env_eval(&e,
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 80; i++) {"
        "  p = p.then(v => {"
        "    if (v === 25) queueMicrotask(() => { throw new Error('expected-mid-chain'); });"
        "    console.log('ok:' + v);"
        "    return v + 1;"
        "  });"
        "}"
        "p.then(v => console.log('after-err:' + v));");
    AsterTurnBudget b = {.max_tasks = 8, .max_microtasks = 15, .time_budget_ns = 0};
    bool saw_exception_flag = false;
    for (;;) {
        AsterTurnReport r = {0};
        AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
        if (r.had_script_exception) saw_exception_flag = true;
        if (st == ASTER_TURN_YIELDED) continue;
        CHECK(st == ASTER_TURN_COMPLETE);
        break;
    }
    CHECK(e.errors == 1 && saw_exception_flag);
    CHECK(e.logs == 81 && strcmp(e.last_log, "after-err:80") == 0);
    env_destroy(&e);

    /* B: Late-handled rejection across yield boundaries must NOT fire spurious unhandledrejection. */
    env_init(&e, true, UINT64_C(5000000000));
    env_eval(&e,
        "let unhandled = 0, caught = '';"
        "window.onunhandledrejection = () => { ++unhandled; };"
        "let lateP = null;"
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 60; i++) {"
        "  p = p.then(v => {"
        "    if (v === 5) lateP = Promise.reject(new Error('caught-across-yield'));"
        "    if (v === 45) lateP.catch(err => { caught = err.message; console.log('caught:' + caught); });"
        "    return v + 1;"
        "  });"
        "}"
        "p.then(() => console.log('late-done:' + unhandled));");
    for (;;) {
        AsterTurnReport r = {0};
        AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
        if (st == ASTER_TURN_YIELDED) continue;
        CHECK(st == ASTER_TURN_COMPLETE);
        break;
    }
    CHECK(e.errors == 0 && e.logs == 2 && strcmp(e.last_log, "late-done:0") == 0);
    env_destroy(&e);

    /* C: Truly unhandled rejection across yield boundary fires unhandledrejection after microtasks complete. */
    env_init(&e, true, UINT64_C(5000000000));
    e.expect_errors = true;
    env_eval(&e,
        "let chainEnded = false;"
        "window.onunhandledrejection = ev => {"
        "  if (!chainEnded) throw Error('unhandledrejection fired before chain finished');"
        "  console.log('ur:' + ev.reason.message);"
        "};"
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 50; i++) {"
        "  p = p.then(v => {"
        "    if (v === 5) Promise.reject(new Error('uncaught-across-yield'));"
        "    if (v === 49) { chainEnded = true; console.log('chain-end'); }"
        "    return v + 1;"
        "  });"
        "}");
    size_t yields = 0;
    for (;;) {
        AsterTurnReport r = {0};
        AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
        if (st == ASTER_TURN_YIELDED) { ++yields; continue; }
        CHECK(st == ASTER_TURN_COMPLETE);
        break;
    }
    CHECK(yields >= 3 && e.errors == 1 && e.logs == 2 && strcmp(e.last_log, "ur:uncaught-across-yield") == 0);
    env_destroy(&e);
    puts("[PASS] exceptions and Promise rejections (caught and uncaught) across yield boundaries");
}

static void test_true_timeout_and_non_termination(void)
{
    /* A: Virtual clock infinite Promise chain - hard execution_limit_ns is NEVER reset across yields! */
    TestEnv e;
    env_init(&e, true, UINT64_C(20000000)); /* 20 ms hard limit */
    e.expect_errors = true;
    e.log_step_ns = UINT64_C(1000000); /* 1 ms active virtual time per microtask */
    env_eval(&e, "function inf(){ console.log('tick'); Promise.resolve().then(inf); } Promise.resolve().then(inf);");
    AsterTurnBudget b = {.max_tasks = 16, .max_microtasks = 0, .time_budget_ns = UINT64_C(3000000)}; /* 3 ms slice */
    size_t yields = 0;
    AsterTurnState final_state = ASTER_TURN_COMPLETE;
    AsterTurnReport last = {0};
    for (size_t i = 0; i < 50; ++i) {
        final_state = aster_pump_turn(e.owner, &b, &last);
        if (final_state == ASTER_TURN_YIELDED) {
            ++yields;
            /* Idle host time between turns does not reset or bypass cumulative script execution. */
            e.now_ns += UINT64_C(50000000);
            continue;
        }
        break;
    }
    CHECK(yields >= 5 && yields <= 10);
    CHECK(final_state == ASTER_TURN_LIMIT && last.status == ASTER_LIMIT);
    CHECK(!last.had_script_exception && e.errors == 1);
    CHECK(e.logs >= 18 && e.logs <= 22);
    env_destroy(&e);

    /* B: Real monotonic clock infinite Promise chain with count budget -> must hit ASTER_TURN_LIMIT. */
    env_init(&e, false, UINT64_C(40000000)); /* 40 ms hard limit */
    e.expect_errors = true;
    env_eval(&e, "let n=0; function spin(){ ++n; Promise.resolve().then(spin); } Promise.resolve().then(spin);");
    AsterTurnBudget rb = {.max_tasks = 16, .max_microtasks = 200, .time_budget_ns = 0};
    yields = 0;
    final_state = ASTER_TURN_COMPLETE;
    for (size_t i = 0; i < 100000; ++i) {
        final_state = aster_pump_turn(e.owner, &rb, &last);
        if (final_state == ASTER_TURN_YIELDED) { ++yields; continue; }
        break;
    }
    CHECK(final_state == ASTER_TURN_LIMIT && last.status == ASTER_LIMIT);
    CHECK(!last.had_script_exception && e.errors == 1);
    env_destroy(&e);

    /* C1: Indivisible synchronous infinite loop in setTimeout -> ASTER_TURN_LIMIT (single diagnostic, not JS exception). */
    env_init(&e, false, UINT64_C(30000000)); /* 30 ms hard limit */
    e.expect_errors = true;
    env_eval(&e, "setTimeout(() => { while (true) {} }, 0);");
    AsterTurnBudget sb = {.max_tasks = 8, .max_microtasks = 0, .time_budget_ns = UINT64_C(4000000)};
    final_state = aster_pump_turn(e.owner, &sb, &last);
    CHECK(final_state == ASTER_TURN_LIMIT && last.status == ASTER_LIMIT && !last.had_script_exception && e.errors == 1);
    env_destroy(&e);

    /* C2: Indivisible synchronous infinite loop in Promise reaction -> ASTER_TURN_LIMIT (single diagnostic). */
    env_init(&e, false, UINT64_C(30000000));
    e.expect_errors = true;
    env_eval(&e, "Promise.resolve().then(() => { while (true) {} });");
    final_state = aster_pump_turn(e.owner, &sb, &last);
    CHECK(final_state == ASTER_TURN_LIMIT && last.status == ASTER_LIMIT && !last.had_script_exception && e.errors == 1);
    env_destroy(&e);

    /* C2b: Indivisible synchronous infinite loop in queueMicrotask -> single diagnostic, never duplicated. */
    env_init(&e, false, UINT64_C(30000000));
    e.expect_errors = true;
    env_eval(&e, "queueMicrotask(() => { while (true) {} });");
    final_state = aster_pump_turn(e.owner, &sb, &last);
    CHECK(final_state == ASTER_TURN_LIMIT && last.status == ASTER_LIMIT && !last.had_script_exception && e.errors == 1);
    env_destroy(&e);

    /* C3: Legacy aster_pump on synchronous infinite loop in setTimeout -> ASTER_LIMIT. */
    env_init(&e, false, UINT64_C(30000000));
    e.expect_errors = true;
    env_eval(&e, "setTimeout(() => { while (true) {} }, 0);");
    uint64_t delay = 0;
    CHECK(aster_pump(e.owner, 8, &delay) == ASTER_LIMIT && e.errors == 1);
    env_destroy(&e);

    /* D: Normal JS exception followed by hard interrupt in the same turn reports both distinctly. */
    env_init(&e, false, UINT64_C(30000000));
    e.expect_errors = true;
    env_eval(&e,
        "queueMicrotask(() => { throw new Error('normal-before-interrupt'); });"
        "Promise.resolve().then(() => { while (true) {} });");
    final_state = aster_pump_turn(e.owner, &sb, &last);
    CHECK(final_state == ASTER_TURN_LIMIT && last.status == ASTER_LIMIT && last.had_script_exception && e.errors == 2);
    env_destroy(&e);

    puts("[PASS] true timeout and non-termination: hard limit preserved across yields and distinct from JS exceptions");
}

static void test_close_reentry_and_cleanup(void)
{
    /* A: Re-entry from JS log callback and native timer callback -> ASTER_TURN_BUSY. */
    TestEnv e;
    env_init(&e, true, UINT64_C(5000000000));
    e.reentry_at_log = 5;
    HostCallbacks hc = {.env = &e, .check_reentry = true};
    uint64_t tid = 0;
    OK(aster_timer_start(e.owner, 0, 0, host_timer_cb, &hc, &tid));
    env_eval(&e,
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 30; i++) p = p.then(v => { console.log('re:' + v); return v + 1; });");
    AsterTurnBudget b = {.max_tasks = 8, .max_microtasks = 10, .time_budget_ns = 0};
    for (;;) {
        AsterTurnReport r = {0};
        AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
        if (st == ASTER_TURN_YIELDED) continue;
        CHECK(st == ASTER_TURN_COMPLETE);
        break;
    }
    CHECK(e.saw_reentry_busy && hc.saw_busy && e.errors == 0 && e.logs == 31);
    env_destroy(&e);

    /* B: Close from inside microtask callback mid-chain -> ASTER_TURN_CLOSED, no further work runs. */
    env_init(&e, true, UINT64_C(5000000000));
    e.close_at_log = 12;
    env_eval(&e,
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 100; i++) p = p.then(v => { console.log('cl:' + v); return v + 1; });"
        "setTimeout(() => console.log('must-not-run'), 0);");
    AsterTurnReport r = {0};
    AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
    CHECK(st == ASTER_TURN_YIELDED && e.logs == 10);
    st = aster_pump_turn(e.owner, &b, &r);
    CHECK(st == ASTER_TURN_CLOSED && r.status == ASTER_CLOSED && e.logs == 12);
    CHECK(aster_pump_turn(e.owner, &b, &r) == ASTER_TURN_CLOSED && e.logs == 12);
    CHECK(e.errors == 0);
    env_destroy(&e);

    /* C: Close/destroy between yielded turns while heavy state (microtasks, timers, rAF, rejection) is queued. */
    env_init(&e, true, UINT64_C(5000000000));
    env_eval(&e,
        "Promise.reject(new Error('dropped-on-close'));"
        "for (let i = 0; i < 10; i++) setTimeout(() => {}, 0);"
        "for (let i = 0; i < 5; i++) requestAnimationFrame(() => {});"
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 300; i++) p = p.then(v => { console.log('q:' + v); return v + 1; });");
    CHECK(aster_pump_turn(e.owner, &b, &r) == ASTER_TURN_YIELDED);
    CHECK(e.logs == 10 && (r.pending & ASTER_TURN_PENDING_MICROTASKS) != 0);
    env_destroy(&e);

    /* D: Destroy and replace AsterScript between yielded turns without closing Aster. */
    env_init(&e, true, UINT64_C(5000000000));
    env_eval(&e,
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 200; i++) p = p.then(v => { console.log('old:' + v); return v + 1; });");
    CHECK(aster_pump_turn(e.owner, &b, &r) == ASTER_TURN_YIELDED);
    OK(aster_script_destroy(e.script));
    e.script = NULL;
    AsterScriptConfig scfg = {.log = env_log, .context = &e, .stack_limit = ASTER_TEST_STACK_LIMIT};
    OK(aster_script_create(e.document, &scfg, &e.script));
    env_eval(&e, "Promise.resolve().then(() => console.log('fresh-realm'));");
    CHECK(aster_pump_turn(e.owner, &b, &r) == ASTER_TURN_COMPLETE);
    CHECK(strcmp(e.last_log, "fresh-realm") == 0 && e.errors == 0);
    env_destroy(&e);

    puts("[PASS] re-entry guard, mid-chain close, between-turn destroy, and realm replacement");
}

static void test_real_clock_spa_hydration_comparison(void)
{
    static const char spa_js[] =
        "const root = document.getElementById('app');"
        "let items = 0;"
        "let p = Promise.resolve(0);"
        "for (let i = 0; i < 2500; i++) {"
        "  p = p.then(v => {"
        "    let acc = 0;"
        "    for (let k = 0; k < 40; k++) acc += (v + k) & 7;"
        "    if ((v % 25) === 0) {"
        "      const node = document.createElement('div');"
        "      node.setAttribute('data-acc', String(acc));"
        "      node.textContent = 'card-' + v;"
        "      root.appendChild(node);"
        "      ++items;"
        "    }"
        "    return v + 1;"
        "  });"
        "}"
        "p.then(v => root.setAttribute('data-done', v + ':' + items));";

    TestEnv base, bud;
    env_init(&base, false, UINT64_C(5000000000));
    env_eval(&base, spa_js);
    uint64_t t0 = aster_now_ns(base.owner);
    uint64_t delay = 0;
    OK(aster_pump_for(base.owner, 64, UINT64_C(2000000), &delay));
    uint64_t base_turn_ns = aster_now_ns(base.owner) - t0;
    CHECK(delay == UINT64_MAX && base.errors == 0);
    size_t base_peak = aster_memory_stats(base.owner).peak_bytes;
    CHECK(base_peak <= ASTER_DEFAULT_MEMORY_LIMIT);
    char *base_dom = env_serialize_dom(&base, NULL);
    env_destroy(&base);

    env_init(&bud, false, UINT64_C(5000000000));
    env_eval(&bud, spa_js);
    AsterTurnBudget b = {.max_tasks = 64, .max_microtasks = 0, .time_budget_ns = UINT64_C(1000000)}; /* 1 ms */
    size_t turns = 0, yields = 0, total_mt = 0, max_mt = 0;
    uint64_t max_turn_ns = 0;
    for (;;) {
        AsterTurnReport r = {0};
        AsterTurnState st = aster_pump_turn(bud.owner, &b, &r);
        ++turns;
        total_mt += r.microtasks_run;
        if (r.microtasks_run > max_mt) max_mt = r.microtasks_run;
        if (r.elapsed_ns > max_turn_ns) max_turn_ns = r.elapsed_ns;
        if (st == ASTER_TURN_YIELDED) { ++yields; continue; }
        CHECK(st == ASTER_TURN_COMPLETE && r.next_delay_ns == UINT64_MAX);
        break;
    }
    CHECK(bud.errors == 0);
    size_t bud_peak = aster_memory_stats(bud.owner).peak_bytes;
    CHECK(bud_peak <= ASTER_DEFAULT_MEMORY_LIMIT);
    char *bud_dom = env_serialize_dom(&bud, NULL);
    CHECK(strcmp(base_dom, bud_dom) == 0);
    CHECK(total_mt >= 2501);
    env_destroy(&bud);

    printf("[COMPARE real-clock 2500-step SPA hydration (8 MiB budget)]\n");
    printf("  baseline (aster_pump_for 2ms): turns=1 max_turn=%.2fms heap_peak=%zu B\n",
           (double)base_turn_ns / 1e6, base_peak);
    printf("  budgeted (time_budget=1ms):    turns=%zu yields=%zu total_mt=%zu max_mt=%zu max_turn=%.2fms heap_peak=%zu B\n",
           turns, yields, total_mt, max_mt, (double)max_turn_ns / 1e6, bud_peak);

    free(base_dom);
    free(bud_dom);
    puts("[PASS] real-clock 2500-step SPA hydration: identical DOM within 8 MiB budget");
}

static void test_render_fairness_and_css_motion_dispatch(void)
{
    /* 1: Count-budget repro: 1 rAF + 250 setTimeout(() => Promise.resolve().then(() => ++n), 0),
     * max_tasks=64, max_microtasks=1 -> frame must run on turn 2 (frame:1), never starved to turn 251. */
    TestEnv e;
    env_init(&e, true, UINT64_C(5000000000));
    env_eval(&e,
        "let n = 0, frameSeen = -1;"
        "requestAnimationFrame(() => { frameSeen = n; console.log('frame:' + n); });"
        "for (let i = 0; i < 250; i++) {"
        "  setTimeout(() => { Promise.resolve().then(() => { ++n; }); }, 0);"
        "}");
    AsterTurnBudget b = {.max_tasks = 64, .max_microtasks = 1, .time_budget_ns = 0};
    AsterTurnReport r = {0};
    AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
    CHECK(st == ASTER_TURN_YIELDED && r.tasks_run == 1 && r.microtasks_run == 1);
    CHECK(r.pending == (ASTER_TURN_PENDING_TASKS | ASTER_TURN_PENDING_RENDER) && e.logs == 0);
    st = aster_pump_turn(e.owner, &b, &r);
    CHECK(st == ASTER_TURN_YIELDED && e.logs == 1 && strcmp(e.last_log, "frame:1") == 0);
    CHECK((r.pending & ASTER_TURN_PENDING_RENDER) == 0 && (r.pending & ASTER_TURN_PENDING_TASKS) != 0);
    size_t turns = 2;
    while (st == ASTER_TURN_YIELDED) {
        st = aster_pump_turn(e.owner, &b, &r);
        ++turns;
        CHECK(turns <= 300);
    }
    CHECK(st == ASTER_TURN_COMPLETE && r.pending == ASTER_TURN_PENDING_NONE && e.errors == 0);
    env_eval(&e, "if (n !== 250 || frameSeen !== 1) throw Error('count-budget fairness mismatch');");
    CHECK(e.errors == 0);
    env_destroy(&e);

    /* 2: Multi-microtask per timer + count budget: render must never overtake incomplete microtasks,
     * yet must run immediately after the first timer's checkpoint completes (not after all 40 timers). */
    env_init(&e, true, UINT64_C(5000000000));
    env_eval(&e,
        "let n = 0, inProgress = false, frameVal = -1;"
        "requestAnimationFrame(() => {"
        "  if (inProgress) throw Error('rAF overtook incomplete microtask checkpoint');"
        "  frameVal = n;"
        "  console.log('mt-frame:' + n);"
        "});"
        "for (let i = 0; i < 40; i++) {"
        "  setTimeout(() => {"
        "    inProgress = true;"
        "    let p = Promise.resolve(0);"
        "    for (let k = 0; k < 5; k++) p = p.then(v => v + 1);"
        "    p.then(() => { ++n; inProgress = false; });"
        "  }, 0);"
        "}");
    AsterTurnBudget mb = {.max_tasks = 64, .max_microtasks = 5, .time_budget_ns = 0};
    st = aster_pump_turn(e.owner, &mb, &r);
    CHECK(st == ASTER_TURN_YIELDED && (r.pending & ASTER_TURN_PENDING_MICROTASKS) != 0 && e.logs == 0);
    size_t frame_turn = 0;
    turns = 1;
    while (st == ASTER_TURN_YIELDED) {
        st = aster_pump_turn(e.owner, &mb, &r);
        ++turns;
        if (!frame_turn && e.logs == 1) frame_turn = turns;
        CHECK(turns <= 200);
    }
    CHECK(st == ASTER_TURN_COMPLETE && e.errors == 0);
    CHECK(frame_turn > 0 && frame_turn <= 3 && strcmp(e.last_log, "mt-frame:1") == 0);
    env_eval(&e, "if (n !== 40 || inProgress || frameVal !== 1) throw Error('multi-mt fairness mismatch');");
    CHECK(e.errors == 0);
    env_destroy(&e);

    /* 3: Time-budget render fairness under virtual clock: 1 rAF + 60 timers exhausting time_budget_ns. */
    env_init(&e, true, UINT64_C(5000000000));
    e.log_step_ns = UINT64_C(1000000); /* 1 ms per log */
    env_eval(&e,
        "let n = 0, frameVal = -1;"
        "requestAnimationFrame(() => { frameVal = n; console.log('tb-frame:' + n); });"
        "for (let i = 0; i < 60; i++) {"
        "  setTimeout(() => { console.log('t:' + i); Promise.resolve().then(() => { ++n; console.log('m:' + i); }); }, 0);"
        "}");
    AsterTurnBudget tb = {.max_tasks = 64, .max_microtasks = 0, .time_budget_ns = UINT64_C(1500000)};
    frame_turn = 0;
    turns = 0;
    for (;;) {
        st = aster_pump_turn(e.owner, &tb, &r);
        ++turns;
        if (!frame_turn && strcmp(e.last_log, "tb-frame:1") == 0) frame_turn = turns;
        if (st == ASTER_TURN_YIELDED) { CHECK(turns <= 200); continue; }
        CHECK(st == ASTER_TURN_COMPLETE);
        break;
    }
    CHECK(frame_turn == 2 && e.errors == 0);
    env_eval(&e, "if (n !== 60 || frameVal !== 1) throw Error('time-budget fairness mismatch');");
    CHECK(e.errors == 0);
    env_destroy(&e);

    /* 4: Bidirectional fairness under continuous self-requeuing timers + continuous due rAF
     * (both count budget and time budget): neither rendering nor ordinary tasks may starve the other. */
    for (int mode = 0; mode < 2; ++mode) {
        env_init(&e, true, UINT64_C(5000000000));
        e.log_step_ns = mode == 1 ? UINT64_C(1000000) : 0;
        env_eval(&e,
            "let timers = 0, frames = 0, framesAtT10 = -1, timersAtF10 = -1;"
            "function nextTimer() {"
            "  ++timers;"
            "  console.log('ct:' + timers);"
            "  Promise.resolve().then(() => { console.log('ctm:' + timers); });"
            "  if (timers === 10) framesAtT10 = frames;"
            "  if (timers < 20) setTimeout(nextTimer, 0);"
            "}"
            "function nextFrame() {"
            "  ++frames;"
            "  console.log('cf:' + frames);"
            "  Promise.resolve().then(() => { console.log('cfm:' + frames); });"
            "  if (frames === 10) timersAtF10 = timers;"
            "  if (frames < 20) requestAnimationFrame(nextFrame);"
            "}"
            "setTimeout(nextTimer, 0);"
            "requestAnimationFrame(nextFrame);");
        AsterTurnBudget fb = mode == 0
            ? (AsterTurnBudget){.max_tasks = 64, .max_microtasks = 1, .time_budget_ns = 0}
            : (AsterTurnBudget){.max_tasks = 64, .max_microtasks = 0, .time_budget_ns = UINT64_C(1500000)};
        uint64_t frame_step = aster_fps_interval_ns(ASTER_FPS_60);
        turns = 0;
        for (;;) {
            st = aster_pump_turn(e.owner, &fb, &r);
            ++turns;
            CHECK(turns <= 200);
            if (st == ASTER_TURN_YIELDED) {
                e.now_ns += frame_step;
                continue;
            }
            if (st == ASTER_TURN_COMPLETE && r.next_delay_ns != UINT64_MAX) {
                e.now_ns += r.next_delay_ns;
                continue;
            }
            CHECK(st == ASTER_TURN_COMPLETE && r.next_delay_ns == UINT64_MAX);
            break;
        }
        CHECK(e.errors == 0);
        env_eval(&e,
            "if (timers !== 20 || frames !== 20) throw Error('incomplete bidirectional progress');"
            "if (framesAtT10 < 4 || timersAtF10 < 4) throw Error('starvation detected: ' + framesAtT10 + '/' + timersAtF10);");
        CHECK(e.errors == 0);
        env_destroy(&e);
    }

    /* 5a: CSS animation event batch downstream dispatch respects yield budget and preserves FIFO order. */
    static const char css_batch_js[] =
        "const st = document.createElement('style');"
        "st.textContent = '@keyframes fade{from{opacity:.2}to{opacity:1}}.box{animation:fade 1s linear both}';"
        "document.head.appendChild(st);"
        "for (let i = 0; i < 4; i++) {"
        "  const d = document.createElement('div');"
        "  d.id = 'b' + i;"
        "  d.className = 'box';"
        "  d.addEventListener('animationstart', () => {"
        "    console.log('anim:' + i);"
        "    Promise.resolve().then(() => console.log('am:' + i + ':1'))"
        "                     .then(() => console.log('am:' + i + ':2'));"
        "  });"
        "  document.body.appendChild(d);"
        "}";
    TestEnv base, bud;
    env_init(&base, true, UINT64_C(5000000000));
    env_eval(&base, css_batch_js);
    uint64_t delay = 0;
    OK(aster_pump(base.owner, 64, &delay));
    CHECK(delay > 0 && delay < UINT64_MAX && base.errors == 0 && base.logs == 12);

    env_init(&bud, true, UINT64_C(5000000000));
    env_eval(&bud, css_batch_js);
    AsterTurnBudget cb = {.max_tasks = 64, .max_microtasks = 1, .time_budget_ns = 0};
    st = aster_pump_turn(bud.owner, &cb, &r);
    /* Single CSS animation event dispatches atomically with its listener checkpoint, then yields before b1. */
    CHECK(st == ASTER_TURN_YIELDED && (r.pending & ASTER_TURN_PENDING_RENDER) != 0);
    CHECK(r.tasks_run == 1 && r.microtasks_run == 2 && bud.logs == 3 && strcmp(bud.last_log, "am:0:2") == 0);
    turns = 1;
    while (st == ASTER_TURN_YIELDED) {
        st = aster_pump_turn(bud.owner, &cb, &r);
        ++turns;
        CHECK(turns <= 16);
    }
    CHECK(st == ASTER_TURN_COMPLETE && r.pending == ASTER_TURN_PENDING_NONE && r.next_delay_ns > 0);
    CHECK(turns >= 4 && bud.errors == 0 && bud.logs == base.logs && bud.log_hash == base.log_hash);
    env_destroy(&base);
    env_destroy(&bud);

    /* 5b: Hard interrupt inside CSS animation batch stops immediately and never dispatches later batch events. */
    env_init(&e, false, UINT64_C(30000000));
    e.expect_errors = true;
    env_eval(&e,
        "const st = document.createElement('style');"
        "st.textContent = '@keyframes fade{from{opacity:.2}to{opacity:1}}.box{animation:fade 1s linear both}';"
        "document.head.appendChild(st);"
        "for (let i = 0; i < 2; i++) {"
        "  const d = document.createElement('div');"
        "  d.className = 'box';"
        "  d.addEventListener('animationstart', () => {"
        "    if (i === 0) { while (true) {} }"
        "    console.log('must-not-run');"
        "  });"
        "  document.body.appendChild(d);"
        "}");
    st = aster_pump_turn(e.owner, &cb, &r);
    CHECK(st == ASTER_TURN_LIMIT && r.status == ASTER_LIMIT && !r.had_script_exception);
    CHECK(e.errors == 1 && e.logs == 0);
    env_destroy(&e);

    puts("[PASS] render fairness (count/time/continuous bidirectional) and CSS motion batch FIFO/interrupt");
}

int main(void)
{
    test_invalid_and_default_regression();
    test_heavy_chain_baseline_vs_budgeted();
    test_ordering_invariants_tasks_input_raf();
    test_render_fairness_and_css_motion_dispatch();
    test_backlog_recovery_and_mixed_pump();
    test_exceptions_and_promise_rejections();
    test_true_timeout_and_non_termination();
    test_close_reentry_and_cleanup();
    test_real_clock_spa_hydration_comparison();
    puts("ALL SCRIPT TURN BUDGET TESTS PASSED");
    return 0;
}
