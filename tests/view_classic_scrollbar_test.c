/* Aster | A S T E R | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "aster/view.h"
#include "aster/script.h"
#include "aster/input.h"
#include "test_memory.h"
#include "internal.h"
#include "view_internal.h"
#include <math.h>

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
    OK(aster_script_evaluate(js, source, strlen(source), "classic-scrollbar-test.js", false));
}

static void attach_document(State *s, const char *app, AsterBackend backend,
                            uint32_t vp_w, uint32_t vp_h, const char *html,
                            AsterDocument **doc_out, AsterScript **js_out)
{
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

static void open_page(State *s, const char *app, AsterBackend backend,
                      AsterScrollbarMode mode, uint8_t classic_width,
                      const char *html, AsterDocument **doc_out, AsterScript **js_out)
{
    *s = (State){0};
    if (mode == ASTER_SCROLLBAR_OVERLAY && classic_width == 0) {
        /* Exercise the default instance helper directly to verify zero behavior change. */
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
    attach_document(s, app, backend, 320, 240, html, doc_out, js_out);
}

static void close_page(State *s, AsterDocument *doc, AsterScript *js)
{
    AsterMemoryStats stats = aster_memory_stats(s->owner);
    CHECK(stats.peak_bytes <= ASTER_DEFAULT_MEMORY_LIMIT);
    OK(aster_view_destroy(s->view));
    s->view = NULL;
    OK(aster_script_destroy(js));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(s->owner));
    s->owner = NULL;
    CHECK(!s->errors);
    CHECK(!s->memory.bytes && !s->memory.blocks);
}

static AsterStatus post_input(State *s, AsterInput input)
{
    input.timestamp_ns = (s->now += 1000000);
    AsterStatus st = aster_input_post(s->owner, &input);
    return st == ASTER_OK ? aster_pump(s->owner, 256, NULL) : st;
}

static void mouse_click(State *s, float x, float y)
{
    OK(post_input(s, (AsterInput){.type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_MOUSE,
                                  .pointer_id = 1, .x = x, .y = y, .button = -1}));
    OK(post_input(s, (AsterInput){.type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE,
                                  .pointer_id = 1, .x = x, .y = y, .buttons = 1, .button = 0, .pressure = 0.5f}));
    OK(post_input(s, (AsterInput){.type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_MOUSE,
                                  .pointer_id = 1, .x = x, .y = y, .buttons = 0, .button = 0}));
    CHECK(!s->errors);
}

static void mouse_drag(State *s, float x0, float y0, float x1, float y1)
{
    OK(post_input(s, (AsterInput){.type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE,
                                  .pointer_id = 1, .x = x0, .y = y0, .buttons = 1, .button = 0, .pressure = 0.5f}));
    OK(post_input(s, (AsterInput){.type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_MOUSE,
                                  .pointer_id = 1, .x = x1, .y = y1, .buttons = 1, .button = -1, .pressure = 0.5f}));
    OK(post_input(s, (AsterInput){.type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_MOUSE,
                                  .pointer_id = 1, .x = x1, .y = y1, .buttons = 0, .button = 0}));
    CHECK(!s->errors);
}

static bool pixel_near_rgb(uint32_t argb, int r, int g, int b, int tol)
{
    int pr = (int)((argb >> 16) & 255u);
    int pg = (int)((argb >> 8) & 255u);
    int pb = (int)(argb & 255u);
    return abs(pr - r) <= tol && abs(pg - g) <= tol && abs(pb - b) <= tol;
}

static void test_config_and_env(void)
{
    AsterConfig c;
    aster_config_init(&c);
    c.platform = aster_posix_platform();
    CHECK(c.scrollbar_mode == ASTER_SCROLLBAR_OVERLAY);
    CHECK(c.classic_scrollbar_width == 0);

    Aster *bad = NULL;
    c.scrollbar_mode = (AsterScrollbarMode)99;
    CHECK(aster_create(&c, &bad) == ASTER_INVALID && !bad);
    aster_config_init(&c);
    c.platform = aster_posix_platform();
    c.classic_scrollbar_width = 65;
    CHECK(aster_create(&c, &bad) == ASTER_INVALID && !bad);

    const char *prev_mode = getenv("ASTER_SCROLLBAR_MODE");
    const char *prev_width = getenv("ASTER_CLASSIC_SCROLLBAR_WIDTH");
    char saved_mode[64] = {0}, saved_width[64] = {0};
    if (prev_mode) snprintf(saved_mode, sizeof(saved_mode), "%s", prev_mode);
    if (prev_width) snprintf(saved_width, sizeof(saved_width), "%s", prev_width);

    CHECK(setenv("ASTER_SCROLLBAR_MODE", "classic", 1) == 0);
    CHECK(setenv("ASTER_CLASSIC_SCROLLBAR_WIDTH", "17", 1) == 0);
    aster_config_init(&c);
    OK(aster_posix_apply_environment(&c));
    CHECK(c.scrollbar_mode == ASTER_SCROLLBAR_CLASSIC);
    CHECK(c.classic_scrollbar_width == 17);

    CHECK(setenv("ASTER_SCROLLBAR_MODE", "overlay", 1) == 0);
    CHECK(unsetenv("ASTER_CLASSIC_SCROLLBAR_WIDTH") == 0);
    aster_config_init(&c);
    OK(aster_posix_apply_environment(&c));
    CHECK(c.scrollbar_mode == ASTER_SCROLLBAR_OVERLAY);
    CHECK(c.classic_scrollbar_width == 0);

    CHECK(setenv("ASTER_SCROLLBAR_MODE", "invalid", 1) == 0);
    aster_config_init(&c);
    CHECK(aster_posix_apply_environment(&c) == ASTER_INVALID);

    CHECK(setenv("ASTER_SCROLLBAR_MODE", "classic", 1) == 0);
    CHECK(setenv("ASTER_CLASSIC_SCROLLBAR_WIDTH", "0", 1) == 0);
    aster_config_init(&c);
    CHECK(aster_posix_apply_environment(&c) == ASTER_INVALID);

    CHECK(setenv("ASTER_CLASSIC_SCROLLBAR_WIDTH", "65", 1) == 0);
    aster_config_init(&c);
    CHECK(aster_posix_apply_environment(&c) == ASTER_INVALID);

    CHECK(setenv("ASTER_CLASSIC_SCROLLBAR_WIDTH", "15px", 1) == 0);
    aster_config_init(&c);
    CHECK(aster_posix_apply_environment(&c) == ASTER_INVALID);

    if (prev_mode) CHECK(setenv("ASTER_SCROLLBAR_MODE", saved_mode, 1) == 0);
    else CHECK(unsetenv("ASTER_SCROLLBAR_MODE") == 0);
    if (prev_width) CHECK(setenv("ASTER_CLASSIC_SCROLLBAR_WIDTH", saved_width, 1) == 0);
    else CHECK(unsetenv("ASTER_CLASSIC_SCROLLBAR_WIDTH") == 0);
}

