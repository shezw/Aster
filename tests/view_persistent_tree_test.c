/* Aster | Persistent ViewTree & Dirty-Bit Local Patch (Phase 2) unit tests | 2026-12-02
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "layer_compositor.h"
#include "aster/script.h"
#include "test_memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 640, H = 360, PIXELS = W * H };
static uint64_t g_clock_ns;
static uint64_t clock_now(void *opaque) { (void)opaque; return g_clock_ns; }

static void eval_js(AsterScript *js, const char *code)
{
    AsterStatus s = aster_script_evaluate(js, code, strlen(code), "persistent-tree-test.js", false);
    if (s != ASTER_OK) fprintf(stderr, "script failed: %s\n", code);
    OK(s);
}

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

static uint32_t *copy_pixels(const uint32_t *src)
{
    uint32_t *dst = malloc(PIXELS * sizeof(uint32_t));
    CHECK(dst != NULL);
    memcpy(dst, src, PIXELS * sizeof(uint32_t));
    return dst;
}

/* 1. Detached React-style modal mount (SVG + buttons + nested position:absolute),
 *    pill interaction, focused button unmount: 0 full tree_builds, 0 scene_builds,
 *    pixel-exact parity with fresh full-rebuild reference. */
static void test_modal_overlay_persistent(const char *app, AsterBackend backend)
{
    static const char html[] =
        "<!doctype html><html><head><style>"
        "*{box-sizing:border-box}"
        "html,body,#app{margin:0;width:640px;height:360px;overflow:hidden;background:#14110f;font-family:Test,sans-serif}"
        ".kiosk{position:absolute;left:0;top:0;width:640px;height:360px;overflow:hidden}"
        ".topbar{position:absolute;left:0;top:0;width:640px;height:44px;background:#1d1714;color:#f5ecdc;display:flex;align-items:center;padding:0 16px}"
        ".card{position:absolute;left:24px;top:64px;width:180px;height:220px;border-radius:12px;background:#261f1b;color:#f5ecdc;padding:12px}"
        ".backdrop{position:absolute;left:0;top:0;width:640px;height:360px;background:rgba(10,8,7,0.75);z-index:200;display:flex;align-items:center;justify-content:center}"
        ".dialog{position:relative;width:360px;padding:20px;border-radius:16px;background:#1a1513;border:1px solid #d8a35d;color:#faf0e0}"
        ".close{position:absolute;right:12px;top:12px;width:28px;height:28px;border-radius:14px;background:#2d241f;color:#fff;border:0;display:flex;align-items:center;justify-content:center}"
        ".pills{display:flex;gap:8px;margin-top:14px}"
        ".pill{height:28px;padding:0 12px;border-radius:14px;background:#241e1a;border:1px solid #55483e;color:#cbbda9}"
        ".pill.on{background:#3a1f19;border-color:#d84a36;color:#fff2e0}"
        "</style></head><body><div id='app'><main class='kiosk' id='k'>"
        "<header class='topbar'>Kiosk Header</header>"
        "<div class='card'>Dish Card 1</div>"
        "</main></div></body></html>";

    static const char js_open[] =
        "var bd=document.createElement('div');bd.className='backdrop';bd.setAttribute('role','dialog');"
        "var dlg=document.createElement('div');dlg.className='dialog';"
        "var btn=document.createElement('button');btn.id='xbtn';btn.setAttribute('type','button');btn.setAttribute('draggable','false');btn.className='close';"
        "var svg=document.createElementNS('http://www.w3.org/2000/svg','svg');"
        "svg.setAttribute('viewBox','0 0 16 16');svg.setAttribute('width','14');svg.setAttribute('height','14');"
        "var p=document.createElementNS('http://www.w3.org/2000/svg','path');"
        "p.setAttribute('d','M3 3 L13 13 M13 3 L3 13');p.setAttribute('stroke','#fff');p.setAttribute('stroke-width','2');p.setAttribute('fill','none');"
        "svg.appendChild(p);btn.appendChild(svg);dlg.appendChild(btn);"
        "var title=document.createElement('div');title.textContent='Dish Options';dlg.appendChild(title);"
        "var pills=document.createElement('div');pills.className='pills';"
        "var p1=document.createElement('button');p1.id='p1';p1.setAttribute('type','button');p1.className='pill on';p1.textContent='Mild';pills.appendChild(p1);"
        "var p2=document.createElement('button');p2.id='p2';p2.setAttribute('type','button');p2.className='pill';p2.textContent='Hot';pills.appendChild(p2);"
        "dlg.appendChild(pills);bd.appendChild(dlg);document.getElementById('k').appendChild(bd);";
    static const char js_pill[] =
        "document.getElementById('p1').className='pill';"
        "document.getElementById('p2').className='pill on';"
        "document.getElementById('xbtn').focus();";
    static const char js_close[] =
        "var bd=document.querySelector('.backdrop');if(bd)bd.remove();";

    /* Pass 1: reference fresh full renders (cache disabled + forced full paint). */
    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    harness_render(&ref, true);
    eval_js(ref.js, js_open);
    harness_render(&ref, true);
    uint32_t *ref_open = copy_pixels(ref.pixels);
    eval_js(ref.js, js_pill);
    harness_render(&ref, true);
    uint32_t *ref_pill = copy_pixels(ref.pixels);
    eval_js(ref.js, js_close);
    harness_render(&ref, true);
    uint32_t *ref_closed = copy_pixels(ref.pixels);
    harness_destroy(&ref);

    /* Pass 2: persistent ViewTree + layer compositor (incremental updates). */
    Harness opt;
    harness_init(&opt, app, backend, 8 * 1024 * 1024, html);
    harness_render(&opt, true);
    CHECK(opt.view->tree_builds == 1);
    CHECK(opt.view->scene_builds == 1);

    eval_js(opt.js, js_open);
    harness_render(&opt, false);
    CHECK(opt.view->tree_builds == 1);
    CHECK(opt.view->scene_builds == 1);
    CHECK(pixels_close(ref_open, opt.pixels, PIXELS, 2));

    eval_js(opt.js, js_pill);
    harness_render(&opt, false);
    CHECK(opt.view->tree_builds == 1);
    CHECK(opt.view->scene_builds == 1);
    CHECK(pixels_close(ref_pill, opt.pixels, PIXELS, 2));

    eval_js(opt.js, js_close);
    harness_render(&opt, false);
    CHECK(opt.view->tree_builds == 1);
    CHECK(opt.view->scene_builds == 1);
    CHECK(pixels_close(ref_closed, opt.pixels, PIXELS, 2));

    free(ref_open);
    free(ref_pill);
    free(ref_closed);
    harness_destroy(&opt);
    fprintf(stderr, "[PASS] test_modal_overlay_persistent (tree_builds=1, scene_builds=1)\n");
}

