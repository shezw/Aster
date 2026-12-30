/* Aster | SPA DOM, events, Shadow DOM, top-layer, focus, contenteditable & controls | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/input.h"
#include "aster/script.h"
#include "aster/view.h"
#include "dom_internal.h"
#include "test_memory.h"

typedef struct {
    TestMemory memory;
    Aster *owner;
    AsterDocument *doc;
    AsterScript *script;
    AsterView *view;
    char clipboard[256];
    size_t clip_writes, errors;
    uint64_t now;
} Harness;

static uint64_t clock_ns(void *context) { return ((Harness *)context)->now; }

static void report_log(void *context, bool error, const char *message, size_t length)
{
    if (error) {
        ++((Harness *)context)->errors;
        fprintf(stderr, "JS ERROR: %.*s\n", (int)length, message);
    }
}

static AsterStatus clip_write(void *context, const char *text, size_t length)
{
    Harness *h = context;
    CHECK(length < sizeof(h->clipboard));
    memcpy(h->clipboard, text, length);
    h->clipboard[length] = '\0';
    ++h->clip_writes;
    return ASTER_OK;
}

static AsterStatus clip_read(void *context, char *buffer, size_t capacity, size_t *length)
{
    Harness *h = context;
    size_t n = strlen(h->clipboard);
    if (n > capacity) return ASTER_LIMIT;
    memcpy(buffer, h->clipboard, n);
    *length = n;
    return ASTER_OK;
}

static void harness_init(Harness *h, const char *app, AsterBackend backend, const char *platform_name,
                         bool disable_text_selection, const char *html)
{
    memset(h, 0, sizeof(*h));
    h->now = UINT64_C(1000000000);
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = h;
    cfg.platform.allocate = test_allocate;
    cfg.platform.deallocate = test_free;
    cfg.platform.now_ns = clock_ns;
    cfg.platform.platform_name = platform_name;
    cfg.platform.clipboard_write_text = clip_write;
    cfg.platform.clipboard_read_text = clip_read;
    cfg.disable_page_text_selection = disable_text_selection;
    OK(aster_create(&cfg, &h->owner));
    OK(aster_mount(h->owner, app));
    OK(aster_document_create(h->owner, &h->doc));
    OK(dom_address_install(h->doc, "https://app.example.test/home", NULL));
    AsterScriptConfig js = {.context = h, .log = report_log};
#ifdef ASTER_TEST_SANITIZED
    js.stack_limit = 4 * 1024 * 1024;
#endif
    OK(aster_script_create(h->doc, &js, &h->script));
    AsterViewFont font = {.path = "NotoSans-Regular.ttf", .family = "Test"};
    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.width = 480;
    vc.height = 360;
    vc.fonts = &font;
    vc.font_count = 1;
    vc.backend = backend;
    OK(aster_view_create(h->doc, &vc, &h->view));
    AsterHTMLParser *p = NULL;
    OK(aster_html_parser_create(h->doc, NULL, NULL, &p));
    OK(aster_html_parser_feed(p, html, strlen(html), true));
    OK(aster_html_parser_destroy(p));
    OK(aster_view_update(h->view));
    OK(aster_pump(h->owner, 256, NULL));
    CHECK(!h->errors);
}

static void harness_destroy(Harness *h)
{
    OK(aster_view_destroy(h->view));
    OK(aster_script_destroy(h->script));
    OK(aster_document_destroy(h->doc));
    aster_close(h->owner);
    OK(aster_destroy(h->owner));
    CHECK(!h->memory.bytes && !h->memory.blocks);
}

static void eval_js(Harness *h, const char *code)
{
    OK(aster_script_evaluate(h->script, code, strlen(code), "spa-dom-test.js", false));
    OK(aster_pump(h->owner, 256, NULL));
    OK(aster_view_update(h->view));
    CHECK(!h->errors);
}

static void post_input(Harness *h, const AsterInput *ev)
{
    OK(aster_input_post(h->owner, ev));
    OK(aster_pump(h->owner, 256, NULL));
    OK(aster_view_update(h->view));
    CHECK(!h->errors);
}

static void click_button_at(Harness *h, float down_x, float down_y, float up_x, float up_y, int32_t button)
{
    uint32_t mask = button == 0 ? 1u : (button == 2 ? 2u : 4u);
    AsterInput down = {
        .type = ASTER_POINTER_DOWN, .timestamp_ns = h->now, .pointer_id = 1,
        .pointer_type = ASTER_POINTER_MOUSE, .button = button, .buttons = mask,
        .x = down_x, .y = down_y, .pressure = 0.5f
    };
    AsterInput up = {
        .type = ASTER_POINTER_UP, .timestamp_ns = h->now + 10000000, .pointer_id = 1,
        .pointer_type = ASTER_POINTER_MOUSE, .button = button, .buttons = 0,
        .x = up_x, .y = up_y, .pressure = 0.0f
    };
    post_input(h, &down);
    h->now += 10000000;
    post_input(h, &up);
}

static void click_at(Harness *h, float x, float y) { click_button_at(h, x, y, x, y, 0); }

static void press_key(Harness *h, const char *key, const char *code, uint32_t mods)
{
    AsterInput kd = {.type = ASTER_KEY_DOWN, .timestamp_ns = h->now, .modifiers = mods};
    snprintf(kd.key, sizeof(kd.key), "%s", key);
    snprintf(kd.code, sizeof(kd.code), "%s", code ? code : "");
    AsterInput ku = {.type = ASTER_KEY_UP, .timestamp_ns = h->now + 5000000, .modifiers = mods};
    snprintf(ku.key, sizeof(ku.key), "%s", key);
    snprintf(ku.code, sizeof(ku.code), "%s", code ? code : "");
    post_input(h, &kd);
    h->now += 5000000;
    post_input(h, &ku);
}

static void type_text(Harness *h, const char *text)
{
    AsterInput ti = {
        .type = ASTER_TEXT_INPUT, .timestamp_ns = h->now,
        .text = text, .text_length = strlen(text)
    };
    post_input(h, &ti);
    h->now += 5000000;
}

/* 1. Shadow DOM clicks/delegatesFocus/controls/forms, top-layer modal unmount recovery,
 *    Escape popover/fullscreen dismiss, JS popoverTargetElement & portal light-dismiss. */
