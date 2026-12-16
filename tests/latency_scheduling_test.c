/* Aster | Heavy-page scheduling, input priority, idle & script-queue latency tests | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/document.h"
#include "aster/input.h"
#include "aster/script.h"
#include "posix.h"
#include "test_memory.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef ASTER_TEST_STACK_LIMIT
#define ASTER_TEST_STACK_LIMIT (1024u * 1024u)
#endif

typedef struct {
    TestMemory mem;
    uint64_t virtual_ns;
    bool use_virtual_clock;
    Aster *owner;
    AsterDocument *doc;
    AsterScript *script;
    size_t errors;
    size_t logs;
    char trace[2048];
    size_t trace_len;
} Env;

static uint64_t env_now_ns(void *ctx)
{
    Env *e = ctx;
    if (e->use_virtual_clock) return e->virtual_ns;
    AsterPlatform p = aster_posix_platform();
    return p.now_ns(p.context);
}

static void env_log(void *ctx, bool error, const char *msg, size_t len)
{
    Env *e = ctx;
    if (error) {
        ++e->errors;
        fprintf(stderr, "unexpected JS error: %.*s\n", (int)len, msg);
        return;
    }
    ++e->logs;
    if (e->trace_len + len + 2 < sizeof(e->trace)) {
        if (e->trace_len) e->trace[e->trace_len++] = ',';
        memcpy(e->trace + e->trace_len, msg, len);
        e->trace_len += len;
        e->trace[e->trace_len] = '\0';
    }
}

static void env_init(Env *e, bool virtual_clock)
{
    memset(e, 0, sizeof(*e));
    e->use_virtual_clock = virtual_clock;
    e->virtual_ns = UINT64_C(1000000000);
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = e;
    cfg.platform.allocate = test_allocate;
    cfg.platform.deallocate = test_free;
    cfg.platform.now_ns = env_now_ns;
    cfg.memory_limit = 16u * 1024u * 1024u;
    OK(aster_create(&cfg, &e->owner));
    OK(aster_document_create(e->owner, &e->doc));
    AsterScriptConfig sc = {
        .context = e,
        .log = env_log,
        .stack_limit = ASTER_TEST_STACK_LIMIT,
        .execution_limit_ns = UINT64_C(5000000000)
    };
    OK(aster_script_create(e->doc, &sc, &e->script));
}

static void env_eval(Env *e, const char *code)
{
    OK(aster_script_evaluate(e->script, code, strlen(code), "latency_test.js", false));
}

static void env_destroy(Env *e)
{
    OK(aster_destroy(e->owner));
    CHECK(e->mem.bytes == 0 && e->mem.blocks == 0);
}

/* 1. Bounded input priority + anti-starvation + input latency telemetry */
typedef struct {
    Env *env;
    char order[64];
    size_t len;
    size_t inputs;
    size_t timers;
    bool advance_on_timer;
} PriorityCtx;

static void prio_mark(PriorityCtx *p, char c)
{
    if (p->len + 1 < sizeof(p->order)) {
        p->order[p->len++] = c;
        p->order[p->len] = '\0';
    }
}

static void prio_input(Aster *a, const AsterInput *in, void *ctx)
{
    (void)a;
    (void)in;
    PriorityCtx *p = ctx;
    ++p->inputs;
    prio_mark(p, 'I');
}

static void prio_timer(Aster *a, void *ctx)
{
    (void)a;
    PriorityCtx *p = ctx;
    ++p->timers;
    prio_mark(p, 'T');
    if (p->advance_on_timer) p->env->virtual_ns += UINT64_C(3000000);
}

