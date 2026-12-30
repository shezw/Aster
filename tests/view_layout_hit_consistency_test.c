/* Aster | Layout & hit-testing consistency regression suite | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "aster/view.h"
#include "aster/script.h"
#include "aster/input.h"
#include "test_memory.h"
#include "internal.h"
#include "view_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    TestMemory memory;
    uint64_t now;
    Aster *owner;
    AsterView *view;
    size_t errors;
} State;

static uint64_t test_now(void *opaque) { return ((State *)opaque)->now; }

static void log_message(void *opaque, bool error, const char *message, size_t length)
{
    State *s = opaque;
    if (error) {
        ++s->errors;
        fprintf(stderr, "JS error: %.*s\n", (int)length, message);
    }
}

static void eval(AsterScript *js, const char *source)
{
    OK(aster_script_evaluate(js, source, strlen(source), "layout-hit-test.js", false));
}

static AsterStatus post_input(State *s, AsterInput input)
{
    input.timestamp_ns = (s->now += 1000000);
    AsterStatus st = aster_input_post(s->owner, &input);
    return st == ASTER_OK ? aster_pump(s->owner, 256, NULL) : st;
}

static void click_at(State *s, float x, float y)
{
    OK(post_input(s, (AsterInput){.type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_MOUSE,
                                  .pointer_id = 1, .x = x, .y = y, .button = -1}));
    OK(post_input(s, (AsterInput){.type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE,
                                  .pointer_id = 1, .x = x, .y = y, .buttons = 1, .button = 0, .pressure = 0.5f}));
    OK(post_input(s, (AsterInput){.type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_MOUSE,
                                  .pointer_id = 1, .x = x, .y = y, .buttons = 0, .button = 0}));
    CHECK(!s->errors);
}

static void open_page(State *s, const char *app, AsterBackend backend,
    AsterScrollbarMode mode, uint8_t classic_width, uint32_t vp_w, uint32_t vp_h,
    const char *html, AsterDocument **doc_out, AsterScript **js_out)
{
    *s = (State){0};
    if (mode == ASTER_SCROLLBAR_OVERLAY && classic_width == 0) {
        s->owner = test_instance(&s->memory);
        s->owner->config.platform.context = s;
        s->owner->config.platform.now_ns = test_now;
    } else {
        AsterConfig config;
        aster_config_init(&config);
        config.platform = aster_posix_platform();
        config.platform.context = s;
        config.platform.allocate = test_allocate;
        config.platform.deallocate = test_free;
        config.platform.now_ns = test_now;
        config.memory_limit = ASTER_DEFAULT_MEMORY_LIMIT; /* Verify 8 MiB budget. */
        config.scrollbar_mode = mode;
        config.classic_scrollbar_width = classic_width;
        OK(aster_create(&config, &s->owner));
    }
    OK(aster_mount(s->owner, app));
    OK(aster_document_create(s->owner, doc_out));
    AsterScriptConfig jsc = {.context = s, .log = log_message};
#ifdef ASTER_TEST_SANITIZED
    jsc.stack_limit = 4 * 1024 * 1024;
#endif
    OK(aster_script_create(*doc_out, &jsc, js_out));
    static const AsterViewFont font = {.path = "NotoSans-Regular.ttf", .family = "Test"};
    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.width = vp_w;
    vc.height = vp_h;
    vc.backend = backend;
    vc.fonts = &font;
    vc.font_count = 1;
    OK(aster_view_create(*doc_out, &vc, &s->view));
    AsterHTMLParser *p = NULL;
    OK(aster_html_parser_create(*doc_out, NULL, NULL, &p));
    OK(aster_html_parser_feed(p, html, strlen(html), true));
    OK(aster_html_parser_destroy(p));
    eval(*js_out, "function check(v, label) { if (!v) throw Error('FAIL: ' + label); }");
    OK(aster_view_update(s->view));
    CHECK(!s->errors);
}

static void close_page(State *s, AsterDocument *doc, AsterScript *js)
{
    AsterMemoryStats stats = aster_memory_stats(s->owner);
    CHECK(stats.peak_bytes <= ASTER_DEFAULT_MEMORY_LIMIT);
    CHECK(!s->errors);
    OK(aster_view_destroy(s->view));
    s->view = NULL;
    OK(aster_script_destroy(js));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(s->owner));
    s->owner = NULL;
    CHECK(!s->memory.bytes && !s->memory.blocks);
}

