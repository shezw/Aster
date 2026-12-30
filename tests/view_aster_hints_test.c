/* Aster | Explicit --aster-* hints & cache verification | 2026-12-02
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "aster/script.h"
#include "aster/input.h"
#include "test_memory.h"

enum { WIDTH = 320, HEIGHT = 180, FRAMES = 8 };

static void eval(AsterScript *s, const char *code)
{ OK(aster_script_evaluate(s, code, strlen(code), "aster-hints-test.js", false)); }

static void log_error(void *unused, bool error, const char *message, size_t length)
{ (void)unused; if (error) fprintf(stderr, "%.*s\n", (int)length, message); CHECK(!error); }

static void compare_pixels(const uint32_t *a, const uint32_t *b, unsigned frame, unsigned tol)
{
    unsigned diff_count = 0, worst = 0;
    unsigned min_x = WIDTH, min_y = HEIGHT, max_x = 0, max_y = 0;
    for (size_t i = 0; i < (size_t)WIDTH * HEIGHT; ++i) {
        if (a[i] == b[i]) continue;
        unsigned d = 0;
        for (unsigned ch = 0; ch < 4; ++ch) {
            int ca = (int)((a[i] >> (ch * 8)) & 0xFFu);
            int cb = (int)((b[i] >> (ch * 8)) & 0xFFu);
            unsigned cd = (unsigned)(ca > cb ? ca - cb : cb - ca);
            if (cd > d) d = cd;
        }
        if (d > worst) worst = d;
        if (d > tol) {
            unsigned x = (unsigned)(i % WIDTH), y = (unsigned)(i / WIDTH);
            if (x < min_x) min_x = x; if (x > max_x) max_x = x;
            if (y < min_y) min_y = y; if (y > max_y) max_y = y;
            ++diff_count;
        }
    }
    if (diff_count > 0) {
        fprintf(stderr, "frame %u pixel mismatch: diff_count=%u worst=%u tol=%u bbox=(%u,%u)-(%u,%u)\n",
                frame, diff_count, worst, tol, min_x, min_y, max_x, max_y);
    }
    CHECK(diff_count == 0);
}

static const CssComputed *node_style_by_id(AsterView *v, const char *id)
{
    for (size_t i = 1; i < v->count; ++i) {
        AsterNode *n = v->nodes[i].node;
        if (!n || n->type != ASTER_NODE_ELEMENT) continue;
        for (size_t a = 0; a < n->attribute_count; ++a) {
            if (n->attributes[a].name.length == 2 &&
                memcmp(html_string(&n->attributes[a].name), "id", 2) == 0 &&
                n->attributes[a].value.length == strlen(id) &&
                memcmp(html_string(&n->attributes[a].value), id, strlen(id)) == 0) {
                return v->nodes[i].style;
            }
        }
    }
    return NULL;
}

static void run_strip_scenario(Aster *a, AsterBackend backend, bool hinted, uint8_t prefetch, uint32_t *frames)
{
    AsterDocument *doc; OK(aster_document_create(a, &doc));
    AsterScriptConfig js = {.log = log_error, .stack_limit = 4 * 1024 * 1024};
    AsterScript *script; OK(aster_script_create(doc, &js, &script));
    AsterViewFont font = {.path = "NotoSans-Regular.ttf", .family = "Test"};
    AsterViewConfig config; aster_view_config_init(&config);
    config.width = WIDTH; config.height = HEIGHT;
    config.fonts = &font; config.font_count = 1;
    config.backend = backend;
    AsterView *v; OK(aster_view_create(doc, &config, &v));

    char html[4096];
    snprintf(html, sizeof(html),
        "<!doctype html><style>"
        "*{box-sizing:border-box}"
        "body{margin:0;font:12px Test;color:#eee}"
        "#shell{width:320px;height:180px;display:flex;flex-direction:column;padding:8px;"
        "background:radial-gradient(circle at 30%% 20%%,#3a241b,#120f0d 75%%);%s}"
        "#toolbar{height:24px;display:flex;align-items:center;justify-content:space-between;margin-bottom:8px;%s}"
        "#vp{width:304px;height:132px;overflow:hidden;%s}"
        "#track{width:1400px;height:132px;display:flex;gap:8px;transform:translateX(0px);%s}"
        ".card{width:88px;height:124px;flex-shrink:0;border-radius:8px;padding:8px;"
        "background:#231c18;border:1px solid #44352c;display:flex;flex-direction:column;justify-content:space-between;%s}"
        ".card.alt{background:#2d1f1a;border-color:#69392a}"
        ".card-inner{font-size:11px;color:#e6c28b}"
        "#invalid-hint{--aster-container:bogus;--aster-item:bogus;--aster-isolation:bogus;--aster-overscan:-5px;--aster-cache-budget:0;--aster-prefetch:0;--aster-surface:gpu}"
        "#boundary-box{width:40px;height:16px;--aster-container:boundary}"
        "</style>"
        "<div id=shell>"
        "  <div id=toolbar><span id=counter>01-03</span><span id=boundary-box>B</span><span id=invalid-hint></span></div>"
        "  <div id=vp><div id=track></div></div>"
        "</div>",
        hinted ? "--aster-item:static;--aster-surface:auto;" : "",
        hinted ? "--aster-isolation:strict;" : "",
        hinted ? "--aster-container:viewport;" : "",
        hinted ? (prefetch ? "--aster-container:strip-x;--aster-overscan:96px;--aster-cache-budget:5;--aster-prefetch:1;"
                           : "--aster-container:strip-x;--aster-overscan:96px;--aster-cache-budget:5;--aster-prefetch:sync;")
               : "",
        hinted ? "--aster-item:card;--aster-isolation:strict;" : "");

    AsterHTMLParser *parser; OK(aster_html_parser_create(doc, NULL, NULL, &parser));
    OK(aster_html_parser_feed(parser, html, strlen(html), true));
    OK(aster_html_parser_destroy(parser));

    eval(script,
        "const track=document.getElementById('track');"
        "let s='';"
        "for(let i=0;i<14;i++)s+='<div id=\"c'+i+'\" class=\"card'+(i%2?' alt':'')+'\">"
        "<div class=\"card-inner\" id=\"ci'+i+'\">Dish '+i+'</div><div>#'+i+'</div></div>';"
        "track.innerHTML=s;");

    uint32_t *pixels = calloc((size_t)WIDTH * HEIGHT, sizeof(*pixels));
    CHECK(pixels);
    AsterDrawTarget dest = {pixels, WIDTH, HEIGHT, WIDTH};

    uint64_t scene_after_init = 0, trees_after_init = 0, reflows_before_text = 0;
    for (unsigned f = 0; f < FRAMES; ++f) {
        if (f == 1) {
            eval(script, "document.getElementById('track').style.transform='translateX(-96px)'");
        } else if (f == 2) {
            eval(script, "document.getElementById('track').style.transform='translateX(-288px)'");
        } else if (f == 3) {
            eval(script, "document.getElementById('track').style.transform='translateX(-520px)'");
        } else if (f == 4) {
            /* Scroll back to warm LRU cards. */
            eval(script, "document.getElementById('track').style.transform='translateX(-288px)'");
        } else if (f == 5) {
            /* Pointerup-style toolbar text update with changed width inside flex child (--aster-isolation: strict). */
            reflows_before_text = v->context_reflows;
            eval(script, "document.getElementById('counter').textContent='Items 04-06'");
        } else if (f == 6) {
            /* Mutate a visible cached card's internal text. */
            eval(script, "document.getElementById('ci4').textContent='Updated 4'");
        } else if (f == 7) {
            /* Fractional translation (smooth fling deceleration). */
            eval(script, "document.getElementById('track').style.transform='translateX(-302.5px)'");
        }

        OK(aster_view_render(v, dest));
        aster_view_presented(v);
        memcpy(frames + (size_t)f * WIDTH * HEIGHT, pixels, (size_t)WIDTH * HEIGHT * sizeof(*pixels));

        if (f == 0 && hinted) {
            scene_after_init = v->scene_builds;
            trees_after_init = v->tree_builds;

            /* Verify parsed --aster-* properties AND strict non-inheritance! */
            const CssComputed *sh = node_style_by_id(v, "shell");
            const CssComputed *tb = node_style_by_id(v, "toolbar");
            const CssComputed *vp = node_style_by_id(v, "vp");
            const CssComputed *tr = node_style_by_id(v, "track");
            const CssComputed *c0 = node_style_by_id(v, "c0");
            const CssComputed *ci0 = node_style_by_id(v, "ci0");
            const CssComputed *bd = node_style_by_id(v, "boundary-box");
            const CssComputed *inv = node_style_by_id(v, "invalid-hint");
            CHECK(sh && sh->aster.item == ASTER_ITEM_STATIC);
            CHECK(tb && tb->aster.isolation == ASTER_ISOLATION_STRICT);
            CHECK(vp && vp->aster.container == ASTER_CONTAINER_VIEWPORT);
            CHECK(tr && tr->aster.container == ASTER_CONTAINER_STRIP_X);
            CHECK(tr->aster.overscan_mode == ASTER_OVERSCAN_PX && tr->aster.overscan == 96.0f);
            CHECK(tr->aster.budget_mode == ASTER_BUDGET_ITEMS && tr->aster.cache_budget == 5);
            CHECK(tr->aster.prefetch == prefetch);
            CHECK(c0 && c0->aster.item == ASTER_ITEM_CARD && c0->aster.isolation == ASTER_ISOLATION_STRICT);
            /* Strict non-inheritance: child of card has zero aster hints! */
            CHECK(ci0 && ci0->aster.item == ASTER_ITEM_NONE && ci0->aster.isolation == ASTER_ISOLATION_NONE &&
                  ci0->aster.container == ASTER_CONTAINER_NONE);
            /* --aster-container: boundary implies strict isolation. */
            CHECK(bd && bd->aster.container == ASTER_CONTAINER_BOUNDARY && bd->aster.isolation == ASTER_ISOLATION_STRICT);
            /* Invalid hints fail closed to defaults and flag ASTER_HINT_INVALID. */
            CHECK(inv && inv->aster.container == ASTER_CONTAINER_NONE && inv->aster.item == ASTER_ITEM_NONE &&
                  inv->aster.isolation == ASTER_ISOLATION_NONE && (inv->aster.flags & ASTER_HINT_INVALID));

            /* Verify standard CSS getComputedStyle still exposes inherited custom properties cleanly. */
            eval(script, "if(getComputedStyle(document.getElementById('c0')).getPropertyValue('--aster-item').trim()!=='card')throw Error('cssom');");

            /* Verify strip & static registered and offscreen cards were NOT painted. */
            CHECK(v->strip_count == 1);
            CHECK(v->static_count == 1);
            AsterCompositorStats st = aster_view_compositor_stats(v);
            CHECK(st.group_captures > 0);
        }
        if (hinted && (f == 1 || f == 2 || f == 3 || f == 4 || f == 7)) {
            if (v->scene_builds != scene_after_init)
                fprintf(stderr, "FAIL prefetch=%u frame=%u scene_builds=%llu init=%llu\n",
                        prefetch, f, (unsigned long long)v->scene_builds, (unsigned long long)scene_after_init);
            /* Drag frames must NEVER trigger full scene rebuild! */
            CHECK(v->scene_builds == scene_after_init);
            CHECK(v->tree_builds == trees_after_init);
        }
        if (hinted && f == 5) {
            /* Toolbar text update must take local isolated boundary path (no full tree/scene rebuild)! */
            CHECK(v->tree_builds == trees_after_init);
            CHECK(v->scene_builds == scene_after_init);
            CHECK(v->context_reflows > reflows_before_text);
        }
        if (hinted && f == 6) {
            /* Mutating text inside a cached card must stay local (no full tree/scene rebuild)! */
            CHECK(v->tree_builds == trees_after_init);
            CHECK(v->scene_builds == scene_after_init);
        }
    }

    if (hinted) {
        AsterCompositorStats st = aster_view_compositor_stats(v);
        CHECK(st.group_reuses > 0);
        CHECK(st.evictions > 0); /* 14 cards scrolled past budget=5 must evict LRU entries */
        /* Verify trim cleanly releases all cached textures. */
        view_compositor_trim(v);
        CHECK(v->compositor.aster_bytes == 0);
        CHECK(v->compositor.aster_first == NULL);
    }

    free(pixels);
    OK(aster_view_destroy(v));
    OK(aster_script_destroy(script));
    OK(aster_document_destroy(doc));
}

