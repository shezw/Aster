/* Aster | A S T E R | L2 iframe integration, rendering, security & hot-plug test | 2026-12-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/aster.h"
#include "aster/document.h"
#include "aster/script.h"
#include "aster/view.h"
#include "posix.h"
#include "dom_internal.h"
#include "iframe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: FAILED: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
#define OK(c) CHECK((c) == ASTER_OK)

typedef struct {
    char buf[8192];
    size_t len;
    bool saw_error;
} LogCapture;

static void capture_log(void *ctx, bool error, const char *text, size_t len)
{
    LogCapture *l = ctx;
    if (error) l->saw_error = true;
    if (l->len + len + 2 < sizeof(l->buf)) {
        memcpy(l->buf + l->len, text, len);
        l->len += len;
        l->buf[l->len++] = '\n';
        l->buf[l->len] = '\0';
    }
}

typedef struct {
    Aster *a;
    AsterDocument *doc;
    AsterScript *script;
    AsterView *view;
    uint32_t *pixels;
    uint32_t w, h;
    LogCapture log;
} TestEnv;

static void env_init(TestEnv *e, AsterBackend backend, uint32_t w, uint32_t h, const char *html)
{
    memset(e, 0, sizeof(*e));
    e->w = w;
    e->h = h;
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = (size_t)64u * 1024u * 1024u;
    OK(aster_create(&cfg, &e->a));
    OK(aster_document_create(e->a, &e->doc));

    AsterScriptConfig scfg = { .log = capture_log, .context = &e->log };
    OK(aster_script_create(e->doc, &scfg, &e->script));

    AsterViewConfig vcfg;
    aster_view_config_init(&vcfg);
    vcfg.backend = backend;
    vcfg.width = w;
    vcfg.height = h;
    vcfg.device_pixel_ratio = 1.0;
    OK(aster_view_create(e->doc, &vcfg, &e->view));

    e->pixels = calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    CHECK(e->pixels != NULL);

    AsterHTMLOptions hopts = { .scripting = true };
    AsterHTMLParser *parser = NULL;
    OK(aster_html_parser_create(e->doc, NULL, &hopts, &parser));
    OK(aster_html_parser_feed(parser, html, strlen(html), true));
    OK(aster_html_parser_destroy(parser));
}

static void env_pump(TestEnv *e, unsigned rounds)
{
    for (unsigned i = 0; i < rounds; ++i) {
        (void)aster_pump(e->a, 64, NULL);
    }
}

static void env_render(TestEnv *e)
{
    AsterDrawTarget target = { .pixels = e->pixels, .width = e->w, .height = e->h, .stride_pixels = e->w };
    OK(aster_view_render(e->view, target));
}

static void env_destroy(TestEnv *e)
{
    free(e->pixels);
    OK(aster_view_destroy(e->view));
    OK(aster_script_destroy(e->script));
    OK(aster_document_destroy(e->doc));
    OK(aster_destroy(e->a));
}

static void test_same_origin_hybrid_and_uaf_safety(AsterBackend backend)
{
    const char *html =
        "<!DOCTYPE html><html><body>"
        "<iframe id='f' name='childA' srcdoc='<!DOCTYPE html><html><body>"
        "<div id=\"msg\">from-child</div>"
        "<script>"
        "console.log(\"child-secret-no-bubble\");"
        "window.childVal = 77;"
        "window.parent.onChildReady("
        "  window.frameElement ? window.frameElement.id : \"none\","
        "  window.top === window.parent,"
        "  window.parent.length,"
        "  window.parent[0] === window,"
        "  window.parent.childA === window"
        ");"
        "</script></body></html>'></iframe>"
        "<script>"
        "window.results = {};"
        "window.onChildReady = function(feId, topEqParent, len, idxMatch, nameMatch) {"
        "  var f = document.getElementById('f');"
        "  var childText = f.contentDocument.getElementById('msg').textContent;"
        "  f.contentDocument.getElementById('msg').textContent = 'mutated-by-parent';"
        "  var afterText = f.contentDocument.getElementById('msg').textContent;"
        "  window.leakedChildBody = f.contentDocument.body;"
        "  window.results = { feId, topEqParent, len, idxMatch, nameMatch, childText, afterText, childVal: f.contentWindow.childVal };"
        "  console.log('SAME_ORIGIN_OK:' + JSON.stringify(window.results));"
        "};"
        "</script></body></html>";

    TestEnv e;
    env_init(&e, backend, 400, 300, html);
    env_pump(&e, 20);
    CHECK(strstr(e.log.buf, "SAME_ORIGIN_OK:") != NULL);
    CHECK(strstr(e.log.buf, "\"feId\":\"f\"") != NULL);
    CHECK(strstr(e.log.buf, "\"topEqParent\":true") != NULL);
    CHECK(strstr(e.log.buf, "\"len\":1") != NULL);
    CHECK(strstr(e.log.buf, "\"idxMatch\":true") != NULL);
    CHECK(strstr(e.log.buf, "\"nameMatch\":true") != NULL);
    CHECK(strstr(e.log.buf, "\"childText\":\"from-child\"") != NULL);
    CHECK(strstr(e.log.buf, "\"afterText\":\"mutated-by-parent\"") != NULL);
    CHECK(strstr(e.log.buf, "\"childVal\":77") != NULL);
    /* Verify #6: child console.log MUST NOT bubble to parent log! */
    CHECK(strstr(e.log.buf, "child-secret-no-bubble") == NULL);

    /* Hot-plug UAF safety test: detach iframe while parent still holds window.leakedChildBody! */
    const char *detach_js =
        "document.getElementById('f').remove();"
        "var ok = false;"
        "try { window.leakedChildBody.getAttribute('id'); } catch (ex) { ok = true; }"
        "console.log('DETACHED_SAFE:' + ok + ':len=' + window.length);";
    OK(aster_script_evaluate(e.script, detach_js, strlen(detach_js), "detach.js", false));
    aster_script_collect(e.script);
    env_pump(&e, 5);
    CHECK(strstr(e.log.buf, "DETACHED_SAFE:true:len=0") != NULL);
    CHECK(e.doc->iframes == NULL);
    CHECK(e.doc->iframe_total_count == 0);

    env_destroy(&e);
    printf("PASS: test_same_origin_hybrid_and_uaf_safety\n");
}

