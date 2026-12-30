/* Aster | Core Layer Compositor (Phase 1) unit tests | 2026-12-02
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "layer_compositor.h"
#include "aster/script.h"
#include "test_memory.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    void (*fn)(void *, uint32_t, uint32_t, uint32_t);
    void *user;
    uint32_t begin, end;
} TestParSlice;

static void *test_par_thread(void *arg)
{
    TestParSlice *s = arg;
    s->fn(s->user, s->begin, s->end, 1u);
    return NULL;
}

static unsigned g_parallel_calls = 0;

static void test_parallel_for(void *ctx, uint32_t count, uint32_t min_grain,
                              void (*fn)(void *, uint32_t, uint32_t, uint32_t), void *user)
{
    (void)ctx;
    if (count <= min_grain || count < 2u) {
        fn(user, 0u, count, 0u);
        return;
    }
    ++g_parallel_calls;
    uint32_t mid = count / 2u;
    TestParSlice slice = { fn, user, mid, count };
    pthread_t th;
    CHECK(pthread_create(&th, NULL, test_par_thread, &slice) == 0);
    fn(user, 0u, mid, 0u);
    CHECK(pthread_join(th, NULL) == 0);
}

enum { W = 640, H = 360, PIXELS = W * H };
static uint64_t g_clock_ns;
static uint64_t clock_now(void *opaque) { (void)opaque; return g_clock_ns; }

static void eval_js(AsterScript *js, const char *code)
{
    AsterStatus s = aster_script_evaluate(js, code, strlen(code), "layer-comp-test.js", false);
    if (s != ASTER_OK) fprintf(stderr, "script failed: %s\n", code);
    OK(s);
}

/* Allow +/- 1..2 LSB per channel when comparing Cairo Porter-Duff vs integer premul blend. */
static bool pixels_close(const uint32_t *a, const uint32_t *b, size_t n, int max_diff)
{
    for (size_t i = 0; i < n; ++i) {
        if (a[i] == b[i]) continue;
        int da = abs((int)((a[i] >> 24) & 0xFFu) - (int)((b[i] >> 24) & 0xFFu));
        int dr = abs((int)((a[i] >> 16) & 0xFFu) - (int)((b[i] >> 16) & 0xFFu));
        int dg = abs((int)((a[i] >> 8) & 0xFFu) - (int)((b[i] >> 8) & 0xFFu));
        int db = abs((int)(a[i] & 0xFFu) - (int)(b[i] & 0xFFu));
        if (da > max_diff || dr > max_diff || dg > max_diff || db > max_diff) {
            fprintf(stderr, "  pixel mismatch @%zu (%zu,%zu): ref=0x%08x got=0x%08x\n",
                    i, i % W, i / W, a[i], b[i]);
            return false;
        }
    }
    return true;
}

typedef struct {
    TestMemory mem;
    Aster *owner;
    AsterDocument *doc;
    AsterScript *js;
    AsterView *view;
    uint32_t *pixels;
} Harness;

static void harness_init(Harness *h, const char *app, AsterBackend backend, size_t budget, const char *html)
{
    *h = (Harness){0};
    h->owner = test_instance(&h->mem);
    h->owner->config.platform.now_ns = clock_now;
    g_clock_ns = 1000000;
    OK(aster_mount(h->owner, app));
    OK(aster_document_create(h->owner, &h->doc));
    AsterScriptConfig sc = { .stack_limit = 4 * 1024 * 1024 };
    OK(aster_script_create(h->doc, &sc, &h->js));
    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig c;
    aster_view_config_init(&c);
    c.width = W;
    c.height = H;
    c.backend = backend;
    c.fonts = &font;
    c.font_count = 1;
    c.compositor_cache_bytes = budget;
    OK(aster_view_create(h->doc, &c, &h->view));
    AsterHTMLParser *parser;
    OK(aster_html_parser_create(h->doc, NULL, NULL, &parser));
    OK(aster_html_parser_feed(parser, html, strlen(html), true));
    OK(aster_html_parser_destroy(parser));
    h->pixels = calloc(PIXELS, sizeof(uint32_t));
    CHECK(h->pixels != NULL);
}