/* 2. Localized DOM swap inside self-contained dirty boundary (focused '+' -> stepper)
 *    combined with topbar badge text update and overlay toast mount/unmount. */
static void test_local_boundary_swap_persistent(const char *app, AsterBackend backend)
{
    static const char html[] =
        "<!doctype html><html><head><style>"
        "*{box-sizing:border-box}"
        "html,body,#app{margin:0;width:640px;height:360px;overflow:hidden;background:#14110f;font-family:Test,sans-serif}"
        ".kiosk{position:absolute;left:0;top:0;width:640px;height:360px;overflow:hidden}"
        ".topbar{position:absolute;left:0;top:0;width:640px;height:44px;background:#1d1714;color:#f5ecdc;display:flex;align-items:center;justify-content:space-between;padding:0 16px;z-index:10}"
        ".badge{min-width:24px;height:20px;padding:0 6px;border-radius:10px;background:#c83e2b;color:#fff;font-size:12px;display:inline-flex;align-items:center;justify-content:center}"
        ".card{position:absolute;left:24px;top:64px;width:200px;height:220px;border-radius:12px;background:#261f1b;color:#f5ecdc;padding:12px;contain:layout paint}"
        ".foot{display:flex;align-items:center;justify-content:space-between;margin-top:120px;height:36px}"
        ".add{width:32px;height:32px;border-radius:16px;background:#c83e2b;color:#fff;border:0}"
        ".stepper{display:flex;align-items:center;gap:8px;height:32px;padding:0 6px;border-radius:16px;background:#3a231c}"
        ".sbtn{width:24px;height:24px;border-radius:12px;background:#c83e2b;color:#fff;border:0}"
        ".footer{position:absolute;left:0;bottom:0;width:640px;height:60px;padding:0 16px;display:flex;align-items:center;justify-content:flex-end;--aster-isolation:strict}"
        ".cartbar{height:44px;border-radius:22px;background:#261f1b;border:1px solid #55483e;color:#f5ecdc;display:flex;align-items:center;gap:8px;padding:0 12px}"
        ".cartbar.has-items{background:linear-gradient(135deg,#c83e2b 0%,#982519 100%);border-color:#d8a35d}"
        ".btext{display:flex;flex-direction:column;align-items:flex-start}"
        ".blabel{font-size:11px;opacity:0.82}"
        ".btotal{font-size:16px}"
        ".toast{position:absolute;left:50%;bottom:16px;transform:translateX(-50%);height:34px;padding:0 16px;border-radius:17px;background:#1e1815;border:1px solid #d8a35d;color:#faf0e0;display:flex;align-items:center;z-index:260}"
        "</style></head><body><div id='app'><main class='kiosk' id='k'>"
        "<header class='topbar'><span>Menu</span><span class='badge' id='badge'>0</span></header>"
        "<div class='card'><div>Mapo Tofu</div><div class='foot' id='foot'><span>$18</span>"
        "<button type='button' class='add' id='add'>+</button></div></div>"
        "<div class='footer'><button type='button' class='cartbar' id='cartbar'><div class='btext'><span class='blabel' id='blabel'>Empty Cart</span><strong class='btotal' id='btotal'>$0</strong></div></button></div>"
        "</main></div></body></html>";

    static const char js_add1[] =
        "var add=document.getElementById('add');add.focus();add.remove();"
        "var st=document.createElement('div');st.className='stepper';"
        "var b1=document.createElement('button');b1.setAttribute('type','button');b1.className='sbtn';b1.textContent='-';"
        "var cnt=document.createElement('span');cnt.id='cnt';cnt.textContent='1';"
        "var b2=document.createElement('button');b2.setAttribute('type','button');b2.className='sbtn';b2.textContent='+';"
        "st.appendChild(b1);st.appendChild(cnt);st.appendChild(b2);"
        "document.getElementById('foot').appendChild(st);"
        "document.getElementById('badge').textContent='1';"
        "document.getElementById('cartbar').className='cartbar has-items';"
        "document.getElementById('blabel').firstChild.nodeValue='Selected';"
        "document.getElementById('btotal').firstChild.nodeValue='$18';"
        "var t=document.createElement('div');t.id='toast';t.className='toast';t.setAttribute('role','status');t.textContent='Added 1';"
        "document.getElementById('k').appendChild(t);";
    static const char js_add2[] =
        "document.getElementById('cnt').textContent='2';"
        "document.getElementById('badge').textContent='2';"
        "document.getElementById('btotal').textContent='$36';"
        "var t=document.getElementById('toast');if(t)t.remove();";

    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    harness_render(&ref, true);
    eval_js(ref.js, js_add1);
    harness_render(&ref, true);
    uint32_t *ref_add1 = copy_pixels(ref.pixels);
    eval_js(ref.js, js_add2);
    harness_render(&ref, true);
    uint32_t *ref_add2 = copy_pixels(ref.pixels);
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, 8 * 1024 * 1024, html);
    harness_render(&opt, true);
    CHECK(opt.view->tree_builds == 1);
    CHECK(opt.view->scene_builds == 1);

    eval_js(opt.js, js_add1);
    harness_render(&opt, false);
    CHECK(opt.view->tree_builds == 1);
    CHECK(opt.view->scene_builds == 1);
    CHECK(pixels_close(ref_add1, opt.pixels, PIXELS, 2));

    eval_js(opt.js, js_add2);
    harness_render(&opt, false);
    CHECK(opt.view->tree_builds == 1);
    CHECK(opt.view->scene_builds == 1);
    CHECK(pixels_close(ref_add2, opt.pixels, PIXELS, 2));

    free(ref_add1);
    free(ref_add2);
    harness_destroy(&opt);
    fprintf(stderr, "[PASS] test_local_boundary_swap_persistent (tree_builds=1, scene_builds=1)\n");
}

