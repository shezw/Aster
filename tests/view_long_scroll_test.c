/* Aster | Long-Page Scroll & Repaint Performance/Parity Tests | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "layer_compositor.h"
#include "aster/script.h"
#include "test_memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t g_clock_ns;
static uint64_t clock_now(void *opaque) { (void)opaque; return g_clock_ns; }

static void eval_js(AsterScript *js, const char *code)
{
    AsterStatus s = aster_script_evaluate(js, code, strlen(code), "long-scroll-test.js", false);
    if (s != ASTER_OK) fprintf(stderr, "script failed: %s\n", code);
    OK(s);
}

static bool pixels_close(const uint32_t *a, const uint32_t *b, uint32_t w, uint32_t h, int max_diff)
{
    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; ++i) {
        if (a[i] == b[i]) continue;
        int da = abs((int)((a[i] >> 24) & 0xFFu) - (int)((b[i] >> 24) & 0xFFu));
        int dr = abs((int)((a[i] >> 16) & 0xFFu) - (int)((b[i] >> 16) & 0xFFu));
        int dg = abs((int)((a[i] >> 8) & 0xFFu) - (int)((b[i] >> 8) & 0xFFu));
        int db = abs((int)(a[i] & 0xFFu) - (int)(b[i] & 0xFFu));
        if (da > max_diff || dr > max_diff || dg > max_diff || db > max_diff) {
            fprintf(stderr, "  pixel mismatch @%zu (%zu,%zu) in %ux%u: ref=0x%08x got=0x%08x\n",
                    i, i % w, i / w, (unsigned)w, (unsigned)h, a[i], b[i]);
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
    uint32_t pw, ph;
} Harness;

static void harness_init(Harness *h, const char *app, AsterBackend backend,
                         uint32_t lw, uint32_t lh, double dpr, size_t budget, size_t mem_limit, const char *html)
{
    *h = (Harness){0};
    if (!mem_limit) {
        h->owner = test_instance(&h->mem);
    } else {
        AsterConfig cfg;
        aster_config_init(&cfg);
        cfg.platform = aster_posix_platform();
        cfg.platform.context = &h->mem;
        cfg.platform.allocate = test_allocate;
        cfg.platform.deallocate = test_free;
        cfg.memory_limit = mem_limit;
        OK(aster_create(&cfg, &h->owner));
    }
    h->owner->config.platform.now_ns = clock_now;
    g_clock_ns = 1000000;
    OK(aster_mount(h->owner, app));
    OK(aster_document_create(h->owner, &h->doc));
    AsterScriptConfig sc = { .stack_limit = 4 * 1024 * 1024 };
    OK(aster_script_create(h->doc, &sc, &h->js));
    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig c;
    aster_view_config_init(&c);
    c.width = lw;
    c.height = lh;
    c.backend = backend;
    c.fonts = &font;
    c.font_count = 1;
    c.compositor_cache_bytes = budget;
    OK(aster_view_create(h->doc, &c, &h->view));
    if (dpr != 1.0) OK(aster_view_set_display(h->view, lw, lh, dpr));
    AsterHTMLParser *parser = NULL;
    OK(aster_html_parser_create(h->doc, NULL, NULL, &parser));
    OK(aster_html_parser_feed(parser, html, strlen(html), true));
    OK(aster_html_parser_destroy(parser));
    h->pw = (uint32_t)(lw * dpr + 0.5);
    h->ph = (uint32_t)(lh * dpr + 0.5);
    h->pixels = calloc((size_t)h->pw * (size_t)h->ph, sizeof(uint32_t));
    CHECK(h->pixels != NULL);
}

static void harness_render(Harness *h, bool full)
{
    g_clock_ns += 16000000;
    OK(aster_pump(h->owner, 512, NULL));
    AsterDrawTarget t = { h->pixels, h->pw, h->ph, h->pw };
    AsterPixelRect r = {0};
    OK(aster_view_render_changes(h->view, t, full, &r));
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

/* 1) Root viewport ScrollWindowLayer + docked fixed top header (GitHub pattern). */
static void test_root_scroll_fixed_header(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "*{box-sizing:border-box}"
        "body{margin:0;background:#0d1117;color:#c9d1d9;font:14px/1.4 Test,sans-serif}"
        ".hdr{position:fixed;top:0;left:0;right:0;height:48px;background:#161b22;border-bottom:1px solid #30363d;z-index:50;padding:14px 16px}"
        ".list{padding-top:52px}"
        ".row{height:40px;padding:10px 16px;border-bottom:1px solid #21262d}"
        ".row.alt{background:#12171f}"
        "</style>"
        "<div class=hdr>Repo Header <span id=cnt>y=0</span></div>"
        "<div class=list id=list></div>";
    const char *fill_js =
        "let s='';for(let i=0;i<160;i++)s+='<div class=\"row'+(i%2?' alt':'')+'\">Issue #'+i+' — Long page root scroll parity</div>';"
        "document.getElementById('list').innerHTML=s;";

    const char *steps[7] = {
        NULL,
        "window.scrollTo(0, 48);",
        "window.scrollTo(0, 96);",
        "window.scrollTo(0, 144);",
        "window.scrollTo(0, 80);",
        "document.getElementById('cnt').textContent='y=128'; window.scrollTo(0, 128);",
        "window.scrollTo(0, 0);"
    };

    const uint32_t W = 640, H = 360;
    size_t npx = (size_t)W * H;
    uint32_t *ref_frames = calloc(npx * 7u, sizeof(uint32_t));
    CHECK(ref_frames != NULL);

    Harness ref;
    harness_init(&ref, app, backend, W, H, 1.0, 0, 0, html);
    eval_js(ref.js, fill_js);
    for (unsigned k = 0; k < 7; ++k) {
        if (steps[k]) eval_js(ref.js, steps[k]);
        harness_render(&ref, true);
        memcpy(ref_frames + (size_t)k * npx, ref.pixels, npx * 4u);
    }
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, W, H, 1.0, ASTER_VIEW_CACHE_AUTO, 0, html);
    eval_js(opt.js, fill_js);

    /* Frame 0: static initial paint -> no scroll window allocated yet. */
    harness_render(&opt, true);
    CHECK(pixels_close(ref_frames + 0 * npx, opt.pixels, W, H, 0));
    CHECK(view_layer_comp_telemetry(opt.view).scroll_window_layers == 0);
    uint64_t builds0 = opt.view->tree_builds;

    /* Frame 1: first scroll -> initial capture of root scroll window below fixed header. */
    eval_js(opt.js, steps[1]);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_frames + 1 * npx, opt.pixels, W, H, 1));
    ViewLayerCompTelemetry t1 = view_layer_comp_telemetry(opt.view);
    CHECK(t1.scroll_window_layers == 1);
    CHECK(t1.surface_renders == 1);

    /* Frames 2..4: forward & reverse root scrolling -> strip-shift only! */
    for (unsigned k = 2; k <= 4; ++k) {
        eval_js(opt.js, steps[k]);
        harness_render(&opt, false);
        CHECK(pixels_close(ref_frames + (size_t)k * npx, opt.pixels, W, H, 1));
        ViewLayerCompTelemetry tk = view_layer_comp_telemetry(opt.view);
        CHECK(tk.scroll_window_layers == 1);
        CHECK(tk.scroll_window_strips == 1);
        CHECK(tk.surface_renders == 0);
    }

    /* Frame 5: live text mutation inside fixed header + root scroll -> STILL strip-shift + 0 layout rebuilds! */
    eval_js(opt.js, steps[5]);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_frames + 5 * npx, opt.pixels, W, H, 1));
    ViewLayerCompTelemetry t5 = view_layer_comp_telemetry(opt.view);
    CHECK(t5.scroll_window_layers == 1);
    CHECK(t5.scroll_window_strips == 1);
    CHECK(t5.surface_renders == 0);
    CHECK(opt.view->tree_builds == builds0);

    /* Frame 6: scroll back to top (0). */
    eval_js(opt.js, steps[6]);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_frames + 6 * npx, opt.pixels, W, H, 1));
    ViewLayerCompTelemetry t6 = view_layer_comp_telemetry(opt.view);
    CHECK(t6.scroll_window_layers == 1);
    CHECK(t6.scroll_window_strips == 1);

    harness_destroy(&opt);
    free(ref_frames);
}