static void harness_render(Harness *h, bool full)
{
    g_clock_ns += 50000000;
    OK(aster_pump(h->owner, 512, NULL));
    AsterPixelRect dirty = {0};
    OK(aster_view_render_changes(h->view, (AsterDrawTarget){ h->pixels, W, H, W }, full, &dirty));
    aster_view_presented(h->view);
}

static void harness_destroy(Harness *h)
{
    free(h->pixels);
    OK(aster_view_destroy(h->view));
    OK(aster_script_destroy(h->js));
    OK(aster_document_destroy(h->doc));
    OK(aster_destroy(h->owner));
    CHECK(!h->mem.bytes && !h->mem.blocks);
}

/* 1) 3-layer DishModal pattern: Base UI + docked topbar -> open translucent backdrop + modal card ->
 *    interact with pill inside modal -> close modal & fast-restore BaseLayer. */
static void test_modal_3layer_lifecycle(const char *app, AsterBackend backend, uint32_t *ref_buf)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#0e0c0b;font:14px Test;color:#faf0e0;position:relative}"
        ".topbar{position:absolute;left:0;top:0;width:640px;height:44px;background:#14110f;z-index:120;padding:10px 20px;box-sizing:border-box}"
        ".grid{position:absolute;left:20px;top:60px;display:flex;gap:16px}"
        ".card{width:180px;height:240px;background:#1c1714;border-radius:14px;padding:14px;box-sizing:border-box}"
        ".badge{display:inline-block;padding:4px 10px;border-radius:8px;background:#b83222;color:#fff}"
        ".backdrop{position:absolute;left:0;top:0;width:640px;height:360px;background:rgba(10,8,7,0.78);z-index:200;display:flex;align-items:center;justify-content:center}"
        ".modal{width:340px;padding:20px;border-radius:18px;background:#1a1513;border:1px solid rgba(216,163,93,0.35)}"
        ".pill{display:inline-block;padding:6px 14px;border-radius:12px;background:#241e1a;color:#cbbda9;margin-right:8px}"
        ".pill.on{background:#3a1f19;color:#fff2e0;border:1px solid #d84a36}"
        "</style>"
        "<div class=topbar>Kiosk Header</div>"
        "<div class=grid>"
        "  <div class=card><div class=badge>Hot</div><p>Mapo Tofu</p></div>"
        "  <div class=card><div class=badge>New</div><p>Kung Pao</p></div>"
        "  <div class=card><div class=badge>Top</div><p>Roast Duck</p></div>"
        "</div>"
        "<div id=portal></div>";

    const char *open_js =
        "document.getElementById('portal').innerHTML = "
        "'<div class=backdrop><div class=modal><h3>Mapo Tofu</h3>"
        "<span id=p1 class=\"pill on\">Mild</span><span id=p2 class=pill>Spicy</span>"
        "</div></div>';";
    const char *toggle_js =
        "document.getElementById('p1').className='pill';"
        "document.getElementById('p2').className='pill on';";
    const char *close_js = "document.getElementById('portal').innerHTML = '';";

    /* Pass A: Reference render with compositor disabled (budget = 0). */
    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    harness_render(&ref, true);
    memcpy(ref_buf + 0 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, open_js);
    harness_render(&ref, true);
    memcpy(ref_buf + 1 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, toggle_js);
    harness_render(&ref, true);
    memcpy(ref_buf + 2 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, close_js);
    harness_render(&ref, true);
    memcpy(ref_buf + 3 * PIXELS, ref.pixels, PIXELS * 4u);
    harness_destroy(&ref);

    /* Pass B: Composited render with AUTO budget. */
    Harness opt;
    harness_init(&opt, app, backend, ASTER_VIEW_CACHE_AUTO, html);

    /* Frame 0: Base UI only (docked .topbar stays inside BaseLayer, 0 extra bytes). */
    harness_render(&opt, true);
    CHECK(pixels_close(ref_buf + 0 * PIXELS, opt.pixels, PIXELS, 0));
    ViewLayerCompTelemetry t0 = view_layer_comp_telemetry(opt.view);
    CHECK(t0.layer_count == 0 && t0.live_bytes == 0);

    /* Frame 1: Open modal (Base snapshot + 0-byte SolidColorLayer + tight modal ContentLayer). */
    eval_js(opt.js, open_js);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 1 * PIXELS, opt.pixels, PIXELS, 2));
    ViewLayerCompTelemetry t1 = view_layer_comp_telemetry(opt.view);
    CHECK(t1.layer_count == 3);
    CHECK(t1.solid_layers == 1);
    CHECK(t1.fast_base_snapshots == 1);
    CHECK(t1.surface_renders == 1); /* Only the tight modal card rendered! */
    size_t full_bytes = (size_t)W * H * 4u;
    CHECK(t1.live_bytes > full_bytes && t1.live_bytes < full_bytes + full_bytes / 2u);

    /* Frame 2: Interact inside modal (toggle spicy pill). BaseLayer must HIT in 0ms! */
    eval_js(opt.js, toggle_js);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 2 * PIXELS, opt.pixels, PIXELS, 2));
    ViewLayerCompTelemetry t2 = view_layer_comp_telemetry(opt.view);
    CHECK(t2.layer_count == 3);
    CHECK(t2.solid_layers == 1);
    CHECK(t2.surface_hits == 1);    /* BaseLayer hit! */
    CHECK(t2.surface_renders == 1); /* Only modal card re-rendered! */

    /* Frame 3: Close modal. BaseLayer fast-restores with 0 renders! */
    eval_js(opt.js, close_js);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 3 * PIXELS, opt.pixels, PIXELS, 0));
    ViewLayerCompTelemetry t3 = view_layer_comp_telemetry(opt.view);
    CHECK(t3.layer_count == 1);
    CHECK(t3.surface_hits == 1);
    CHECK(t3.surface_renders == 0);

    harness_destroy(&opt);
}