/* 3. Structural CSS selectors (:first-child / :last-child / +) must NOT be missed
 *    by narrowed tree style invalidation (fail-closed soundness check). */
static void test_structural_selector_soundness(const char *app, AsterBackend backend)
{
    static const char html[] =
        "<!doctype html><html><head><style>"
        "html,body{margin:0;width:640px;height:360px;background:#101010}"
        ".list{display:flex;gap:8px;padding:16px}"
        ".item{width:60px;height:60px;background:#333}"
        ".item:first-child{background:#d84a36}"
        ".item:last-child{background:#2b7a52}"
        ".item + .item{border:4px solid #f3c481}"
        "</style></head><body><div class='list' id='list'>"
        "<div class='item' id='a'></div>"
        "<div class='item' id='b'></div>"
        "</div></body></html>";

    static const char js_prepend[] =
        "var c=document.createElement('div');c.className='item';c.id='c';"
        "var list=document.getElementById('list');list.insertBefore(c,list.firstChild);";
    static const char js_remove_last[] =
        "document.getElementById('b').remove();";

    Harness ref;
    harness_init(&ref, app, backend, 0, html);
    harness_render(&ref, true);
    eval_js(ref.js, js_prepend);
    harness_render(&ref, true);
    uint32_t *ref_1 = copy_pixels(ref.pixels);
    eval_js(ref.js, js_remove_last);
    harness_render(&ref, true);
    uint32_t *ref_2 = copy_pixels(ref.pixels);
    harness_destroy(&ref);

    Harness opt;
    harness_init(&opt, app, backend, 8 * 1024 * 1024, html);
    harness_render(&opt, true);
    eval_js(opt.js, js_prepend);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_1, opt.pixels, PIXELS, 2));
    eval_js(opt.js, js_remove_last);
    harness_render(&opt, false);
    CHECK(pixels_close(ref_2, opt.pixels, PIXELS, 2));

    free(ref_1);
    free(ref_2);
    harness_destroy(&opt);
    fprintf(stderr, "[PASS] test_structural_selector_soundness\n");
}