static const char LANE_HTML[] =
    "<!doctype html><style>"
    "html,body{margin:0;padding:0;background:#fff}"
    "#lane{width:150px;height:56px;overflow:auto;display:flex;flex-wrap:wrap;align-content:flex-start;background:#fff}"
    "button{box-sizing:border-box;width:72px;height:24px;border:0;margin:0;padding:0;color:transparent;font:12px/24px Test}"
    "#a{background:#16a34a}#b{background:#1d4ed8}"
    "#tail{flex:0 0 100%;height:90px;background:#fef08a}"
    "</style>"
    "<div id=lane><button id=a>A</button><button id=b>B</button><div id=tail></div></div>";

static void test_overlay_default_unchanged(const char *app, AsterBackend backend)
{
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    open_page(&s, app, backend, ASTER_SCROLLBAR_OVERLAY, 0, LANE_HTML, &doc, &js);
    eval(js,
        "var lane=document.getElementById('lane'), a=document.getElementById('a'), b=document.getElementById('b');"
        "var clicks=[]; a.onclick=()=>clicks.push('a'); b.onclick=()=>clicks.push('b');"
        "check(lane.clientWidth===150 && lane.offsetWidth===150, 'overlay clientWidth 150');"
        "check(getComputedStyle(lane).width==='150px', 'overlay computed width 150px');"
        "var ra=a.getBoundingClientRect(), rb=b.getBoundingClientRect();"
        "check(ra.top===0 && rb.top===0 && rb.left===72, 'overlay same row');");
    mouse_click(&s, 108.f, 12.f);
    eval(js, "check(clicks.join(',')==='b', 'overlay click hits B on row 1');");
    close_page(&s, doc, js);
}

static void test_classic_lane_wrap_click_paint(const char *app, AsterBackend backend, uint8_t cfg_width, int expected_bar)
{
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, cfg_width, LANE_HTML, &doc, &js);

    char check_js[1024];
    int n = snprintf(check_js, sizeof(check_js),
        "var lane=document.getElementById('lane'), a=document.getElementById('a'), b=document.getElementById('b');"
        "var clicks=[]; a.onclick=()=>clicks.push('a'); b.onclick=()=>clicks.push('b');"
        "check(lane.clientWidth===%d, 'classic clientWidth');"
        "check(lane.offsetWidth===150 && lane.clientLeft===0, 'classic outer width preserved');"
        "check(getComputedStyle(lane).width==='150px', 'classic content-box computed width 150px');"
        "var ra=a.getBoundingClientRect(), rb=b.getBoundingClientRect();"
        "check(ra.left===0 && ra.top===0, 'button A origin');"
        "check(rb.left===0 && rb.top===24 && (rb.top-ra.top)===24, 'button B wraps down 24px');"
        "check(lane.scrollHeight===138, 'classic scrollHeight 24+24+90');"
        "check(document.documentElement.clientWidth===320, 'viewport stays overlay');",
        150 - expected_bar);
    CHECK(n > 0 && (size_t)n < sizeof(check_js));
    eval(js, check_js);

    /* Render and verify painted pixels match wrapped button B and classic gutter track/thumb. */
    uint32_t *pixels = calloc(320u * 240u, sizeof(*pixels));
    CHECK(pixels);
    AsterDrawTarget target = {pixels, 320, 240, 320};
    AsterPixelRect damage = {0};
    OK(aster_view_render_changes(s.view, target, true, &damage));
    aster_view_presented(s.view);
    CHECK(pixel_near_rgb(pixels[12u * 320u + 20u], 22, 163, 74, 4));    /* A at row 1 */
    CHECK(pixel_near_rgb(pixels[36u * 320u + 20u], 29, 78, 216, 4));    /* B at row 2 */
    CHECK(pixel_near_rgb(pixels[12u * 320u + 108u], 255, 255, 255, 4)); /* Old row-1 B slot is empty */
    int gutter_x = 150 - expected_bar / 2;
    CHECK(!pixel_near_rgb(pixels[10u * 320u + (size_t)gutter_x], 255, 255, 255, 2)); /* Classic thumb/track visible */
    CHECK(!pixel_near_rgb(pixels[50u * 320u + (size_t)gutter_x], 255, 255, 255, 2)); /* Classic track visible at bottom */

    /* Old row-1 coordinate must miss B; new row-2 coordinate must click B. */
    mouse_click(&s, 108.f, 12.f);
    eval(js, "check(clicks.length===0, 'old row-1 coord misses B');");
    mouse_click(&s, 36.f, 36.f);
    eval(js, "check(clicks.join(',')==='b', 'new row-2 coord clicks B'); clicks=[];");

    /* Clicking lower track in the reserved gutter scrolls without clicking buttons. */
    mouse_click(&s, (float)gutter_x, 50.f);
    eval(js, "check(lane.scrollTop>0 && clicks.length===0, 'classic track click scrolls without activating buttons');");
    /* Dragging thumb back to top resets scrollTop to 0. */
    mouse_drag(&s, (float)gutter_x, 30.f, (float)gutter_x, 2.f);
    eval(js, "check(lane.scrollTop===0, 'classic thumb drag to top');");

    /* Hiding track via scrollbar-width: none restores 150px width and single-row layout. */
    eval(js,
        "lane.style.scrollbarWidth='none';"
        "check(lane.clientWidth===150, 'scrollbar-width:none restores clientWidth 150');"
        "var ra2=a.getBoundingClientRect(), rb2=b.getBoundingClientRect();"
        "check(rb2.top===0 && rb2.left===72, 'scrollbar-width:none restores single row');");
    OK(aster_view_render_changes(s.view, target, false, &damage));
    aster_view_presented(s.view);
    CHECK(pixel_near_rgb(pixels[12u * 320u + 108u], 29, 78, 216, 4)); /* B back on row 1 */
    mouse_click(&s, 108.f, 12.f);
    eval(js, "check(clicks.join(',')==='b', 'click hits restored row-1 B');");

    free(pixels);
    close_page(&s, doc, js);
}