/* 2) Standalone mask + floating toast (explicit sibling overlays). */
static void test_standalone_mask_and_toast(const char *app, AsterBackend backend, uint32_t *ref_buf)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#203040;font:14px Test;color:#fff;position:relative}"
        ".box{position:absolute;left:40px;top:40px;width:240px;height:140px;background:#c04030}"
        ".mask{position:absolute;left:0;top:0;width:640px;height:360px;background:rgba(0,0,0,0.55);z-index:100}"
        ".toast{position:absolute;left:220px;top:290px;width:200px;height:38px;border-radius:19px;background:#1a1513;color:#faf0e0;z-index:260;padding:8px 16px;box-sizing:border-box}"
        "</style>"
        "<div class=box>Base Content</div>"
        "<div id=ov></div>";

    const char *show_js =
        "document.getElementById('ov').innerHTML = '<div class=mask></div><div id=t class=toast>Added 1 item</div>';";
    const char *upd_js = "document.getElementById('t').textContent = 'Added 2 items';";

    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    harness_render(&ref, true);
    memcpy(ref_buf + 0 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, show_js);
    harness_render(&ref, true);
    memcpy(ref_buf + 1 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, upd_js);
    harness_render(&ref, true);
    memcpy(ref_buf + 2 * PIXELS, ref.pixels, PIXELS * 4u);
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, ASTER_VIEW_CACHE_AUTO, html);
    harness_render(&opt, true);
    CHECK(pixels_close(ref_buf + 0 * PIXELS, opt.pixels, PIXELS, 0));

    eval_js(opt.js, show_js);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 1 * PIXELS, opt.pixels, PIXELS, 2));
    ViewLayerCompTelemetry t1 = view_layer_comp_telemetry(opt.view);
    CHECK(t1.layer_count == 3);
    CHECK(t1.solid_layers == 1);
    CHECK(t1.fast_base_snapshots == 1);
    CHECK(t1.surface_renders == 1);

    eval_js(opt.js, upd_js);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 2 * PIXELS, opt.pixels, PIXELS, 2));
    ViewLayerCompTelemetry t2 = view_layer_comp_telemetry(opt.view);
    CHECK(t2.layer_count == 3);
    CHECK(t2.surface_hits == 1);
    CHECK(t2.surface_renders == 1);

    harness_destroy(&opt);
}