static void test_input_priority_and_antistarvation(void)
{
    Env e;
    env_init(&e, true);
    PriorityCtx pc = {.env = &e, .advance_on_timer = true};
    OK(aster_input_handler(e.owner, prio_input, &pc));

    /* Queue 10 ready timers BEFORE user input arrives. */
    for (int i = 0; i < 10; ++i) {
        uint64_t id = 0;
        OK(aster_timer_start(e.owner, 0, 0, prio_timer, &pc, &id));
    }
    /* Input arrives at virtual_ns; advance 2ms to simulate queue wait latency. */
    AsterInput ev = {.type = ASTER_KEY_DOWN, .timestamp_ns = e.virtual_ns, .key = "a", .code = "KeyA"};
    OK(aster_input_post(e.owner, &ev));
    e.virtual_ns += UINT64_C(2000000);

    AsterTurnBudget b;
    aster_turn_budget_init(&b);
    CHECK(b.prioritize_input == true);
    b.max_tasks = 2;
    b.time_budget_ns = UINT64_C(2000000);
    AsterTurnReport r = {0};
    AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
    CHECK(st == ASTER_TURN_YIELDED);
    /* Input MUST dispatch first ahead of all 10 queued timers! */
    CHECK(pc.order[0] == 'I' && pc.inputs == 1 && r.inputs_run == 1);
    CHECK(r.max_input_latency_ns == UINT64_C(2000000));
    CHECK((r.pending & ASTER_TURN_PENDING_TASKS) != 0);

    /* Drain remaining timers cleanly. */
    while (st == ASTER_TURN_YIELDED) st = aster_pump_turn(e.owner, &b, &r);
    CHECK(st == ASTER_TURN_COMPLETE && pc.timers == 10 && pc.inputs == 1);

    /* Anti-starvation: 10 continuous inputs + 2 timers must not starve timers (burst cap = 4). */
    memset(&pc, 0, sizeof(pc));
    pc.env = &e;
    for (int i = 0; i < 2; ++i) {
        uint64_t id = 0;
        OK(aster_timer_start(e.owner, 0, 0, prio_timer, &pc, &id));
    }
    for (int i = 0; i < 10; ++i) {
        ev.timestamp_ns = e.virtual_ns;
        OK(aster_input_post(e.owner, &ev));
    }
    b.max_tasks = 6;
    b.time_budget_ns = 0;
    st = aster_pump_turn(e.owner, &b, &r);
    CHECK(st == ASTER_TURN_YIELDED && (r.pending & ASTER_TURN_PENDING_INPUT) != 0);
    /* First 4 are inputs, 5th grants anti-starvation slot to timer! */
    CHECK(memcmp(pc.order, "IIIIT", 5) == 0);
    while (st == ASTER_TURN_YIELDED) st = aster_pump_turn(e.owner, &b, &r);
    CHECK(st == ASTER_TURN_COMPLETE && pc.inputs == 10 && pc.timers == 2);

    /* Input priority must still NEVER overtake an incomplete microtask checkpoint. */
    env_eval(&e,
        "let p = Promise.resolve();"
        "for (let i = 0; i < 20; i++) p = p.then(() => console.log('m' + i));");
    ev.timestamp_ns = e.virtual_ns;
    OK(aster_input_post(e.owner, &ev));
    size_t inputs_before = pc.inputs;
    AsterTurnBudget mb;
    aster_turn_budget_init(&mb);
    mb.max_tasks = 16;
    mb.max_microtasks = 5;
    st = aster_pump_turn(e.owner, &mb, &r);
    CHECK(st == ASTER_TURN_YIELDED && (r.pending & ASTER_TURN_PENDING_MICROTASKS) != 0);
    CHECK((r.pending & ASTER_TURN_PENDING_INPUT) != 0);
    CHECK(pc.inputs == inputs_before && r.inputs_run == 0);
    while (st == ASTER_TURN_YIELDED) st = aster_pump_turn(e.owner, &mb, &r);
    CHECK(st == ASTER_TURN_COMPLETE && pc.inputs == inputs_before + 1 && e.logs == 20 && e.errors == 0);

    env_destroy(&e);
    puts("[PASS] bounded input priority, anti-starvation, telemetry, and microtask barrier");
}

/* 2. O(1) timer tail append + mid/tail cancellation + early-due insertion */
typedef struct {
    int expected_next;
    int fired;
} TimerOrderCtx;

static void ordered_timer_cb(Aster *a, void *ctx)
{
    (void)a;
    int *val = ctx;
    (void)val;
}

typedef struct {
    int seq;
    int *log;
    size_t *count;
} SeqTimer;

static void seq_timer_cb(Aster *a, void *ctx)
{
    (void)a;
    SeqTimer *st = ctx;
    st->log[(*st->count)++] = st->seq;
}