static uint32_t *render_surface(AsterView *view, uint32_t w, uint32_t h)
{
    uint32_t *pixels = calloc((size_t)w * (size_t)h, sizeof(*pixels));
    CHECK(pixels);
    AsterDrawTarget target = {pixels, w, h, w};
    OK(aster_view_render(view, target));
    return pixels;
}

static bool pixel_near_rgb(uint32_t argb, int r, int g, int b, int tol)
{
    int pr = (int)((argb >> 16) & 0xff);
    int pg = (int)((argb >> 8) & 0xff);
    int pb = (int)(argb & 0xff);
    return abs(pr - r) <= tol && abs(pg - g) <= tol && abs(pb - b) <= tol;
}

static void test_color_math(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "html,body{margin:0;padding:0;background:#fff}"
        "#badge{--label-h:0;--label-s:88;--label-l:45;--lightness-switch:1;--border-alpha:0;"
        "width:100px;height:40px;border:4px solid;"
        "background:hsl(var(--label-h),calc(var(--label-s)*1%),calc(var(--label-l)*1%));"
        "background-clip:padding-box;"
        "color:hsl(0deg,0%,calc(var(--lightness-switch)*100%));"
        "border-color:hsl(var(--label-h),calc(var(--label-s)*1%),calc((var(--label-l) - 25)*1%),var(--border-alpha));}"
        "#rgbmath{color:rgb(calc(100 + 55),min(255,300),clamp(0,-10,255));"
        "background:hsl(calc(60deg * 2),calc(50% + 50%),calc(25% * 2));}"
        "</style><div id='badge'></div><div id='rgbmath'></div>";
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    open_page(&s, app, backend, ASTER_SCROLLBAR_OVERLAY, 0, 200, 120, html, &doc, &js);
    eval(js,
        "var bs = getComputedStyle(document.getElementById('badge'));"
        "check(bs.color === 'rgb(255, 255, 255)', 'primer label white text: ' + bs.color);"
        "check(bs.borderTopColor.indexOf('rgba(') === 0 && bs.borderTopColor.indexOf(', 0)') > 0, 'transparent border: ' + bs.borderTopColor);"
        "var rs = getComputedStyle(document.getElementById('rgbmath'));"
        "check(rs.color === 'rgb(155, 255, 0)', 'rgb calc/min/clamp: ' + rs.color);"
        "check(rs.backgroundColor === 'rgb(0, 255, 0)', 'hsl calc: ' + rs.backgroundColor);");
    uint32_t *px = render_surface(s.view, 200, 120);
    /* Border pixel (1,1) must be white (transparent border over white body), NOT black. */
    CHECK(pixel_near_rgb(px[1 * 200 + 1], 255, 255, 255, 4));
    /* Interior pixel (20,20) must be Primer red (~#d80e0e -> 216,14,14). */
    CHECK(pixel_near_rgb(px[20 * 200 + 20], 216, 14, 14, 8));
    free(px);
    close_page(&s, doc, js);
}

static void test_table_layout_fixed(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "html,body{margin:0;padding:0}"
        "table{table-layout:fixed;width:400px;border-spacing:0}"
        "td{padding:0;border:0;overflow:hidden;white-space:nowrap}"
        "#c0{width:40%}#c2{width:80px}"
        "#t2 td:first-child{width:calc(25% + 20px)}"
        "</style>"
        "<table id='t1'><colgroup><col id='c0'><col><col id='c2'></colgroup>"
        "<tr><td id='a0'>A</td><td id='a1'>B</td><td id='a2'>C</td></tr>"
        "<tr><td>SuperLongUnbreakableTokenThatMustNotExpandFixedColumnOne1234567890</td><td>X</td><td>Y</td></tr>"
        "</table>"
        "<table id='t2'><tr><td id='b0'>One</td><td id='b1'>Two</td></tr></table>";
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    open_page(&s, app, backend, ASTER_SCROLLBAR_OVERLAY, 0, 440, 200, html, &doc, &js);
    eval(js,
        "var t1 = document.getElementById('t1');"
        "check(getComputedStyle(t1).tableLayout === 'fixed', 'computed tableLayout');"
        "var r0 = document.getElementById('a0').getBoundingClientRect();"
        "var r1 = document.getElementById('a1').getBoundingClientRect();"
        "var r2 = document.getElementById('a2').getBoundingClientRect();"
        "check(Math.abs(r0.width - 160) < 1.5, 'col0 40% = 160, got ' + r0.width);"
        "check(Math.abs(r1.width - 160) < 1.5, 'col1 rem = 160, got ' + r1.width);"
        "check(Math.abs(r2.width - 80) < 1.5, 'col2 80px = 80, got ' + r2.width);"
        "check(document.elementFromPoint(80, r0.top + 4) === document.getElementById('a0'), 'hit a0');"
        "check(document.elementFromPoint(240, r1.top + 4) === document.getElementById('a1'), 'hit a1');"
        "check(document.elementFromPoint(360, r2.top + 4) === document.getElementById('a2'), 'hit a2');"
        "var b0 = document.getElementById('b0').getBoundingClientRect();"
        "var b1 = document.getElementById('b1').getBoundingClientRect();"
        "check(Math.abs(b0.width - 120) < 1.5, 'calc(25%+20px)=120, got ' + b0.width);"
        "check(Math.abs(b1.width - 280) < 1.5, 'rem=280, got ' + b1.width);");
    close_page(&s, doc, js);
}