/* 3) Top-to-bottom Occlusion Culling: opaque full-screen cover skips BaseLayer completely. */
static void test_occlusion_culling(const char *app, AsterBackend backend, uint32_t *ref_buf)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#224466;position:relative}"
        ".base{position:absolute;left:30px;top:30px;width:300px;height:200px;background:#dd5533}"
        ".cover{position:absolute;left:0;top:0;width:640px;height:360px;background:#121820;z-index:300}"
        "</style>"
        "<div class=base></div>"
        "<div class=cover></div>";

    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    harness_render(&ref, true);
    memcpy(ref_buf, ref.pixels, PIXELS * 4u);
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, ASTER_VIEW_CACHE_AUTO, html);
    harness_render(&opt, true);
    CHECK(pixels_close(ref_buf, opt.pixels, PIXELS, 0));
    ViewLayerCompTelemetry t = view_layer_comp_telemetry(opt.view);
    CHECK(t.layer_count == 2);
    CHECK(t.solid_layers == 1);
    CHECK(t.occluded_skips == 1);
    CHECK(t.surface_renders == 0);
    CHECK(t.live_bytes == 0);

    harness_destroy(&opt);
}

/* 4) Animated opacity overlay: both BaseLayer and overlay ContentLayer hit cached surfaces. */
static void test_animated_opacity_overlay(const char *app, AsterBackend backend, uint32_t *ref_buf)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#182028;font:14px Test;color:#fff;position:relative}"
        ".base{position:absolute;left:20px;top:20px;width:400px;height:240px;background:#2a3a4a;padding:16px}"
        "#card{position:absolute;left:200px;top:100px;width:240px;height:140px;background:#8c2f24;border-radius:16px;"
        "padding:16px;box-sizing:border-box;z-index:150;opacity:1;transition:opacity 200ms linear}"
        "#card.fade{opacity:0.25}"
        "</style>"
        "<div class=base>Underlying page</div>"
        "<div id=card>Fading Overlay</div>";

    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    harness_render(&ref, true);
    memcpy(ref_buf + 0 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, "document.getElementById('card').className='fade';");
    harness_render(&ref, true);
    memcpy(ref_buf + 1 * PIXELS, ref.pixels, PIXELS * 4u);
    harness_render(&ref, true);
    memcpy(ref_buf + 2 * PIXELS, ref.pixels, PIXELS * 4u);
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, ASTER_VIEW_CACHE_AUTO, html);
    harness_render(&opt, true);
    CHECK(pixels_close(ref_buf + 0 * PIXELS, opt.pixels, PIXELS, 1));

    eval_js(opt.js, "document.getElementById('card').className='fade';");
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 1 * PIXELS, opt.pixels, PIXELS, 2));

    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 2 * PIXELS, opt.pixels, PIXELS, 2));
    ViewLayerCompTelemetry t = view_layer_comp_telemetry(opt.view);
    CHECK(t.layer_count == 2);
    CHECK(t.surface_hits == 2);    /* BOTH BaseLayer and fading card HIT! */
    CHECK(t.surface_renders == 0); /* ZERO rasterization during fade! */

    harness_destroy(&opt);
}