static void test_timer_tail_ordering_and_cancel(void)
{
    Env e;
    env_init(&e, true);
    enum { N = 120 };
    SeqTimer items[N];
    uint64_t ids[N];
    int fired_log[N];
    size_t fired_count = 0;
    for (int i = 0; i < N; ++i) {
        items[i] = (SeqTimer){.seq = i, .log = fired_log, .count = &fired_count};
        OK(aster_timer_start(e.owner, (uint64_t)(i / 10) * UINT64_C(1000000), 0, seq_timer_cb, &items[i], &ids[i]));
    }
    /* Cancel tail, middle, and head timers, then insert an early-due timer. */
    CHECK(aster_timer_cancel(e.owner, ids[N - 1]));
    CHECK(aster_timer_cancel(e.owner, ids[55]));
    CHECK(aster_timer_cancel(e.owner, ids[0]));
    SeqTimer early = {.seq = -1, .log = fired_log, .count = &fired_count};
    uint64_t early_id = 0;
    OK(aster_timer_start(e.owner, 0, 0, seq_timer_cb, &early, &early_id));
    (void)ordered_timer_cb;

    e.virtual_ns += UINT64_C(100000000);
    uint64_t delay = 0;
    OK(aster_pump(e.owner, 256, &delay));
    CHECK(delay == UINT64_MAX && fired_count == N - 3 + 1);
    /* First 10 items have delay=0 (ids[1..9] then early=-1 because same due FIFO), then 10..N-2 skipping 55. */
    size_t idx = 0;
    for (int i = 1; i < 10; ++i) CHECK(fired_log[idx++] == i);
    CHECK(fired_log[idx++] == -1);
    for (int i = 10; i < N - 1; ++i) {
        if (i == 55) continue;
        CHECK(fired_log[idx++] == i);
    }
    CHECK(idx == fired_count);
    env_destroy(&e);
    puts("[PASS] O(1) timer tail append, cancellation, and FIFO ordering");
}

/* 3. Unthrottled MessageChannel / BroadcastChannel macrotasks (zero 4ms timer clamp!) */
static void test_messagechannel_no_4ms_clamp(void)
{
    Env e;
    env_init(&e, true);
    uint64_t t0 = e.virtual_ns;
    env_eval(&e,
        "const mc = new MessageChannel();"
        "let count = 0;"
        "mc.port1.onmessage = (ev) => {"
        "  if (ev.data !== count) throw Error('order mismatch');"
        "  count++;"
        "  if (count < 30) mc.port2.postMessage(count);"
        "  else console.log('mc_done:' + count);"
        "};"
        "mc.port2.postMessage(0);"
        "const bc1 = new BroadcastChannel('t'), bc2 = new BroadcastChannel('t');"
        "bc2.onmessage = (ev) => console.log('bc:' + ev.data);"
        "bc1.postMessage('ok');");

    /* Virtual clock NEVER advances: all 30 MessageChannel bounces + BroadcastChannel MUST finish at t == t0! */
    AsterTurnBudget b;
    aster_turn_budget_init(&b);
    b.max_tasks = 4;
    AsterTurnReport r = {0};
    size_t turns = 0;
    for (;;) {
        AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
        ++turns;
        CHECK(turns <= 64);
        if (st == ASTER_TURN_COMPLETE) break;
        CHECK(st == ASTER_TURN_YIELDED && r.next_delay_ns == 0);
    }
    CHECK(e.virtual_ns == t0);
    CHECK(e.errors == 0 && e.logs == 2);
    CHECK(strstr(e.trace, "mc_done:30") != NULL && strstr(e.trace, "bc:ok") != NULL);
    env_destroy(&e);
    puts("[PASS] MessageChannel & BroadcastChannel run unthrottled without 4ms timer clamp");
}