static void test_policy_aligned_xscroll_and_hover_skip(Aster *a, AsterBackend backend)
{
    AsterDocument *doc; OK(aster_document_create(a, &doc));
    AsterScriptConfig js = {.log = log_error, .stack_limit = 4 * 1024 * 1024};
    AsterScript *script; OK(aster_script_create(doc, &js, &script));
    AsterViewFont font = {.path = "NotoSans-Regular.ttf", .family = "Test"};
    AsterViewConfig config; aster_view_config_init(&config);
    config.width = WIDTH; config.height = HEIGHT;
    config.fonts = &font; config.font_count = 1;
    config.backend = backend;
    AsterView *v; OK(aster_view_create(doc, &config, &v));

    const char *html =
        "<!doctype html><style>"
        "*{box-sizing:border-box}body{margin:0;font:12px Test;background:#111;color:#fff}"
        "#vp{width:320px;height:140px;overflow:hidden;--aster-container:viewport}"
        "#xtrack{width:640px;height:140px;display:flex;gap:8px;padding:8px;transform:translateX(0px);user-select:none;"
        "--aster-xscroll:strict;--aster-cache-budget:6}"
        ".el{width:120px;height:124px;flex-shrink:0;background:#223040;padding:8px;--aster-element:card}"
        ".el:hover{background:#cc3322}"
        "#ybox{width:100px;height:20px;--aster-yscroll:snap}"
        "#fbox{width:100px;height:20px;--aster-xscroll:auto;--aster-scroll-policy:freeze-children}"
        "#lbox{width:60px;height:20px;--aster-element:layer}"
        "#nbox{width:60px;height:20px;--aster-layer:none}"
        "</style>"
        "<div id=vp><div id=xtrack>"
        "  <div id=e0 class=el><span id=e0t>Item 0</span></div>"
        "  <div id=e1 class=el><span id=e1t>Item 1</span></div>"
        "  <div id=e2 class=el><span id=e2t>Item 2</span></div>"
        "</div></div>"
        "<div id=ybox></div><div id=fbox></div><div id=lbox></div><div id=nbox></div>";

    AsterHTMLParser *parser; OK(aster_html_parser_create(doc, NULL, NULL, &parser));
    OK(aster_html_parser_feed(parser, html, strlen(html), true));
    OK(aster_html_parser_destroy(parser));

    uint32_t *pixels = calloc((size_t)WIDTH * HEIGHT, sizeof(*pixels));
    CHECK(pixels != NULL);
    AsterDrawTarget dest = {pixels, WIDTH, HEIGHT, WIDTH};
    OK(aster_view_render(v, dest));
    aster_view_presented(v);

    /* Verify Phase 3 policy-aligned parsing & non-inheritance. */
    const CssComputed *xt = node_style_by_id(v, "xtrack");
    const CssComputed *e0 = node_style_by_id(v, "e0");
    const CssComputed *e0t = node_style_by_id(v, "e0t");
    const CssComputed *yb = node_style_by_id(v, "ybox");
    const CssComputed *fb = node_style_by_id(v, "fbox");
    const CssComputed *lb = node_style_by_id(v, "lbox");
    const CssComputed *nb = node_style_by_id(v, "nbox");
    CHECK(xt && xt->aster.container == ASTER_CONTAINER_STRIP_X &&
          xt->aster.scroll_policy == ASTER_SCROLL_POLICY_SKIP_EFFECTS);
    CHECK(e0 && e0->aster.item == ASTER_ITEM_CARD);
    CHECK(e0t && e0t->aster.item == ASTER_ITEM_NONE && e0t->aster.scroll_policy == ASTER_SCROLL_POLICY_AUTO);
    CHECK(yb && yb->aster.container == ASTER_CONTAINER_STRIP_Y &&
          yb->aster.scroll_policy == ASTER_SCROLL_POLICY_SKIP_EFFECTS);
    CHECK(fb && fb->aster.container == ASTER_CONTAINER_STRIP_X &&
          fb->aster.scroll_policy == ASTER_SCROLL_POLICY_FREEZE_CHILDREN);
    CHECK(lb && lb->aster.layer == ASTER_LAYER_FORCE);
    CHECK(nb && nb->aster.layer == ASTER_LAYER_NONE);
    CHECK(v->strip_count >= 1);

    /* 1) Normal pointer move over e0 (buttons=0): :hover activates on e0. */
    AsterInput mv0 = {.type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_MOUSE,
                      .pointer_id = 1, .button = -1, .x = 50.0f, .y = 50.0f, .buttons = 0, .timestamp_ns = 1000000};
    OK(aster_input_post(a, &mv0));
    OK(aster_pump(a, 256, NULL));
    OK(aster_view_render(v, dest));
    aster_view_presented(v);
    e0 = node_style_by_id(v, "e0");
    CHECK(e0 && view_paint_color(e0, CSS_BACKGROUND_COLOR).r == 0xCC);

    /* 2) Pointer down on e0, then drag over e1 (buttons=1): skip-effects freezes :hover! */
    AsterInput dn0 = {.type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_MOUSE,
                      .pointer_id = 1, .button = 0, .buttons = 1, .x = 50.0f, .y = 50.0f, .timestamp_ns = 2000000};
    OK(aster_input_post(a, &dn0));
    OK(aster_pump(a, 256, NULL));
    OK(aster_view_render(v, dest));
    aster_view_presented(v);
    uint64_t scenes_before = v->scene_builds;
    AsterInput drag1 = {.type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_MOUSE,
                        .pointer_id = 1, .button = -1, .buttons = 1, .x = 180.0f, .y = 50.0f, .timestamp_ns = 3000000};
    OK(aster_input_post(a, &drag1));
    OK(aster_pump(a, 256, NULL));
    OK(aster_view_render(v, dest));
    aster_view_presented(v);
    const CssComputed *e1 = node_style_by_id(v, "e1");
    CHECK(e1 && view_paint_color(e1, CSS_BACKGROUND_COLOR).r == 0x22); /* e1 did NOT hover during drag! */
    CHECK(v->scene_builds == scenes_before);

    /* 3) Pointer up over e1 (buttons=0): :hover resumes normally on e1. */
    AsterInput up1 = {.type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_MOUSE,
                      .pointer_id = 1, .button = 0, .buttons = 0, .x = 180.0f, .y = 50.0f, .timestamp_ns = 4000000};
    OK(aster_input_post(a, &up1));
    OK(aster_pump(a, 256, NULL));
    OK(aster_view_render(v, dest));
    aster_view_presented(v);
    e1 = node_style_by_id(v, "e1");
    CHECK(e1 && view_paint_color(e1, CSS_BACKGROUND_COLOR).r == 0xCC); /* Hover restored after release! */

    free(pixels);
    OK(aster_view_destroy(v));
    OK(aster_script_destroy(script));
    OK(aster_document_destroy(doc));
}