/* 5) Memory budget degradation: tiny explicit budget degrades gracefully to single-target render. */
static void test_budget_degradation(const char *app, AsterBackend backend, uint32_t *ref_buf)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#111;position:relative}"
        ".base{position:absolute;left:20px;top:20px;width:200px;height:100px;background:#357}"
        ".backdrop{position:absolute;left:0;top:0;width:640px;height:360px;background:rgba(0,0,0,0.6);z-index:200}"
        ".modal{position:absolute;left:180px;top:90px;width:280px;height:160px;background:#422;border-radius:12px}"
        "</style>"
        "<div class=base></div>"
        "<div class=backdrop><div class=modal></div></div>";

    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    harness_render(&ref, true);
    memcpy(ref_buf, ref.pixels, PIXELS * 4u);
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, 64 * 1024, html);
    harness_render(&opt, true);
    CHECK(pixels_close(ref_buf, opt.pixels, PIXELS, 0));
    CHECK(aster_view_compositor_stats(opt.view).layer_bytes <= 64 * 1024);

    harness_destroy(&opt);
}

/* 6) Standard ScrollWindowLayer (Y-axis): zero --aster-* hints, strip-shift + live scrollbar parity. */
static void test_standard_scroll_window_y(const char *app, AsterBackend backend, uint32_t *ref_buf)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#141210;font:14px Test;color:#f5ede0;position:relative}"
        ".hdr{position:absolute;left:0;top:0;width:640px;height:40px;background:#201a16;padding:10px 16px;box-sizing:border-box}"
        "#list{position:absolute;left:40px;top:52px;width:360px;height:260px;overflow-y:auto;background:#1d1815;border:2px solid #443830;box-sizing:border-box}"
        ".row{height:36px;line-height:36px;padding:0 12px;border-bottom:1px solid #2e2620;box-sizing:border-box}"
        ".row.alt{background:#241e1a}"
        "</style>"
        "<div class=hdr>Standard Scroll Window</div>"
        "<div id=list></div>";

    const char *fill_js =
        "let s='';for(let i=0;i<24;i++)s+='<div id=r'+i+' class=\"row'+(i%2?' alt':'')+'\">Order Row #'+i+'</div>';"
        "document.getElementById('list').innerHTML=s;";
    const char *steps[6] = {
        NULL,
        "document.getElementById('list').scrollTop = 24;",
        "document.getElementById('list').scrollTop = 56;",
        "document.getElementById('list').scrollTop = 40;",
        "document.getElementById('r2').textContent = 'Updated Order #2';",
        "document.getElementById('list').scrollTop = 0;"
    };

    uint32_t *frames = calloc((size_t)PIXELS * 6u, sizeof(uint32_t));
    CHECK(frames != NULL);

    /* Reference with compositor disabled. */
    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    eval_js(ref.js, fill_js);
    for (unsigned k = 0; k < 6; ++k) {
        if (steps[k]) eval_js(ref.js, steps[k]);
        harness_render(&ref, true);
        memcpy(frames + (size_t)k * PIXELS, ref.pixels, PIXELS * 4u);
    }
    harness_destroy(&ref);

    /* Composited ScrollWindowLayer with AUTO budget. */
    Harness opt;
    harness_init(&opt, app, backend, ASTER_VIEW_CACHE_AUTO, html);
    eval_js(opt.js, fill_js);

    /* Frame 0: initial render at scrollTop=0 -> 0 extra RAM. */
    harness_render(&opt, true);
    CHECK(pixels_close(frames + 0 * PIXELS, opt.pixels, PIXELS, 0));
    ViewLayerCompTelemetry t0 = view_layer_comp_telemetry(opt.view);
    CHECK(t0.scroll_window_layers == 0 && t0.live_bytes == 0);

    /* Frame 1: scrollTop=24 -> activates ScrollWindowLayer (initial viewport capture). */
    eval_js(opt.js, steps[1]);
    harness_render(&opt, false);
    CHECK(pixels_close(frames + 1 * PIXELS, opt.pixels, PIXELS, 1));
    ViewLayerCompTelemetry t1 = view_layer_comp_telemetry(opt.view);
    CHECK(t1.scroll_window_layers == 1);
    CHECK(t1.surface_renders == 1);

    /* Frame 2: scrollTop=56 (+32px down) -> strip-shift ONLY (0 full surface renders!). */
    eval_js(opt.js, steps[2]);
    harness_render(&opt, false);
    CHECK(pixels_close(frames + 2 * PIXELS, opt.pixels, PIXELS, 1));
    ViewLayerCompTelemetry t2 = view_layer_comp_telemetry(opt.view);
    CHECK(t2.scroll_window_layers == 1);
    CHECK(t2.scroll_window_strips == 1);
    CHECK(t2.surface_renders == 0);

    /* Frame 3: scrollTop=40 (-16px up) -> reverse strip-shift ONLY. */
    eval_js(opt.js, steps[3]);
    harness_render(&opt, false);
    CHECK(pixels_close(frames + 3 * PIXELS, opt.pixels, PIXELS, 1));
    ViewLayerCompTelemetry t3 = view_layer_comp_telemetry(opt.view);
    CHECK(t3.scroll_window_layers == 1);
    CHECK(t3.scroll_window_strips == 1);
    CHECK(t3.surface_renders == 0);

    /* Frame 4: content mutation inside scroll container -> hash mismatch -> clean re-capture. */
    eval_js(opt.js, steps[4]);
    harness_render(&opt, false);
    CHECK(pixels_close(frames + 4 * PIXELS, opt.pixels, PIXELS, 1));
    ViewLayerCompTelemetry t4 = view_layer_comp_telemetry(opt.view);
    CHECK(t4.scroll_window_layers == 1);
    CHECK(t4.surface_renders == 1);

    /* Frame 5: scroll back to 0 -> strip-shift works even when ViewScroll is freed at 0. */
    eval_js(opt.js, steps[5]);
    harness_render(&opt, false);
    CHECK(pixels_close(frames + 5 * PIXELS, opt.pixels, PIXELS, 1));
    ViewLayerCompTelemetry t5 = view_layer_comp_telemetry(opt.view);
    CHECK(t5.scroll_window_layers == 1);
    CHECK(t5.scroll_window_strips == 1);

    harness_destroy(&opt);
    free(frames);
    (void)ref_buf;
}