static void test_shadow_and_toplayer(const char *app, AsterBackend backend)
{
    const char html[] =
        "<!doctype html><meta charset=utf-8>"
        "<style>body{margin:0;font-family:Test}*{box-sizing:border-box}"
        "#outside{position:absolute;left:10px;top:10px;width:100px;height:30px}"
        "#host{position:absolute;left:10px;top:50px;width:220px;height:140px}"
        "#popBtn{position:absolute;left:10px;top:210px;width:100px;height:30px}"
        "#pop{position:absolute;left:130px;top:210px;width:120px;height:60px;margin:0;padding:0;border:0}"
        "#nested{position:absolute;left:270px;top:210px;width:100px;height:40px;margin:0;padding:0;border:0}"
        "#svg{position:absolute;left:250px;top:10px;width:60px;height:40px}"
        "</style>"
        "<button id=outside>Out</button>"
        "<div id=host></div>"
        "<button id=popBtn>Pop</button>"
        "<div id=pop popover=auto><button id=sub style='width:80px;height:30px'>Sub</button></div>"
        "<div id=nested popover=auto><span id=nestedHit style='display:block;width:80px;height:30px'>N</span></div>"
        "<svg id=svg viewBox='0 0 60 40'><rect id=srect x=0 y=0 width=60 height=40 tabindex=0></rect></svg>";
    Harness h;
    harness_init(&h, app, backend, "MacIntel", false, html);
    eval_js(&h,
        "globalThis.ok=(v,m)=>{if(!v)throw Error('FAIL:'+m)};"
        "globalThis.log=[];"
        "const outside=document.getElementById('outside');"
        "outside.addEventListener('click',()=>log.push('outside'));"
        "const host=document.getElementById('host');"
        "const sr=host.attachShadow({mode:'open',delegatesFocus:true});"
        "sr.innerHTML=`<style>:host{display:block;position:relative}#pad{position:absolute;left:0;top:0;width:200px;height:20px}"
        "#sb{position:absolute;left:0;top:24px;width:90px;height:24px}"
        "#cb{position:absolute;left:100px;top:24px;width:20px;height:20px}"
        "#fbtn{position:absolute;left:130px;top:24px;width:80px;height:24px}</style>"
        "<div id=pad></div><button id=sb><span id=slbl>SB</span></button>"
        "<input id=cb type=checkbox><form id=sf></form><button id=fbtn form=sf type=submit>Go</button>"
        "<dialog id=sdlg>Modal</dialog>`;"
        "globalThis.sr=sr;"
        "sr.getElementById('sb').addEventListener('click',()=>log.push('sb'));"
        "sr.getElementById('cb').addEventListener('input',()=>log.push('cb-input'));"
        "sr.getElementById('cb').addEventListener('change',()=>log.push('cb-change'));"
        "sr.getElementById('sf').addEventListener('submit',e=>{e.preventDefault();log.push('sf-submit')});"
        "host.focus();"
        "ok(document.activeElement===host,'delegatesFocus host active');"
        "ok(sr.activeElement===sr.getElementById('sb'),'delegatesFocus inner active');"
#if SVG_ENABLE
        "const rect=document.getElementById('srect');"
        "rect.focus();ok(rect.tabIndex===0 && document.activeElement===rect,'SVGElement focus');"
        "rect.blur();ok(document.activeElement!==rect,'SVGElement blur');"
#endif
    );
    /* Click padding inside delegatesFocus shadow root -> focuses #sb */
    click_at(&h, 25, 58);
    eval_js(&h, "ok(sr.activeElement===sr.getElementById('sb'),'click shadow pad delegates focus');");

    /* ShadowRoot.elementFromPoint / elementsFromPoint */
    eval_js(&h,
        "{const r=sr.getElementById('sb').getBoundingClientRect();"
        "const cx=r.left+r.width/2, cy=r.top+r.height/2;"
        "const hit=sr.elementFromPoint(cx,cy);"
        "ok(hit===sr.getElementById('sb')||hit===sr.getElementById('slbl'),'shadow elementFromPoint');"
        "const hits=sr.elementsFromPoint(cx,cy);"
        "ok(Array.isArray(hits)&&hits.some(n=>n===sr.getElementById('sb')),'shadow elementsFromPoint');}"
    );

    /* Pointer jitter across shadow boundary (down on inner #sb, up on #host outside inner #sb) */
    eval_js(&h,
        "{const r=sr.getElementById('sb').getBoundingClientRect();"
        "globalThis.sbX=r.left+r.width/2;globalThis.sbY=r.top+r.height/2;"
        "const cbr=sr.getElementById('cb').getBoundingClientRect();"
        "globalThis.cbX=cbr.left+cbr.width/2;globalThis.cbY=cbr.top+cbr.height/2;"
        "const fbr=sr.getElementById('fbtn').getBoundingClientRect();"
        "globalThis.fbX=fbr.left+fbr.width/2;globalThis.fbY=fbr.top+fbr.height/2;"
        "globalThis.hostClicks=0;host.addEventListener('click',()=>++hostClicks);}"
    );
    /* Click #sb directly, then click #cb and #fbtn */
    click_at(&h, 30, 84); /* host top:50 + #sb top:24 = 74..98 */
    eval_js(&h, "ok(log.includes('sb'),'click inside shadow button');");

    /* Click down inside #slbl, release on #pad -> common ancestor crosses shadow boundary */
    click_button_at(&h, 25, 84, 25, 58, 0);
    eval_js(&h, "ok(hostClicks>=1,'cross-shadow-boundary click fires on common ancestor');");

    /* Click checkbox inside shadow root -> checked toggles + input & change fire */
    click_at(&h, 120, 84); /* host left:10 + #cb left:100 = 110..130 */
    eval_js(&h,
        "ok(sr.getElementById('cb').checked,'shadow checkbox checked');"
        "ok(log.includes('cb-input') && log.includes('cb-change'),'shadow checkbox input+change');"
    );

    /* Click form-associated submit button inside shadow root */
    click_at(&h, 165, 84); /* host left:10 + #fbtn left:130 = 140..220 */
    eval_js(&h, "ok(log.includes('sf-submit'),'shadow form=\"id\" submit');");

    /* Open modal dialog inside Shadow DOM -> blocks outside click; unmount host -> recovers! */
    eval_js(&h, "sr.getElementById('sdlg').showModal();");
    click_at(&h, 30, 20);
    eval_js(&h, "ok(!log.includes('outside'),'shadow modal blocks outside click');");
    eval_js(&h, "host.remove();");
    click_at(&h, 30, 20);
    eval_js(&h, "ok(log.includes('outside'),'removing shadow host clears modal deadlock');");

    /* JS-assigned popoverTargetElement (without id) + nested portal showPopover({source}) + Escape */
    eval_js(&h,
        "const popBtn=document.getElementById('popBtn');"
        "const pop=document.getElementById('pop');"
        "const nested=document.getElementById('nested');"
        "const sub=document.getElementById('sub');"
        "popBtn.popoverTargetElement=pop;"
        "ok(popBtn.popoverTargetElement===pop,'popoverTargetElement getter');"
        "ok(!pop.matches(':popover-open'),'pop initially closed');"
    );
    click_at(&h, 30, 220); /* click #popBtn */
    eval_js(&h, "ok(pop.matches(':popover-open'),'click JS popoverTargetElement opens popover');");

    /* Open nested popover with source inside #pop, click nested -> #pop stays open! */
    eval_js(&h, "nested.showPopover({source:sub});ok(nested.matches(':popover-open'),'nested open');");
    click_at(&h, 300, 225); /* click inside #nested */
    eval_js(&h,
        "ok(nested.matches(':popover-open'),'nested stays open after self click');"
        "ok(pop.matches(':popover-open'),'ancestor popover preserved via source invoker chain');"
    );

    /* First Escape dismisses topmost nested popover; second Escape dismisses outer popover */
    press_key(&h, "Escape", "Escape", 0);
    eval_js(&h,
        "ok(!nested.matches(':popover-open'),'1st Escape dismisses nested popover');"
        "ok(pop.matches(':popover-open'),'1st Escape keeps outer popover open');"
    );
    press_key(&h, "Escape", "Escape", 0);
    eval_js(&h, "ok(!pop.matches(':popover-open'),'2nd Escape dismisses outer popover');");

    /* Fullscreen Escape exit (C top-layer fullscreen state) */
    {
        AsterNode *outside_node = NULL;
        for (AsterNode *n = h.doc->nodes; n; n = n->all_next) {
            AsterStringView id = aster_node_attribute(n, "id", NULL);
            if (id.data && id.length == 7 && !memcmp(id.data, "outside", 7)) { outside_node = n; break; }
        }
        CHECK(outside_node);
        dom_fullscreen_set(h.doc, outside_node);
        CHECK(h.doc->fullscreen == outside_node);
        press_key(&h, "Escape", "Escape", 0);
        CHECK(h.doc->fullscreen == NULL);
    }

    harness_destroy(&h);
}