static void test_transform_scroll_overflow(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "html,body{margin:0;padding:0}"
        ".box{width:400px;height:60px;overflow:auto;position:relative}"
        ".inner{width:400px;height:40px}"
        "#s1 .inner{position:relative;left:50%;transform:translateX(-50%)}"
        "#s2 .inner{position:absolute;left:50%;transform:translateX(-50%)}"
        "#s3 .inner{position:static;transform:translateX(100px)}"
        "#s4 .inner{position:relative;left:100px;transform:translateX(100px)}"
        "#s5-wrap{width:200px;height:40px;overflow:auto}"
        "#s5{width:200px;height:40px;contain:paint}"
        "#s5 .wide{width:500px;height:20px}"
        "</style>"
        "<div id='s1' class='box'><div class='inner'></div></div>"
        "<div id='s2' class='box'><div class='inner'></div></div>"
        "<div id='s3' class='box'><div class='inner'></div></div>"
        "<div id='s4' class='box'><div class='inner'></div></div>"
        "<div id='s5-wrap'><div id='s5'><div class='wide'></div></div></div>";
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    /* Run in classic scrollbar mode so phantom horizontal overflow would visibly reserve gutter! */
    open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, 15, 440, 320, html, &doc, &js);
    eval(js,
        "var s1=document.getElementById('s1'), s2=document.getElementById('s2'),"
        "    s3=document.getElementById('s3'), s4=document.getElementById('s4'),"
        "    s5=document.getElementById('s5-wrap');"
        "check(s1.scrollWidth === 400, 'rel centered scrollWidth=400, got ' + s1.scrollWidth);"
        "check(s1.clientHeight === 60, 'rel centered no classic h-bar, clientHeight=' + s1.clientHeight);"
        "check(s2.scrollWidth === 400, 'abs centered scrollWidth=400, got ' + s2.scrollWidth);"
        "check(s2.clientHeight === 60, 'abs centered no classic h-bar, clientHeight=' + s2.clientHeight);"
        "check(s3.scrollWidth === 500, 'static translateX(100)=500, got ' + s3.scrollWidth);"
        "check(s4.scrollWidth === 600, 'rel left:100+tx:100=600, got ' + s4.scrollWidth);"
        "check(s5.scrollWidth === 200 && s5.clientHeight === 40, 'contain:paint stops parent overflow=200, got ' + s5.scrollWidth + '/' + s5.clientHeight);");
    close_page(&s, doc, js);
}

static void test_logical_sizing_and_overlay(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "html,body{margin:0;padding:0}"
        "#a{inline-size:180px;block-size:64px;min-inline-size:120px;max-inline-size:200px;min-block-size:40px;max-block-size:100px}"
        "#b{width:100px;inline-size:160px;height:20px;block-size:50px}"
        "#c{inline-size:160px;width:120px;block-size:50px;height:30px}"
        "#ov{width:100px;height:50px;overflow:overlay}"
        "#ov .tall{height:200px}"
        "</style>"
        "<div id='a'></div><div id='b'></div><div id='c'></div>"
        "<div id='ov'><div class='tall'></div></div>";
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    open_page(&s, app, backend, ASTER_SCROLLBAR_OVERLAY, 0, 320, 240, html, &doc, &js);
    eval(js,
        "var ra=document.getElementById('a').getBoundingClientRect();"
        "var rb=document.getElementById('b').getBoundingClientRect();"
        "var rc=document.getElementById('c').getBoundingClientRect();"
        "check(ra.width===180 && ra.height===64, 'logical sizing: ' + ra.width + 'x' + ra.height);"
        "check(rb.width===160 && rb.height===50, 'logical overrides physical: ' + rb.width + 'x' + rb.height);"
        "check(rc.width===120 && rc.height===30, 'physical overrides logical: ' + rc.width + 'x' + rc.height);"
        "var ov=document.getElementById('ov'), os=getComputedStyle(ov);"
        "check(os.overflowX==='auto' && os.overflowY==='auto', 'overflow:overlay -> auto: ' + os.overflowX + '/' + os.overflowY);"
        "ov.scrollTop = 40;"
        "check(ov.scrollTop === 40, 'overflow:overlay scrolls: ' + ov.scrollTop);");
    close_page(&s, doc, js);
}

