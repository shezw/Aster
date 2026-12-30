/* Aster | A S T E R | Dynamic FPS (DFPS) verification | 2026-12-01
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "aster/aster.h"
#include "aster/document.h"
#include "aster/script.h"
#include "aster/view.h"
#include "test_memory.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    TestMemory memory;
    uint64_t now;
    unsigned wakes;
    unsigned observer_calls;
    AsterFpsTier last_tier;
    uint32_t last_fps;
    Aster *owner;
    AsterDocument *document;
    AsterScript *script;
    AsterView *view;
    size_t errors;
} State;

static void *state_alloc(void *ctx, size_t bytes) { return test_allocate(&((State *)ctx)->memory, bytes); }
static void state_free(void *ctx, void *ptr) { test_free(&((State *)ctx)->memory, ptr); }
static uint64_t clock_ns(void *ctx) { return ((State *)ctx)->now; }
static void wake_cb(void *ctx) { ++((State *)ctx)->wakes; }
static void fps_observer(Aster *a, AsterFpsTier tier, uint32_t fps, void *ctx)
{
    (void)a;
    State *s = ctx;
    ++s->observer_calls;
    s->last_tier = tier;
    s->last_fps = fps;
}
static void log_cb(void *ctx, bool error, const char *text, size_t len)
{
    State *s = ctx;
    if (error) {
        ++s->errors;
        fprintf(stderr, "JS error: %.*s\n", (int)len, text);
    }
}
static void eval(State *s, const char *code)
{
    OK(aster_script_evaluate(s->script, code, strlen(code), "dfps-test.js", false));
    CHECK(!s->errors);
}

static void create_state(State *s, const AsterConfig *override, const char *app_dir, AsterBackend backend, bool with_view)
{
    memset(s, 0, sizeof(*s));
    s->now = UINT64_C(1000000);
    AsterConfig c;
    if (override) c = *override;
    else aster_config_init(&c);
    c.platform = aster_posix_platform();
    c.platform.context = s;
    c.platform.allocate = state_alloc;
    c.platform.deallocate = state_free;
    c.platform.now_ns = clock_ns;
    c.platform.wake = wake_cb;
    OK(aster_create(&c, &s->owner));
    aster_set_fps_observer(s->owner, fps_observer, s);
    if (app_dir) OK(aster_mount(s->owner, app_dir));
    OK(aster_document_create(s->owner, &s->document));
    AsterScriptConfig js = {.context = s, .log = log_cb, .stack_limit = 4 * 1024 * 1024};
    OK(aster_script_create(s->document, &js, &s->script));
    if (with_view) {
        AsterViewFont font = {.path = "NotoSans-Regular.ttf", .family = "Test", .generic = true};
        AsterViewConfig vc;
        aster_view_config_init(&vc);
        vc.backend = backend;
        vc.width = 240;
        vc.height = 160;
        vc.fonts = &font;
        vc.font_count = 1;
        OK(aster_view_create(s->document, &vc, &s->view));
    }
}

static void destroy_state(State *s)
{
    if (s->view) OK(aster_view_destroy(s->view));
    if (s->script) OK(aster_script_destroy(s->script));
    if (s->document) OK(aster_document_destroy(s->document));
    if (s->owner) OK(aster_destroy(s->owner));
    CHECK(!s->memory.bytes && !s->memory.blocks);
}

static void test_tier_helpers(void)
{
    CHECK(aster_fps_max() == (uint32_t)ASTER_MAX_FPS);
    static const AsterFpsTier valid[] = {
        ASTER_FPS_0, ASTER_FPS_1, ASTER_FPS_5, ASTER_FPS_10,
        ASTER_FPS_30, ASTER_FPS_60, ASTER_FPS_90, ASTER_FPS_120, ASTER_FPS_MAX
    };
    for (size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i)
        CHECK(aster_fps_tier_valid(valid[i]));
    CHECK(!aster_fps_tier_valid((AsterFpsTier)2));
    CHECK(!aster_fps_tier_valid((AsterFpsTier)24));
    CHECK(!aster_fps_tier_valid((AsterFpsTier)45));
    CHECK(!aster_fps_tier_valid((AsterFpsTier)144));
    CHECK(!aster_fps_tier_valid((AsterFpsTier)0xFFFEu));

    CHECK(aster_fps_resolve(ASTER_FPS_0) == 0);
    CHECK(aster_fps_interval_ns(ASTER_FPS_0) == UINT64_MAX);
    CHECK(aster_fps_resolve(ASTER_FPS_1) == 1);
    CHECK(aster_fps_interval_ns(ASTER_FPS_1) == UINT64_C(1000000000));
    CHECK(aster_fps_resolve(ASTER_FPS_5) == 5);
    CHECK(aster_fps_interval_ns(ASTER_FPS_5) == UINT64_C(200000000));
    CHECK(aster_fps_resolve(ASTER_FPS_10) == 10);
    CHECK(aster_fps_interval_ns(ASTER_FPS_10) == UINT64_C(100000000));
    CHECK(aster_fps_resolve(ASTER_FPS_30) == 30);
    CHECK(aster_fps_interval_ns(ASTER_FPS_30) == UINT64_C(1000000000) / 30);
    CHECK(aster_fps_resolve(ASTER_FPS_60) == 60);
    CHECK(aster_fps_interval_ns(ASTER_FPS_60) == UINT64_C(1000000000) / 60);
    CHECK(aster_fps_resolve(ASTER_FPS_MAX) == (uint32_t)ASTER_MAX_FPS);
    CHECK(aster_fps_interval_ns(ASTER_FPS_MAX) == UINT64_C(1000000000) / (uint32_t)ASTER_MAX_FPS);
    if ((uint32_t)ASTER_MAX_FPS >= 120u) {
        CHECK(aster_fps_resolve(ASTER_FPS_90) == 90);
        CHECK(aster_fps_resolve(ASTER_FPS_120) == 120);
    } else {
        CHECK(aster_fps_resolve(ASTER_FPS_120) == (uint32_t)ASTER_MAX_FPS);
    }

    AsterFpsTier parsed = ASTER_FPS_0;
    OK(aster_fps_parse_tier("0", &parsed)); CHECK(parsed == ASTER_FPS_0);
    OK(aster_fps_parse_tier("1", &parsed)); CHECK(parsed == ASTER_FPS_1);
    OK(aster_fps_parse_tier("5", &parsed)); CHECK(parsed == ASTER_FPS_5);
    OK(aster_fps_parse_tier("10", &parsed)); CHECK(parsed == ASTER_FPS_10);
    OK(aster_fps_parse_tier("30", &parsed)); CHECK(parsed == ASTER_FPS_30);
    OK(aster_fps_parse_tier("60", &parsed)); CHECK(parsed == ASTER_FPS_60);
    OK(aster_fps_parse_tier("90", &parsed)); CHECK(parsed == ASTER_FPS_90);
    OK(aster_fps_parse_tier("120", &parsed)); CHECK(parsed == ASTER_FPS_120);
    OK(aster_fps_parse_tier("max", &parsed)); CHECK(parsed == ASTER_FPS_MAX);
    OK(aster_fps_parse_tier("MAX", &parsed)); CHECK(parsed == ASTER_FPS_MAX);
    OK(aster_fps_parse_tier("Max", &parsed)); CHECK(parsed == ASTER_FPS_MAX);
    CHECK(aster_fps_parse_tier("", &parsed) == ASTER_INVALID);
    CHECK(aster_fps_parse_tier("24", &parsed) == ASTER_INVALID);
    CHECK(aster_fps_parse_tier("-1", &parsed) == ASTER_INVALID);
    CHECK(aster_fps_parse_tier("60fps", &parsed) == ASTER_INVALID);
}

static void test_js_api_and_raf_follow(void)
{
    State s;
    create_state(&s, NULL, NULL, ASTER_ROMAN, false);
    CHECK(aster_get_fps_tier(s.owner) == ASTER_FPS_60);
    CHECK(aster_get_fps(s.owner) == aster_fps_resolve(ASTER_FPS_60));
    CHECK(aster_set_fps_tier(s.owner, (AsterFpsTier)42) == ASTER_INVALID);

    eval(&s,
        "if (typeof aster !== 'object' || typeof aster.fps !== 'object') throw Error('missing aster.fps');"
        "if (aster.fps.get() !== 60 || aster.fps.getTier() !== 60) throw Error('default fps');"
        "if (aster.fps.max < 1 || aster.fps.MAX !== 'max') throw Error('max metadata');"
        "if (aster.fps.tiers.join(',') !== '0,1,5,10,30,60,90,120,max') throw Error('tiers list');"
        "let threw = false; try { aster.fps.set(24); } catch (e) { threw = e instanceof RangeError; }"
        "if (!threw) throw Error('invalid tier must throw RangeError');"
        "if (aster.fps.set(10) !== true || aster.fps.get() !== 10 || aster.fps.getTier() !== 10) throw Error('js set 10');"
    );
    CHECK(s.observer_calls == 1 && s.last_tier == ASTER_FPS_10 && s.last_fps == 10);

    if (!aster_is_js_fps_fixed(s.owner)) {
        eval(&s,
            "if (aster.fps.getJsFps() !== 10 || aster.fps.isJsFixed() !== false) throw Error('js follow 10');"
            "var ticks = 0; function step(){ ++ticks; requestAnimationFrame(step); } requestAnimationFrame(step);"
        );
        uint64_t delay = 0;
        OK(aster_pump(s.owner, 64, &delay));
        CHECK(delay == UINT64_C(100000000));
        eval(&s, "if (ticks !== 1) throw Error('first tick');");

        /* Mid-interval at +50ms: must not fire at 10fps, remaining delay is 50ms. */
        s.now += UINT64_C(50000000);
        OK(aster_pump(s.owner, 64, &delay));
        CHECK(delay == UINT64_C(50000000));
        eval(&s, "if (ticks !== 1) throw Error('early 10fps tick');");

        /* Upgrade from 10fps to 60fps at +50ms: since 50ms >= 16.66ms, wakes immediately! */
        unsigned wakes_before = s.wakes;
        OK(aster_set_fps_tier(s.owner, ASTER_FPS_60));
        CHECK(s.wakes > wakes_before);
        OK(aster_pump(s.owner, 64, &delay));
        CHECK(delay == aster_fps_interval_ns(ASTER_FPS_60));
        eval(&s, "if (ticks !== 2) throw Error('immediate wakeup on upgrade');");

        /* Switch to 0fps: rAF pauses (delay == UINT64_MAX), timers still fire to wake back up. */
        OK(aster_set_fps_tier(s.owner, ASTER_FPS_0));
        s.now += UINT64_C(500000000);
        OK(aster_pump(s.owner, 64, &delay));
        CHECK(delay == UINT64_MAX);
        eval(&s, "if (ticks !== 2) throw Error('0fps must pause following rAF');");

        eval(&s, "var woke = false; setTimeout(() => { woke = true; aster.fps.set('max'); }, 10);");
        OK(aster_pump(s.owner, 64, &delay));
        CHECK(delay == UINT64_C(10000000));
        s.now += UINT64_C(10000000);
        OK(aster_pump(s.owner, 64, &delay));
        CHECK(aster_get_fps_tier(s.owner) == ASTER_FPS_MAX);
        CHECK(aster_get_fps(s.owner) == aster_fps_max());
        CHECK(delay == aster_fps_interval_ns(ASTER_FPS_MAX));
        eval(&s, "if (!woke || ticks !== 3 || aster.fps.getTier() !== 'max') throw Error('timer wake from 0fps to max');");
    }

    destroy_state(&s);
}