static void test_cross_origin_captcha_modal_drag_and_hotplug(AsterBackend backend)
{
    /* Simulates xiaoyunque.com captcha flow:
     * 1) Parent has black mask background (#000000).
     * 2) Cross-origin sandboxed iframe (sandbox="allow-scripts", no allow-same-origin -> opaque cross-origin!)
     *    renders transparent background with a centered green popup box (#00ff00) + slider track.
     * 3) Strict SOP: contentDocument === null, contentWindow.document throws SecurityError.
     * 4) Bidirectional postMessage with exact e.source === iframe.contentWindow identity.
     * 5) Slider drag via pointerdown -> out-of-bounds pointermove -> pointerup completes captcha
     *    and removes iframe, reclaiming memory immediately. */
    const char *html =
        "<!DOCTYPE html><html><head><style>"
        "html,body{margin:0;padding:0;width:400px;height:300px;background:#000000;}"
        "#cap{position:absolute;left:50px;top:40px;width:200px;height:120px;border:0;}"
        "</style></head><body>"
        "<iframe id='cap' sandbox='allow-scripts' srcdoc=\""
        "<!DOCTYPE html><html><head><style>"
        "html,body{margin:0;padding:0;width:200px;height:120px;background:transparent;}"
        "#card{position:absolute;left:40px;top:20px;width:120px;height:80px;background:#00ff00;}"
        "</style></head><body><div id='card'></div><script>"
        "var dragging=false,maxX=0;"
        "var card=document.getElementById('card');"
        "card.addEventListener('pointerdown',function(e){dragging=true;maxX=e.clientX;});"
        "window.addEventListener('pointermove',function(e){if(dragging && e.clientX>maxX)maxX=e.clientX;});"
        "window.addEventListener('pointerup',function(e){"
        "  if(dragging){dragging=false;window.parent.postMessage({type:'verified',maxX:Math.round(maxX),feNull:window.frameElement===null},'*');}"
        "});"
        "window.onmessage=function(e){"
        "  if(e.data && e.data.cmd==='ping'){"
        "    e.source.postMessage({type:'pong',fromParent:e.source===window.parent},'*');"
        "  }"
        "};"
        "window.parent.postMessage({type:'ready'},'*');"
        "</script></body></html>\"></iframe>"
        "<script>"
        "var cap = document.getElementById('cap');"
        "window.addEventListener('message', function(e) {"
        "  if (e.data && e.data.type === 'ready') {"
        "    var docNull = (cap.contentDocument === null);"
        "    var secErr = false;"
        "    try { void cap.contentWindow.document; } catch (ex) { secErr = (ex.name === 'SecurityError'); }"
        "    var srcMatch = (e.source === cap.contentWindow);"
        "    console.log('XORIGIN_READY:' + docNull + ':' + secErr + ':' + srcMatch);"
        "    e.source.postMessage({cmd: 'ping'}, '*');"
        "  } else if (e.data && e.data.type === 'pong') {"
        "    console.log('XORIGIN_PONG:' + e.data.fromParent);"
        "  } else if (e.data && e.data.type === 'verified') {"
        "    console.log('CAPTCHA_VERIFIED:' + e.data.maxX + ':' + e.data.feNull);"
        "    cap.remove();"
        "  }"
        "});"
        "</script></body></html>";

    TestEnv e;
    env_init(&e, backend, 400, 300, html);
    env_pump(&e, 25);

    CHECK(strstr(e.log.buf, "XORIGIN_READY:true:true:true") != NULL);
    CHECK(strstr(e.log.buf, "XORIGIN_PONG:true") != NULL);

    /* Render parent view & check offscreen transparent compositing:
     * iframe is at (50,40) size 200x120.
     * Inside iframe, green card is at local (40,20) size 120x80 => parent (90..210, 60..140).
     * Pixel (150, 100) must be GREEN (#ff00ff00).
     * Pixel (60, 50) is inside iframe but outside green card => transparent child over black mask => BLACK (#ff000000)! */
    env_render(&e);
    uint32_t px_green = e.pixels[100u * e.w + 150u];
    uint32_t px_mask  = e.pixels[50u * e.w + 60u];
    uint8_t g_r = (uint8_t)((px_green >> 16) & 0xff), g_g = (uint8_t)((px_green >> 8) & 0xff), g_b = (uint8_t)(px_green & 0xff);
    uint8_t m_r = (uint8_t)((px_mask >> 16) & 0xff), m_g = (uint8_t)((px_mask >> 8) & 0xff), m_b = (uint8_t)(px_mask & 0xff);
    CHECK(g_g > 240 && g_r < 15 && g_b < 15);
    CHECK(m_r < 15 && m_g < 15 && m_b < 15);

    size_t live_with_iframe = aster_memory_stats(e.a).live_bytes;

    /* Simulate slider drag: pointerdown at (110, 80) [local (60,40) on #card],
     * drag far right to (310, 80) [local x=260, OUTSIDE iframe right edge 250!], then pointerup! */
    AsterInput down = { .type = ASTER_POINTER_DOWN, .pointer_id = 1, .pointer_type = ASTER_POINTER_MOUSE, .button = 0, .buttons = 1, .x = 110.0f, .y = 80.0f };
    AsterInput move = { .type = ASTER_POINTER_MOVE, .pointer_id = 1, .pointer_type = ASTER_POINTER_MOUSE, .button = -1, .buttons = 1, .x = 310.0f, .y = 80.0f };
    AsterInput up   = { .type = ASTER_POINTER_UP,   .pointer_id = 1, .pointer_type = ASTER_POINTER_MOUSE, .button = 0, .buttons = 0, .x = 310.0f, .y = 80.0f };
    OK(aster_input_post(e.a, &down));
    OK(aster_input_post(e.a, &move));
    OK(aster_input_post(e.a, &up));
    env_pump(&e, 20);

    CHECK(strstr(e.log.buf, "CAPTCHA_VERIFIED:260:true") != NULL);
    CHECK(e.doc->iframes == NULL);
    CHECK(e.doc->iframe_total_count == 0);

    /* Hot-plug memory reclamation check: closing cross-origin iframe frees its child runtime + offscreen surface! */
    aster_script_collect(e.script);
    size_t live_after_close = aster_memory_stats(e.a).live_bytes;
    CHECK(live_after_close < live_with_iframe);

    env_destroy(&e);
    printf("PASS: test_cross_origin_captcha_modal_drag_and_hotplug (live %zu -> %zu bytes)\n",
           live_with_iframe, live_after_close);
}