/* 2. Focus fixup when activeElement becomes hidden, display:none, disabled, inert, or modal-blocked. */
static void test_focus_fixup(const char *app, AsterBackend backend)
{
    const char html[] =
        "<!doctype html><meta charset=utf-8>"
        "<input id=a><button id=b>B</button><button id=c>C</button>"
        "<div id=wrap><button id=d>D</button></div><button id=e>E</button><dialog id=m>M</dialog>";
    Harness h;
    harness_init(&h, app, backend, "MacIntel", false, html);
    eval_js(&h,
        "globalThis.ok=(v,m)=>{if(!v)throw Error('FAIL:'+m)};"
        "const a=document.getElementById('a'),b=document.getElementById('b'),c=document.getElementById('c');"
        "const d=document.getElementById('d'),w=document.getElementById('wrap'),e=document.getElementById('e'),m=document.getElementById('m');"
        "a.focus();ok(document.activeElement===a,'focus a');a.hidden=true;"
    );
    eval_js(&h, "ok(document.activeElement===document.body,'hidden clears focus');");
    eval_js(&h, "b.focus();ok(document.activeElement===b,'focus b');b.style.display='none';");
    eval_js(&h, "ok(document.activeElement===document.body,'display:none clears focus');");
    eval_js(&h, "c.focus();ok(document.activeElement===c,'focus c');c.disabled=true;");
    eval_js(&h, "ok(document.activeElement===document.body,'disabled clears focus');");
    eval_js(&h, "d.focus();ok(document.activeElement===d,'focus d');w.inert=true;");
    eval_js(&h, "ok(document.activeElement===document.body,'inert clears focus');");
    eval_js(&h, "e.focus();ok(document.activeElement===e,'focus e');m.showModal();");
    eval_js(&h, "ok(document.activeElement!==e,'modal clears outside focus');");
    harness_destroy(&h);
}