static void test_fixed_js_frames_and_host_policy(void)
{
    AsterConfig c;
    aster_config_init(&c);
    c.fps_tier = ASTER_FPS_10;
    c.fixed_js_frames = true;
    c.fixed_js_fps = ASTER_FPS_30;
    c.allow_script_fps_control = false;

    State s;
    create_state(&s, &c, NULL, ASTER_ROMAN, false);
    CHECK(aster_is_js_fps_fixed(s.owner));
    CHECK(aster_get_fps(s.owner) == 10);
    uint32_t expected_js = ASTER_FIXED_JS_FRAMES ? aster_fps_resolve((AsterFpsTier)ASTER_FIXED_JS_FRAMES) : 30;
    CHECK(aster_get_js_fps(s.owner) == expected_js);

    /* Script control disabled by host: set() returns false, tier stays 10. */
    eval(&s,
        "if (aster.fps.set(60) !== false) throw Error('script control should be denied');"
        "if (aster.fps.get() !== 10 || !aster.fps.isJsFixed()) throw Error('host policy preserved');"
    );

    /* Change dynamic FPS to 0fps: fixed JS rAF still ticks at expected_js! */
    OK(aster_set_fps_tier(s.owner, ASTER_FPS_0));
    CHECK(aster_get_fps(s.owner) == 0);
    CHECK(aster_get_js_fps(s.owner) == expected_js);
    eval(&s, "var jsTicks = 0; function f(){ ++jsTicks; requestAnimationFrame(f); } requestAnimationFrame(f);");
    uint64_t delay = 0;
    uint64_t js_interval = aster_get_js_frame_interval_ns(s.owner);
    OK(aster_pump(s.owner, 64, &delay));
    CHECK(delay == js_interval);
    s.now += js_interval;
    OK(aster_pump(s.owner, 64, &delay));
    eval(&s, "if (jsTicks !== 2) throw Error('fixed JS rAF must keep running independently');");

#if ASTER_FIXED_JS_FRAMES
    CHECK(aster_set_js_fps_fixed(s.owner, false, ASTER_FPS_60) == ASTER_DENIED);
#else
    /* Runtime unlock returns JS rAF to following dynamic FPS (currently 0fps). */
    OK(aster_set_js_fps_fixed(s.owner, false, ASTER_FPS_60));
    CHECK(!aster_is_js_fps_fixed(s.owner));
    CHECK(aster_get_js_fps(s.owner) == 0);
    s.now += js_interval * 5;
    OK(aster_pump(s.owner, 64, &delay));
    CHECK(delay == UINT64_MAX);
    eval(&s, "if (jsTicks !== 2) throw Error('unlocked JS rAF must follow 0fps');");
#endif

    destroy_state(&s);
}

