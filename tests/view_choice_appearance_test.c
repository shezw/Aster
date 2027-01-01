/* Aster | A S T E R | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "dom_internal.h"
#include <stdlib.h>

enum { WIDTH = 320, HEIGHT = 240, BUDGET_BYTES = 8 * 1024 * 1024 };

typedef struct {
    TestMemory memory;
    Aster *owner;
    AsterDocument *document;
    AsterScript *script;
    AsterView *view;
    size_t errors;
} State;

typedef struct {
    char url[1024];
    unsigned count;
} SubmitTrace;

static void log_message(void *opaque, bool error, const char *message, size_t length)
{
    State *s = opaque;
    if (error) {
        ++s->errors;
        fprintf(stderr, "%.*s\n", (int)length, message);
    }
}

static AsterStatus on_submit(void *opaque, const AsterResourceLoadOptions *request)
{
    SubmitTrace *trace = opaque;
    CHECK(strlen(request->url) < sizeof(trace->url));
    strcpy(trace->url, request->url);
    ++trace->count;
    return ASTER_OK;
}

static void eval(State *s, const char *code)
{
    OK(aster_script_evaluate(s->script, code, strlen(code), "choice-appearance-test.js", false));
    CHECK(!s->errors);
}

static AsterStatus post(State *s, AsterInput input)
{
    AsterStatus status = aster_input_post(s->owner, &input);
    return status == ASTER_OK ? aster_pump(s->owner, 512, NULL) : status;
}

static void move_to(State *s, float x, float y)
{
    OK(post(s, (AsterInput){.type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = x, .y = y}));
    CHECK(!s->errors);
}

static void click_at(State *s, float x, float y)
{
    OK(post(s, (AsterInput){.type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = x, .y = y}));
    OK(post(s, (AsterInput){.type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = x, .y = y, .buttons = 1}));
    OK(post(s, (AsterInput){.type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_MOUSE, .pointer_id = 1, .x = x, .y = y}));
    CHECK(!s->errors);
}

static void key_press(State *s, const char *name)
{
    AsterInput down = {.type = ASTER_KEY_DOWN};
    AsterInput up = {.type = ASTER_KEY_UP};
    snprintf(down.key, sizeof(down.key), "%s", name);
    snprintf(up.key, sizeof(up.key), "%s", name);
    OK(post(s, down));
    OK(post(s, up));
    CHECK(!s->errors);
}

static void render(State *s, uint32_t *pixels)
{
    OK(aster_view_render(s->view, (AsterDrawTarget){pixels, WIDTH, HEIGHT, WIDTH}));
}

static uint32_t rgb_at(const uint32_t *pixels, unsigned x, unsigned y)
{
    return pixels[y * WIDTH + x] & 0x00ffffffu;
}

static unsigned count_deviating(const uint32_t *pixels, unsigned x0, unsigned y0,
                                unsigned w, unsigned h, uint32_t expected)
{
    unsigned bad = 0;
    for (unsigned y = y0; y < y0 + h; ++y) {
        for (unsigned x = x0; x < x0 + w; ++x) {
            if (rgb_at(pixels, x, y) != expected) ++bad;
        }
    }
    return bad;
}

static bool near_rgb(uint32_t actual, uint32_t expected, int tol)
{
    int ar = (int)((actual >> 16) & 255u), ag = (int)((actual >> 8) & 255u), ab = (int)(actual & 255u);
    int er = (int)((expected >> 16) & 255u), eg = (int)((expected >> 8) & 255u), eb = (int)(expected & 255u);
    return abs(ar - er) <= tol && abs(ag - eg) <= tol && abs(ab - eb) <= tol;
}

static unsigned count_near(const uint32_t *pixels, unsigned x0, unsigned y0,
                           unsigned w, unsigned h, uint32_t expected, int tol)
{
    unsigned hits = 0;
    for (unsigned y = y0; y < y0 + h; ++y) {
        for (unsigned x = x0; x < x0 + w; ++x) {
            if (near_rgb(rgb_at(pixels, x, y), expected, tol)) ++hits;
        }
    }
    return hits;
}

static unsigned count_outline_ring(const uint32_t *pixels, unsigned bx, unsigned by,
                                   unsigned bw, unsigned bh, uint32_t bg)
{
    unsigned hits = 0;
    for (unsigned y = by - 2; y < by + bh + 2; ++y) {
        for (unsigned x = bx - 2; x < bx + bw + 2; ++x) {
            if (x >= bx && x < bx + bw && y >= by && y < by + bh) continue;
            if (rgb_at(pixels, x, y) != bg) ++hits;
        }
    }
    return hits;
}

static void create(State *s, AsterBackend backend)
{
    OK(aster_document_create(s->owner, &s->document));
    AsterScriptConfig js = {.context = s, .log = log_message};
#ifdef ASTER_TEST_SANITIZED
    js.stack_limit = 4 * 1024 * 1024;
#endif
    OK(aster_script_create(s->document, &js, &s->script));
    const AsterViewFont fonts[] = {{.path = "NotoSans-Regular.ttf", .family = "Test"}};
    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.width = WIDTH;
    vc.height = HEIGHT;
    vc.backend = backend;
    vc.fonts = fonts;
    vc.font_count = 1;
    OK(aster_view_create(s->document, &vc, &s->view));
    const char html[] =
        "<!doctype html><meta charset=utf-8><style>"
        "html,body{margin:0;padding:0;background:#ffffff;font:12px Test}"
        "input,label{position:absolute;margin:0}"
        ".custom{appearance:none;box-sizing:border-box;width:28px;height:28px;border:2px solid #182026;padding:0;background:#276350;color:#ffffff}"
        ".custom:checked{background:#964262}"
        ".custom:indeterminate{background:#4b5d8c}"
        ".custom:disabled{background:#707880;border-color:#444b52}"
        ".webkit-custom{-webkit-appearance:none}"
        ".restore{appearance:auto}"
        ".minimal{appearance:none;box-sizing:border-box;width:28px;height:28px;border:2px solid #222222;padding:0}"
        "#cb{left:10px;top:10px}#r1{left:50px;top:10px}#r2{left:90px;top:10px}"
        "#minimal{left:130px;top:10px}#minradio{left:170px;top:10px}"
        "#lbl{left:210px;top:10px;width:80px;height:28px}"
        "#ncb{left:10px;top:60px}#nrad{left:40px;top:60px}#ndis{left:70px;top:60px}#nacc{left:100px;top:60px;accent-color:#c63d30}"
        "#dyn{left:130px;top:60px;box-sizing:border-box;width:28px;height:28px;border:2px solid #182026;padding:0;background:#276350;color:#ffffff}"
        "#dyn:checked{background:#964262}"
        "#autosz{left:170px;top:60px}"
        "#fs{position:absolute;left:210px;top:52px;margin:0;padding:0;border:0;width:40px;height:30px}"
        "#fscb{left:4px;top:8px}"
        "#darkwrap{position:absolute;left:0;top:100px;width:320px;height:40px;color-scheme:dark;background:#141716}"
        "#dcb{left:10px;top:10px}#dcb2{left:40px;top:10px}#drad{left:70px;top:10px}"
        "#dcustom{left:110px;top:6px}"
        "#txt{left:10px;top:160px;width:60px;height:24px}"
        "#num{left:80px;top:160px;width:60px;height:24px}"
        "#dt{left:150px;top:160px;width:90px;height:24px}"
        "#rng{left:250px;top:160px;width:60px;height:20px}"
        "</style>"
        "<form id=f action=\"/submit\">"
        "<input id=cb class=custom type=checkbox name=agree value=yes>"
        "<input id=r1 class=custom type=radio name=plan value=a checked>"
        "<input id=r2 class=custom type=radio name=plan value=b>"
        "<input id=minimal class=minimal type=checkbox>"
        "<input id=minradio class=minimal type=radio name=mg>"
        "<label id=lbl for=cb>Toggle</label>"
        "<input id=ncb type=checkbox name=nat value=1>"
        "<input id=nrad type=radio name=ng value=x checked>"
        "<input id=ndis type=checkbox name=off value=1 disabled checked>"
        "<input id=nacc type=checkbox checked>"
        "<input id=dyn type=checkbox checked>"
        "<input id=autosz type=checkbox>"
        "<fieldset id=fs><input id=fscb type=checkbox checked></fieldset>"
        "<div id=darkwrap>"
        "<input id=dcb type=checkbox>"
        "<input id=dcb2 type=checkbox checked>"
        "<input id=drad type=radio name=dg checked>"
        "<input id=dcustom class=custom type=checkbox checked>"
        "</div>"
        "<input id=txt type=text value=abc>"
        "<input id=num type=number value=5>"
        "<input id=dt type=date value=2026-12-16>"
        "<input id=rng type=range value=50>"
        "</form>";
    AsterHTMLParser *p = NULL;
    OK(aster_html_parser_create(s->document, NULL, NULL, &p));
    OK(aster_html_parser_feed(p, html, sizeof(html) - 1, true));
    OK(aster_html_parser_destroy(p));
    eval(s, "function check(ok,msg){if(!ok)throw Error(msg);}const by=id=>document.getElementById(id);");
}

static void destroy(State *s)
{
    OK(aster_view_destroy(s->view));
    OK(aster_script_destroy(s->script));
    OK(aster_document_destroy(s->document));
    s->view = NULL;
    s->script = NULL;
    s->document = NULL;
}

static void run_suite(State *s, AsterBackend backend, uint32_t *pixels)
{
    create(s, backend);
    SubmitTrace trace = {0};
    aster_document_set_navigation_handler(s->document, on_submit, &trace);

    /* 1. Computed style defaults, prefix aliases, and non-choice isolation. */
    eval(s,
         "const cb=by('cb'),r1=by('r1'),r2=by('r2'),ncb=by('ncb'),nrad=by('nrad'),"
         "dyn=by('dyn'),autosz=by('autosz'),minimal=by('minimal'),minradio=by('minradio');"
         "check(getComputedStyle(ncb).appearance==='auto','default checkbox appearance auto');"
         "check(getComputedStyle(ncb).webkitAppearance==='auto','default checkbox webkitAppearance auto');"
         "check(getComputedStyle(ncb).getPropertyValue('-webkit-appearance')==='auto','default checkbox -webkit-appearance');"
         "check(getComputedStyle(nrad).appearance==='auto','default radio appearance auto');"
         "check(getComputedStyle(cb).appearance==='none','custom checkbox appearance none');"
         "check(getComputedStyle(cb).webkitAppearance==='none','custom checkbox webkitAppearance none');"
         "check(getComputedStyle(r1).appearance==='none','custom radio appearance none');"
         "check(getComputedStyle(minimal).backgroundColor==='rgba(0, 0, 0, 0)','minimal checkbox transparent bg');"
         "check(getComputedStyle(minradio).borderTopLeftRadius==='0px','minimal radio zero radius');"
         "check(getComputedStyle(by('num')).appearance==='auto','number keeps appearance auto');"
         "check(ncb.getBoundingClientRect().width===16 && ncb.getBoundingClientRect().height===16,'native 16x16');"
         "check(nrad.getBoundingClientRect().width===16 && nrad.getBoundingClientRect().height===16,'native radio 16x16');"
         "check(cb.getBoundingClientRect().width===28 && cb.getBoundingClientRect().height===28,'custom 28x28');"
         "check(by('txt').getBoundingClientRect().width===68 && by('num').getBoundingClientRect().width===68,'text/number keep UA padding+border');"
         "check(by('dt').getBoundingClientRect().width===98 && by('rng').getBoundingClientRect().width===60,'date/range keep UA sizing');"
         "check(getComputedStyle(by('txt')).paddingLeft==='2px' && getComputedStyle(by('txt')).borderTopWidth==='2px','text UA chrome untouched');");

    /* 2. Initial render: repro custom checkbox & radio center 20x20 = 400 exact pixels. */
    render(s, pixels);
    CHECK(count_deviating(pixels, 14, 14, 20, 20, 0x276350u) == 0);
    CHECK(count_deviating(pixels, 54, 14, 20, 20, 0x964262u) == 0);
    CHECK(count_deviating(pixels, 94, 14, 20, 20, 0x276350u) == 0);
    /* Author 2px border stays intact on all 4 sides. */
    CHECK(rgb_at(pixels, 10, 10) == 0x182026u);
    CHECK(rgb_at(pixels, 50, 10) == 0x182026u);
    /* Minimal appearance:none checkbox & radio have zero native bg/radius/marks even when checked/indeterminate/disabled. */
    CHECK(count_deviating(pixels, 134, 14, 20, 20, 0xffffffu) == 0);
    CHECK(count_deviating(pixels, 174, 14, 20, 20, 0xffffffu) == 0);
    eval(s, "minimal.checked=true;minradio.checked=true;");
    render(s, pixels);
    CHECK(count_deviating(pixels, 134, 14, 20, 20, 0xffffffu) == 0);
    CHECK(count_deviating(pixels, 174, 14, 20, 20, 0xffffffu) == 0);
    eval(s, "minimal.indeterminate=true;");
    render(s, pixels);
    CHECK(count_deviating(pixels, 134, 14, 20, 20, 0xffffffu) == 0);
    eval(s, "minimal.indeterminate=false;minimal.disabled=true;");
    render(s, pixels);
    CHECK(count_deviating(pixels, 134, 14, 20, 20, 0xffffffu) == 0);
    CHECK(rgb_at(pixels, 130, 10) == 0x222222u);
    eval(s, "minimal.disabled=false;minimal.checked=false;minradio.checked=false;");

    /* 3. Click to check, uncheck, and re-check (repro regression check) + accent-color ignored on appearance:none. */
    eval(s, "cb.style.accentColor='#ff2200';r1.style.accentColor='#ff2200';r2.style.accentColor='#ff2200';");
    click_at(s, 24, 24);
    eval(s, "check(cb.checked,'click checks custom checkbox');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 14, 14, 20, 20, 0x964262u) == 0);

    click_at(s, 24, 24);
    eval(s, "check(!cb.checked,'second click unchecks custom checkbox');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 14, 14, 20, 20, 0x276350u) == 0);

    click_at(s, 24, 24);
    eval(s, "check(cb.checked,'third click re-checks custom checkbox');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 14, 14, 20, 20, 0x964262u) == 0);

    /* Indeterminate on appearance:none uses author :indeterminate fill, zero native bar. */
    eval(s, "cb.indeterminate=true;");
    render(s, pixels);
    CHECK(count_deviating(pixels, 14, 14, 20, 20, 0x4b5d8cu) == 0);
    eval(s, "cb.indeterminate=false;");

    /* Click second radio: mutual exclusion + 400/400 pure center on both radios. */
    click_at(s, 104, 24);
    eval(s, "check(!r1.checked && r2.checked,'radio mutual exclusion via mouse');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 54, 14, 20, 20, 0x276350u) == 0);
    CHECK(count_deviating(pixels, 94, 14, 20, 20, 0x964262u) == 0);
    click_at(s, 64, 24);
    eval(s, "check(r1.checked && !r2.checked,'radio re-select via mouse');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 54, 14, 20, 20, 0x964262u) == 0);
    CHECK(count_deviating(pixels, 94, 14, 20, 20, 0x276350u) == 0);

    /* 4. Label activation on appearance:none checkbox. */
    click_at(s, 250, 24);
    eval(s, "check(!cb.checked && document.activeElement===cb,'label toggles and focuses custom checkbox');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 14, 14, 20, 20, 0x276350u) == 0);

    /* 5. Keyboard navigation (Tab -> :focus-visible ring, Space toggle, Arrow radio switch). */
    eval(s, "document.activeElement.blur();");
    move_to(s, 2, 2);
    render(s, pixels);
    CHECK(count_outline_ring(pixels, 10, 10, 28, 28, 0xffffffu) == 0);
    key_press(s, "Tab");
    eval(s, "check(document.activeElement===cb && cb.matches(':focus-visible'),'Tab focuses custom checkbox with focus-visible');");
    render(s, pixels);
    CHECK(count_outline_ring(pixels, 10, 10, 28, 28, 0xffffffu) > 80);
    CHECK(count_deviating(pixels, 14, 14, 20, 20, 0x276350u) == 0);
    key_press(s, " ");
    eval(s, "check(cb.checked,'Space checks custom checkbox');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 14, 14, 20, 20, 0x964262u) == 0);
    key_press(s, "Tab");
    eval(s, "check(document.activeElement===r1 && r1.matches(':focus-visible'),'Tab moves to checked radio');");
    key_press(s, "ArrowRight");
    eval(s, "check(!r1.checked && r2.checked && document.activeElement===r2,'ArrowRight switches custom radio');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 54, 14, 20, 20, 0x276350u) == 0);
    CHECK(count_deviating(pixels, 94, 14, 20, 20, 0x964262u) == 0);
    eval(s, "document.activeElement.blur();");

    /* 6. Form submission preserves checked custom checkbox & radio and skips disabled/unchecked. */
    eval(s, "by('f').requestSubmit();");
    CHECK(trace.count == 1);
    CHECK(strstr(trace.url, "agree=yes") != NULL);
    CHECK(strstr(trace.url, "plan=b") != NULL);
    CHECK(strstr(trace.url, "ng=x") != NULL);
    CHECK(strstr(trace.url, "off=") == NULL);
    CHECK(strstr(trace.url, "nat=") == NULL);

    /* 7. Dynamic CSS cascade: auto -> none -> -webkit-appearance:none -> removeProperty -> class toggle -> revert/initial. */
    render(s, pixels);
    /* The untouched document uses a neutral palette in both color schemes. */
    CHECK(count_near(pixels, 132, 62, 24, 24, 0x1469dfu, 16) > 200);
    CHECK(count_near(pixels, 42, 112, 12, 12, 0x8ab4f8u, 16) > 40);
    eval(s, "document.documentElement.setAttribute('data-aster-theme','celadon');");
    render(s, pixels);
    eval(s, "check(by('txt').getBoundingClientRect().width===86 && by('num').getBoundingClientRect().width===86,'Celadon padding+border');"
            "check(by('dt').getBoundingClientRect().width===116 && by('rng').getBoundingClientRect().width===60,'Celadon date/range');"
            "check(getComputedStyle(by('txt')).paddingLeft==='12px' && getComputedStyle(by('txt')).borderTopWidth==='1px','Celadon chrome');");
    /* #dyn starts native checked at (130, 60) 28x28: has Celadon primary fill and Porcelain checkmark. */
    CHECK(count_near(pixels, 132, 62, 24, 24, 0x2f6973u, 16) > 200);
    CHECK(count_near(pixels, 132, 62, 24, 24, 0xfdfdfcu, 32) > 20);

    /* Inline appearance:none -> pure #964262 center 20x20. */
    eval(s, "dyn.style.appearance='none';check(getComputedStyle(dyn).appearance==='none','inline none');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 134, 64, 20, 20, 0x964262u) == 0);

    /* Remove inline style -> restores UA appearance:auto and native checkmark. */
    eval(s, "dyn.style.removeProperty('appearance');check(getComputedStyle(dyn).appearance==='auto','removeProperty restores auto');");
    render(s, pixels);
    CHECK(count_near(pixels, 132, 62, 24, 24, 0x2f6973u, 16) > 200);
    CHECK(count_near(pixels, 132, 62, 24, 24, 0xfdfdfcu, 32) > 20);

    /* Prefix alias via CSSOM and class. */
    eval(s, "dyn.style.webkitAppearance='none';check(getComputedStyle(dyn).appearance==='none' && getComputedStyle(dyn).webkitAppearance==='none','webkitAppearance none');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 134, 64, 20, 20, 0x964262u) == 0);

    eval(s, "dyn.style.webkitAppearance='';check(getComputedStyle(dyn).appearance==='auto','clear webkitAppearance restores auto');");
    render(s, pixels);
    CHECK(count_near(pixels, 132, 62, 24, 24, 0x2f6973u, 16) > 200);

    eval(s, "dyn.className='webkit-custom';check(getComputedStyle(dyn).appearance==='none','class -webkit-appearance:none');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 134, 64, 20, 20, 0x964262u) == 0);

    eval(s, "dyn.className='webkit-custom restore';check(getComputedStyle(dyn).appearance==='auto','class override restores auto');");
    render(s, pixels);
    CHECK(count_near(pixels, 132, 62, 24, 24, 0x2f6973u, 16) > 200);

    eval(s, "dyn.className='';dyn.style.appearance='initial';check(getComputedStyle(dyn).appearance==='none','appearance:initial -> none');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 134, 64, 20, 20, 0x964262u) == 0);

    eval(s, "dyn.style.appearance='revert';check(getComputedStyle(dyn).appearance==='auto','appearance:revert -> auto');");
    render(s, pixels);
    CHECK(count_near(pixels, 132, 62, 24, 24, 0x2f6973u, 16) > 200);

    /* Unsized checkbox toggles cleanly between 16x16 (native) and 0x0 (appearance:none). */
    eval(s,
         "check(autosz.getBoundingClientRect().width===16 && autosz.getBoundingClientRect().height===16,'autosz native 16x16');"
         "autosz.style.appearance='none';"
         "check(autosz.getBoundingClientRect().width===0 && autosz.getBoundingClientRect().height===0,'autosz none 0x0');"
         "autosz.style.appearance='';"
         "check(autosz.getBoundingClientRect().width===16 && autosz.getBoundingClientRect().height===16,'autosz restored 16x16');");

    /* 8. Existing Light & Dark themes, accent-color, hover, and disabled behavior. */
    render(s, pixels);
    /* Light unchecked #ncb at (10,60) 16x16: #fdfdfc surface, #b0b9b4 border. */
    CHECK(rgb_at(pixels, 18, 68) == 0xfdfdfcu);
    uint32_t border_idle = rgb_at(pixels, 18, 60);
    move_to(s, 18, 68);
    render(s, pixels);
    uint32_t border_hover = rgb_at(pixels, 18, 60);
    CHECK(border_hover != border_idle);
    CHECK(near_rgb(border_hover, 0x2f6973u, 48));
    move_to(s, 2, 2);
    render(s, pixels);
    CHECK(rgb_at(pixels, 18, 60) == border_idle);

    /* Light checked native radio #nrad at (40,60) 16x16: circular (corner is page bg), white dot, Celadon fill. */
    CHECK(rgb_at(pixels, 40, 60) == 0xffffffu);
    CHECK(rgb_at(pixels, 48, 68) == 0xfdfdfcu);
    CHECK(count_near(pixels, 42, 62, 12, 12, 0x2f6973u, 16) > 30);

    /* Native indeterminate #ncb renders Celadon fill + Porcelain horizontal dash, then restores unchecked. */
    eval(s, "ncb.indeterminate=true;");
    render(s, pixels);
    CHECK(count_near(pixels, 12, 62, 12, 12, 0x2f6973u, 16) > 40);
    CHECK(near_rgb(rgb_at(pixels, 18, 68), 0xfdfdfcu, 24));
    CHECK(count_near(pixels, 12, 66, 12, 4, 0xfdfdfcu, 32) >= 8);
    eval(s, "ncb.indeterminate=false;");
    render(s, pixels);
    CHECK(rgb_at(pixels, 18, 68) == 0xfdfdfcu);
    CHECK(rgb_at(pixels, 18, 60) == border_idle);

    /* Native radio :focus-visible ring preserves circular contour (outer corner stays page white). */
    eval(s, "ncb.focus();");
    key_press(s, "Tab");
    eval(s, "check(document.activeElement===nrad && nrad.matches(':focus-visible'),'Tab reaches native radio with focus-visible');");
    render(s, pixels);
    CHECK(count_outline_ring(pixels, 40, 60, 16, 16, 0xffffffu) > 30);
    CHECK(rgb_at(pixels, 38, 58) == 0xffffffu);
    eval(s, "nrad.blur();");

    /* Light native accent-color #nacc at (100,60) 16x16: #c63d30 fill + bright checkmark. */
    CHECK(count_near(pixels, 102, 62, 12, 12, 0xc63d30u, 16) > 40);
    CHECK(count_near(pixels, 102, 62, 12, 12, 0xfdfdfcu, 36) > 8);

    /* Disabled native & custom controls: non-interactive + dynamic disabled repaint (including fieldset). */
    eval(s, "cb.disabled=true;");
    click_at(s, 24, 24);
    eval(s, "check(cb.checked,'disabled custom checkbox ignores click');");
    render(s, pixels);
    CHECK(count_deviating(pixels, 14, 14, 20, 20, 0x707880u) == 0);
    eval(s, "cb.disabled=false;");

    /* Dynamic fieldset.disabled repaints native checkbox #fscb at (214,60). */
    render(s, pixels);
    uint32_t fscb_enabled = rgb_at(pixels, 217, 63);
    eval(s, "by('fs').disabled=true;");
    render(s, pixels);
    uint32_t fscb_disabled = rgb_at(pixels, 217, 63);
    CHECK(fscb_disabled != fscb_enabled);
    eval(s, "by('fs').disabled=false;");
    render(s, pixels);
    CHECK(rgb_at(pixels, 217, 63) == fscb_enabled);

    /* Dark theme (Tenmoku): #dcb unchecked (10,110), #dcb2 checked (40,110), #drad checked (70,110), #dcustom appearance:none (110,106). */
    CHECK(rgb_at(pixels, 18, 118) == 0x1d2220u);
    CHECK(count_near(pixels, 42, 112, 12, 12, 0x6eb0bcu, 16) > 40);
    CHECK(count_near(pixels, 42, 112, 12, 12, 0x141716u, 36) > 8);
    CHECK(rgb_at(pixels, 78, 118) == 0x141716u);
    CHECK(count_near(pixels, 72, 112, 12, 12, 0x6eb0bcu, 16) > 30);
    CHECK(count_deviating(pixels, 114, 110, 20, 20, 0x964262u) == 0);

    /* Non-choice range control still renders track/thumb pixels. */
    CHECK(count_deviating(pixels, 250, 160, 60, 20, 0xffffffu) > 80);

    eval(s, "document.documentElement.removeAttribute('data-aster-theme');");
    render(s, pixels);
    CHECK(count_near(pixels, 42, 62, 12, 12, 0x1469dfu, 16) > 30);
    CHECK(count_near(pixels, 42, 112, 12, 12, 0x8ab4f8u, 16) > 40);
    CHECK(count_deviating(pixels, 114, 110, 20, 20, 0x964262u) == 0);

    /* Verify 8 MiB budget. */
    AsterMemoryStats stats = aster_memory_stats(s->owner);
    CHECK(stats.limit_bytes == (size_t)BUDGET_BYTES);
    CHECK(stats.peak_bytes <= (size_t)BUDGET_BYTES);
    printf("PASS: choice appearance (%s) peak=%zu / %u bytes\n",
           backend == ASTER_ROMAN ? "roman" : (backend == ASTER_THORVG ? "thorvg" : "cairo"), stats.peak_bytes, (unsigned)BUDGET_BYTES);
    destroy(s);
}

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    State s = {0};
    s.owner = test_instance(&s.memory);
    OK(aster_mount(s.owner, argv[1]));
    AsterBackend backend = !strcmp(argv[2], "roman") ? ASTER_ROMAN : (!strcmp(argv[2], "thorvg") ? ASTER_THORVG : ASTER_CAIRO);
    uint32_t *pixels = calloc(WIDTH * HEIGHT, sizeof(*pixels));
    CHECK(pixels);
    size_t baseline = aster_memory_stats(s.owner).live_bytes;
    run_suite(&s, backend, pixels);
    CHECK(aster_memory_stats(s.owner).live_bytes == baseline);
    OK(aster_destroy(s.owner));
    CHECK(!s.memory.bytes && !s.memory.blocks);
    free(pixels);
    return 0;
}
