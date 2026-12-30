/* Aster | A S T E R | Spatial Focus (D-Pad / Rotary / Hardware Keys) tests | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include <string.h>

static void log_message(void *ctx, bool error, const char *msg, size_t len)
{
    if (error) {
        ++*(size_t *)ctx;
        fprintf(stderr, "JS ERROR: %.*s\n", (int)len, msg);
    }
}

static void eval_js(AsterScript *s, const char *src)
{ OK(aster_script_evaluate(s, src, strlen(src), "spatial-focus-test.js", false)); }

static void press_key(Aster *a, const char *key)
{
    AsterInput down = {.type = ASTER_KEY_DOWN, .button = -1};
    snprintf(down.key, sizeof(down.key), "%s", key);
    snprintf(down.code, sizeof(down.code), "%s", key);
    OK(aster_input_post(a, &down));
    AsterInput up = down;
    up.type = ASTER_KEY_UP;
    OK(aster_input_post(a, &up));
    OK(aster_pump(a, 64, NULL));
}

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    TestMemory mem = {0};
    Aster *a = test_instance(&mem);
    OK(aster_mount(a, argv[1]));
    AsterBackend backend = (!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));

    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));
    size_t js_errors = 0;
    AsterScriptConfig scfg = {.log = log_message, .context = &js_errors, .stack_limit = 4 * 1024 * 1024};
    AsterScript *script = NULL;
    OK(aster_script_create(doc, &scfg, &script));

    AsterViewFont font = {.path = "NotoSans-Regular.ttf", .family = "Test"};
    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.backend = backend;
    vc.width = 480;
    vc.height = 320;
    vc.fonts = &font;
    vc.font_count = 1;
    vc.navigation_mode = ASTER_NAV_SPATIAL;
    AsterView *view = NULL;
    OK(aster_view_create(doc, &vc, &view));
    CHECK(aster_view_navigation_mode(view) == ASTER_NAV_SPATIAL);

    const char html[] =
        "<!doctype html><style>"
        "body{margin:10px;font-family:Test}"
        ".grid{display:grid;grid-template-columns:120px 120px 120px;gap:12px}"
        "button{height:36px}"
        "#list{height:90px;overflow:auto;margin-top:12px;border:1px solid #999}"
        "#list button{display:block;width:200px;height:36px;margin:8px 0}"
        "</style>"
        "<div class=grid>"
        "  <button id=b00>00</button>"
        "  <button id=b01>01</button>"
        "  <button id=b02>02</button>"
        "  <button id=b10>10</button>"
        "  <button id=b11>11</button>"
        "  <button id=b12>12</button>"
        "</div>"
        "<input id=txt type=text value='abcd' style='display:block;width:200px;height:28px;margin-top:10px'>"
        "<input id=rng type=range min=0 max=10 value=5 style='display:block;width:200px;height:24px;margin-top:8px'>"
        "<input id=chk type=checkbox style='display:block;margin-top:8px'>"
        "<div id=list>"
        "  <button id=s0>S0</button><button id=s1>S1</button><button id=s2>S2</button><button id=s3>S3</button>"
        "</div>"
        "<dialog id=dlg><button id=d0>D0</button><button id=d1>D1</button></dialog>";
    AsterHTMLParser *p = NULL;
    OK(aster_html_parser_create(doc, NULL, NULL, &p));
    OK(aster_html_parser_feed(p, html, sizeof(html) - 1, true));
    OK(aster_html_parser_destroy(p));
    OK(aster_view_update(view));

    /* 1. Initial ArrowDown focuses first visible element (b00) with :focus-visible. */
    press_key(a, "ArrowDown");
    eval_js(script,
        "if(document.activeElement.id!=='b00')throw Error('expected b00, got '+document.activeElement.id);"
        "if(!document.activeElement.matches(':focus-visible'))throw Error('focus-visible not set');");

    /* 2. Full 2D grid navigation: Right -> Down -> Right -> Up -> Left -> Left. */
    press_key(a, "ArrowRight");
    eval_js(script, "if(document.activeElement.id!=='b01')throw Error('expected b01');");
    press_key(a, "ArrowDown");
    eval_js(script, "if(document.activeElement.id!=='b11')throw Error('expected b11');");
    press_key(a, "ArrowRight");
    eval_js(script, "if(document.activeElement.id!=='b12')throw Error('expected b12');");
    press_key(a, "ArrowUp");
    eval_js(script, "if(document.activeElement.id!=='b02')throw Error('expected b02');");
    press_key(a, "ArrowLeft");
    eval_js(script, "if(document.activeElement.id!=='b01')throw Error('expected b01');");

    /* 3. Disabled neighbor is skipped cleanly. */
    eval_js(script, "document.getElementById('b01').disabled=true; document.getElementById('b00').focus();");
    press_key(a, "ArrowRight");
    eval_js(script, "if(document.activeElement.id!=='b02')throw Error('disabled skip failed: '+document.activeElement.id);");
    eval_js(script, "document.getElementById('b01').disabled=false;");

    /* 4. Text input: ArrowLeft/ArrowRight move caret inside input, ArrowDown escapes to range! */
    eval_js(script, "{ const t=document.getElementById('txt'); t.focus(); t.setSelectionRange(2,2); }");
    press_key(a, "ArrowLeft");
    eval_js(script,
        "{ const t=document.getElementById('txt');"
        "if(document.activeElement!==t || t.selectionStart!==1)throw Error('text caret ArrowLeft hijacked'); }");
    press_key(a, "ArrowDown");
    eval_js(script, "if(document.activeElement.id!=='rng')throw Error('vertical escape from text failed: '+document.activeElement.id);");

    /* 5. Range slider keeps ArrowRight to increment value (does not jump away). */
    press_key(a, "ArrowRight");
    eval_js(script,
        "{ const r=document.getElementById('rng');"
        "if(document.activeElement!==r || r.value!=='6')throw Error('range ArrowRight broken: '+r.value); }");

    /* 6. Rotary NavigateNext / NavigatePrevious + Select activation on checkbox & button. */
    press_key(a, "NavigateNext");
    eval_js(script, "if(document.activeElement.id!=='chk')throw Error('rotary next expected chk, got '+document.activeElement.id);");
    press_key(a, "Select");
    eval_js(script, "if(!document.getElementById('chk').checked)throw Error('Select did not toggle checkbox');");
    press_key(a, "NavigatePrevious");
    eval_js(script, "if(document.activeElement.id!=='rng')throw Error('rotary prev expected rng');");

    /* 7. Scroll container auto-reveal when spatially navigating down to off-screen s3. */
    eval_js(script, "document.getElementById('s0').focus();");
    press_key(a, "ArrowDown");
    press_key(a, "ArrowDown");
    press_key(a, "ArrowDown");
    eval_js(script,
        "if(document.activeElement.id!=='s3')throw Error('scroll list expected s3, got '+document.activeElement.id);"
        "if(document.getElementById('list').scrollTop<=0)throw Error('scroll container did not scroll to reveal s3');");

    /* 8. Modal <dialog> traps spatial focus and closes on GoBack. */
    eval_js(script, "window.d1Clicks=0; document.getElementById('d1').onclick=()=>{++window.d1Clicks}; document.getElementById('dlg').showModal();");
    eval_js(script, "if(document.activeElement.id!=='d0')throw Error('modal expected d0, got '+document.activeElement.id);");
    press_key(a, "ArrowRight");
    eval_js(script, "if(document.activeElement.id!=='d1')throw Error('modal right expected d1');");
    press_key(a, "ArrowUp"); /* Must stay trapped inside modal (cannot escape to b00..b12). */
    eval_js(script, "if(document.activeElement.id!=='d1')throw Error('modal escaped trap to '+document.activeElement.id);");
    press_key(a, "Select");
    eval_js(script, "if(window.d1Clicks!==1)throw Error('Select inside modal failed');");
    press_key(a, "GoBack");
    eval_js(script, "if(document.getElementById('dlg').open)throw Error('GoBack did not close modal dialog');");

    /* 9. Default mode disables Arrow hijack while explicit C API aster_view_focus_move() works. */
    aster_view_set_navigation_mode(view, ASTER_NAV_DEFAULT);
    CHECK(aster_view_navigation_mode(view) == ASTER_NAV_DEFAULT);
    eval_js(script, "document.getElementById('b00').focus();");
    press_key(a, "ArrowRight");
    eval_js(script, "if(document.activeElement.id!=='b00')throw Error('default mode should not hijack ArrowRight');");
    bool moved = false;
    OK(aster_view_focus_move(view, ASTER_FOCUS_DIR_RIGHT, &moved));
    CHECK(moved);
    eval_js(script, "if(document.activeElement.id!=='b01')throw Error('explicit aster_view_focus_move failed');");

    CHECK(!js_errors);
    OK(aster_view_destroy(view));
    OK(aster_script_destroy(script));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
    puts("Aster spatial focus (D-Pad / rotary / hardware keys): PASS");
    return 0;
}