static void test_dynamic_growth_shrink_and_narrow(const char *app, AsterBackend backend)
{
    const char html[] =
        "<!doctype html><style>"
        "body{margin:0}"
        "#lane{width:150px;height:56px;overflow:auto;display:flex;flex-wrap:wrap;align-content:flex-start}"
        "button{box-sizing:border-box;width:72px;height:24px;border:0;margin:0;padding:0}"
        "#tail{flex:0 0 100%;height:10px}"
        "#n1{width:10px;height:10px;overflow:scroll}"
        "#n2{width:0px;height:0px;overflow:scroll}"
        "#n3{box-sizing:border-box;width:20px;height:20px;padding:5px;overflow:scroll}"
        "#n4{width:12px;height:40px;overflow:auto;scrollbar-gutter:stable both-edges}"
        "</style>"
        "<div id=lane><button id=a>A</button><button id=b>B</button><div id=tail>hi</div></div>"
        "<div id=n1></div><div id=n2></div><div id=n3></div><div id=n4></div>";
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, 15, html, &doc, &js);
    eval(js,
        "var lane=document.getElementById('lane'), b=document.getElementById('b'), tail=document.getElementById('tail');"
        "check(lane.clientWidth===150 && b.getBoundingClientRect().top===0, 'initial non-overflow 150px');"
        "for (var k=0; k<5; ++k) {"
        "  tail.style.height=(90 + k*10) + 'px';"
        "  tail.textContent='grown-' + k;"
        "  check(lane.clientWidth===135 && lane.offsetWidth===150, 'grown pass ' + k + ' no cumulative shrink');"
        "  check(b.getBoundingClientRect().top===24, 'grown wrap ' + k);"
        "  lane.scrollTop=9999;"
        "  check(lane.scrollTop===lane.scrollHeight - lane.clientHeight && lane.scrollTop>0, 'scroll clamp ' + k);"
        "  tail.style.height='10px';"
        "  tail.textContent='small-' + k;"
        "  check(lane.clientWidth===150 && lane.offsetWidth===150, 'shrunk restore ' + k);"
        "  check(b.getBoundingClientRect().top===0, 'shrunk unwrap ' + k);"
        "  check(lane.scrollTop===0, 'scrollTop clamped back to 0 on shrink ' + k);"
        "}"
        "var n1=document.getElementById('n1'), n2=document.getElementById('n2'), n3=document.getElementById('n3'), n4=document.getElementById('n4');"
        "check(n1.clientWidth===0 && n1.clientHeight===0 && n1.offsetWidth===10 && n1.offsetHeight===10, 'narrow 10px');"
        "check(n2.clientWidth===0 && n2.clientHeight===0 && n2.offsetWidth===0 && n2.offsetHeight===0, 'narrow 0px');"
        "check(n3.clientWidth>=0 && n3.clientHeight>=0 && n3.offsetWidth===20 && n3.offsetHeight===20, 'narrow padded border-box');"
        "check(n4.clientWidth===0 && n4.offsetWidth===12, 'narrow stable both-edges');");
    close_page(&s, doc, js);
}