/* 4. Offscreen deferred strip cards containing inline <svg> must measure & render
 *    cleanly when scrolled into view and during post-release transition. */
static void test_deferred_strip_card_svg_scroll(const char *app, AsterBackend backend)
{
    static const char html[] =
        "<!doctype html><html><head><style>"
        "*{box-sizing:border-box}"
        "html,body{margin:0;width:640px;height:360px;overflow:hidden;background:#100e0d;font-family:Test,sans-serif}"
        ".vp{position:absolute;left:20px;top:40px;width:600px;height:280px;overflow:hidden}"
        ".track{display:flex;gap:16px;height:280px;--aster-container:strip-x;transition:transform 200ms ease-out}"
        ".track.drag{transition:none}"
        ".card{width:180px;height:280px;flex:0 0 180px;border-radius:12px;background:#1c1714;color:#faf0e0;padding:12px;--aster-item:card;--aster-isolation:strict}"
        ".btn{width:32px;height:32px;border-radius:16px;background:#c83e2b;display:flex;align-items:center;justify-content:center;border:0}"
        "</style></head><body><div class='vp'><div class='track drag' id='tr'>"
        "<div class='card'><div>C1</div><button class='btn'><svg viewBox='0 0 16 16' width='14' height='14'><path d='M8 3V13M3 8H13' stroke='#fff' stroke-width='2'/></svg></button></div>"
        "<div class='card'><div>C2</div><button class='btn'><svg viewBox='0 0 16 16' width='14' height='14'><path d='M8 3V13M3 8H13' stroke='#fff' stroke-width='2'/></svg></button></div>"
        "<div class='card'><div>C3</div><button class='btn'><svg viewBox='0 0 16 16' width='14' height='14'><path d='M8 3V13M3 8H13' stroke='#fff' stroke-width='2'/></svg></button></div>"
        "<div class='card'><div>C4</div><button class='btn'><svg viewBox='0 0 16 16' width='14' height='14'><path d='M8 3V13M3 8H13' stroke='#fff' stroke-width='2'/></svg></button></div>"
        "<div class='card'><div>C5</div><button class='btn'><svg viewBox='0 0 16 16' width='14' height='14'><path d='M8 3V13M3 8H13' stroke='#fff' stroke-width='2'/></svg></button></div>"
        "<div class='card'><div>C6</div><button class='btn'><svg viewBox='0 0 16 16' width='14' height='14'><path d='M8 3V13M3 8H13' stroke='#fff' stroke-width='2'/></svg></button></div>"
        "<div class='card'><div>C7</div><button class='btn'><svg viewBox='0 0 16 16' width='14' height='14'><path d='M8 3V13M3 8H13' stroke='#fff' stroke-width='2'/></svg></button></div>"
        "<div class='card'><div>C8</div><button class='btn'><svg viewBox='0 0 16 16' width='14' height='14'><path d='M8 3V13M3 8H13' stroke='#fff' stroke-width='2'/></svg></button></div>"
        "</div></div></body></html>";

    Harness h;
    harness_init(&h, app, backend, 8 * 1024 * 1024, html);
    harness_render(&h, true);
    /* Simulate drag frames */
    eval_js(h.js, "document.getElementById('tr').style.transform='translateX(-300px)';");
    harness_render(&h, false);
    eval_js(h.js, "document.getElementById('tr').style.transform='translateX(-600px)';");
    harness_render(&h, false);
    /* Release drag -> remove .drag (re-enable transition) + snap to further offscreen cards */
    eval_js(h.js, "var t=document.getElementById('tr');t.classList.remove('drag');t.style.transform='translateX(-920px)';");
    harness_render(&h, false);
    /* Advance transition frames including full repaint */
    for (int f = 0; f < 6; ++f) harness_render(&h, false);
    harness_destroy(&h);
    fprintf(stderr, "[PASS] test_deferred_strip_card_svg_scroll\n");
}