/* 4. C11 requestIdleCallback: genuine idle gating, real timeRemaining, input preemption, timeout guarantee */
static void test_request_idle_callback_semantics(void)
{
    Env e;
    env_init(&e, true);
    env_eval(&e,
        "let log = [];"
        "let savedDeadline = null;"
        "const cid = requestIdleCallback(() => log.push('cancelled'));"
        "cancelIdleCallback(cid);"
        "requestIdleCallback((d) => {"
        "  savedDeadline = d;"
        "  const rem = d.timeRemaining();"
        "  if (!(d instanceof IdleDeadline)) throw Error('not IdleDeadline');"
        "  if (d.didTimeout !== false) throw Error('unexpected didTimeout');"
        "  if (rem < 0 || rem > 50) throw Error('rem out of range: ' + rem);"
        "  log.push('idle1:' + Math.round(rem));"
        "  requestIdleCallback((d2) => {"
        "    log.push('idle2:' + d2.didTimeout);"
        "  });"
        "});"
        "setTimeout(() => log.push('timer0'), 0);"
        "setTimeout(() => log.push('timer20'), 20);"
        "globalThis.__getLog = () => log.join(',');"
        "globalThis.__postRem = () => savedDeadline ? savedDeadline.timeRemaining() : -1;");

    /* Turn 1: timer0 is due now; next timer20 is 20ms away; turn budget is 4ms ->
     * timer0 MUST run BEFORE idle1, and idle1 sees timeRemaining() <= 4ms! */
    AsterTurnBudget b;
    aster_turn_budget_init(&b);
    b.max_tasks = 16;
    b.time_budget_ns = UINT64_C(4000000);
    AsterTurnReport r = {0};
    AsterTurnState st = aster_pump_turn(e.owner, &b, &r);
    /* idle1 ran and re-scheduled idle2 (deferred to next turn), so state is YIELDED with PENDING_IDLE! */
    CHECK(st == ASTER_TURN_YIELDED && (r.pending & ASTER_TURN_PENDING_IDLE) != 0);
    env_eval(&e, "console.log(__getLog() + '|post=' + __postRem());");
    CHECK(e.errors == 0);
    CHECK(strcmp(e.trace, "timer0,idle1:4|post=0") == 0);

    /* Turn 2: idle2 runs cleanly before timer20! */
    st = aster_pump_turn(e.owner, &b, &r);
    CHECK(st == ASTER_TURN_COMPLETE && r.next_delay_ns == UINT64_C(20000000));
    e.trace_len = 0;
    e.trace[0] = '\0';
    env_eval(&e, "console.log(__getLog());");
    CHECK(strcmp(e.trace, "timer0,idle1:4,idle2:false") == 0);

    /* Timeout guarantee: continuous ready timers do NOT starve an idle callback once options.timeout elapses. */
    e.trace_len = 0;
    e.trace[0] = '\0';
    env_eval(&e,
        "let tc = 0;"
        "function spam() { if (++tc < 20) setTimeout(spam, 0); }"
        "setTimeout(spam, 0);"
        "requestIdleCallback((d) => { console.log('timedout:' + d.didTimeout + ':rem=' + d.timeRemaining()); }, { timeout: 10 });");
    /* Advance 12ms so timeout expires while timers remain ready! */
    e.virtual_ns += UINT64_C(12000000);
    b.max_tasks = 2; /* 1 timer + 1 timed-out idle callback */
    b.time_budget_ns = 0;
    st = aster_pump_turn(e.owner, &b, &r);
    CHECK(e.errors == 0 && strcmp(e.trace, "timedout:true:rem=0") == 0);
    while (st == ASTER_TURN_YIELDED) {
        e.virtual_ns += UINT64_C(5000000);
        st = aster_pump_turn(e.owner, &b, &r);
    }
    CHECK(st == ASTER_TURN_COMPLETE && e.errors == 0);
    env_destroy(&e);
    puts("[PASS] C11 requestIdleCallback: idle gating, bounded timeRemaining, deferral, and timeout guarantee");
}

/* 5 & 6. Yieldable async HTML chunking + yieldable deferred & ordered script queues */
typedef struct {
    bool done;
    AsterStatus status;
} LoadFlag;

static void on_doc_loaded(AsterDocument *doc, AsterStatus status, void *ctx)
{
    (void)doc;
    LoadFlag *f = ctx;
    f->done = true;
    f->status = status;
}

static void write_file_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    size_t n = strlen(text);
    CHECK(fwrite(text, 1, n, f) == n);
    CHECK(fclose(f) == 0);
}