/* 7) Standard ScrollWindowLayer (X-axis): horizontal overflow-x:auto with scrollbar-width:none. */
static void test_standard_scroll_window_x(const char *app, AsterBackend backend, uint32_t *ref_buf)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#10151c;font:14px Test;color:#eef;position:relative}"
        "#rail{position:absolute;left:20px;top:60px;width:520px;height:180px;overflow-x:auto;overflow-y:hidden;"
        "scrollbar-width:none;background:#18222e;display:flex;gap:12px;padding:12px;box-sizing:border-box}"
        ".tile{width:140px;height:156px;flex-shrink:0;background:#263648;border-radius:10px;padding:12px;box-sizing:border-box}"
        ".tile.hi{background:#3a2832}"
        "</style>"
        "<div id=rail></div>";

    const char *fill_js =
        "let s='';for(let i=0;i<10;i++)s+='<div class=\"tile'+(i%2?' hi':'')+'\">Tile '+i+'</div>';"
        "document.getElementById('rail').innerHTML=s;";

    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    eval_js(ref.js, fill_js);
    harness_render(&ref, true);
    memcpy(ref_buf + 0 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, "document.getElementById('rail').scrollLeft = 40;");
    harness_render(&ref, true);
    memcpy(ref_buf + 1 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, "document.getElementById('rail').scrollLeft = 84;");
    harness_render(&ref, true);
    memcpy(ref_buf + 2 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, "document.getElementById('rail').scrollLeft = 52;");
    harness_render(&ref, true);
    memcpy(ref_buf + 3 * PIXELS, ref.pixels, PIXELS * 4u);
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, ASTER_VIEW_CACHE_AUTO, html);
    eval_js(opt.js, fill_js);
    harness_render(&opt, true);
    CHECK(pixels_close(ref_buf + 0 * PIXELS, opt.pixels, PIXELS, 0));

    eval_js(opt.js, "document.getElementById('rail').scrollLeft = 40;");
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 1 * PIXELS, opt.pixels, PIXELS, 1));
    CHECK(view_layer_comp_telemetry(opt.view).scroll_window_layers == 1);

    eval_js(opt.js, "document.getElementById('rail').scrollLeft = 84;");
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 2 * PIXELS, opt.pixels, PIXELS, 1));
    ViewLayerCompTelemetry tx1 = view_layer_comp_telemetry(opt.view);
    CHECK(tx1.scroll_window_layers == 1 && tx1.scroll_window_strips == 1 && tx1.surface_renders == 0);

    eval_js(opt.js, "document.getElementById('rail').scrollLeft = 52;");
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 3 * PIXELS, opt.pixels, PIXELS, 1));
    ViewLayerCompTelemetry tx2 = view_layer_comp_telemetry(opt.view);
    CHECK(tx2.scroll_window_layers == 1 && tx2.scroll_window_strips == 1 && tx2.surface_renders == 0);

    harness_destroy(&opt);
}