static void test_rtl_thin_gutter_and_dual_axis(const char *app, AsterBackend backend)
{
    const char rtl_html[] =
        "<!doctype html><style>"
        "body{margin:0}"
        "#rtl{position:absolute;left:0;top:0;width:150px;height:56px;overflow:auto;direction:rtl}"
        "#rtl-btn{display:block;width:60px;height:24px;border:0;margin:0;padding:0}"
        "#rtl-box{width:60px;height:14px}"
        "#rtl-wide{width:220px;height:90px}"
        "#rtl-lane{position:absolute;left:160px;top:0;width:150px;height:56px;overflow:auto;direction:rtl;"
        "  display:flex;flex-wrap:wrap;align-content:flex-start}"
        "#rtl-lane button{box-sizing:border-box;width:72px;height:24px;border:0;margin:0;padding:0}"
        "#rtl-lane .tail{flex:0 0 100%;height:90px}"
        "#thin{position:absolute;left:0;top:70px;width:150px;height:56px;overflow:auto;scrollbar-width:thin}"
        "#thin>div{height:100px}"
        "#stable{position:absolute;left:160px;top:70px;width:150px;height:56px;overflow:auto;scrollbar-gutter:stable}"
        "#both{position:absolute;left:0;top:140px;width:150px;height:56px;overflow:auto;scrollbar-gutter:both-edges stable}"
        "#both-btn{display:block;width:40px;height:24px;border:0;margin:0;padding:0}"
        "#vis{width:150px;height:20px;overflow:visible;scrollbar-gutter:stable}"
        "#clp{width:150px;height:20px;overflow:clip;scrollbar-gutter:stable}"
        "#hid{width:150px;height:20px;overflow:hidden;scrollbar-gutter:stable}"
        "#yx{position:absolute;left:160px;top:140px;width:150px;height:60px;overflow:auto}"
        "#yx>div{width:140px;height:80px}"
        "#xy{position:absolute;left:0;top:205px;width:150px;height:60px;overflow:auto}"
        "#xy>div{width:180px;height:50px}"
        "#auto-h{position:absolute;left:160px;top:205px;width:120px;overflow-x:scroll;overflow-y:auto}"
        "#auto-h>div{width:180px;height:20px}"
        "</style>"
        "<div id=rtl><button id=rtl-btn>R</button><div id=rtl-box></div><div id=rtl-wide></div></div>"
        "<div id=rtl-lane><button id=ra>A</button><button id=rb>B</button><div class=tail></div></div>"
        "<div id=thin><div></div></div>"
        "<div id=stable></div>"
        "<div id=both><button id=both-btn>B</button></div>"
        "<div id=vis></div><div id=clp></div><div id=hid></div>"
        "<div id=yx><div></div></div>"
        "<div id=xy><div></div></div>"
        "<div id=auto-h><div></div></div>";

    /* Baseline overlay RTL geometry & clicks: independent expected coordinates. */
    {
        State s;
        AsterDocument *doc = NULL;
        AsterScript *js = NULL;
        open_page(&s, app, backend, ASTER_SCROLLBAR_OVERLAY, 0, rtl_html, &doc, &js);
        eval(js,
            "var rtl=document.getElementById('rtl'), rtlBtn=document.getElementById('rtl-btn'), rtlBox=document.getElementById('rtl-box');"
            "var ra=document.getElementById('ra'), rb=document.getElementById('rb');"
            "var clicks=[];"
            "rtlBtn.onclick=()=>clicks.push('rtl-btn'); rtlBox.onclick=()=>clicks.push('rtl-box'); rb.onclick=()=>clicks.push('rb');"
            "check(rtl.clientLeft===0 && rtl.clientWidth===150 && rtl.clientHeight===56, 'overlay RTL client metrics');"
            "var rbtn=rtlBtn.getBoundingClientRect(), rbox=rtlBox.getBoundingClientRect();"
            "check(rbtn.left===0 && rbtn.right===60 && rbtn.top===0 && rbtn.bottom===24, 'overlay RTL button [0,0,60,24]');"
            "check(rbox.left===90 && rbox.right===150 && rbox.top===24 && rbox.bottom===38, 'overlay RTL block right-aligned [90,24,150,38]');"
            "var rra=ra.getBoundingClientRect(), rrb=rb.getBoundingClientRect();"
            "check(rra.left===238 && rra.right===310 && rra.top===0, 'overlay RTL flex A right-aligned');"
            "check(rrb.left===166 && rrb.right===238 && rrb.top===0, 'overlay RTL flex B same row');"
            "rtl.scrollLeft=-9999; check(rtl.scrollLeft===-70, 'overlay RTL scrollLeft clamp -70'); rtl.scrollLeft=0;");
        mouse_click(&s, 30.f, 12.f);   /* hits rtl-btn [0..60, 0..24] */
        mouse_click(&s, 120.f, 12.f);  /* misses rtl-btn */
        mouse_click(&s, 120.f, 30.f);  /* hits rtl-box [90..150, 24..38] */
        mouse_click(&s, 200.f, 12.f);  /* hits rb [166..238, 0..24] */
        eval(js, "check(clicks.join(',')==='rtl-btn,rtl-box,rb', 'overlay RTL clicks match exact coordinates');");
        close_page(&s, doc, js);
    }

    /* Classic 15px RTL + thin + scrollbar-gutter + dual-axis. */
    {
        State s;
        AsterDocument *doc = NULL;
        AsterScript *js = NULL;
        open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, 15, rtl_html, &doc, &js);
        eval(js,
            "var rtl=document.getElementById('rtl'), rtlBtn=document.getElementById('rtl-btn'), rtlBox=document.getElementById('rtl-box');"
            "var rtlLane=document.getElementById('rtl-lane'), ra=document.getElementById('ra'), rb=document.getElementById('rb');"
            "var clicks=[];"
            "rtlBtn.onclick=()=>clicks.push('rtl-btn'); rtlBox.onclick=()=>clicks.push('rtl-box');"
            "ra.onclick=()=>clicks.push('ra'); rb.onclick=()=>clicks.push('rb');"
            "check(rtl.clientLeft===15 && rtl.clientWidth===135 && rtl.clientHeight===41, 'RTL classic left vertical + bottom horizontal');"
            "check(rtl.offsetWidth===150 && rtl.offsetHeight===56, 'RTL outer size preserved');"
            "var rbtn=rtlBtn.getBoundingClientRect(), rbox=rtlBox.getBoundingClientRect();"
            "check(rbtn.left===15 && rbtn.right===75 && rbtn.top===0 && rbtn.bottom===24, 'classic RTL button shifts +15 to [15,0,75,24]');"
            "check(rbox.left===90 && rbox.right===150 && rbox.top===24 && rbox.bottom===38, 'classic RTL block stays right-aligned [90,24,150,38]');"
            "check(rtlLane.clientLeft===15 && rtlLane.clientWidth===135, 'classic RTL flex lane clientLeft=15 clientWidth=135');"
            "var rra=ra.getBoundingClientRect(), rrb=rb.getBoundingClientRect();"
            "check(rra.left===238 && rra.right===310 && rra.top===0, 'classic RTL flex A stays right-aligned');"
            "check(rrb.left===238 && rrb.right===310 && rrb.top===24, 'classic RTL flex B wraps down 24px right-aligned');"
            "rtl.scrollLeft=-9999;"
            "check(rtl.scrollLeft===-85 && rtl.scrollLeft===-(rtl.scrollWidth - rtl.clientWidth), 'RTL negative scrollLeft clamp -85');"
            "rtl.scrollLeft=0;"
            "var thin=document.getElementById('thin');"
            "check(thin.clientWidth===142, 'classic thin width 8px (150-8)');"
            "var stable=document.getElementById('stable'), both=document.getElementById('both'), bothBtn=document.getElementById('both-btn');"
            "bothBtn.onclick=()=>clicks.push('both');"
            "check(stable.clientWidth===135 && stable.clientLeft===0, 'stable non-overflow reserves 15px');"
            "check(getComputedStyle(both).scrollbarGutter==='stable both-edges', 'both-edges canonicalized');"
            "check(both.clientWidth===120 && both.clientLeft===15, 'stable both-edges reserves both inline edges');"
            "check(bothBtn.getBoundingClientRect().left===15 && bothBtn.getBoundingClientRect().top===140, 'both-edges shifts child right by 15px');"
            "check(document.getElementById('vis').clientWidth===150, 'visible ignores scrollbar-gutter');"
            "check(document.getElementById('clp').clientWidth===150, 'clip ignores scrollbar-gutter');"
            "check(document.getElementById('hid').clientWidth===135, 'hidden honors scrollbar-gutter:stable');"
            "var yx=document.getElementById('yx'), xy=document.getElementById('xy'), ah=document.getElementById('auto-h');"
            "check(yx.clientWidth===135 && yx.clientHeight===45 && yx.scrollWidth===140 && yx.scrollHeight===80, 'Y triggers X dual-axis');"
            "check(xy.clientWidth===135 && xy.clientHeight===45 && xy.scrollWidth===180 && xy.scrollHeight===50, 'X triggers Y dual-axis');"
            "check(ah.clientHeight===20 && ah.offsetHeight===35 && ah.scrollHeight===20, 'auto-height overflow-x:scroll grows border box without vertical overflow');");

        /* 1) Clicking left vertical scrollbar [0..15, 0..41] scrolls vertically and does not click rtl-btn. */
        mouse_click(&s, 7.f, 34.f);
        eval(js, "check(rtl.scrollTop>0 && clicks.length===0, 'RTL left vertical track scrolls without button click'); rtl.scrollTop=0;");
        /* 2) Clicking left part of bottom horizontal track [15..150, 41..56] scrolls left (negative scrollLeft). */
        mouse_click(&s, 30.f, 48.f);
        eval(js, "check(rtl.scrollLeft<0 && clicks.length===0, 'RTL bottom horizontal track scrolls negative scrollLeft'); rtl.scrollLeft=0;");
        /* 3) Independent expected coordinates for misses and hits in RTL & both-edges. */
        mouse_click(&s, 7.f, 12.f);    /* inside left vertical scrollbar thumb: misses rtl-btn */
        mouse_click(&s, 120.f, 12.f);  /* empty right area of row 1: misses rtl-btn */
        mouse_click(&s, 45.f, 12.f);   /* hits rtl-btn [15..75, 0..24] */
        mouse_click(&s, 120.f, 30.f);  /* hits rtl-box [90..150, 24..38] */
        mouse_click(&s, 200.f, 12.f);  /* old overlay row-1 slot of rb: misses rb in classic mode */
        mouse_click(&s, 270.f, 36.f);  /* hits wrapped rb [238..310, 24..48] */
        mouse_click(&s, 167.f, 45.f);  /* hits rtl-lane left vertical track [160..175, 0..56]: scrolls without button click */
        mouse_click(&s, 7.f, 152.f);   /* inside both-edges left empty gutter [0..15]: misses both-btn */
        mouse_click(&s, 30.f, 152.f);  /* hits both-btn [15..55, 140..164] */
        eval(js,
            "check(rtlLane.scrollTop>0, 'classic RTL flex lane left track scrolled');"
            "check(clicks.join(',')==='rtl-btn,rtl-box,rb,both', 'classic RTL and both-edges hit/miss coordinates exact');");
        close_page(&s, doc, js);
    }
}