/* 2) Nested overflow:hidden flex app shell at Retina 2x (Xiaoyunque Studio Shell pattern). */
static void test_nested_overflow_hidden_shell_retina(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "*{box-sizing:border-box}"
        "html,body{margin:0;width:100%;height:100%;overflow:hidden;background:#111216;color:#eceef4;font:13px/1.4 Test,sans-serif}"
        ".shell{display:flex;width:100%;height:100%;overflow:hidden}"
        ".side{width:120px;height:100%;background:#181a20;border-right:1px solid #262934;padding:12px;flex-shrink:0}"
        ".main{flex:1;height:100%;display:flex;flex-direction:column;overflow:hidden}"
        ".top{height:40px;background:#181a20;border-bottom:1px solid #262934;padding:10px 14px;flex-shrink:0}"
        ".feed{flex:1;overflow-y:auto;padding:12px;background:#111216}"
        ".card{height:56px;margin-bottom:10px;background:#1b1e26;border:1px solid #2a2e3a;border-radius:8px;padding:10px}"
        "</style>"
        "<div class=shell><div class=side>Sidebar</div><div class=main>"
        "<div class=top>Toolbar</div><div class=feed id=feed></div>"
        "</div></div>";
    const char *fill_js =
        "let s='';for(let i=0;i<80;i++)s+='<div class=card>Card #'+i+' — Retina nested scroll</div>';"
        "document.getElementById('feed').innerHTML=s;";
    /* 44.5 CSS px = 89 exact physical pixels at DPR 2.0! */
    const char *steps[5] = {
        NULL,
        "document.getElementById('feed').scrollTop = 44.5;",
        "document.getElementById('feed').scrollTop = 89.0;",
        "document.getElementById('feed').scrollTop = 133.5;",
        "document.getElementById('feed').scrollTop = 66.5;"
    };

    const uint32_t LW = 480, LH = 300;
    const double DPR = 2.0;
    const uint32_t PW = 960, PH = 600;
    size_t npx = (size_t)PW * PH;
    uint32_t *ref_frames = calloc(npx * 5u, sizeof(uint32_t));
    CHECK(ref_frames != NULL);

    Harness ref;
    harness_init(&ref, app, backend, LW, LH, DPR, 0, 16u * 1024u * 1024u, html);
    eval_js(ref.js, fill_js);
    for (unsigned k = 0; k < 5; ++k) {
        if (steps[k]) eval_js(ref.js, steps[k]);
        harness_render(&ref, true);
        memcpy(ref_frames + (size_t)k * npx, ref.pixels, npx * 4u);
    }
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, LW, LH, DPR, ASTER_VIEW_CACHE_AUTO, 16u * 1024u * 1024u, html);
    eval_js(opt.js, fill_js);
    harness_render(&opt, true);
    CHECK(pixels_close(ref_frames + 0 * npx, opt.pixels, PW, PH, 0));

    eval_js(opt.js, steps[1]);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_frames + 1 * npx, opt.pixels, PW, PH, 1));
    CHECK(view_layer_comp_telemetry(opt.view).scroll_window_layers == 1);

    for (unsigned k = 2; k < 5; ++k) {
        eval_js(opt.js, steps[k]);
        harness_render(&opt, false);
        CHECK(pixels_close(ref_frames + (size_t)k * npx, opt.pixels, PW, PH, 1));
        ViewLayerCompTelemetry tk = view_layer_comp_telemetry(opt.view);
        CHECK(tk.scroll_window_layers == 1);
        CHECK(tk.scroll_window_strips == 1);
        CHECK(tk.surface_renders == 0);
    }

    harness_destroy(&opt);
    free(ref_frames);
}