/* 3. Native C11 contenteditable editing, beforeinput cancel, IME, execCommand, Space no-scroll. */
static void test_contenteditable_and_ime(const char *app, AsterBackend backend)
{
    const char html[] =
        "<!doctype html><meta charset=utf-8>"
        "<style>body{margin:0;font-family:Test;height:1400px}"
        "#ed{position:absolute;left:10px;top:10px;width:240px;height:40px}"
        "#pe{position:absolute;left:10px;top:60px;width:240px;height:40px}"
        "#other{position:absolute;left:10px;top:110px;width:240px;height:20px}"
        "</style>"
        "<div id=ed></div><div id=pe contenteditable=plaintext-only></div><p id=other>Outside</p>";
    Harness h;
    /* Enable disable_page_text_selection to verify contenteditable STILL accepts click & selection. */
    harness_init(&h, app, backend, "MacIntel", true, html);
    eval_js(&h,
        "globalThis.ok=(v,m)=>{if(!v)throw Error('FAIL:'+m)};"
        "const ed=document.getElementById('ed'),pe=document.getElementById('pe');"
        "ok(ed.contentEditable==='inherit' && !ed.isContentEditable,'initial inherit');"
        "let threw=false;try{ed.contentEditable='bogus';}catch(e){threw=e.name==='SyntaxError';}"
        "ok(threw,'invalid contentEditable throws SyntaxError');"
        "ed.contentEditable='true';"
        "ok(ed.contentEditable==='true' && ed.isContentEditable && ed.tabIndex===0,'contentEditable true');"
        "ok(pe.contentEditable==='plaintext-only' && pe.isContentEditable,'plaintext-only');"
        "globalThis.events=[];"
        "ed.addEventListener('beforeinput',e=>events.push('bi:'+e.inputType+':'+(e.data==null?'':e.data)));"
        "ed.addEventListener('input',e=>events.push('in:'+e.inputType+':'+(e.data==null?'':e.data)));"
    );
    /* Click empty contenteditable -> focus + collapsed selection + IME active */
    click_at(&h, 30, 25);
    AsterImeState ime = {0};
    OK(aster_view_ime_state(h.view, &ime));
    CHECK(ime.active);
    AsterRect caret = {0};
    OK(aster_view_caret_rect(h.view, &caret));
    CHECK(caret.height > 0);
    eval_js(&h, "ok(document.activeElement===ed,'click focuses empty contenteditable');");

    /* Type text */
    type_text(&h, "Hi");
    eval_js(&h,
        "ok(ed.textContent==='Hi','typed text inserted');"
        "ok(events.includes('bi:insertText:Hi') && events.includes('in:insertText:Hi'),'beforeinput+input');"
    );

    /* Slate/Lexical pattern: beforeinput preventDefault blocks native mutation */
    eval_js(&h, "ed.addEventListener('beforeinput',e=>e.preventDefault(),{once:true});");
    type_text(&h, "X");
    eval_js(&h, "ok(ed.textContent==='Hi','preventDefault on beforeinput blocks DOM edit');");

    /* Space inserts space and must NOT scroll page */
    press_key(&h, " ", "Space", 0);
    type_text(&h, " ");
    eval_js(&h, "ok(window.scrollY===0,'Space inside contenteditable does not scroll page');");

    /* Backspace, ArrowLeft, Delete, Enter (<br>), Cmd+A scoped to editing host */
    press_key(&h, "Backspace", "Backspace", 0);
    eval_js(&h, "ok(ed.textContent==='Hi','Backspace deletes trailing space');");
    press_key(&h, "ArrowLeft", "ArrowLeft", 0);
    press_key(&h, "Delete", "Delete", 0);
    eval_js(&h, "ok(ed.textContent==='H','ArrowLeft+Delete deletes forward char');");
    press_key(&h, "Enter", "Enter", 0);
    eval_js(&h, "ok(ed.querySelector('br')!==null,'Enter inserts <br> in contenteditable=true');");

    /* IME composition inside contenteditable */
    eval_js(&h,
        "globalThis.comp=[];"
        "for(const t of ['compositionstart','compositionupdate','compositionend'])"
        "  ed.addEventListener(t,e=>comp.push(t+':'+(e.data==null?'':e.data)));"
    );
    AsterInput cs = {.type = ASTER_COMPOSITION_START, .timestamp_ns = h.now};
    AsterInput cu = {.type = ASTER_COMPOSITION_UPDATE, .timestamp_ns = h.now + 1000, .text = "ni", .text_length = 2};
    AsterInput ce = {.type = ASTER_COMPOSITION_END, .timestamp_ns = h.now + 2000, .text = "你好", .text_length = 6};
    post_input(&h, &cs);
    post_input(&h, &cu);
    post_input(&h, &ce);
    eval_js(&h,
        "ok(ed.textContent.includes('你好'),'IME committed into contenteditable');"
        "ok(comp.join()==='compositionstart:,compositionupdate:ni,compositionupdate:你好,compositionend:你好','IME event sequence');"
    );

    /* execCommand insertText / selectAll / cut / paste on contenteditable */
    eval_js(&h,
        "ok(document.execCommand('selectAll'),'execCommand selectAll');"
        "ok(!getSelection().toString().includes('Outside'),'selectAll scoped to editing host');"
        "ok(document.execCommand('insertText',false,'Hello'),'execCommand insertText');"
        "ok(ed.textContent==='Hello','execCommand replaced content');"
        "ok(document.execCommand('delete'),'execCommand delete');"
        "ok(ed.textContent==='Hell','execCommand delete removed one char');"
    );
    press_key(&h, "a", "KeyA", ASTER_MOD_META);
    press_key(&h, "x", "KeyX", ASTER_MOD_META);
    CHECK(h.clip_writes >= 1 && !strcmp(h.clipboard, "Hell"));
    eval_js(&h, "ok(ed.textContent==='','Cmd+X cut contenteditable');");
    press_key(&h, "v", "KeyV", ASTER_MOD_META);
    eval_js(&h, "ok(ed.textContent==='Hell','Cmd+V pasted into contenteditable');");

    /* plaintext-only Enter inserts newline instead of <br> */
    click_at(&h, 30, 75);
    type_text(&h, "A");
    press_key(&h, "Enter", "Enter", 0);
    type_text(&h, "B");
    eval_js(&h, "ok(pe.querySelector('br')===null && pe.textContent==='A\\nB','plaintext-only Enter uses \\n');");

    harness_destroy(&h);
}