static void test_clip_path_and_clip_rect(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "html,body{margin:0;padding:0;background:#fff}"
        "#under{position:absolute;left:0;top:0;width:300px;height:200px;background:#00cc00;border:0}"
        "#ov-inset{position:absolute;left:0;top:0;width:100px;height:100px;background:#cc0000;clip-path:inset(0px 0px 100% round 28px)}"
        "#ov-circle0{position:absolute;left:100px;top:0;width:100px;height:100px;background:#cc0000;clip-path:circle(0px at 100% 100%)}"
        "#ov-rect0{position:absolute;left:200px;top:0;width:100px;height:100px;background:#cc0000;clip:rect(0,0,0,0)}"
        "#ov-circle{position:absolute;left:0;top:100px;width:100px;height:100px;background:#0000cc;clip-path:circle(30px at 50% 50%)}"
        "#ov-poly{position:absolute;left:100px;top:100px;width:100px;height:100px;background:#cc00cc;clip-path:polygon(0 0,100% 0,0 100%)}"
        "#ov-static-wrap{clip-path:inset(0 0 100%)}"
        "#ov-abs-child{position:absolute;left:200px;top:100px;width:100px;height:100px;background:#cc6600}"
        "</style>"
        "<button id='under'></button>"
        "<div id='ov-inset'></div>"
        "<div id='ov-circle0'></div>"
        "<div id='ov-rect0'></div>"
        "<div id='ov-circle'></div>"
        "<div id='ov-poly'></div>"
        "<div id='ov-static-wrap'><div id='ov-abs-child'></div></div>";
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    open_page(&s, app, backend, ASTER_SCROLLBAR_OVERLAY, 0, 320, 220, html, &doc, &js);
    eval(js,
        "var clicks = [];"
        "['under','ov-inset','ov-circle0','ov-rect0','ov-circle','ov-poly','ov-abs-child'].forEach(function(id){"
        "  document.getElementById(id).addEventListener('click', function(){ clicks.push(id); });"
        "});"
        "var under = document.getElementById('under');"
        /* 1. Hidden overlays must NOT block elementFromPoint */
        "check(document.elementFromPoint(50, 50) === under, 'inset(0 0 100%) pass-through');"
        "check(document.elementFromPoint(150, 50) === under, 'circle(0px) pass-through');"
        "check(document.elementFromPoint(250, 50) === under, 'clip:rect(0,0,0,0) pass-through');"
        /* 2. Partial circle: center hits ov-circle, corner passes through to under */
        "check(document.elementFromPoint(50, 150) === document.getElementById('ov-circle'), 'circle center hit');"
        "check(document.elementFromPoint(10, 110) === under, 'circle corner miss');"
        /* 3. Partial polygon (upper-left triangle): (120,120) hits, (180,180) passes through */
        "check(document.elementFromPoint(120, 120) === document.getElementById('ov-poly'), 'poly inside hit');"
        "check(document.elementFromPoint(180, 180) === under, 'poly outside miss');"
        /* 4. Static clip-path ancestor must clip position:absolute descendant too */
        "check(document.elementFromPoint(250, 150) === under, 'static clip-path clips abs child');");

    /* Verify actual painted pixels match hit-test regions on both Cairo and ThorVG */
    uint32_t *px = render_surface(s.view, 320, 220);
    CHECK(pixel_near_rgb(px[50 * 320 + 50], 0, 204, 0, 6));    /* ov-inset hidden -> green */
    CHECK(pixel_near_rgb(px[50 * 320 + 150], 0, 204, 0, 6));   /* ov-circle0 hidden -> green */
    CHECK(pixel_near_rgb(px[50 * 320 + 250], 0, 204, 0, 6));   /* ov-rect0 hidden -> green */
    CHECK(pixel_near_rgb(px[150 * 320 + 50], 0, 0, 204, 6));   /* ov-circle center -> blue */
    CHECK(pixel_near_rgb(px[110 * 320 + 10], 0, 204, 0, 6));   /* ov-circle corner -> green */
    CHECK(pixel_near_rgb(px[120 * 320 + 120], 204, 0, 204, 6));/* ov-poly inside -> magenta */
    CHECK(pixel_near_rgb(px[180 * 320 + 180], 0, 204, 0, 6));  /* ov-poly outside -> green */
    CHECK(pixel_near_rgb(px[150 * 320 + 250], 0, 204, 0, 6));  /* abs child of empty clip-path -> green */
    free(px);

    /* Dispatch real pointer clicks and verify targets */
    click_at(&s, 50, 50);    /* under */
    click_at(&s, 50, 150);   /* ov-circle */
    click_at(&s, 10, 110);   /* under */
    click_at(&s, 120, 120);  /* ov-poly */
    click_at(&s, 250, 150);  /* under */
    eval(js,
        "check(clicks.join(',') === 'under,ov-circle,under,ov-poly,under', 'click sequence: ' + clicks.join(','));");
    close_page(&s, doc, js);
}