/* 3) Long multi-span syntax-highlighted <pre> parity (GitHub code view pattern). */
static void test_multispan_code_pre_parity(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;background:#0d1117;color:#c9d1d9;font:13px/1.5 Test,monospace}"
        "pre{margin:0;padding:12px 16px}"
        ".kw{color:#ff7b72}.fn{color:#d2a8ff}.ty{color:#79c0ff}.cm{color:#8b949e}"
        "</style><pre id=code></pre>";
    const char *fill_js =
        "let s='';for(let i=0;i<500;i++)"
        "s+='<span class=cm>'+String(i+1).padStart(4,' ')+'</span> '"
        "+'<span class=kw>static</span> <span class=ty>int</span> '"
        "+'<span class=fn>fn_'+i+'</span>(int x) { return x + '+i+'; }\\n';"
        "document.getElementById('code').innerHTML=s;";
    const char *steps[4] = {
        NULL,
        "window.scrollTo(0, 60);",
        "window.scrollTo(0, 120);",
        "window.scrollTo(0, 4000);"
    };

    const uint32_t W = 640, H = 360;
    size_t npx = (size_t)W * H;
    uint32_t *ref_frames = calloc(npx * 4u, sizeof(uint32_t));
    CHECK(ref_frames != NULL);

    Harness ref;
    harness_init(&ref, app, backend, W, H, 1.0, 0, 64u * 1024u * 1024u, html);
    eval_js(ref.js, fill_js);
    for (unsigned k = 0; k < 4; ++k) {
        if (steps[k]) eval_js(ref.js, steps[k]);
        harness_render(&ref, true);
        memcpy(ref_frames + (size_t)k * npx, ref.pixels, npx * 4u);
    }
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, W, H, 1.0, ASTER_VIEW_CACHE_AUTO, 64u * 1024u * 1024u, html);
    eval_js(opt.js, fill_js);
    for (unsigned k = 0; k < 4; ++k) {
        if (steps[k]) eval_js(opt.js, steps[k]);
        harness_render(&opt, k == 0);
        CHECK(pixels_close(ref_frames + (size_t)k * npx, opt.pixels, W, H, 1));
    }
    /* Step 2 should have used strip-shift (delta = 60px < 360px). */
    eval_js(opt.js, "window.scrollTo(0, 4040);");
    harness_render(&opt, false);
    ViewLayerCompTelemetry ts = view_layer_comp_telemetry(opt.view);
    CHECK(ts.scroll_window_layers == 1);
    CHECK(ts.scroll_window_strips == 1);

    harness_destroy(&opt);
    free(ref_frames);
}