static void test_modern_web_patterns_12_22_28(const char *app, AsterBackend backend)
{
    const char html[] =
        "<!doctype html><style>"
        "body{margin:0}"
        "#p12{position:absolute;left:0;top:0;width:210px;height:124px;overflow:auto}"
        "#p12 article{height:172px}#p12 footer{height:33px}"
        "#p22{position:absolute;left:0;top:0;width:220px;height:118px;overflow:auto}"
        "#p22 .sticky{position:sticky;top:0;height:26px;background:#0f766e}"
        "#p22 .body{height:190px}"
        "#p22 .chip{position:absolute;top:75px;right:4px;width:48px;height:20px;background:#f59e0b}"
        "#outer{position:absolute;left:0;top:120px;width:230px;height:118px;overflow:auto}"
        "#inner{width:150px;height:64px;overflow:auto}"
        "#inner .row{height:34px}"
        "#outer .tail{height:180px}"
        "</style>"
        "<div id=p12 style='display:none'><article></article><article></article><footer id=f12></footer></div>"
        "<div id=p22><div id=st22 class=sticky>S</div><div class=body></div><div id=ch22 class=chip>C</div></div>"
        "<div id=outer><div id=inner><div class=row id=r1>1</div><div class=row id=r2>2</div><div class=row id=r3>3</div><div class=row id=r4>4</div></div><div class=tail></div></div>";
    State s;
    AsterDocument *doc = NULL;
    AsterScript *js = NULL;
    open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, 15, html, &doc, &js);

    /* Case 22 (sticky + absolute chip) and Case 28 (nested scroll). */
    eval(js,
        "var p22=document.getElementById('p22'), st22=document.getElementById('st22'), ch22=document.getElementById('ch22');"
        "var outer=document.getElementById('outer'), inner=document.getElementById('inner'), r3=document.getElementById('r3');"
        "var hits=[]; st22.onclick=()=>hits.push('st22'); ch22.onclick=()=>hits.push('ch22'); r3.onclick=()=>hits.push('r3');"
        "check(p22.clientWidth===205 && p22.offsetWidth===220, 'case 22 clientWidth 205');"
        "check(ch22.getBoundingClientRect().right===201, 'case 22 abspos right:4 aligns to inner scrollport edge');"
        "p22.scrollTop=72;"
        "check(st22.getBoundingClientRect().top===0, 'case 22 sticky pinned at top');"
        "check(outer.clientWidth===215 && inner.clientWidth===135, 'case 28 nested classic clientWidths');"
        "inner.scrollTop=68;");
    mouse_click(&s, 20.f, 12.f);   /* sticky header */
    mouse_click(&s, 175.f, 13.f);  /* chip scrolled up to y=75-72=3..23, x=153..201 */
    mouse_click(&s, 40.f, 136.f);  /* inner row 3 scrolled to top of #inner (y=120..154) */
    eval(js, "check(hits.join(',')==='st22,ch22,r3', 'cases 22 & 28 real clicks align');");

    /* Case 12 (article-end). */
    eval(js,
        "p22.style.display='none'; outer.style.display='none';"
        "var p12=document.getElementById('p12'), f12=document.getElementById('f12');"
        "p12.style.display='block'; hits=[]; f12.onclick=()=>hits.push('f12');"
        "check(p12.clientWidth===195 && p12.scrollHeight===377, 'case 12 clientWidth 195 and scrollHeight 377');"
        "p12.scrollTop=9999;"
        "check(p12.scrollTop===253, 'case 12 scrolled to exact bottom');");
    mouse_click(&s, 40.f, 108.f);
    eval(js, "check(hits.join(',')==='f12', 'case 12 footer click aligns');");
    close_page(&s, doc, js);
}

static void build_nested_fixed_html(char *buf, size_t cap, unsigned depth)
{
    size_t pos = 0;
    int w = snprintf(buf + pos, cap - pos,
        "<!doctype html><style>body{margin:0}"
        "div{width:220px;height:100px;overflow:auto}"
        "p{margin:0;width:260px;height:110px}</style>");
    CHECK(w > 0 && (size_t)w < cap - pos);
    pos += (size_t)w;
    for (unsigned i = 0; i < depth; ++i) {
        w = snprintf(buf + pos, cap - pos, "<div class=sc id=d%u>", i);
        CHECK(w > 0 && (size_t)w < cap - pos);
        pos += (size_t)w;
    }
    w = snprintf(buf + pos, cap - pos, "<p class=ov></p>");
    CHECK(w > 0 && (size_t)w < cap - pos);
    pos += (size_t)w;
    for (unsigned i = 0; i < depth; ++i) {
        w = snprintf(buf + pos, cap - pos, "</div><p class=ov></p>");
        CHECK(w > 0 && (size_t)w < cap - pos);
        pos += (size_t)w;
    }
}

static void build_nested_auto_width_html(char *buf, size_t cap, unsigned depth)
{
    size_t pos = 0;
    int w = snprintf(buf + pos, cap - pos,
        "<!doctype html><style>body{margin:0}"
        "#d0{width:320px;height:100px;overflow:auto}"
        ".sc{width:auto;height:100px;overflow:auto}"
        ".ov{margin:0;width:360px;height:110px}</style>");
    CHECK(w > 0 && (size_t)w < cap - pos);
    pos += (size_t)w;
    for (unsigned i = 0; i < depth; ++i) {
        w = snprintf(buf + pos, cap - pos, "<div class=sc id=d%u>", i);
        CHECK(w > 0 && (size_t)w < cap - pos);
        pos += (size_t)w;
    }
    w = snprintf(buf + pos, cap - pos, "<p class=ov></p>");
    CHECK(w > 0 && (size_t)w < cap - pos);
    pos += (size_t)w;
    for (unsigned i = 0; i < depth; ++i) {
        w = snprintf(buf + pos, cap - pos, "</div><p class=ov></p>");
        CHECK(w > 0 && (size_t)w < cap - pos);
        pos += (size_t)w;
    }
}