static void test_pointer_events_and_classic_scroll_hit(const char *app, AsterBackend backend)
{
    const char *html =
        "<!doctype html><style>"
        "html,body{margin:0;padding:0}"
        "#hdr{position:fixed;left:0;top:0;width:300px;height:40px;pointer-events:none;z-index:10}"
        "#hdr-btn{pointer-events:auto;position:absolute;left:220px;top:5px;width:60px;height:30px;border:0}"
        "#page-btn{position:absolute;left:20px;top:5px;width:80px;height:30px;border:0}"
        "#sc{position:absolute;left:0;top:50px;width:200px;height:120px;overflow-y:scroll;border:0}"
        "#spacer{height:120px}"
        "#sc-btn{display:block;width:100%;height:40px;border:0}"
        "#tail{height:120px}"
        "</style>"
        "<header id='hdr'><button id='hdr-btn'>H</button></header>"
        "<button id='page-btn'>P</button>"
        "<div id='sc'><div id='spacer'></div><button id='sc-btn'>S</button><div id='tail'></div></div>";
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, 15, 320, 220, html, &doc, &js);
    eval(js,
        "var hits = [];"
        "['hdr-btn','page-btn','sc-btn'].forEach(function(id){"
        "  document.getElementById(id).addEventListener('click', function(){ hits.push(id); });"
        "});"
        "check(document.elementFromPoint(50, 20) === document.getElementById('page-btn'), 'pointer-events:none header passes through');"
        "check(document.elementFromPoint(250, 20) === document.getElementById('hdr-btn'), 'pointer-events:auto child hits');"
        "var sc = document.getElementById('sc');"
        "check(sc.clientWidth === 185, 'classic gutter 15px reserves layout space: ' + sc.clientWidth);"
        "sc.scrollTop = 120;"
        "check(sc.scrollTop === 120, 'sc scrolled to 120');"
        "check(document.elementFromPoint(90, 70) === document.getElementById('sc-btn'), 'scrolled button hittable');"
        /* Rightmost 15px (x=192) is the classic scrollbar track, must hit #sc, NOT #sc-btn! */
        "check(document.elementFromPoint(192, 70) === sc, 'classic scrollbar track hits container, not child');");
    click_at(&s, 50, 20);
    click_at(&s, 250, 20);
    click_at(&s, 90, 70);
    eval(js, "check(hits.join(',') === 'page-btn,hdr-btn,sc-btn', 'clicks: ' + hits.join(','));");
    close_page(&s, doc, js);
}

int main(int argc, char **argv)
{
    CHECK(argc >= 3);
    const char *app = argv[1];
    AsterBackend backend = (!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    test_color_math(app, backend);
    test_table_layout_fixed(app, backend);
    test_transform_scroll_overflow(app, backend);
    test_logical_sizing_and_overlay(app, backend);
    test_clip_path_and_clip_rect(app, backend);
    test_pointer_events_and_classic_scroll_hit(app, backend);
    return 0;
}