/* 4. Textarea ArrowUp/ArrowDown, Mac shortcuts, and composition cancel/reset suppression. */
static void test_textarea_and_composition_cancel(const char *app, AsterBackend backend)
{
    const char html[] =
        "<!doctype html><meta charset=utf-8>"
        "<form id=f><textarea id=ta>alpha beta\ngamma delta\nepsilon</textarea>"
        "<input id=inp value=abc></form>";
    Harness h;
    harness_init(&h, app, backend, "MacIntel", false, html);
    eval_js(&h,
        "globalThis.ok=(v,m)=>{if(!v)throw Error('FAIL:'+m)};"
        "const ta=document.getElementById('ta'),inp=document.getElementById('inp'),f=document.getElementById('f');"
        "ta.focus();ta.setSelectionRange(2,2);"
    );
    /* ArrowDown moves from line 1 col 2 into line 2 (proportional font x-projection) */
    press_key(&h, "ArrowDown", "ArrowDown", 0);
    eval_js(&h,
        "globalThis.line2Pos=ta.selectionStart;"
        "ok(line2Pos>=11 && line2Pos<=15 && ta.selectionEnd===line2Pos,'textarea ArrowDown');"
    );
    /* Shift+ArrowUp extends selection back to line 1 */
    press_key(&h, "ArrowUp", "ArrowUp", ASTER_MOD_SHIFT);
    eval_js(&h, "ok(ta.selectionStart<=4 && ta.selectionEnd===line2Pos,'textarea Shift+ArrowUp');");
    /* Mac Cmd+ArrowRight -> line end (10), Cmd+ArrowDown -> doc end */
    eval_js(&h, "ta.setSelectionRange(2,2);");
    press_key(&h, "ArrowRight", "ArrowRight", ASTER_MOD_META);
    eval_js(&h, "ok(ta.selectionStart===10,'Mac Cmd+ArrowRight line end');");
    press_key(&h, "ArrowLeft", "ArrowLeft", ASTER_MOD_META);
    eval_js(&h, "ok(ta.selectionStart===0,'Mac Cmd+ArrowLeft line start');");
    press_key(&h, "ArrowRight", "ArrowRight", ASTER_MOD_ALT);
    eval_js(&h, "ok(ta.selectionStart===5,'Mac Opt+ArrowRight word jump');");
    press_key(&h, "ArrowDown", "ArrowDown", ASTER_MOD_META);
    eval_js(&h, "ok(ta.selectionStart===ta.value.length,'Mac Cmd+ArrowDown doc end');");
    press_key(&h, "Backspace", "Backspace", ASTER_MOD_ALT);
    eval_js(&h, "ok(ta.value==='alpha beta\\ngamma delta\\n','Mac Opt+Backspace word delete');");
    press_key(&h, "ArrowLeft", "ArrowLeft", 0);
    press_key(&h, "Backspace", "Backspace", ASTER_MOD_META);
    eval_js(&h, "ok(ta.value==='alpha beta\\n\\n','Mac Cmd+Backspace line delete');");

    /* Compositionstart preventDefault must suppress update & end */
    eval_js(&h,
        "inp.focus();inp.setSelectionRange(3,3);"
        "globalThis.clog=[];"
        "inp.addEventListener('compositionstart',e=>{clog.push('start');e.preventDefault();},{once:true});"
        "inp.addEventListener('compositionupdate',()=>clog.push('update'));"
        "inp.addEventListener('compositionend',()=>clog.push('end'));"
    );
    AsterInput cs = {.type = ASTER_COMPOSITION_START, .timestamp_ns = h.now};
    AsterInput cu = {.type = ASTER_COMPOSITION_UPDATE, .timestamp_ns = h.now + 1000, .text = "zz", .text_length = 2};
    AsterInput ce = {.type = ASTER_COMPOSITION_END, .timestamp_ns = h.now + 2000, .text = "ZZ", .text_length = 2};
    post_input(&h, &cs);
    post_input(&h, &cu);
    post_input(&h, &ce);
    eval_js(&h,
        "ok(inp.value==='abc','cancelled compositionstart did not mutate value');"
        "ok(clog.join()==='start','cancelled composition suppressed update and end');"
    );

    /* form.reset() mid-composition invalidates composition without resurrection */
    eval_js(&h, "clog=[];");
    post_input(&h, &cs);
    post_input(&h, &cu);
    eval_js(&h, "f.reset();");
    post_input(&h, &cu);
    post_input(&h, &ce);
    eval_js(&h, "ok(inp.value==='abc','form.reset invalidated composition cleanly');");

    harness_destroy(&h);
}