static void test_nested_reflow_counts(const char *app, AsterBackend backend)
{
    char html[4096];
    static const unsigned depths[] = {4, 8, 12, 16};
    for (size_t di = 0; di < sizeof(depths) / sizeof(depths[0]); ++di) {
        unsigned depth = depths[di];
        build_nested_fixed_html(html, sizeof(html), depth);

        State s_ov, s_cl;
        AsterDocument *d_ov = NULL, *d_cl = NULL;
        AsterScript *j_ov = NULL, *j_cl = NULL;

        open_page(&s_ov, app, backend, ASTER_SCROLLBAR_OVERLAY, 0, html, &d_ov, &j_ov);
        uint64_t ov_boxes = s_ov.view->boxes_laid_out;
        close_page(&s_ov, d_ov, j_ov);

        open_page(&s_cl, app, backend, ASTER_SCROLLBAR_CLASSIC, 15, html, &d_cl, &j_cl);
        uint64_t cl_boxes = s_cl.view->boxes_laid_out;

        /* Fixed-size nested scrollers must scale linearly O(depth), matching overlay count. */
        CHECK(ov_boxes == (uint64_t)(2u * depth + 3u));
        CHECK(cl_boxes == ov_boxes);

        eval(j_cl,
            "var scs=document.querySelectorAll('.sc');"
            "for (var i=0;i<scs.length;++i) {"
            "  check(scs[i].offsetWidth===220 && scs[i].offsetHeight===100, 'nested fixed outer size ' + i);"
            "  check(scs[i].clientWidth===205 && scs[i].clientHeight===85, 'nested fixed classic bars ' + i);"
            "}");

        if (depth == 12) {
            /* Dynamic recovery across all 12 nested levels when overflowing paragraphs are hidden and restored. */
            uint64_t before_shrink = s_cl.view->boxes_laid_out;
            eval(j_cl,
                "var ovs=document.querySelectorAll('.ov');"
                "for (var i=0;i<ovs.length;++i) ovs[i].style.display='none';"
                "var scs=document.querySelectorAll('.sc');"
                "for (var i=0;i<scs.length;++i) {"
                "  check(scs[i].clientWidth===220 && scs[i].clientHeight===100, 'nested shrink restored ' + i);"
                "}");
            uint64_t shrink_delta = s_cl.view->boxes_laid_out - before_shrink;
            CHECK(shrink_delta > 0 && shrink_delta <= (uint64_t)(2u * depth + 3u));

            uint64_t before_grow = s_cl.view->boxes_laid_out;
            eval(j_cl,
                "var ovs=document.querySelectorAll('.ov');"
                "for (var i=0;i<ovs.length;++i) ovs[i].style.display='block';"
                "var scs=document.querySelectorAll('.sc');"
                "for (var i=0;i<scs.length;++i) {"
                "  check(scs[i].clientWidth===205 && scs[i].clientHeight===85, 'nested regrow classic bars ' + i);"
                "}");
            uint64_t grow_delta = s_cl.view->boxes_laid_out - before_grow;
            CHECK(grow_delta > 0 && grow_delta <= ov_boxes);
        }
        close_page(&s_cl, d_cl, j_cl);
    }

    /* Width-dependent nested auto-width scrollers (depth 12): definite-height deferral keeps
     * boxes_laid_out strictly linear O(depth) while cascading widths and recovering cleanly. */
    build_nested_auto_width_html(html, sizeof(html), 12);
    {
        State s;
        AsterDocument *doc = NULL;
        AsterScript *js = NULL;
        open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, 15, html, &doc, &js);
        uint64_t init_boxes = s.view->boxes_laid_out;
        CHECK(init_boxes == 27u);
        eval(js,
            "var scs=document.querySelectorAll('.sc');"
            "for (var i=0;i<scs.length;++i) {"
            "  var expectedOuter = 320 - i * 15;"
            "  var expectedClient = expectedOuter - 15;"
            "  check(scs[i].offsetWidth===expectedOuter, 'nested auto outer width ' + i + '=' + scs[i].offsetWidth);"
            "  check(scs[i].clientWidth===expectedClient && scs[i].clientHeight===85, 'nested auto client ' + i);"
            "}");
        uint64_t before_restore = s.view->boxes_laid_out;
        eval(js,
            "var ovs=document.querySelectorAll('.ov');"
            "for (var i=0;i<ovs.length;++i) ovs[i].style.display='none';"
            "var scs=document.querySelectorAll('.sc');"
            "for (var i=0;i<scs.length;++i) {"
            "  check(scs[i].offsetWidth===320 && scs[i].clientWidth===320 && scs[i].clientHeight===100, 'nested auto restored ' + i);"
            "}");
        uint64_t restore_delta = s.view->boxes_laid_out - before_restore;
        CHECK(restore_delta > 0 && restore_delta <= 40u);
        close_page(&s, doc, js);
    }

    /* Width-dependent nested indefinite-height (max-height) scrollers (depth 12):
     * exact speculative memoization keeps boxes_laid_out polynomial (never 2^n) and recovers cleanly. */
    {
        size_t pos = 0;
        int w = snprintf(html + pos, sizeof(html) - pos,
            "<!doctype html><style>body{margin:0}"
            "#d0{width:320px;max-height:100px;overflow:auto}"
            ".sc{width:auto;max-height:100px;overflow:auto}"
            ".ov{margin:0;width:360px;height:110px}</style>");
        CHECK(w > 0 && (size_t)w < sizeof(html) - pos);
        pos += (size_t)w;
        for (unsigned i = 0; i < 12; ++i) {
            w = snprintf(html + pos, sizeof(html) - pos, "<div class=sc id=d%u>", i);
            CHECK(w > 0 && (size_t)w < sizeof(html) - pos);
            pos += (size_t)w;
        }
        w = snprintf(html + pos, sizeof(html) - pos, "<p class=ov></p>");
        CHECK(w > 0 && (size_t)w < sizeof(html) - pos);
        pos += (size_t)w;
        for (unsigned i = 0; i < 12; ++i) {
            w = snprintf(html + pos, sizeof(html) - pos, "</div><p class=ov></p>");
            CHECK(w > 0 && (size_t)w < sizeof(html) - pos);
            pos += (size_t)w;
        }
        State s;
        AsterDocument *doc = NULL;
        AsterScript *js = NULL;
        open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, 15, html, &doc, &js);
        uint64_t init_boxes = s.view->boxes_laid_out;
        CHECK(init_boxes <= 220u);
        eval(js,
            "var scs=document.querySelectorAll('.sc');"
            "for (var i=0;i<scs.length;++i) {"
            "  var expectedOuter = 320 - i * 15;"
            "  var expectedClient = expectedOuter - 15;"
            "  check(scs[i].offsetWidth===expectedOuter, 'nested max-height outer ' + i + '=' + scs[i].offsetWidth);"
            "  check(scs[i].clientWidth===expectedClient && scs[i].clientHeight===85, 'nested max-height client ' + i);"
            "}");
        uint64_t before_restore = s.view->boxes_laid_out;
        eval(js,
            "var ovs=document.querySelectorAll('.ov');"
            "for (var i=0;i<ovs.length;++i) ovs[i].style.display='none';"
            "var scs=document.querySelectorAll('.sc');"
            "for (var i=0;i<scs.length;++i) {"
            "  check(scs[i].offsetWidth===320 && scs[i].clientWidth===320 && scs[i].clientHeight===0, 'nested max-height restored ' + i);"
            "}");
        uint64_t restore_delta = s.view->boxes_laid_out - before_restore;
        CHECK(restore_delta > 0 && restore_delta <= 40u);
        close_page(&s, doc, js);
    }

    /* Varying initial container widths + width-dependent wrapping children + single-axis triggering dual-axis. */
    {
        const char var_html[] =
            "<!doctype html><style>"
            "body{margin:0}"
            ".wrap{height:60px;overflow:auto;display:flex;flex-wrap:wrap;align-content:flex-start}"
            ".item{box-sizing:border-box;width:60px;height:24px}"
            "#c1{width:190px}"
            "#c2{width:200px}"
            "#c3{width:150px;height:60px;overflow:auto}"
            "#c3>div{width:140px;height:80px}"
            "#c4{width:180px;height:60px;overflow:auto}"
            "#c4>div{width:190px;height:50px}"
            "#c5{width:240px;height:60px;overflow:auto}"
            "#c5>div{width:140px;height:80px}"
            "</style>"
            "<div id=c1 class=wrap><div class=item></div><div class=item></div><div class=item></div><div class=item></div><div class=item></div><div class=item></div></div>"
            "<div id=c2 class=wrap><div class=item></div><div class=item></div><div class=item></div><div class=item></div><div class=item></div><div class=item></div></div>"
            "<div id=c3><div></div></div>"
            "<div id=c4><div></div></div>"
            "<div id=c5><div></div></div>";
        State s;
        AsterDocument *doc = NULL;
        AsterScript *js = NULL;
        open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, 15, var_html, &doc, &js);
        eval(js,
            /* c1: 190px fits 3x60=180 on 2 rows (48px <= 60px) -> no scrollbar!
             * When resized to 170px -> only 2 per row -> 3 rows (72px > 60px) -> vertical scrollbar (clientWidth=155).
             * When resized back to 190px -> restores 190px and 2 rows! */
            "var c1=document.getElementById('c1'), c2=document.getElementById('c2');"
            "check(c1.clientWidth===190 && c1.scrollHeight===60, 'c1 190px fits 2 rows no bar');"
            "c1.style.width='170px';"
            "check(c1.clientWidth===155 && c1.scrollHeight===72, 'c1 shrunk to 170px wraps to 3 rows and reserves bar');"
            "c1.style.width='190px';"
            "check(c1.clientWidth===190 && c1.scrollHeight===60, 'c1 restored to 190px drops bar');"
            /* c2: 200px fits 3x60=180 (2 rows, 48px), adding 2 more items -> 3 rows (72px > 60px) -> vertical bar ->
             * 200-15=185 STILL fits 3x60=180 (3 rows = 72px), whereas narrowing to 190px with 8 items -> 190-15=175 < 180 -> 4 rows (96px)! */
            "c2.innerHTML += '<div class=item></div><div class=item></div>';"
            "check(c2.clientWidth===185 && c2.scrollHeight===72, 'c2 200-15=185 keeps 3 items/row');"
            "c2.style.width='190px';"
            "check(c2.clientWidth===175 && c2.scrollHeight===96, 'c2 190-15=175 wraps to 2 items/row (4 rows)');"
            /* Single-axis triggering dual-axis vs single-axis only: */
            "var c3=document.getElementById('c3'), c4=document.getElementById('c4'), c5=document.getElementById('c5');"
            "check(c3.clientWidth===135 && c3.clientHeight===45, 'c3 Y triggers X dual-axis');"
            "check(c4.clientWidth===165 && c4.clientHeight===45, 'c4 X triggers Y dual-axis');"
            "check(c5.clientWidth===225 && c5.clientHeight===60, 'c5 Y only no bogus X bar');");
        close_page(&s, doc, js);
    }
}