static void test_view_motion_and_metrics(const char *app_dir, AsterBackend backend)
{
    State s;
    create_state(&s, NULL, app_dir, backend, true);
    const char html[] =
        "<!doctype html><style>"
        "@keyframes slide{from{transform:translateX(0px)}to{transform:translateX(100px)}}"
        "#box{width:40px;height:40px;background:#e11;animation:slide 1s linear both}"
        "#scroller{width:100px;height:60px;overflow:auto}"
        "#tall{width:100px;height:400px}"
        "</style><div id=box></div><div id=scroller><div id=tall></div></div>";
    AsterHTMLParser *p = NULL;
    OK(aster_html_parser_create(s.document, NULL, NULL, &p));
    OK(aster_html_parser_feed(p, html, sizeof(html) - 1, true));
    OK(aster_html_parser_destroy(p));

    uint32_t *pixels = calloc(240 * 160, sizeof(*pixels));
    CHECK(pixels);
    AsterDrawTarget target = {.pixels = pixels, .width = 240, .height = 160, .stride_pixels = 240};

    /* Run at 10fps (100ms interval). */
    OK(aster_set_fps_tier(s.owner, ASTER_FPS_10));
    uint64_t delay = 0;
    OK(aster_pump(s.owner, 64, &delay));
    CHECK(delay == UINT64_C(100000000));
    AsterPixelRect dirty = {0};
    OK(aster_view_render_changes(s.view, target, true, &dirty));
    CHECK(dirty.width > 0 && dirty.height > 0);
    aster_view_presented(s.view);
    aster_frame_report_present(s.owner, UINT64_C(123456));

    AsterFrameMetrics m = aster_frame_metrics(s.owner);
    CHECK((m.flags & ASTER_ACTIVITY_CSS_MOTION) != 0);
    CHECK((m.flags & ASTER_ACTIVITY_VISIBLE) != 0);
    CHECK(m.current_fps == 10);
    CHECK(m.tier == ASTER_FPS_10);
    CHECK(m.last_present_ns == UINT64_C(123456));
    CHECK(m.frame_count == 1);
    CHECK(m.last_dirty_pixels == dirty.width * dirty.height);

    /* Unrelated 20ms timer wakes pump mid-frame: CSS motion must NOT dirty/repaint! */
    eval(&s, "var timerRan = 0; setTimeout(() => ++timerRan, 20);");
    s.now += UINT64_C(20000000);
    OK(aster_pump(s.owner, 64, &delay));
    CHECK(delay == UINT64_C(80000000));
    eval(&s, "if (timerRan !== 1) throw Error('timer must run');");
    OK(aster_view_render_changes(s.view, target, false, &dirty));
    CHECK(dirty.width == 0 && dirty.height == 0);
    aster_view_presented(s.view);

    /* Advance remaining 80ms -> 100ms frame boundary: CSS motion ticks & repaints! */
    s.now += UINT64_C(80000000);
    OK(aster_pump(s.owner, 64, &delay));
    CHECK(delay == UINT64_C(100000000));
    OK(aster_view_render_changes(s.view, target, false, &dirty));
    CHECK(dirty.width > 0 && dirty.height > 0);
    aster_view_presented(s.view);
    CHECK(aster_frame_metrics(s.owner).frame_count == 2);

    /* Pause at 0fps: CSS animation & smooth scroll must not wake or repaint. */
    eval(&s, "document.getElementById('scroller').scrollTo({top:200,behavior:'smooth'});");
    OK(aster_set_fps_tier(s.owner, ASTER_FPS_0));
    s.now += UINT64_C(250000000);
    OK(aster_pump(s.owner, 64, &delay));
    CHECK(delay == UINT64_MAX);
    OK(aster_view_render_changes(s.view, target, false, &dirty));
    CHECK(dirty.width == 0 && dirty.height == 0);
    CHECK((aster_frame_metrics(s.owner).flags & ASTER_ACTIVITY_SCROLL) != 0);

    /* Resume at 60fps: immediately advances smooth scroll & CSS animation. */
    OK(aster_set_fps_tier(s.owner, ASTER_FPS_60));
    OK(aster_pump(s.owner, 64, &delay));
    OK(aster_view_render_changes(s.view, target, false, &dirty));
    CHECK(dirty.width > 0 && dirty.height > 0);
    eval(&s, "if (document.getElementById('scroller').scrollTop !== 200) throw Error('smooth scroll resume');");

    free(pixels);
    destroy_state(&s);
}

