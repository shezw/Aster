/* Aster | A S T E R | Host IME & Clipboard contract tests | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include <string.h>

typedef struct {
    TestMemory *memory;
    char buf[70000];
    size_t len;
    unsigned write_calls;
    unsigned read_calls;
    bool deny_read;
    bool deny_write;
} ClipHost;

static void *clip_alloc(void *ctx, size_t bytes)
{ return test_allocate(((ClipHost *)ctx)->memory, bytes); }
static void clip_free(void *ctx, void *mem)
{ test_free(((ClipHost *)ctx)->memory, mem); }

static AsterStatus clip_write(void *ctx, const char *text, size_t length)
{
    ClipHost *h = ctx;
    ++h->write_calls;
    if (h->deny_write) return ASTER_DENIED;
    if (length >= sizeof(h->buf)) return ASTER_LIMIT;
    if (length) memcpy(h->buf, text, length);
    h->buf[length] = '\0';
    h->len = length;
    return ASTER_OK;
}

static AsterStatus clip_read(void *ctx, char *buffer, size_t capacity, size_t *length)
{
    ClipHost *h = ctx;
    ++h->read_calls;
    if (!length) return ASTER_INVALID;
    *length = 0;
    if (h->deny_read) return ASTER_DENIED;
    *length = h->len;
    if (h->len > capacity) {
        if (buffer && capacity) memcpy(buffer, h->buf, capacity);
        return ASTER_LIMIT;
    }
    if (h->len) memcpy(buffer, h->buf, h->len);
    return ASTER_OK;
}

typedef struct {
    AsterImeState last;
    unsigned count;
} ImeTracker;

static void on_ime(void *ctx, AsterView *view, const AsterImeState *state)
{
    (void)view;
    ImeTracker *t = ctx;
    t->last = *state;
    ++t->count;
}

static void log_message(void *ctx, bool error, const char *msg, size_t len)
{
    if (error) {
        ++*(size_t *)ctx;
        fprintf(stderr, "JS ERROR: %.*s\n", (int)len, msg);
    }
}

static void eval_js(AsterScript *s, const char *src)
{ OK(aster_script_evaluate(s, src, strlen(src), "ime-clipboard-test.js", false)); }

static void post_key(Aster *a, const char *key, uint32_t mods)
{
    AsterInput down = {.type = ASTER_KEY_DOWN, .modifiers = mods, .button = -1};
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
    (void)test_instance;
    CHECK(argc == 3);
    TestMemory mem = {0};
    ClipHost clip = {.memory = &mem};
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = &clip;
    cfg.platform.allocate = clip_alloc;
    cfg.platform.deallocate = clip_free;
    cfg.platform.clipboard_write_text = clip_write;
    cfg.platform.clipboard_read_text = clip_read;
    cfg.platform.platform_name = "Linux";
    cfg.memory_limit = 32 * 1024 * 1024;
    Aster *a = NULL;
    OK(aster_create(&cfg, &a));
    OK(aster_mount(a, argv[1]));
    AsterBackend backend = (!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));

    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));
    size_t js_errors = 0;
    AsterScriptConfig scfg = {.log = log_message, .context = &js_errors, .stack_limit = 4 * 1024 * 1024};
    AsterScript *script = NULL;
    OK(aster_script_create(doc, &scfg, &script));

    ImeTracker ime = {0};
    AsterViewFont font = {.path = "NotoSans-Regular.ttf", .family = "Test"};
    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.backend = backend;
    vc.width = 640;
    vc.height = 480;
    vc.fonts = &font;
    vc.font_count = 1;
    vc.ime_changed = on_ime;
    vc.ime_context = &ime;
    AsterView *view = NULL;
    OK(aster_view_create(doc, &vc, &view));

    const char html[] =
        "<!doctype html><style>body{margin:10px;font-family:Test}input,textarea{display:block;width:220px;height:28px;margin:6px 0}</style>"
        "<input id=t type=text value='Hello World'>"
        "<input id=pw type=password value='secret'>"
        "<input id=em type=email value='a@b.c'>"
        "<input id=num type=number value='42'>"
        "<input id=imn type=text inputmode=numeric value=''>"
        "<input id=imnone type=text inputmode=none value=''>"
        "<input id=ro type=text readonly value='locked'>"
        "<textarea id=ta>line1</textarea>"
        "<button id=btn>OK</button>";
    AsterHTMLParser *p = NULL;
    OK(aster_html_parser_create(doc, NULL, NULL, &p));
    OK(aster_html_parser_feed(p, html, sizeof(html) - 1, true));
    OK(aster_html_parser_destroy(p));
    OK(aster_view_update(view));

    /* 1. Initial IME state is inactive. */
    AsterImeState st = {0};
    OK(aster_view_ime_state(view, &st));
    CHECK(!st.active && !st.composing && st.purpose == ASTER_IME_PURPOSE_NONE);

    /* 2. Focus text input -> IME activates with TEXT purpose & valid rects. */
    eval_js(script, "document.getElementById('t').focus();");
    CHECK(ime.count >= 1 && ime.last.active && !ime.last.composing);
    CHECK(ime.last.purpose == ASTER_IME_PURPOSE_TEXT);
    CHECK(ime.last.caret.height > 0 && ime.last.control.width > 100);
    unsigned prev_count = ime.count;
    eval_js(script, "document.getElementById('t').focus();");
    CHECK(ime.count == prev_count); /* Deduplicated */

    /* 3. Purpose hints across input types, inputmode, readonly, textarea. */
    eval_js(script, "document.getElementById('pw').focus();");
    CHECK(ime.last.active && ime.last.purpose == ASTER_IME_PURPOSE_PASSWORD);
    eval_js(script, "document.getElementById('em').focus();");
    CHECK(ime.last.active && ime.last.purpose == ASTER_IME_PURPOSE_EMAIL);
    eval_js(script, "document.getElementById('num').focus();");
    CHECK(ime.last.active && ime.last.purpose == ASTER_IME_PURPOSE_DECIMAL);
    eval_js(script, "document.getElementById('imn').focus();");
    CHECK(ime.last.active && ime.last.purpose == ASTER_IME_PURPOSE_NUMERIC);
    eval_js(script, "document.getElementById('imnone').focus();");
    CHECK(ime.last.active && ime.last.purpose == ASTER_IME_PURPOSE_NONE);
    eval_js(script, "document.getElementById('ta').focus();");
    CHECK(ime.last.active && ime.last.purpose == ASTER_IME_PURPOSE_MULTILINE);
    eval_js(script, "document.getElementById('ro').focus();");
    CHECK(!ime.last.active);
    eval_js(script, "document.getElementById('btn').focus();");
    CHECK(!ime.last.active);

    /* 4. Composition lifecycle & hardened out-of-order host resilience. */
    eval_js(script, "{ const t=document.getElementById('t'); t.value=''; t.focus(); }");
    CHECK(ime.last.active && !ime.last.composing);
    /* UPDATE without preceding START auto-starts cleanly. */
    OK(aster_input_post(a, &(AsterInput){.type = ASTER_COMPOSITION_UPDATE, .text = "拼", .text_length = 3, .button = -1}));
    OK(aster_pump(a, 64, NULL));
    CHECK(ime.last.active && ime.last.composing);
    OK(aster_input_post(a, &(AsterInput){.type = ASTER_COMPOSITION_END, .text = "拼音", .text_length = 6, .button = -1}));
    OK(aster_pump(a, 64, NULL));
    CHECK(ime.last.active && !ime.last.composing);
    eval_js(script, "if(document.getElementById('t').value!=='拼音')throw Error('bad commit: '+document.getElementById('t').value);");

    /* END without START commits cleanly as direct text. */
    OK(aster_input_post(a, &(AsterInput){.type = ASTER_COMPOSITION_END, .text = "!", .text_length = 1, .button = -1}));
    OK(aster_pump(a, 64, NULL));
    eval_js(script, "if(document.getElementById('t').value!=='拼音!')throw Error('bad bare commit');");

    /* FOCUS_OUT mid-composition finishes cleanly and deactivates host IME. */
    OK(aster_input_post(a, &(AsterInput){.type = ASTER_COMPOSITION_START, .button = -1}));
    OK(aster_input_post(a, &(AsterInput){.type = ASTER_COMPOSITION_UPDATE, .text = "x", .text_length = 1, .button = -1}));
    OK(aster_pump(a, 64, NULL));
    CHECK(ime.last.composing);
    OK(aster_input_post(a, &(AsterInput){.type = ASTER_FOCUS_OUT, .button = -1}));
    OK(aster_pump(a, 64, NULL));
    CHECK(!ime.last.active && !ime.last.composing);
    OK(aster_input_post(a, &(AsterInput){.type = ASTER_FOCUS_IN, .button = -1}));
    OK(aster_pump(a, 64, NULL));
    CHECK(ime.last.active && !ime.last.composing);

    /* 5. Clipboard Copy, Cut, Paste (including ClipboardEvent, cancel, large 2-pass, UTF-8 sanitize). */
    eval_js(script,
        "{ const t=document.getElementById('t'); t.value='AsterOS'; t.focus(); t.setSelectionRange(0,5);"
        "window.pasteLog=[];"
        "t.addEventListener('paste', e => { window.pasteLog.push(e.clipboardData.getData('text/plain'));"
        "  if (window.blockPaste) e.preventDefault(); }); }");
    post_key(a, "c", ASTER_MOD_CONTROL);
    CHECK(clip.write_calls == 1 && clip.len == 5 && !memcmp(clip.buf, "Aster", 5));

    /* Cut removes selection and copies to host. */
    eval_js(script, "{ const t=document.getElementById('t'); t.setSelectionRange(5,7); }");
    post_key(a, "x", ASTER_MOD_CONTROL);
    CHECK(clip.write_calls == 2 && clip.len == 2 && !memcmp(clip.buf, "OS", 2));
    eval_js(script, "if(document.getElementById('t').value!=='Aster')throw Error('cut failed');");

    /* Paste reads from host, exposes clipboardData, and inserts into input. */
    memcpy(clip.buf, "-UI", 4);
    clip.len = 3;
    post_key(a, "v", ASTER_MOD_CONTROL);
    eval_js(script,
        "if(document.getElementById('t').value!=='Aster-UI')throw Error('paste failed: '+document.getElementById('t').value);"
        "if(window.pasteLog[0]!=='-UI')throw Error('paste event data mismatch');");

    /* Paste event preventDefault blocks DOM insertion. */
    eval_js(script, "window.blockPaste=true;");
    memcpy(clip.buf, "BLOCKED", 8);
    clip.len = 7;
    post_key(a, "v", ASTER_MOD_CONTROL);
    eval_js(script,
        "window.blockPaste=false;"
        "if(document.getElementById('t').value!=='Aster-UI')throw Error('cancelled paste still inserted');"
        "if(window.pasteLog[1]!=='BLOCKED')throw Error('cancelled paste data missing');");

    /* Malformed UTF-8 + embedded NUL from host is sanitized safely. */
    const char dirty[] = {'A', '\0', (char)0xff, 'B', (char)0xe4, (char)0xb8, (char)0xad};
    memcpy(clip.buf, dirty, sizeof(dirty));
    clip.len = sizeof(dirty);
    eval_js(script, "{ const t=document.getElementById('t'); t.value=''; t.setSelectionRange(0,0); }");
    post_key(a, "v", ASTER_MOD_CONTROL);
    eval_js(script,
        "{ const v=document.getElementById('t').value;"
        "if(v!=='A\\uFFFDB中')throw Error('bad utf8 sanitize: '+JSON.stringify(v)); }");

    /* Large two-pass paste (> 1024 bytes triggers ASTER_LIMIT resize path). */
    memset(clip.buf, 'Z', 2048);
    clip.buf[2048] = '\0';
    clip.len = 2048;
    eval_js(script, "{ const t=document.getElementById('t'); t.value=''; t.setSelectionRange(0,0); }");
    post_key(a, "v", ASTER_MOD_CONTROL);
    eval_js(script, "if(document.getElementById('t').value.length!==2048)throw Error('large paste failed');");

    /* Password field blocks copy/cut, allows paste. */
    eval_js(script, "{ const pw=document.getElementById('pw'); pw.focus(); pw.setSelectionRange(0,6); }");
    unsigned writes_before = clip.write_calls;
    post_key(a, "c", ASTER_MOD_CONTROL);
    post_key(a, "x", ASTER_MOD_CONTROL);
    CHECK(clip.write_calls == writes_before);
    memcpy(clip.buf, "123", 4);
    clip.len = 3;
    post_key(a, "v", ASTER_MOD_CONTROL);
    eval_js(script, "if(document.getElementById('pw').value!=='123')throw Error('password paste failed');");

    /* Readonly field blocks paste and cut, allows copy. */
    eval_js(script, "{ const ro=document.getElementById('ro'); ro.focus(); ro.setSelectionRange(0,6); }");
    post_key(a, "c", ASTER_MOD_CONTROL);
    CHECK(clip.len == 6 && !memcmp(clip.buf, "locked", 6));
    memcpy(clip.buf, "nope", 5);
    clip.len = 4;
    post_key(a, "v", ASTER_MOD_CONTROL);
    eval_js(script, "if(document.getElementById('ro').value!=='locked')throw Error('readonly paste mutated');");

    /* Detaching focused editor mid-composition notifies IME inactive without leak. */
    eval_js(script, "{ const t=document.getElementById('t'); t.focus(); }");
    OK(aster_input_post(a, &(AsterInput){.type = ASTER_COMPOSITION_START, .button = -1}));
    OK(aster_input_post(a, &(AsterInput){.type = ASTER_COMPOSITION_UPDATE, .text = "abc", .text_length = 3, .button = -1}));
    OK(aster_pump(a, 64, NULL));
    CHECK(ime.last.active && ime.last.composing);
    eval_js(script, "document.getElementById('t').remove();");
    CHECK(!ime.last.active && !ime.last.composing);

    CHECK(!js_errors);
    OK(aster_view_destroy(view));
    OK(aster_script_destroy(script));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
    puts("Aster host IME & clipboard contract hardening: PASS");
    return 0;
}