/* 5. dblclick, auxclick, contextmenu, oncontextmenu, and event.detail count. */
static void test_pointer_click_synthesis(const char *app, AsterBackend backend)
{
    const char html[] =
        "<!doctype html><meta charset=utf-8>"
        "<style>body{margin:0}#box{position:absolute;left:20px;top:20px;width:120px;height:60px}</style>"
        "<div id=box>Target</div>";
    Harness h;
    harness_init(&h, app, backend, "MacIntel", false, html);
    eval_js(&h,
        "globalThis.ok=(v,m)=>{if(!v)throw Error('FAIL:'+m)};"
        "globalThis.ev=[];"
        "const box=document.getElementById('box');"
        "for(const t of ['mousedown','mouseup','click','dblclick','auxclick','contextmenu'])"
        "  box.addEventListener(t,e=>ev.push(t+':'+e.button+':'+e.detail));"
        "box.oncontextmenu=e=>{ev.push('oncm:'+e.button);e.preventDefault();};"
    );
    /* Double-click within 500ms & 4px */
    click_at(&h, 50, 40);
    h.now += UINT64_C(120000000);
    click_at(&h, 51, 41);
    eval_js(&h,
        "ok(ev.includes('click:0:1'),'first click detail=1');"
        "ok(ev.includes('click:0:2') && ev.includes('dblclick:0:2'),'second click detail=2 + dblclick');"
    );
    /* >500ms gap resets detail to 1 */
    eval_js(&h, "ev=[];");
    h.now += UINT64_C(650000000);
    click_at(&h, 51, 41);
    eval_js(&h, "ok(ev.includes('click:0:1') && !ev.some(s=>s.startsWith('dblclick')),'timeout resets detail');");
    /* >4px jump resets detail to 1 */
    eval_js(&h, "ev=[];");
    h.now += UINT64_C(80000000);
    click_at(&h, 70, 41);
    eval_js(&h, "ok(ev.includes('click:0:1') && !ev.some(s=>s.startsWith('dblclick')),'distance resets detail');");

    /* Middle click -> auxclick only */
    eval_js(&h, "ev=[];");
    click_button_at(&h, 50, 40, 50, 40, 1);
    eval_js(&h,
        "ok(ev.includes('auxclick:1:1'),'middle click auxclick');"
        "ok(!ev.some(s=>s.startsWith('click:')||s.startsWith('contextmenu:')),'middle click no click/contextmenu');"
    );

    /* Right click -> auxclick + contextmenu + oncontextmenu */
    eval_js(&h, "ev=[];");
    click_button_at(&h, 50, 40, 50, 40, 2);
    eval_js(&h,
        "ok(ev.includes('auxclick:2:1'),'right click auxclick');"
        "ok(ev.includes('contextmenu:2:0')||ev.some(s=>s.startsWith('contextmenu:2:')),'right click contextmenu');"
        "ok(ev.includes('oncm:2'),'oncontextmenu handler called');"
    );
    harness_destroy(&h);
}