/* 8) --aster-layer: force / none policy-enforced compositing overrides. */
static void test_aster_layer_policy(const char *app, AsterBackend backend, uint32_t *ref_buf)
{
    /* Part A: --aster-layer: force promotes an ordinary element with NO z-index and NO animation. */
    const char *html_force =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#161a20;font:14px Test;color:#fff;position:relative}"
        ".base{position:absolute;left:20px;top:20px;width:300px;height:200px;background:#243444;padding:12px}"
        "#badge{position:absolute;left:420px;top:40px;width:140px;height:60px;background:#a83224;border-radius:10px;"
        "padding:10px;box-sizing:border-box;--aster-layer:force}"
        "</style>"
        "<div class=base>Base UI</div>"
        "<div id=badge>Forced Layer</div>";

    Harness ref;
    harness_init(&ref, app, backend, 0, html_force);
    harness_render(&ref, true);
    memcpy(ref_buf + 0 * PIXELS, ref.pixels, PIXELS * 4u);
    eval_js(ref.js, "document.getElementById('badge').textContent = 'Updated Badge';");
    harness_render(&ref, true);
    memcpy(ref_buf + 1 * PIXELS, ref.pixels, PIXELS * 4u);
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, ASTER_VIEW_CACHE_AUTO, html_force);
    harness_render(&opt, true);
    CHECK(pixels_close(ref_buf + 0 * PIXELS, opt.pixels, PIXELS, 2));
    ViewLayerCompTelemetry tf0 = view_layer_comp_telemetry(opt.view);
    CHECK(tf0.layer_count == 2);
    CHECK(tf0.policy_forced_layers == 1);

    eval_js(opt.js, "document.getElementById('badge').textContent = 'Updated Badge';");
    harness_render(&opt, false);
    CHECK(pixels_close(ref_buf + 1 * PIXELS, opt.pixels, PIXELS, 2));
    ViewLayerCompTelemetry tf1 = view_layer_comp_telemetry(opt.view);
    CHECK(tf1.layer_count == 2);
    CHECK(tf1.policy_forced_layers == 1);
    CHECK(tf1.surface_hits == 1); /* BaseLayer hit in 0ms! */
    harness_destroy(&opt);

    /* Part B: --aster-layer: none blocks promotion even with high z-index: 200. */
    const char *html_none =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#161a20;font:14px Test;color:#fff;position:relative}"
        ".base{position:absolute;left:20px;top:20px;width:300px;height:200px;background:#243444;padding:12px}"
        ".ov{position:absolute;left:180px;top:90px;width:260px;height:140px;background:#3a2030;z-index:200;"
        "padding:12px;box-sizing:border-box;--aster-layer:none}"
        "</style>"
        "<div class=base>Base UI</div>"
        "<div class=ov>Blocked Layer</div>";

    harness_init(&ref, app, backend, 0, html_none);
    harness_render(&ref, true);
    memcpy(ref_buf + 0 * PIXELS, ref.pixels, PIXELS * 4u);
    harness_destroy(&ref);

    harness_init(&opt, app, backend, ASTER_VIEW_CACHE_AUTO, html_none);
    harness_render(&opt, true);
    CHECK(pixels_close(ref_buf + 0 * PIXELS, opt.pixels, PIXELS, 0));
    ViewLayerCompTelemetry tn = view_layer_comp_telemetry(opt.view);
    CHECK(tn.layer_count == 0);
    CHECK(tn.policy_blocked_layers == 1);
    CHECK(tn.live_bytes == 0);
    harness_destroy(&opt);
}