static void test_yieldable_html_and_deferred_scripts(const char *fixture_dir)
{
    char dir[512];
    int n = snprintf(dir, sizeof(dir), "%s", fixture_dir ? fixture_dir : "aster-latency-test-tmp");
    CHECK(n > 0 && (size_t)n < sizeof(dir));
    CHECK(mkdir(dir, 0700) == 0 || errno == EEXIST);

    /* Create 4 deferred external scripts, each queuing microtasks, plus a 40 KiB HTML body. */
    char path[512];
    for (int i = 0; i < 4; ++i) {
        snprintf(path, sizeof(path), "%s/d%d.js", dir, i);
        char js[512];
        snprintf(js, sizeof(js),
            "console.log('S%d:start');"
            "let p%d = Promise.resolve();"
            "for (let k = 0; k < 12; k++) p%d = p%d.then(() => console.log('S%d:m' + k));"
            "p%d.then(() => console.log('S%d:end'));",
            i, i, i, i, i, i, i);
        write_file_text(path, js);
    }
    snprintf(path, sizeof(path), "%s/index.html", dir);
    FILE *hf = fopen(path, "wb");
    CHECK(hf != NULL);
    fputs("<!doctype html><html><head><meta charset='utf-8'>", hf);
    for (int i = 0; i < 4; ++i) {
        fprintf(hf, "<script defer src='d%d.js' onload=\"console.log('S%d:load')\"></script>", i, i);
    }
    fputs("</head><body>", hf);
    for (int i = 0; i < 600; ++i) {
        fprintf(hf, "<div id='n%d'>Aster yieldable HTML parse chunk verification row %d</div>\n", i, i);
    }
    fputs("<script>"
          "document.addEventListener('DOMContentLoaded', () => console.log('DCL'));"
          "window.addEventListener('load', () => console.log('LOAD'));"
          "</script></body></html>", hf);
    CHECK(fclose(hf) == 0);

    /* Compare unbudgeted aster_pump vs budgeted aster_pump_turn (max_microtasks=4, time_budget_ns=1ns)! */
    Env base, bud;
    env_init(&base, false);
    OK(aster_mount(base.owner, dir));
    LoadFlag lf_base = {0};
    OK(aster_document_load_async(base.doc, &(AsterResourceLoadOptions){.url = "index.html"}, NULL, on_doc_loaded, &lf_base));
    for (int step = 0; step < 500; ++step) {
        uint64_t delay = 0;
        OK(aster_pump(base.owner, 64, &delay));
        if (delay == UINT64_MAX && lf_base.done) break;
    }
    CHECK(lf_base.done && lf_base.status == ASTER_OK && base.errors == 0);
    size_t base_nodes = aster_document_node_count(base.doc);
    CHECK(base_nodes > 1200);

    env_init(&bud, false);
    OK(aster_mount(bud.owner, dir));
    LoadFlag lf_bud = {0};
    OK(aster_document_load_async(bud.doc, &(AsterResourceLoadOptions){.url = "index.html"}, NULL, on_doc_loaded, &lf_bud));
    AsterTurnBudget tb;
    aster_turn_budget_init(&tb);
    tb.max_tasks = 8;
    tb.max_microtasks = 4;
    tb.time_budget_ns = 1; /* Force yielding between HTML 4 KiB chunks & deferred scripts! */
    AsterTurnReport tr = {0};
    size_t yields = 0;
    for (int step = 0; step < 2000; ++step) {
        AsterTurnState st = aster_pump_turn(bud.owner, &tb, &tr);
        if (st == ASTER_TURN_YIELDED) {
            ++yields;
            continue;
        }
        CHECK(st == ASTER_TURN_COMPLETE);
        break;
    }
    CHECK(lf_bud.done && lf_bud.status == ASTER_OK && bud.errors == 0);
    /* Must have yielded many times across HTML chunks, deferred scripts, and microtask slices! */
    CHECK(yields >= 20);
    /* Exact DOM parity and exact log ordering (S0:start..m11..end..load -> S1..S3 -> DCL -> LOAD)! */
    CHECK(aster_document_node_count(bud.doc) == base_nodes);
    CHECK(bud.logs == base.logs && strcmp(bud.trace, base.trace) == 0);
    CHECK(strstr(bud.trace, "S0:end,S0:load,S1:start") != NULL);
    CHECK(strstr(bud.trace, "S3:end,S3:load,DCL,LOAD") != NULL);

    env_destroy(&base);
    env_destroy(&bud);

    for (int i = 0; i < 4; ++i) {
        snprintf(path, sizeof(path), "%s/d%d.js", dir, i);
        unlink(path);
    }
    snprintf(path, sizeof(path), "%s/index.html", dir);
    unlink(path);
    rmdir(dir);
    puts("[PASS] yieldable HTML chunk parsing and deferred script queues preserve exact HTML5 ordering");
}

int main(int argc, char **argv)
{
    (void)test_instance;
    const char *fixture_dir = argc > 1 ? argv[1] : NULL;
    test_input_priority_and_antistarvation();
    test_timer_tail_ordering_and_cancel();
    test_messagechannel_no_4ms_clamp();
    test_request_idle_callback_semantics();
    test_yieldable_html_and_deferred_scripts(fixture_dir);
    puts("ALL LATENCY SCHEDULING TESTS PASSED");
    return 0;
}