/* 6. insertAdjacentElement/Text, reflected HTMLElement global attrs, and SPA router flow. */
static void test_spa_apis_and_router(const char *app, AsterBackend backend)
{
    const char html[] =
        "<!doctype html><meta charset=utf-8>"
        "<style>body{margin:0;font-family:Test}"
        "button,input{position:absolute;left:10px;width:160px;height:30px}"
        "#go{top:10px}#inp{top:50px}#openM{top:90px}</style>"
        "<div id=root></div><div id=adj><span id=mid>M</span></div>"
        "<img id=im><a id=lnk href='https://example.test'>L</a>";
    Harness h;
    harness_init(&h, app, backend, "MacIntel", false, html);
    eval_js(&h,
        "globalThis.ok=(v,m)=>{if(!v)throw Error('FAIL:'+m)};"
        "const mid=document.getElementById('mid');"
        "const a=document.createElement('i'),b=document.createElement('b'),c=document.createElement('u'),d=document.createElement('s');"
        "ok(mid.insertAdjacentElement('beforebegin',a)===a,'beforebegin elem');"
        "ok(mid.insertAdjacentElement('afterbegin',b)===b,'afterbegin elem');"
        "ok(mid.insertAdjacentElement('BeforeEnd',c)===c,'beforeend elem CI');"
        "ok(mid.insertAdjacentElement('afterend',d)===d,'afterend elem');"
        "mid.insertAdjacentText('beforebegin','1');mid.insertAdjacentText('afterbegin','2');"
        "mid.insertAdjacentText('beforeend','3');mid.insertAdjacentText('afterend','4');"
        "ok(document.getElementById('adj').innerHTML==='<i></i>1<span id=\"mid\">2<b></b>M<u></u>3</span>4<s></s>','adjacent HTML');"
        "const det=document.createElement('div');"
        "ok(det.insertAdjacentElement('beforebegin',document.createElement('p'))===null,'detached returns null');"
        "det.insertAdjacentText('afterend','noop');"
        "let syn=false;try{mid.insertAdjacentElement('nope',det);}catch(e){syn=e.name==='SyntaxError';}"
        "ok(syn,'invalid adjacent pos throws SyntaxError');"
    );
    eval_js(&h,
        "const el=document.getElementById('adj');"
        "el.autofocus=true;el.inputMode='DECIMAL';el.enterKeyHint='Send';el.lang='zh-CN';el.nonce='n1';"
        "el.autocapitalize='words';el.draggable=true;el.spellcheck=false;"
        "ok(el.autofocus===true && el.hasAttribute('autofocus'),'autofocus');"
        "ok(el.inputMode==='decimal' && el.enterKeyHint==='send','inputMode+enterKeyHint');"
        "ok(el.lang==='zh-CN' && el.nonce==='n1' && el.autocapitalize==='words','lang+nonce+autocapitalize');"
        "ok(el.draggable===true && el.spellcheck===false,'draggable+spellcheck');"
        "ok(document.getElementById('mid').spellcheck===false,'spellcheck inherits false');"
        "ok(document.getElementById('im').draggable===true && document.getElementById('lnk').draggable===true,'img+a draggable auto');"
    );

    /* SPA React-style root delegation + history.pushState + controlled input + back unmount */
    eval_js(&h,
        "const root=document.getElementById('root');"
        "globalThis.spa={route:'home',clicks:0,text:''};"
        "function render(){"
        "  if(spa.route==='home'){"
        "    root.innerHTML='<button id=go data-action=edit>Edit</button>';"
        "  }else{"
        "    root.innerHTML='<input id=inp><button id=openM data-action=modal>Modal</button><div id=mh></div>';"
        "    const mh=document.getElementById('mh');"
        "    const s=mh.attachShadow({mode:'open'});s.innerHTML='<dialog id=d>D</dialog>';"
        "    globalThis.modalDlg=s.getElementById('d');"
        "  }"
        "}"
        "root.addEventListener('click',e=>{"
        "  const act=e.target&&e.target.getAttribute&&e.target.getAttribute('data-action');"
        "  if(act==='edit'){++spa.clicks;spa.route='editor';history.pushState({route:'editor'},'','/editor');render();}"
        "  else if(act==='modal'){modalDlg.showModal();}"
        "});"
        "root.addEventListener('input',e=>{if(e.target&&e.target.id==='inp')spa.text=e.target.value;});"
        "window.addEventListener('popstate',e=>{spa.route=(e.state&&e.state.route)||'home';render();});"
        "render();"
    );
    /* Click delegated button on /home -> navigates to /editor */
    click_at(&h, 40, 20);
    eval_js(&h, "ok(spa.route==='editor' && location.pathname==='/editor','SPA pushState route swap');");
    /* Click input on /editor and type -> controlled delegated input updates */
    click_at(&h, 40, 62);
    type_text(&h, "React");
    eval_js(&h, "ok(spa.text==='React','controlled input fires delegated input event');");
    /* Open Shadow DOM modal on /editor, then navigate back via browser history */
    click_at(&h, 40, 102);
    OK(aster_document_history_go(h.doc, -1));
    OK(aster_pump(h.owner, 256, NULL));
    OK(aster_view_update(h.view));
    CHECK(!h.errors);
    eval_js(&h, "ok(spa.route==='home' && location.pathname==='/home','popstate restored /home');");
    /* Verify button on /home is clickable after back navigation (no modal deadlock/stale focus) */
    click_at(&h, 40, 20);
    eval_js(&h, "ok(spa.clicks===2 && spa.route==='editor','post-back button clickable');");

    harness_destroy(&h);
}

int main(int argc, char **argv)
{
    (void)test_instance;
    CHECK(argc == 3);
    AsterBackend backend = (!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    test_shadow_and_toplayer(argv[1], backend);
    test_focus_fixup(argv[1], backend);
    test_contenteditable_and_ime(argv[1], backend);
    test_textarea_and_composition_cancel(argv[1], backend);
    test_pointer_click_synthesis(argv[1], backend);
    test_spa_apis_and_router(argv[1], backend);
    puts("PASS spa_dom_interaction: shadow, top-layer, focus fixup, contenteditable/IME, textarea, pointer clicks, SPA router");
    return 0;
}