static void test_sandbox_depth_and_active_caps(AsterBackend backend)
{
    /* 1) sandbox="" blocks scripts completely.
     * 2) Nesting depth > 4 is capped cleanly without recursion crash.
     * 3) Appending 20 iframes caps active instances at 16 cleanly. */
    const char *html =
        "<!DOCTYPE html><html><body>"
        "<iframe sandbox='' srcdoc='<script>window.parent.postMessage(\"SHOULD_NOT_RUN\",\"*\");</script>'></iframe>"
        "<div id='many'></div>"
        "<script>"
        "window.addEventListener('message', function(e){ console.log('MSG:' + e.data); });"
        "var box = document.getElementById('many');"
        "for (var i = 0; i < 20; ++i) {"
        "  var f = document.createElement('iframe');"
        "  f.srcdoc = '<p>' + i + '</p>';"
        "  box.appendChild(f);"
        "}"
        "</script></body></html>";

    TestEnv e;
    env_init(&e, backend, 300, 200, html);
    env_pump(&e, 20);

    CHECK(strstr(e.log.buf, "SHOULD_NOT_RUN") == NULL);
    CHECK(e.doc->iframe_total_count <= 16u);
    env_destroy(&e);

    /* Depth cap test: recursive JS iframe chain stops cleanly at max depth 4. */
    const char *nested =
        "<!DOCTYPE html><html><body><script>"
        "function spawn(n) {"
        "  if (n >= 6) return;"
        "  var f = document.createElement('iframe');"
        "  f.srcdoc = '<!DOCTYPE html><html><body><script>window.parent.spawnInto(document,' + (n + 1) + ');</' + 'script></body></html>';"
        "  document.body.appendChild(f);"
        "}"
        "window.spawnInto = function(doc, n) {"
        "  if (n >= 6) return;"
        "  var f = doc.createElement('iframe');"
        "  f.srcdoc = '<!DOCTYPE html><html><body><script>window.top.spawnInto(document,' + (n + 1) + ');</' + 'script></body></html>';"
        "  doc.body.appendChild(f);"
        "};"
        "spawn(0);"
        "</script></body></html>";
    env_init(&e, backend, 300, 200, nested);
    env_pump(&e, 30);
    /* Verify tree depth never exceeds 4. */
    AsterDocument *cur = e.doc;
    unsigned depth = 0;
    while (cur && cur->iframes && cur->iframes->child_doc) {
        ++depth;
        cur = cur->iframes->child_doc;
        CHECK(depth <= 4u);
    }
    CHECK(depth == 4u);
    env_destroy(&e);
    printf("PASS: test_sandbox_depth_and_active_caps (max_depth=%u)\n", depth);
}