static void test_posix_env(void)
{
    AsterConfig c;
    aster_config_init(&c);
    setenv("ASTER_FPS", "30", 1);
    setenv("ASTER_FIXED_JS_FRAMES", "10", 1);
    setenv("ASTER_ALLOW_SCRIPT_FPS", "0", 1);
    OK(aster_posix_apply_environment(&c));
    CHECK(c.fps_tier == ASTER_FPS_30);
    CHECK(c.fixed_js_frames == true && c.fixed_js_fps == ASTER_FPS_10);
    CHECK(c.allow_script_fps_control == false);

    setenv("ASTER_FIXED_JS_FRAMES", "follow", 1);
    OK(aster_posix_apply_environment(&c));
    CHECK(c.fixed_js_frames == false);

    setenv("ASTER_FPS", "max", 1);
    OK(aster_posix_apply_environment(&c));
    CHECK(c.fps_tier == ASTER_FPS_MAX);

    setenv("ASTER_FPS", "24", 1);
    CHECK(aster_posix_apply_environment(&c) == ASTER_INVALID);

    unsetenv("ASTER_FPS");
    unsetenv("ASTER_FIXED_JS_FRAMES");
    unsetenv("ASTER_ALLOW_SCRIPT_FPS");
}

int main(int argc, char **argv)
{
    (void)test_instance;
    CHECK(argc == 3);
    AsterBackend backend = !strcmp(argv[2], "roman") ? ASTER_ROMAN : (!strcmp(argv[2], "thorvg") ? ASTER_THORVG : ASTER_CAIRO);
    test_tier_helpers();
    test_js_api_and_raf_follow();
    test_fixed_js_frames_and_host_policy();
    test_view_motion_and_metrics(argv[1], backend);
    test_posix_env();
    printf("PASS: DFPS tiers/observer/rAF-follow/fixed-js-frames/0fps-pause/view-motion/metrics/env (%s, max=%u, compiled_fixed_js=%u)\n",
           argv[2], aster_fps_max(), (unsigned)ASTER_FIXED_JS_FRAMES);
    return 0;
}