/* ── Test 9: 2-thread parallel_for bit-exact compositor & backend parity ──── */
static void test_parallel_for_parity(const char *app, AsterBackend backend, uint32_t *ref_buf)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;width:640px;height:360px;background:#141a24;font:16px Test;color:#eef;position:relative}"
        ".base{position:absolute;left:24px;top:24px;width:592px;height:312px;background:#203048;border-radius:12px;padding:16px;box-sizing:border-box}"
        ".mask{position:fixed;inset:0;background:rgba(0,0,0,0.55);z-index:10}"
        ".modal{position:fixed;left:120px;top:60px;width:400px;height:240px;background:rgba(44,62,80,0.88);border-radius:14px;padding:18px;box-sizing:border-box;z-index:20;opacity:0.9}"
        "</style>"
        "<div class=base><h3>Parallel Base</h3><p>Testing multi-core band blit and fill.</p></div>"
        "<div class=mask></div>"
        "<div class=modal id=m>Modal Over Translucent Backdrop</div>";

    Harness single;
    harness_init(&single, app, backend, ASTER_VIEW_CACHE_AUTO, html);
    harness_render(&single, true);
    memcpy(ref_buf, single.pixels, PIXELS * 4u);
    eval_js(single.js, "document.getElementById('m').style.opacity = '0.7';");
    harness_render(&single, false);
    memcpy(ref_buf + PIXELS, single.pixels, PIXELS * 4u);
    harness_destroy(&single);

    g_parallel_calls = 0;
    Harness par;
    harness_init(&par, app, backend, ASTER_VIEW_CACHE_AUTO, html);
    par.owner->config.platform.parallel_workers = 2u;
    par.owner->config.platform.parallel_for = test_parallel_for;
    harness_render(&par, true);
    CHECK(pixels_close(ref_buf, par.pixels, PIXELS, 0));
    eval_js(par.js, "document.getElementById('m').style.opacity = '0.7';");
    harness_render(&par, false);
    CHECK(pixels_close(ref_buf + PIXELS, par.pixels, PIXELS, 0));
    CHECK(g_parallel_calls > 0u);
    harness_destroy(&par);
}

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    AsterBackend backend = (!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    uint32_t *ref_buf = calloc((size_t)PIXELS * 4u, sizeof(uint32_t));
    CHECK(ref_buf != NULL);
    test_modal_3layer_lifecycle(argv[1], backend, ref_buf);
    test_standalone_mask_and_toast(argv[1], backend, ref_buf);
    test_occlusion_culling(argv[1], backend, ref_buf);
    test_animated_opacity_overlay(argv[1], backend, ref_buf);
    test_budget_degradation(argv[1], backend, ref_buf);
    test_standard_scroll_window_y(argv[1], backend, ref_buf);
    test_standard_scroll_window_x(argv[1], backend, ref_buf);
    test_aster_layer_policy(argv[1], backend, ref_buf);
    test_parallel_for_parity(argv[1], backend, ref_buf);
    free(ref_buf);
    puts("PASS core layer compositor (3-layer modal, solid mask, fast snapshot/restore, occlusion, fade, budget, ScrollWindowLayer X/Y, --aster-layer force/none, 2-thread parallel_for parity)");
    return 0;
}