static void test_named_target_and_location_navigation(AsterBackend backend)
{
    const char *html =
        "<!DOCTYPE html><html><body>"
        "<iframe id='t' name='viewer' srcdoc='<p id=v>initial</p>'></iframe>"
        "<a id='lnk' target='viewer' href='data:text/html,<script>window.parent.postMessage(\"NAV_OK\",\"*\");</script>'>go</a>"
        "<script>"
        "window.addEventListener('message', function(e){ console.log('GOT:' + e.data); });"
        "</script></body></html>";

    TestEnv e;
    env_init(&e, backend, 300, 200, html);
    env_pump(&e, 15);
    const char *click_js = "document.getElementById('lnk').click();";
    OK(aster_script_evaluate(e.script, click_js, strlen(click_js), "click.js", false));
    env_pump(&e, 25);
    CHECK(strstr(e.log.buf, "GOT:NAV_OK") != NULL);

    /* Now navigate cross-origin child via contentWindow.location.href! */
    const char *loc_js =
        "document.getElementById('t').contentWindow.location.href = "
        "'data:text/html,<script>window.parent.postMessage(\"LOC_OK\",\"*\");</script>';";
    OK(aster_script_evaluate(e.script, loc_js, strlen(loc_js), "loc.js", false));
    env_pump(&e, 25);
    CHECK(strstr(e.log.buf, "GOT:LOC_OK") != NULL);

    env_destroy(&e);
    printf("PASS: test_named_target_and_location_navigation\n");
}