/* 4) Interactive scroll + paint-only class toggle + 160-frame memory stability. */
static void test_interactive_scroll_memory_stability(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "*{box-sizing:border-box}"
        "body{margin:0;background:#0d1117;color:#c9d1d9;font:14px/1.4 Test,sans-serif}"
        ".hdr{position:fixed;top:0;left:0;right:0;height:44px;background:#161b22;z-index:50;padding:12px 16px}"
        ".wrap{padding-top:48px}"
        ".row{height:38px;padding:8px 14px;border-bottom:1px solid #21262d;border-left:3px solid transparent;background:#0d1117}"
        ".row.active{background:#1f2a3c;border-left-color:#58a6ff}"
        "</style>"
        "<div class=hdr>Live <span id=counter>0</span></div>"
        "<div class=wrap id=wrap></div>";
    const char *fill_js =
        "let s='';for(let i=0;i<300;i++)s+='<div class=row id=r'+i+'>Row #'+i+' interactive scroll stability</div>';"
        "document.getElementById('wrap').innerHTML=s;";

    const uint32_t W = 640, H = 360;
    Harness opt;
    harness_init(&opt, app, backend, W, H, 1.0, ASTER_VIEW_CACHE_AUTO, 32u * 1024u * 1024u, html);
    eval_js(opt.js, fill_js);
    harness_render(&opt, true);
    uint64_t initial_builds = opt.view->tree_builds;
    size_t live_f80 = 0, live_f160 = 0, live_f240 = 0;

    char js_buf[256];
    for (unsigned f = 1; f <= 240; ++f) {
        unsigned y = (f * 36u) % 8000u;
        unsigned active = f % 300u;
        unsigned prev = (f - 1u) % 300u;
        snprintf(js_buf, sizeof(js_buf),
                 "window.scrollTo(0,%u);"
                 "document.getElementById('counter').textContent='%u';"
                 "document.getElementById('r%u').className='row';"
                 "document.getElementById('r%u').className='row active';",
                 y, f, prev, active);
        eval_js(opt.js, js_buf);
        harness_render(&opt, false);
        if (f == 80) live_f80 = opt.mem.bytes;
        if (f == 160) live_f160 = opt.mem.bytes;
        if (f == 240) live_f240 = opt.mem.bytes;
    }

    /* Zero full layout tree rebuilds across 240 frames of scroll + text + paint-only class toggle! */
    CHECK(opt.view->tree_builds == initial_builds);

    /* Print and verify flat steady-state memory after cache fills (f=160 -> f=240). */
    fprintf(stderr, "  [mem-stability] f80=%zu f160=%zu f240=%zu text_cache=%zu(%u) layer_comp=%zu\n",
            live_f80, live_f160, live_f240, opt.view->text_img_bytes, opt.view->text_img_count,
            view_layer_comp_bytes(&opt.view->compositor));
    size_t steady_growth = live_f240 > live_f160 ? (live_f240 - live_f160) : 0;
    CHECK(steady_growth <= 256u * 1024u);
    CHECK(opt.view->text_img_bytes <= 2u * 1024u * 1024u);
    CHECK(opt.view->text_img_count <= 256u);

    harness_destroy(&opt);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s <app-dir> <cairo|thorvg>\n", argv[0]);
        return 2;
    }
    AsterBackend backend = (!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    test_root_scroll_fixed_header(argv[1], backend);
    test_nested_overflow_hidden_shell_retina(argv[1], backend);
    test_multispan_code_pre_parity(argv[1], backend);
    test_interactive_scroll_memory_stability(argv[1], backend);
    printf("view_long_scroll_test (%s): ALL PASSED\n", argv[2]);
    return 0;
}