int main(int argc, char **argv)
{
    CHECK(argc >= 3);
    AsterBackend backend = (!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    TestMemory mem = {0};
    Aster *a = test_instance(&mem);
    OK(aster_mount(a, argv[1]));
    size_t base = aster_memory_stats(a).live_bytes;

    uint32_t *plain = calloc((size_t)FRAMES * WIDTH * HEIGHT, sizeof(*plain));
    uint32_t *hinted_sync = calloc((size_t)FRAMES * WIDTH * HEIGHT, sizeof(*hinted_sync));
    uint32_t *hinted_paced = calloc((size_t)FRAMES * WIDTH * HEIGHT, sizeof(*hinted_paced));
    CHECK(plain && hinted_sync && hinted_paced);

    run_strip_scenario(a, backend, false, 0, plain);
    CHECK(aster_memory_stats(a).live_bytes == base);
    run_strip_scenario(a, backend, true, 0, hinted_sync);
    CHECK(aster_memory_stats(a).live_bytes == base);
    run_strip_scenario(a, backend, true, 1, hinted_paced);
    CHECK(aster_memory_stats(a).live_bytes == base);
    test_policy_aligned_xscroll_and_hover_skip(a, backend);
    CHECK(aster_memory_stats(a).live_bytes == base);

    for (unsigned f = 0; f < FRAMES; ++f) {
        /* Integer frames must match within 2 LSB; fractional 0.5px frame allows bilinear AA delta
         * (ThorVG software rasterizer shifts 0.5px picture vs vector stroke AA by up to ~90 LSB). */
        unsigned tol = (f == 7) ? (backend == ASTER_THORVG ? 96 : 32) : 2;
        compare_pixels(plain + (size_t)f * WIDTH * HEIGHT, hinted_sync + (size_t)f * WIDTH * HEIGHT, f, tol);
        compare_pixels(plain + (size_t)f * WIDTH * HEIGHT, hinted_paced + (size_t)f * WIDTH * HEIGHT, f, tol);
    }

    free(plain);
    free(hinted_sync);
    free(hinted_paced);
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
    return 0;
}