#if NET_ENABLE && HTTP_ENABLE
static void test_xfo_and_csp_frame_ancestors(AsterBackend backend)
{
    TestEnv e;
    env_init(&e, backend, 200, 120, "<!DOCTYPE html><html><body><iframe id='f'></iframe></body></html>");
    env_pump(&e, 5);
    OK(dom_address_install(e.doc, "https://app.xiaoyunque.com/login", NULL));
    DomIframe *f = e.doc->iframes;
    CHECK(f != NULL);

    /* X-Frame-Options: DENY blocks everything. */
    AsterHttpHeader h_deny[] = { { "X-Frame-Options", "DENY" } };
    CHECK(!dom_iframe_check_frame_headers(f, "https://app.xiaoyunque.com/frame", h_deny, 1));

    /* X-Frame-Options: SAMEORIGIN allows same origin, blocks cross origin. */
    AsterHttpHeader h_same[] = { { "X-Frame-Options", "SAMEORIGIN" } };
    CHECK(dom_iframe_check_frame_headers(f, "https://app.xiaoyunque.com/frame", h_same, 1));
    CHECK(!dom_iframe_check_frame_headers(f, "https://captcha.example.com/v1", h_same, 1));

    /* Conflicting/invalid XFO fails closed. */
    AsterHttpHeader h_bad[] = { { "X-Frame-Options", "ALLOWALL" } };
    CHECK(!dom_iframe_check_frame_headers(f, "https://app.xiaoyunque.com/frame", h_bad, 1));

    /* CSP frame-ancestors overrides X-Frame-Options (even when XFO is DENY!). */
    AsterHttpHeader h_csp_allow[] = {
        { "X-Frame-Options", "DENY" },
        { "Content-Security-Policy", "default-src 'self'; frame-ancestors https://*.xiaoyunque.com" }
    };
    CHECK(dom_iframe_check_frame_headers(f, "https://captcha.example.com/v1", h_csp_allow, 2));

    /* CSP frame-ancestors 'none' blocks even same-origin. */
    AsterHttpHeader h_csp_none[] = {
        { "Content-Security-Policy", "frame-ancestors 'none'" }
    };
    CHECK(!dom_iframe_check_frame_headers(f, "https://app.xiaoyunque.com/frame", h_csp_none, 1));

    /* CSP frame-ancestors 'self' allows same-origin, blocks cross-origin. */
    AsterHttpHeader h_csp_self[] = {
        { "Content-Security-Policy", "frame-ancestors 'self'" }
    };
    CHECK(dom_iframe_check_frame_headers(f, "https://app.xiaoyunque.com/frame", h_csp_self, 1));
    CHECK(!dom_iframe_check_frame_headers(f, "https://captcha.example.com/v1", h_csp_self, 1));

    env_destroy(&e);
    printf("PASS: test_xfo_and_csp_frame_ancestors\n");
}
#endif

static void test_detached_context_and_pending_xorigin_identity(AsterBackend backend)
{
    const char *html =
        "<!DOCTYPE html><html><body>"
        "<script>"
        "var f = document.createElement('iframe');"
        "f.src = 'data:text/html,<script>window.parent.postMessage(\"XID_OK\",\"*\");</' + 'script>';"
        "document.body.appendChild(f);"
        "var savedCW = f.contentWindow;"
        "var f2 = document.createElement('iframe');"
        "document.body.appendChild(f2);"
        "var oldBlankWin = f2.contentWindow;"
        "f2.src = 'data:text/html,<script>window.parent.postMessage(\"REPLACED_OK\",\"*\");</' + 'script>';"
        "window.addEventListener('message', function(e) {"
        "  if (e.data === 'XID_OK') {"
        "    console.log('XID_MATCH:' + (e.source === savedCW));"
        "  } else if (e.data === 'REPLACED_OK') {"
        "    /* Access detached same-origin about:blank global after cross-origin replacement: must NOT crash! */"
        "    var a = oldBlankWin.top;"
        "    var b = oldBlankWin.parent;"
        "    var c = oldBlankWin.length;"
        "    oldBlankWin.postMessage('noop', '*');"
        "    console.log('DETACHED_CTX_SAFE:' + (a === null) + ':' + (b === null) + ':' + (c === null));"
        "  }"
        "});"
        "</script></body></html>";

    TestEnv e;
    env_init(&e, backend, 300, 200, html);
    env_pump(&e, 30);
    CHECK(strstr(e.log.buf, "XID_MATCH:true") != NULL);
    CHECK(strstr(e.log.buf, "DETACHED_CTX_SAFE:true:true:true") != NULL);
    env_destroy(&e);
    printf("PASS: test_detached_context_and_pending_xorigin_identity\n");
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    AsterBackend backend = aster_backend_compiled(ASTER_ROMAN) ? ASTER_ROMAN : (aster_backend_compiled(ASTER_CAIRO) ? ASTER_CAIRO : ASTER_THORVG);
    if (argc > 1) backend = !strcmp(argv[1], "roman") ? ASTER_ROMAN : (!strcmp(argv[1], "thorvg") ? ASTER_THORVG : ASTER_CAIRO);

    AsterBuildInfo info = aster_build_info();
    CHECK((info.features & ASTER_FEATURE_IFRAME) != 0u);

    test_same_origin_hybrid_and_uaf_safety(backend);
    test_cross_origin_captcha_modal_drag_and_hotplug(backend);
    test_sandbox_depth_and_active_caps(backend);
    test_named_target_and_location_navigation(backend);
#if NET_ENABLE && HTTP_ENABLE
    test_xfo_and_csp_frame_ancestors(backend);
#endif
    test_detached_context_and_pending_xorigin_identity(backend);
    printf("ALL IFRAME TESTS PASSED (%s)\n", backend == ASTER_ROMAN ? "roman" : (backend == ASTER_CAIRO ? "cairo" : "thorvg"));
    return 0;
}