static void test_width_dependent_height_nesting(const char *app, AsterBackend backend, uint8_t bar_w)
{
    /* Case A: width-dependent child height (aspect-ratio: 2/1) inside nested auto scrollers.
     * At 220px inner overflows (24 + 110 = 134 > 130), but once outer reserves bar_w (205/203px),
     * inner height drops to 24 + 102.5/101.5 <= 130 so inner must NOT keep a bogus scrollbar. */
    const char case_a_html[] =
        "<!doctype html><style>"
        "html,body{margin:0;padding:0;background:#fff}"
        "#outer{width:220px;height:100px;overflow-x:hidden;overflow-y:auto;background:#fff}"
        "#inner{height:130px;overflow:auto;background:#fff}"
        "nav{display:flex;flex-wrap:wrap}"
        "button{box-sizing:border-box;width:100px;height:24px;padding:0;margin:0;border:0;color:transparent}"
        "#b1{background:#16a34a}#b2{background:#1d4ed8}"
        "#ar{width:100%;aspect-ratio:2/1;background:#fef08a}"
        "</style>"
        "<div id=outer><div id=inner>"
        "<nav><button id=b1>1</button><button id=b2>2</button></nav>"
        "<div id=ar></div>"
        "</div></div>";
    int expected_w = 220 - (int)bar_w;
    {
        State s;
        AsterDocument *doc = NULL;
        AsterScript *js = NULL;
        open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, bar_w, case_a_html, &doc, &js);
        eval(js,
            "var outer=document.getElementById('outer'), inner=document.getElementById('inner');"
            "var b1=document.getElementById('b1'), b2=document.getElementById('b2');"
            "var clicks=[]; b1.onclick=()=>clicks.push('b1'); b2.onclick=()=>clicks.push('b2');");

        uint32_t *pixels = calloc(320u * 240u, sizeof(*pixels));
        CHECK(pixels);
        AsterDrawTarget target = {pixels, 320, 240, 320};
        AsterPixelRect damage = {0};

        static const char *const modes[] = {"auto", "scroll", "auto"};
        for (size_t step = 0; step < 3; ++step) {
            char js_buf[1024];
            int n = snprintf(js_buf, sizeof(js_buf),
                "clicks=[];"
                "outer.style.overflowY='%s';"
                "check(outer.clientWidth===%d, 'case A step %zu outer clientWidth');"
                "check(inner.clientWidth===%d && inner.offsetWidth===%d, 'case A step %zu inner has no bogus scrollbar');"
                "var r1=b1.getBoundingClientRect(), r2=b2.getBoundingClientRect();"
                "check(r1.left===0 && r1.top===0 && r1.right===100 && r1.bottom===24, 'case A step %zu b1 bounds');"
                "check(r2.left===100 && r2.top===0 && r2.right===200 && r2.bottom===24, 'case A step %zu b2 stays row 1');",
                modes[step], expected_w, step, expected_w, expected_w, step, step, step);
            CHECK(n > 0 && (size_t)n < sizeof(js_buf));
            eval(js, js_buf);

            OK(aster_view_render_changes(s.view, target, step == 0, &damage));
            aster_view_presented(s.view);
            CHECK(pixel_near_rgb(pixels[12u * 320u + 50u], 22, 163, 74, 4));   /* b1 green */
            CHECK(pixel_near_rgb(pixels[12u * 320u + 152u], 29, 78, 216, 4));  /* b2 blue on row 1 */
            CHECK(pixel_near_rgb(pixels[36u * 320u + 50u], 254, 240, 138, 4)); /* #ar yellow below b1 */

            mouse_click(&s, 50.f, 36.f);  /* misses both buttons (on #ar) */
            mouse_click(&s, 152.f, 12.f); /* hits b2 on row 1 */
            eval(js, "check(clicks.join(',')==='b2', 'case A real click (152,12) hits b2');");
        }

        /* Dynamic narrow -> genuine inner wrap + scrollbar -> restore back to 220px single row. */
        {
            int narrow_outer = 210 - (int)bar_w;      /* 195 or 193 (< 200 -> nav wraps to 48px) */
            int narrow_inner = narrow_outer - (int)bar_w; /* 48 + 97.5 > 130 -> inner truly overflows */
            char js_buf[1024];
            int n = snprintf(js_buf, sizeof(js_buf),
                "clicks=[]; outer.style.width='210px';"
                "check(outer.clientWidth===%d && inner.clientWidth===%d, 'case A narrowed inner truly overflows');"
                "check(b2.getBoundingClientRect().left===0 && b2.getBoundingClientRect().top===24, 'case A narrowed b2 wraps');",
                narrow_outer, narrow_inner);
            CHECK(n > 0 && (size_t)n < sizeof(js_buf));
            eval(js, js_buf);
            mouse_click(&s, 152.f, 12.f); /* old row-1 slot misses b2 */
            mouse_click(&s, 50.f, 36.f);  /* hits wrapped b2 */
            eval(js, "check(clicks.join(',')==='b2', 'case A narrowed click hits wrapped b2');");

            n = snprintf(js_buf, sizeof(js_buf),
                "clicks=[]; outer.style.width='220px';"
                "check(outer.clientWidth===%d && inner.clientWidth===%d, 'case A restored drops inner scrollbar');"
                "check(b2.getBoundingClientRect().left===100 && b2.getBoundingClientRect().top===0, 'case A restored b2 row 1');",
                expected_w, expected_w);
            CHECK(n > 0 && (size_t)n < sizeof(js_buf));
            eval(js, js_buf);
            mouse_click(&s, 152.f, 12.f);
            eval(js, "check(clicks.join(',')==='b2', 'case A restored click hits row-1 b2');");
        }

        free(pixels);
        close_page(&s, doc, js);
    }

    /* Case B (simpler padding-top:50% and aspect-ratio:2/1) + indefinite max-height variant + dual-axis auto. */
    {
        const char case_b_html[] =
            "<!doctype html><style>"
            "body{margin:0}"
            "#op{width:220px;height:95px;overflow:auto}"
            "#ip{height:106px;overflow:auto}"
            "#pad{height:0;padding-top:50%}"
            "#oa{width:220px;height:95px;overflow-x:hidden;overflow-y:auto}"
            "#ia{height:106px;overflow:auto}"
            "#rat{width:100%;aspect-ratio:2/1}"
            "#om{width:220px;height:100px;overflow-x:hidden;overflow-y:auto}"
            "#im{max-height:130px;overflow:auto}"
            "#im nav{display:flex;flex-wrap:wrap}"
            "#im button{box-sizing:border-box;width:100px;height:24px;padding:0;margin:0;border:0}"
            "#im .ar{width:100%;aspect-ratio:2/1}"
            "</style>"
            "<div id=op><div id=ip><div id=pad></div></div></div>"
            "<div id=oa><div id=ia><div id=rat></div></div></div>"
            "<div id=om><div id=im><nav><button id=m1>1</button><button id=m2>2</button></nav><div class=ar></div></div></div>";
        State s;
        AsterDocument *doc = NULL;
        AsterScript *js = NULL;
        open_page(&s, app, backend, ASTER_SCROLLBAR_CLASSIC, bar_w, case_b_html, &doc, &js);
        char js_buf[1024];
        int n = snprintf(js_buf, sizeof(js_buf),
            "var op=document.getElementById('op'), ip=document.getElementById('ip');"
            "var oa=document.getElementById('oa'), ia=document.getElementById('ia');"
            "var om=document.getElementById('om'), im=document.getElementById('im'), m2=document.getElementById('m2');"
            "var modes=['auto','scroll','auto'];"
            "for (var k=0;k<modes.length;++k) {"
            "  op.style.overflowY=modes[k]; oa.style.overflowY=modes[k]; om.style.overflowY=modes[k];"
            "  check(op.clientWidth===%d && ip.clientWidth===%d && ip.scrollHeight===106 && ip.clientHeight===106, 'case B pad ' + k);"
            "  check(oa.clientWidth===%d && ia.clientWidth===%d && ia.scrollHeight===106 && ia.clientHeight===106, 'case B ar ' + k);"
            "  check(om.clientWidth===%d && im.clientWidth===%d && m2.getBoundingClientRect().top===190, 'case B max-height ' + k);"
            "}",
            expected_w, expected_w, expected_w, expected_w, expected_w, expected_w);
        CHECK(n > 0 && (size_t)n < sizeof(js_buf));
        eval(js, js_buf);
        close_page(&s, doc, js);
    }
}

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    AsterBackend backend = (!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    test_config_and_env();
    test_overlay_default_unchanged(argv[1], backend);
    test_classic_lane_wrap_click_paint(argv[1], backend, 0, 15);
    test_classic_lane_wrap_click_paint(argv[1], backend, 15, 15);
    test_classic_lane_wrap_click_paint(argv[1], backend, 17, 17);
    test_dynamic_growth_shrink_and_narrow(argv[1], backend);
    test_rtl_thin_gutter_and_dual_axis(argv[1], backend);
    test_modern_web_patterns_12_22_28(argv[1], backend);
    test_nested_reflow_counts(argv[1], backend);
    test_width_dependent_height_nesting(argv[1], backend, 15);
    test_width_dependent_height_nesting(argv[1], backend, 17);
    printf("PASS: classic scrollbars (%s)\n", argv[2]);
    return 0;
}