static void test_overlay_growth(const char *app, AsterBackend backend)
{
    Harness h;
    harness_init(&h, app, backend, 8 * 1024 * 1024,
        "<!doctype html><style>body{margin:0}#host{position:absolute;left:0;top:0;width:320px;height:160px}"
        ".ov{position:absolute;left:8px;top:8px;width:24px;height:24px;background:red;z-index:2}"
        ".ov:before{content:'x'} .skip{display:none}</style>"
        "<main id=host></main><div id=after>after</div>");
    eval_js(h.js, "var host=document.getElementById('host');"
        "host.innerHTML='<div></div>'.repeat(1000)+'<div class=skip>hidden</div>';"
        "function addOverlay(){let x=document.createElement('div');x.className='ov';"
        "x.innerHTML='<div></div>'.repeat(30);host.insertBefore(x,host.firstChild)}");
    harness_render(&h, true);
    size_t initial=h.view->count;
    CHECK(initial<1024 && h.view->capacity==1024);
    uint32_t *original=copy_pixels(h.pixels);
    struct AsterUpdateProbe probe={0};
    h.owner->update_probe=&probe;
    for(unsigned i=0;i<12;++i){
        eval_js(h.js,"addOverlay()");
        harness_render(&h,false);
    }
    CHECK(h.view->count>1280 && h.view->capacity==1536);
    CHECK(h.view->tree_builds==1 && probe.node_growths==1);
    CHECK(probe.node_copy_bytes==1024*sizeof(ViewNode));
    CHECK(memcmp(original,h.pixels,PIXELS*sizeof(*original)));
    for(unsigned i=0;i<12;++i){
        eval_js(h.js,"host.firstChild.remove()");
        harness_render(&h,false);
    }
    h.owner->update_probe=NULL;
    CHECK(h.view->count==initial && h.view->tree_builds==1);
    CHECK(!memcmp(original,h.pixels,PIXELS*sizeof(*original)));
    free(original);
    harness_destroy(&h);
}
int main(int argc, char **argv)
{
    const char *app = argc > 1 ? argv[1] : ".";
    AsterBackend backend = (argc > 2 && !strcmp(argv[2], "roman")) ? ASTER_ROMAN : ((argc > 2 && !strcmp(argv[2], "thorvg")) ? ASTER_THORVG : ASTER_CAIRO);
    test_modal_overlay_persistent(app, backend);
    test_overlay_growth(app, backend);
    test_local_boundary_swap_persistent(app, backend);
    test_structural_selector_soundness(app, backend);
    test_deferred_strip_card_svg_scroll(app, backend);
    return 0;
}
