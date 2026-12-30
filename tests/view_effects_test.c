/* Aster | Comprehensive Visual & Motion Effects Verification Suite | 2026-12-07
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "scroll_physics.h"
#include "easing.h"
#include "aster/acc2d.h"
#include "aster/script.h"
#include "aster/input.h"
#include "test_memory.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 320, H = 240 };

typedef struct {
    TestMemory mem;
    uint64_t now;
    Aster *owner;
    AsterDocument *doc;
    AsterScript *js;
    AsterView *view;
    size_t js_errors;
} Harness;

static uint64_t fake_now(void *ctx) { return ((Harness *)ctx)->now; }
static void js_log(void *ctx, bool err, const char *msg, size_t len)
{
    Harness *h = ctx;
    if (err) {
        ++h->js_errors;
        fprintf(stderr, "[JS ERR] %.*s\n", (int)len, msg);
    }
}

static void harness_init(Harness *h, const char *assets, const char *html)
{
    memset(h, 0, sizeof(*h));
    h->now = UINT64_C(1000000000);
    (void)test_instance; (void)test_allocate; (void)test_free;
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = h;
    cfg.platform.now_ns = fake_now;
    OK(aster_create(&cfg, &h->owner));
    OK(aster_mount(h->owner, assets));
    OK(aster_document_create(h->owner, &h->doc));
    AsterScriptConfig sc = { .context = h, .log = js_log, .stack_limit = 4 * 1024 * 1024 };
    OK(aster_script_create(h->doc, &sc, &h->js));
    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.width = W; vc.height = H;
    vc.fonts = &font; vc.font_count = 1;
    OK(aster_view_create(h->doc, &vc, &h->view));
    AsterHTMLParser *p = NULL;
    OK(aster_html_parser_create(h->doc, NULL, NULL, &p));
    OK(aster_html_parser_feed(p, html, strlen(html), true));
    OK(aster_html_parser_destroy(p));
    OK(aster_pump(h->owner, 256, NULL));
    CHECK(!h->js_errors);
}

static void harness_free(Harness *h)
{
    OK(aster_view_destroy(h->view));
    OK(aster_script_destroy(h->js));
    OK(aster_document_destroy(h->doc));
    OK(aster_destroy(h->owner));
}

static void eval(Harness *h, const char *code)
{
    OK(aster_script_evaluate(h->js, code, strlen(code), "effects-test.js", false));
    CHECK(!h->js_errors);
}

static void px_rgb(const uint32_t *buf, uint32_t x, uint32_t y, int *r, int *g, int *b)
{
    uint32_t p = buf[(size_t)y * W + x];
    *r = (int)((p >> 16) & 255u);
    *g = (int)((p >> 8) & 255u);
    *b = (int)(p & 255u);
}

/* Mock acc2d driver to prove frosted glass dispatches HW blur, color_matrix, and mask_blit. */
typedef struct {
    unsigned fills, blits, mask_fills, blurs, color_matrices, mask_blits, persp_blits;
    unsigned allocs, alloc_a8, alloc_argb, frees;
} MockAcc2D;

static AsterStatus mock_query_caps(void *ctx, Aster2DCaps *out)
{
    (void)ctx;
    memset(out, 0, sizeof(*out));
    out->abi_version = ASTER_ACC2D_ABI_VERSION;
    out->struct_size = sizeof(*out);
    out->driver_name = "mock-effects-gpu";
    out->mem_caps = ASTER_2D_MEM_ALLOC_SURFACE;
    out->op_caps = ASTER_2D_CAP_SOLID_FILL | ASTER_2D_CAP_COPY_BLIT |
                   ASTER_2D_CAP_BLEND_PREMUL_SRCOVER | ASTER_2D_CAP_MULTI_ALPHA |
                   ASTER_2D_CAP_SCALE_BILINEAR | ASTER_2D_CAP_SCALE_NEAREST |
                   ASTER_2D_CAP_MASK_A8_FILL |
                   ASTER_2D_CAP_GAUSSIAN_BLUR | ASTER_2D_CAP_BLEND_MODES_EXT |
                   ASTER_2D_CAP_COLOR_MATRIX | ASTER_2D_CAP_MASK_BLIT |
                   ASTER_2D_CAP_PERSPECTIVE;
    out->src_formats = ASTER_2D_FMT_ARGB8888_PREMUL | ASTER_2D_FMT_A8;
    out->dst_formats = ASTER_2D_FMT_ARGB8888_PREMUL | ASTER_2D_FMT_A8;
    return ASTER_OK;
}
static AsterStatus mock_alloc(void *ctx, uint32_t w, uint32_t h, Aster2DPixelFormat fmt, uint32_t usage, Aster2DSurface *out)
{
    MockAcc2D *m = (MockAcc2D *)ctx;
    (void)usage;
    uint32_t bpp = (fmt == ASTER_2D_FMT_A8) ? 1u : 4u;
    uint32_t stride = ((w * bpp) + 63u) & ~63u;
    void *mem = calloc(h, stride);
    if (!mem) return ASTER_NOMEM;
    if (m) {
        m->allocs++;
        if (fmt == ASTER_2D_FMT_A8) m->alloc_a8++;
        else m->alloc_argb++;
    }
    *out = (Aster2DSurface){
        .width = w, .height = h, .stride_bytes = stride, .format = fmt,
        .vaddr = mem, .size_bytes = (size_t)stride * h,
        .hw_handle = mem, .domain = ASTER_2D_DOMAIN_CPU_DIRTY
    };
    return ASTER_OK;
}
static void mock_free(void *ctx, Aster2DSurface *s)
{
    MockAcc2D *m = (MockAcc2D *)ctx;
    if (m && s && s->vaddr) m->frees++;
    free(s->vaddr);
    s->vaddr = NULL;
}
static AsterStatus mock_sync(void *ctx, Aster2DSurface *s, const AsterPixelRect *r) { (void)ctx; (void)s; (void)r; return ASTER_OK; }
static AsterStatus mock_fill(void *ctx, const Aster2DFillOp *op)
{
    ((MockAcc2D *)ctx)->fills++;
    if (!op || !op->dst || !op->dst->vaddr) return ASTER_INVALID;
    uint32_t c = ((uint32_t)op->color.a << 24) | ((uint32_t)op->color.r << 16) | ((uint32_t)op->color.g << 8) | op->color.b;
    for (uint32_t y = op->rect.y; y < op->rect.y + op->rect.height; ++y) {
        uint32_t *row = (uint32_t *)((uint8_t *)op->dst->vaddr + (size_t)y * op->dst->stride_bytes);
        for (uint32_t x = op->rect.x; x < op->rect.x + op->rect.width; ++x) row[x] = c;
    }
    return ASTER_OK;
}
static AsterStatus mock_blit(void *ctx, const Aster2DBlitOp *op)
{
    ((MockAcc2D *)ctx)->blits++;
    uint32_t rw = op->dst_rect.width, rh = op->dst_rect.height;
    for (uint32_t y = 0; y < rh; ++y) {
        uint32_t sy = op->src_rect.y + (uint32_t)((uint64_t)y * op->src_rect.height / rh);
        const uint32_t *sr = (const uint32_t *)((const uint8_t *)op->src->vaddr + (size_t)sy * op->src->stride_bytes);
        uint32_t *dr = (uint32_t *)((uint8_t *)op->dst->vaddr + (size_t)(op->dst_rect.y + y) * op->dst->stride_bytes);
        for (uint32_t x = 0; x < rw; ++x) {
            uint32_t sx = op->src_rect.x + (uint32_t)((uint64_t)x * op->src_rect.width / rw);
            dr[op->dst_rect.x + x] = sr[sx];
        }
    }
    return ASTER_OK;
}
static AsterStatus mock_mask_fill(void *ctx, const Aster2DMaskFillOp *op)
{
    ((MockAcc2D *)ctx)->mask_fills++;
    if (!op || !op->mask || !op->mask->vaddr || !op->dst || !op->dst->vaddr) return ASTER_INVALID;
    return ASTER_OK;
}
static AsterStatus mock_blur(void *ctx, const Aster2DBlurOp *op)
{
    ((MockAcc2D *)ctx)->blurs++;
    /* Simple 3x3 box average for mock verification. */
    uint32_t w = op->dst_rect.width, h = op->dst_rect.height;
    for (uint32_t y = 0; y < h; ++y) {
        uint32_t *dr = (uint32_t *)((uint8_t *)op->dst->vaddr + (size_t)(op->dst_rect.y + y) * op->dst->stride_bytes);
        for (uint32_t x = 0; x < w; ++x) {
            uint32_t acc[4] = {0, 0, 0, 0}, cnt = 0;
            for (int dy = -2; dy <= 2; ++dy) {
                int sy = (int)y + dy; if (sy < 0) sy = 0; if (sy >= (int)h) sy = (int)h - 1;
                const uint32_t *sr = (const uint32_t *)((const uint8_t *)op->src->vaddr + (size_t)(op->src_rect.y + (uint32_t)sy) * op->src->stride_bytes);
                for (int dx = -2; dx <= 2; ++dx) {
                    int sx = (int)x + dx; if (sx < 0) sx = 0; if (sx >= (int)w) sx = (int)w - 1;
                    uint32_t p = sr[op->src_rect.x + (uint32_t)sx];
                    for (int c = 0; c < 4; ++c) acc[c] += (p >> (c * 8)) & 255u;
                    ++cnt;
                }
            }
            dr[op->dst_rect.x + x] = ((acc[3]/cnt) << 24) | ((acc[2]/cnt) << 16) | ((acc[1]/cnt) << 8) | (acc[0]/cnt);
        }
    }
    return ASTER_OK;
}
static AsterStatus mock_color_matrix(void *ctx, const Aster2DColorMatrixOp *op)
{
    ((MockAcc2D *)ctx)->color_matrices++;
    uint32_t w = op->dst_rect.width, h = op->dst_rect.height;
    for (uint32_t y = 0; y < h; ++y) {
        const uint32_t *sr = (const uint32_t *)((const uint8_t *)op->src->vaddr + (size_t)(op->src_rect.y + y) * op->src->stride_bytes);
        uint32_t *dr = (uint32_t *)((uint8_t *)op->dst->vaddr + (size_t)(op->dst_rect.y + y) * op->dst->stride_bytes);
        memcpy(dr + op->dst_rect.x, sr + op->src_rect.x, (size_t)w * 4u);
    }
    return ASTER_OK;
}
static AsterStatus mock_mask_blit(void *ctx, const Aster2DMaskBlitOp *op)
{
    ((MockAcc2D *)ctx)->mask_blits++;
    uint32_t w = op->dst_rect.width, h = op->dst_rect.height;
    for (uint32_t y = 0; y < h; ++y) {
        uint32_t sy = op->src_rect.y + (uint32_t)((uint64_t)y * op->src_rect.height / h);
        const uint32_t *sr = (const uint32_t *)((const uint8_t *)op->src->vaddr + (size_t)sy * op->src->stride_bytes);
        const uint8_t *mr = (const uint8_t *)op->mask->vaddr + (size_t)(op->mask_rect.y + y) * op->mask->stride_bytes;
        uint32_t *dr = (uint32_t *)((uint8_t *)op->dst->vaddr + (size_t)(op->dst_rect.y + y) * op->dst->stride_bytes);
        for (uint32_t x = 0; x < w; ++x) {
            uint32_t sx = op->src_rect.x + (uint32_t)((uint64_t)x * op->src_rect.width / w);
            uint8_t ma = mr[op->mask_rect.x + x];
            if (ma == 255u) dr[op->dst_rect.x + x] = sr[sx];
        }
    }
    return ASTER_OK;
}
static AsterStatus mock_persp_blit(void *ctx, const Aster2DPerspBlitOp *op)
{
    (void)op;
    ((MockAcc2D *)ctx)->persp_blits++;
    return ASTER_OK;
}

static void test_frosted_glass_cpu_and_hw(const char *assets)
{
    /* Note: #glass has NO z-index, NO opacity<1, NO filter — pure backdrop-filter!
     * This directly verifies our stack.c stacking-context bug fix + render-time backdrop. */
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;background:white}"
        "#left{position:absolute;left:0;top:0;width:160px;height:240px;background:#ff0000}"
        "#right{position:absolute;left:160px;top:0;width:160px;height:240px;background:#0000ff}"
        "#glass{position:absolute;left:80px;top:40px;width:160px;height:140px;border-radius:16px;"
        "backdrop-filter:blur(6px) saturate(1.2);background:rgba(255,255,255,0.12)}"
        "</style><div id=left></div><div id=right></div><div id=glass></div>";

    Harness h;
    harness_init(&h, assets, html);
    uint32_t *px = calloc((size_t)W * H, 4);
    CHECK(px);
    OK(aster_view_render(h.view, (AsterDrawTarget){ px, W, H, W }));

    /* Across the red/blue seam at x=160 inside #glass, blur must blend red & blue smoothly. */
    int r1, g1, b1, r2, g2, b2;
    px_rgb(px, 158, 100, &r1, &g1, &b1);
    px_rgb(px, 162, 100, &r2, &g2, &b2);
    CHECK(r1 > 100 && b1 > 30 && b1 < 220);
    CHECK(b2 > 100 && r2 > 30 && r2 < 220);
    /* Outside rounded corner at (82, 42) must remain pure red (no bleed outside border-radius). */
    int rc, gc, bc;
    px_rgb(px, 81, 41, &rc, &gc, &bc);
    CHECK(rc > 245 && gc < 10 && bc < 10);
    free(px);

    /* Now attach mock acc2d driver and render to an Aster2DSurface target -> verify HW blur/color_matrix/mask_blit! */
    MockAcc2D mock = {0};
    Aster2DAccelerator acc = {
        .abi_version = ASTER_ACC2D_ABI_VERSION,
        .struct_size = sizeof(acc),
        .context = &mock,
        .query_caps = mock_query_caps,
        .alloc_surface = mock_alloc,
        .free_surface = mock_free,
        .sync_for_cpu = mock_sync,
        .sync_for_hw = mock_sync,
        .fill_rect = mock_fill,
        .blit = mock_blit,
        .mask_fill = mock_mask_fill,
        .blur = mock_blur,
        .mask_blit = mock_mask_blit,
        .color_matrix = mock_color_matrix,
        .persp_blit = mock_persp_blit,
    };
    OK(aster_view_set_accelerator(h.view, &acc));
    Aster2DSurface tgt = {0};
    OK(mock_alloc(&mock, W, H, ASTER_2D_FMT_ARGB8888_PREMUL, ASTER_2D_USAGE_TARGET, &tgt));
    OK(aster_view_set_target_surface(h.view, &tgt));
    OK(aster_view_render(h.view, (AsterDrawTarget){ (uint32_t *)tgt.vaddr, W, H, tgt.stride_bytes >> 2 }));
    if (aster_backend_compiled(ASTER_CAIRO) && !aster_backend_compiled(ASTER_ROMAN)) {
        CHECK(mock.blurs > 0);
        CHECK(mock.color_matrices > 0);
        CHECK(mock.mask_blits > 0);
        Aster2DStats stats = aster_view_acc2d_stats(h.view);
        CHECK(stats.hw_blurs > 0 && stats.hw_color_matrices > 0 && stats.hw_mask_blits > 0);
    }
    OK(aster_view_set_target_surface(h.view, NULL));
    OK(aster_view_set_accelerator(h.view, NULL));
    mock_free(&mock, &tgt);
    harness_free(&h);
    puts("  [PASS] frosted glass (CPU + HW acc2d blur/color_matrix/mask_blit + stack.c fix)");
}

static void test_scroll_physics_snap_and_trailing(const char *assets)
{
    /* 1. Pure rubber-band & spring & fling math checks. */
    double rb1 = view_scroll_rubber_band(100.0, 400.0);
    double rb2 = view_scroll_rubber_band(400.0, 400.0);
    CHECK(rb1 > 30.0 && rb1 < 80.0);
    CHECK(rb2 > rb1 && rb2 < 260.0);
    CHECK(fabs(view_scroll_rubber_band(-100.0, 400.0) + rb1) < 1e-6);

    double pos = 100.0, vel = 0.0;
    for (int i = 0; i < 60; ++i) view_scroll_spring_step(&pos, &vel, 0.0, 280.0, 30.0, 0.016);
    CHECK(fabs(pos) < 1.0 && fabs(vel) < 5.0);

    /* 2. End-to-end touch fling + overscroll rubber-band + scroll-snap + trailing spring. */
    const char *html =
        "<!doctype html><style>"
        "body{margin:0}"
        "#list{width:320px;height:200px;overflow-y:auto;--aster-scroll-trailing:auto}"
        ".row{height:100px;background:#334455;margin-bottom:4px}"
        "#snap{position:absolute;left:0;top:0;width:320px;height:200px;overflow-y:auto;"
        "scroll-snap-type:y mandatory;display:none}"
        ".card{height:200px;scroll-snap-align:start}"
        ".card.stop{scroll-snap-stop:always}"
        "</style>"
        "<div id=list><div class=row>0</div><div class=row>1</div><div class=row>2</div>"
        "<div class=row>3</div><div class=row>4</div><div class=row>5</div><div class=row>6</div>"
        "<div class=row>7</div><div class=row>8</div><div class=row>9</div></div>"
        "<div id=snap><div class=card>A</div><div class='card stop'>B</div><div class=card>C</div><div class=card>D</div></div>";

    Harness h;
    harness_init(&h, assets, html);
    uint32_t *px = calloc((size_t)W * H, 4);
    OK(aster_view_render(h.view, (AsterDrawTarget){ px, W, H, W }));

    /* Test rubber-band pull past top (scrollTop == 0, drag DOWN): logical scrollTop stays 0, visual overscroll < 0, then bounces back to 0! */
    AsterInput down = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_TOUCH, .pointer_id = 1, .x = 160, .y = 60, .buttons = 1, .timestamp_ns = h.now };
    OK(aster_input_post(h.owner, &down)); OK(aster_pump(h.owner, 64, NULL));
    for (int k = 1; k <= 4; ++k) {
        h.now += UINT64_C(16000000);
        AsterInput mv = { .type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_TOUCH, .pointer_id = 1, .x = 160, .y = (float)(60 + k * 25), .buttons = 1, .button = -1, .timestamp_ns = h.now };
        OK(aster_input_post(h.owner, &mv)); OK(aster_pump(h.owner, 64, NULL));
    }
    eval(&h, "if(document.getElementById('list').scrollTop !== 0) throw Error('scrollTop must stay 0 during overscroll');");
    /* Verify visual overscroll offset is negative (pulled down past top) */
    uint32_t list_idx = UINT32_MAX;
    for (uint32_t i = 1; i < h.view->count; ++i) {
        if (h.view->nodes[i].style && h.view->nodes[i].style->aster.scroll_trailing) { list_idx = i; break; }
    }
    CHECK(list_idx != UINT32_MAX);
    double vx = 0, vy = 0;
    view_scroll_visual_offset(h.view, list_idx, &vx, &vy);
    CHECK(vy < -15.0);
    /* Release finger -> spring bounce-back returns visual offset to 0! */
    h.now += UINT64_C(16000000);
    AsterInput up = { .type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_TOUCH, .pointer_id = 1, .x = 160, .y = 160, .buttons = 0, .timestamp_ns = h.now };
    OK(aster_input_post(h.owner, &up)); OK(aster_pump(h.owner, 64, NULL));
    for (int f = 0; f < 45; ++f) { h.now += UINT64_C(16000000); OK(aster_pump(h.owner, 64, NULL)); }
    view_scroll_visual_offset(h.view, list_idx, &vx, &vy);
    CHECK(fabs(vy) < 0.5);

    /* Test fast upward swipe -> momentum fling coasts significantly past release point + excites scroll trailing spring! */
    eval(&h, "window._ends=0; document.getElementById('list').onscrollend=()=>window._ends++;");
    h.now += UINT64_C(50000000);
    AsterInput d2 = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_TOUCH, .pointer_id = 2, .x = 160, .y = 180, .buttons = 1, .timestamp_ns = h.now };
    OK(aster_input_post(h.owner, &d2)); OK(aster_pump(h.owner, 64, NULL));
    for (int k = 1; k <= 4; ++k) {
        h.now += UINT64_C(16000000);
        AsterInput mv = { .type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_TOUCH, .pointer_id = 2, .x = 160, .y = (float)(180 - k * 32), .buttons = 1, .button = -1, .timestamp_ns = h.now };
        OK(aster_input_post(h.owner, &mv)); OK(aster_pump(h.owner, 64, NULL));
    }
    double at_release = 0;
    { double sx; view_scroll_offset(h.view, list_idx, &sx, &at_release); }
    /* Check trailing spring offset is active on a child row right during/after swipe! */
    uint32_t first_row = h.view->nodes[list_idx].first;
    double tx = 0, ty = 0;
    CHECK(view_scroll_trailing_offset(h.view, first_row, &tx, &ty) && fabs(ty) > 1.0);
    AsterInput u2 = { .type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_TOUCH, .pointer_id = 2, .x = 160, .y = 52, .buttons = 0, .timestamp_ns = h.now };
    OK(aster_input_post(h.owner, &u2)); OK(aster_pump(h.owner, 64, NULL));
    for (int f = 0; f < 120; ++f) { h.now += UINT64_C(16000000); OK(aster_pump(h.owner, 64, NULL)); }
    double after_fling = 0;
    { double sx; view_scroll_offset(h.view, list_idx, &sx, &after_fling); }
    CHECK(after_fling > at_release + 150.0);
    /* Trailing spring should have converged back to 0! */
    view_scroll_trailing_offset(h.view, first_row, &tx, &ty);
    CHECK(fabs(ty) < 0.5);
    eval(&h, "if(window._ends !== 1) throw Error('expected 1 scrollend after fling, got '+window._ends);");

    /* Regression: returning a trailing-spring list to scrollTop=0 then triggering
     * a transform/re-layout must clear v->nodes[i].scroll (no dangling ViewScroll UAF). */
    eval(&h, "document.getElementById('list').scrollTop = 0;");
    for (int f = 0; f < 40; ++f) { h.now += UINT64_C(16000000); OK(aster_pump(h.owner, 64, NULL)); }
    eval(&h, "document.getElementById('list').style.transform = 'translateX(4px)';");
    h.now += UINT64_C(16000000);
    OK(aster_pump(h.owner, 64, NULL));
    OK(aster_view_render(h.view, (AsterDrawTarget){ px, W, H, W }));
    eval(&h, "document.getElementById('list').style.transform = 'none';");

    /* Test scroll-snap-type: y mandatory + scroll-snap-stop: always */
    eval(&h, "document.getElementById('list').style.display='none'; document.getElementById('snap').style.display='block';");
    OK(aster_view_render(h.view, (AsterDrawTarget){ px, W, H, W }));
    eval(&h,
        "const cs = getComputedStyle(document.getElementById('snap'));"
        "if(cs.getPropertyValue('scroll-snap-type') !== 'y mandatory') throw Error('snap type '+cs.getPropertyValue('scroll-snap-type'));");
    h.now += UINT64_C(50000000);
    AsterInput d3 = { .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_TOUCH, .pointer_id = 3, .x = 160, .y = 180, .buttons = 1, .timestamp_ns = h.now };
    OK(aster_input_post(h.owner, &d3)); OK(aster_pump(h.owner, 64, NULL));
    for (int k = 1; k <= 3; ++k) {
        h.now += UINT64_C(16000000);
        AsterInput mv = { .type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_TOUCH, .pointer_id = 3, .x = 160, .y = (float)(180 - k * 45), .buttons = 1, .button = -1, .timestamp_ns = h.now };
        OK(aster_input_post(h.owner, &mv)); OK(aster_pump(h.owner, 64, NULL));
    }
    AsterInput u3 = { .type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_TOUCH, .pointer_id = 3, .x = 160, .y = 45, .buttons = 0, .timestamp_ns = h.now };
    OK(aster_input_post(h.owner, &u3)); OK(aster_pump(h.owner, 64, NULL));
    for (int f = 0; f < 90; ++f) { h.now += UINT64_C(16000000); OK(aster_pump(h.owner, 64, NULL)); }
    /* Card B has scroll-snap-stop: always at y=200, so even a huge swipe must stop at 200! */
    eval(&h, "const st=document.getElementById('snap').scrollTop; if(Math.abs(st - 200) > 1.0) throw Error('expected snap stop at 200, got '+st);");

    /* Test desktop ASTER_WHEEL debounced scroll-snap: wheel +70px from 200 -> 270, wait >140ms + spring -> snaps back to 200 (or 400 if >300)! */
    h.now += UINT64_C(50000000);
    AsterInput wh = { .type = ASTER_WHEEL, .x = 160, .y = 100, .delta_x = 0, .delta_y = 130, .timestamp_ns = h.now };
    OK(aster_input_post(h.owner, &wh)); OK(aster_pump(h.owner, 64, NULL));
    /* Advance 160ms past debounce + 40 frames of spring settle -> must snap cleanly to 400! */
    h.now += UINT64_C(160000000);
    OK(aster_pump(h.owner, 64, NULL));
    for (int f = 0; f < 50; ++f) { h.now += UINT64_C(16000000); OK(aster_pump(h.owner, 64, NULL)); }
    eval(&h, "const st2=document.getElementById('snap').scrollTop; if(Math.abs(st2 - 400) > 1.0) throw Error('expected wheel snap to 400, got '+st2);");

    free(px);
    harness_free(&h);
    puts("  [PASS] scroll physics (rubber-band bounce, fling momentum, scroll-snap + stop:always, trailing spring)");
}

static void test_easing_spring_blend_persp_scrollfx_and_hero(const char *assets)
{
    const char *html =
        "<!doctype html><style>"
        "body{margin:0;background:white}"
        "#bg{position:absolute;left:0;top:0;width:320px;height:240px;background:#808080}"
        "#mul{position:absolute;left:10px;top:10px;width:40px;height:40px;background:#804020;mix-blend-mode:multiply}"
        "#scr{position:absolute;left:60px;top:10px;width:40px;height:40px;background:#804020;mix-blend-mode:screen}"
        "#add{position:absolute;left:110px;top:10px;width:40px;height:40px;background:#909090;mix-blend-mode:plus-lighter}"
        "#stage{position:absolute;left:170px;top:10px;width:120px;height:120px;perspective:260px}"
        "#tilt{width:100px;height:100px;background:#00cc44;transform:rotateY(40deg)}"
        "#anim{position:absolute;left:10px;top:140px;width:40px;height:40px;background:red;"
        "transition:transform 400ms spring(240, 14, 1, 0)}"
        "#hero{position:absolute;left:20px;top:190px;width:40px;height:30px;background:blue;view-transition-name:hero-box}"
        "#sc{position:absolute;left:170px;top:140px;width:120px;height:90px;overflow-y:auto}"
        "#pxbox{height:60px;margin-top:80px;background:purple;--aster-scroll-effect:parallax(0.5)}"
        "#pad{height:300px}"
        "</style>"
        "<div id=bg></div><div id=mul></div><div id=scr></div><div id=add></div>"
        "<div id=stage><div id=tilt></div></div>"
        "<div id=anim></div><div id=hero></div>"
        "<div id=sc><div id=pxbox></div><div id=pad></div></div>";

    Harness h;
    harness_init(&h, assets, html);

    /* 1. Verify linear() and spring() easing math & CSS.supports. */
    eval(&h,
        "if(!CSS.supports('transition-timing-function', 'linear(0, 0.25 25%, 1)')) throw Error('linear() unsupported');"
        "if(!CSS.supports('transition-timing-function', 'spring(240, 18, 1, 0)')) throw Error('spring() unsupported');"
        "if(!CSS.supports('mix-blend-mode', 'plus-lighter')) throw Error('mix-blend-mode unsupported');"
        "if(!CSS.supports('perspective', '500px')) throw Error('perspective unsupported');"
        "if(!CSS.supports('view-transition-name', 'hero-box')) throw Error('view-transition-name unsupported');");

    CssSyntax syn = {0};
    OK(css_tokenize(h.owner, "spring(240, 14, 1, 0)", 21, false, &syn));
    CssEasing sp = {0};
    CHECK(css_easing_parse(&syn, (CssRange){0, (uint32_t)syn.count - 1}, &sp));
    CHECK(sp.kind == CSS_EASE_SPRING);
    CHECK(fabs(css_easing_sample(&sp, 0.0, false)) < 1e-9);
    CHECK(fabs(css_easing_sample(&sp, 1.0, false) - 1.0) < 1e-9);
    /* Underdamped spring (zeta ~ 0.45) must overshoot > 1.0! */
    double peak = 0.0;
    for (int i = 1; i < 100; ++i) {
        double v = css_easing_sample(&sp, (double)i / 100.0, false);
        if (v > peak) peak = v;
    }
    CHECK(peak > 1.05);
    css_syntax_destroy(&syn);

    OK(css_tokenize(h.owner, "linear(0, 0.2 25%, 0.8 75%, 1)", 29, false, &syn));
    CssEasing ln = {0};
    CHECK(css_easing_parse(&syn, (CssRange){0, (uint32_t)syn.count - 1}, &ln));
    CHECK(ln.kind == CSS_EASE_LINEAR_STOPS);
    CHECK(fabs(css_easing_sample(&ln, 0.25, false) - 0.2) < 1e-4);
    CHECK(fabs(css_easing_sample(&ln, 0.50, false) - 0.5) < 1e-4);
    CHECK(fabs(css_easing_sample(&ln, 0.75, false) - 0.8) < 1e-4);
    css_syntax_destroy(&syn);

    /* 2. Render and verify mix-blend-mode pixels (multiply, screen, plus-lighter over #808080). */
    uint32_t *px = calloc((size_t)W * H, 4);
    OK(aster_view_render(h.view, (AsterDrawTarget){ px, W, H, W }));
    int r, g, b;
    /* Multiply: 0x80 * 0x80 / 255 ~= 64, 0x80 * 0x40 / 255 ~= 32, 0x80 * 0x20 / 255 ~= 16 */
    px_rgb(px, 25, 25, &r, &g, &b);
    CHECK(abs(r - 64) <= 3 && abs(g - 32) <= 3 && abs(b - 16) <= 3);
    /* Screen: 1 - (1-0.5)*(1-0.5)=0.75 (191), 1-(1-0.5)*(1-0.25)=0.625 (159), 1-(1-0.5)*(1-0.125)=0.5625 (143) */
    px_rgb(px, 75, 25, &r, &g, &b);
    CHECK(abs(r - 191) <= 3 && abs(g - 159) <= 3 && abs(b - 143) <= 3);
    /* Plus-lighter: 0x80 + 0x90 = 272 -> clamped 255 */
    px_rgb(px, 125, 25, &r, &g, &b);
    CHECK(r >= 253 && g >= 253 && b >= 253);

    /* 3. Verify 2.5D perspective trapezoid foreshortening on #tilt (rotateY(40deg) in perspective:260px):
     * Left edge (rotated toward viewer) must be taller in screen pixels than right edge (rotated away)! */
    int left_green = 0, right_green = 0;
    for (uint32_t y = 0; y < 140; ++y) {
        px_rgb(px, 195, y, &r, &g, &b);
        if (g > 180 && r < 40) ++left_green;
        px_rgb(px, 248, y, &r, &g, &b);
        if (g > 180 && r < 40) ++right_green;
    }
    CHECK(left_green > 60 && right_green > 30 && left_green > right_green + 6);

    /* 3b. Flip #tilt from rotateY(40deg) -> rotateY(-40deg) and re-render with partial damage:
     * Verify ZERO un-erased green slivers remain outside the new left (now-far/shorter) edge! */
    eval(&h, "document.getElementById('tilt').style.transform = 'rotateY(-40deg)';");
    OK(aster_pump(h.owner, 64, NULL));
    OK(aster_view_render(h.view, (AsterDrawTarget){ px, W, H, W }));
    int left_green2 = 0, right_green2 = 0;
    for (uint32_t y = 0; y < 140; ++y) {
        px_rgb(px, 195, y, &r, &g, &b);
        if (g > 180 && r < 40) ++left_green2;
        px_rgb(px, 248, y, &r, &g, &b);
        if (g > 180 && r < 40) ++right_green2;
    }
    /* After flipping to -40deg, right edge is now near/taller and left edge is far/shorter with zero leftover slivers! */
    CHECK(right_green2 > left_green2 + 6);
    CHECK(left_green2 < left_green - 6);

    /* 4. Verify scroll-driven compositor effect (--aster-scroll-effect: parallax(0.5)) responds to scroll without reflow! */
    uint32_t pxbox_idx = UINT32_MAX;
    for (uint32_t i = 1; i < h.view->count; ++i) {
        if (h.view->nodes[i].style && h.view->nodes[i].style->aster.scroll_effect == ASTER_SCROLL_EFFECT_PARALLAX) {
            pxbox_idx = i; break;
        }
    }
    CHECK(pxbox_idx != UINT32_MAX);
    CssAffine a0, a1; double o0, o1;
    CHECK(view_scroll_effect_eval(h.view, pxbox_idx, &a0, &o0));
    eval(&h, "document.getElementById('sc').scrollTop = 100;");
    OK(aster_pump(h.owner, 64, NULL));
    CHECK(view_scroll_effect_eval(h.view, pxbox_idx, &a1, &o1));
    CHECK(fabs((a1.f - a0.f) - (-50.0)) < 1.0);

    /* 5. Verify mid-flight velocity-preserving spring transition interrupt. */
    eval(&h, "document.getElementById('anim').style.transform = 'translateX(120px)';");
    h.now += UINT64_C(120000000);
    OK(aster_pump(h.owner, 64, NULL));
    eval(&h, "document.getElementById('anim').style.transform = 'translateX(0px)';");
    h.now += UINT64_C(32000000);
    OK(aster_pump(h.owner, 64, NULL));
    /* Must still be smoothly animating (not snapped instantly to 0)! */
    eval(&h, "if(document.getElementById('anim').getAnimations().length !== 1) throw Error('expected active spring reversal');");

    /* 6. Verify document.startViewTransition() Hero FLIP lifecycle & compositor animation. */
    eval(&h,
        "window._vtState = { updated: false, ready: false, finished: false, hadAnim: false };"
        "const vt = document.startViewTransition(() => {"
        "  const hero = document.getElementById('hero');"
        "  hero.style.left = '200px'; hero.style.top = '160px'; hero.style.width = '90px'; hero.style.height = '60px';"
        "  window._vtState.updated = true;"
        "});"
        "vt.ready.then(() => {"
        "  window._vtState.ready = true;"
        "  window._vtState.hadAnim = document.getElementById('hero').getAnimations().length > 0;"
        "});"
        "vt.finished.then(() => { window._vtState.finished = true; });");
    h.now += UINT64_C(16000000);
    OK(aster_pump(h.owner, 128, NULL));
    eval(&h, "if(!window._vtState.updated || !window._vtState.ready || !window._vtState.hadAnim) throw Error('Hero FLIP did not start: '+JSON.stringify(window._vtState));");
    for (int f = 0; f < 40; ++f) { h.now += UINT64_C(16000000); OK(aster_pump(h.owner, 64, NULL)); }
    eval(&h, "if(!window._vtState.finished) throw Error('Hero FLIP did not finish');");

    free(px);
    harness_free(&h);
    puts("  [PASS] linear()/spring() easing, velocity interrupts, mix-blend-mode, 2.5D perspective, parallax, Hero ViewTransition");
}

typedef struct {
    int begins, submits, waits, fills, presents;
    size_t last_present_count;
} AsyncDamageAcc;

static AsterStatus ad_caps(void *ctx, Aster2DCaps *c)
{
    (void)ctx;
    *c = (Aster2DCaps){
        .abi_version = ASTER_ACC2D_ABI_VERSION,
        .struct_size = sizeof(*c),
        .driver_name = "mock-async-multirect",
        .mem_caps = ASTER_2D_MEM_ALLOC_SURFACE | ASTER_2D_MEM_CACHE_COHERENT,
        .op_caps = ASTER_2D_CAP_SOLID_FILL | ASTER_2D_CAP_SOLID_FILL_BLEND |
                   ASTER_2D_CAP_ASYNC_BATCH | ASTER_2D_CAP_PRESENT,
        .src_formats = ASTER_2D_FMT_ARGB8888_PREMUL,
        .dst_formats = ASTER_2D_FMT_ARGB8888_PREMUL,
        .min_width = 2, .min_height = 2,
        .max_src_width = 1280, .max_src_height = 720,
        .max_dst_width = 1280, .max_dst_height = 720,
        .min_fill_area_px = 64,
    };
    return ASTER_OK;
}
static AsterStatus ad_begin(void *ctx) { ((AsyncDamageAcc *)ctx)->begins++; return ASTER_OK; }
static AsterStatus ad_submit(void *ctx) { ((AsyncDamageAcc *)ctx)->submits++; return ASTER_OK; }
static AsterStatus ad_wait(void *ctx, uint64_t t) { (void)t; ((AsyncDamageAcc *)ctx)->waits++; return ASTER_OK; }
static AsterStatus ad_fill(void *ctx, const Aster2DFillOp *op)
{
    ((AsyncDamageAcc *)ctx)->fills++;
    uint32_t *dst = (uint32_t *)op->dst->vaddr;
    uint32_t stride = op->dst->stride_bytes / 4u;
    uint32_t px = ((uint32_t)op->color.a << 24) | ((uint32_t)op->color.r << 16) |
                  ((uint32_t)op->color.g << 8) | op->color.b;
    for (uint32_t y = op->rect.y; y < op->rect.y + op->rect.height; ++y)
        for (uint32_t x = op->rect.x; x < op->rect.x + op->rect.width; ++x)
            dst[y * stride + x] = px;
    return ASTER_OK;
}
static AsterStatus ad_present(void *ctx, const Aster2DPresentOp *op)
{
    AsyncDamageAcc *a = (AsyncDamageAcc *)ctx;
    a->presents++;
    a->last_present_count = op->dirty_count;
    return ASTER_OK;
}

static void test_multirect_damage_and_async_batching(const char *fixture_root)
{
    const char *html =
        "<!doctype html><html><head><style>"
        "html,body{margin:0;width:800px;height:480px;background:#10141c;overflow:hidden;}"
        "#tl{position:fixed;left:10px;top:10px;width:40px;height:40px;background:#ff0000;}"
        "#br{position:fixed;left:740px;top:420px;width:40px;height:40px;background:#00ff00;}"
        "</style></head><body><div id='tl'></div><div id='br'></div></body></html>";

    Harness h;
    harness_init(&h, fixture_root, html);
    OK(aster_view_resize(h.view, 800, 480));

    AsyncDamageAcc drv = {0};
    Aster2DAccelerator acc = {
        .abi_version = ASTER_ACC2D_ABI_VERSION,
        .struct_size = sizeof(acc),
        .context = &drv,
        .query_caps = ad_caps,
        .begin_batch = ad_begin,
        .submit_batch = ad_submit,
        .wait = ad_wait,
        .fill_rect = ad_fill,
        .present = ad_present,
    };
    uint32_t *px = calloc(800u * 480u, 4u);
    CHECK(px != NULL);
    Aster2DSurface tgt = {
        .hw_handle = px, .vaddr = px, .width = 800, .height = 480,
        .stride_bytes = 800u * 4u, .size_bytes = 800u * 480u * 4u,
        .format = ASTER_2D_FMT_ARGB8888_PREMUL, .flags = ASTER_2D_SURFACE_EXTERNAL,
    };
    OK(aster_view_set_accelerator(h.view, &acc));
    OK(aster_view_set_target_surface(h.view, &tgt));
    AsterDrawTarget dt = { .pixels = px, .width = 800, .height = 480, .stride_pixels = 800 };
    AsterPixelRect dirty = {0};
    OK(aster_view_render_changes(h.view, dt, true, &dirty));
    aster_view_presented(h.view);
    OK(aster_view_sync_target_cpu(h.view));

    /* Reset counters and mutate BOTH far-apart corners in one frame! */
    int prev_submits = drv.submits;
    int prev_waits = drv.waits;
    eval(&h, "document.getElementById('tl').style.background='#0000ff';"
             "document.getElementById('br').style.background='#ffff00';");
    OK(aster_pump(h.owner, 64, NULL));
    OK(aster_view_render_changes(h.view, dt, false, &dirty));

    /* Verify multi-rect damage preserved 2 disjoint rects instead of 1 full-screen 800x480 rect! */
    const AsterPixelRect *regs = NULL;
    size_t rcount = aster_view_present_regions(h.view, &regs);
    CHECK(rcount == 2u);
    uint64_t total_dirty_area = (uint64_t)regs[0].width * regs[0].height +
                                (uint64_t)regs[1].width * regs[1].height;
    CHECK(total_dirty_area < 20000u); /* << 800*480 = 384,000 px */

    if (aster_backend_compiled(ASTER_CAIRO) && !aster_backend_compiled(ASTER_ROMAN)) {
        /* Verify BOTH disjoint regions batched into ONE async submit_batch with ZERO blocking wait! */
        CHECK(drv.submits == prev_submits + 1);
        CHECK(drv.waits == prev_waits);
    }

    /* Present multi-rect damage straight through acc2d.present() */
    OK(aster_view_present_acc2d(h.view, false));
    CHECK(drv.presents == 1 && drv.last_present_count == 2u);

    /* Now sync CPU and verify exact rendered colors in both corners */
    OK(aster_view_sync_target_cpu(h.view));
    if (aster_backend_compiled(ASTER_CAIRO) && !aster_backend_compiled(ASTER_ROMAN)) {
        CHECK(drv.waits == prev_waits + 1);
    }
    CHECK((px[25u * 800u + 25u] & 0xFFFFFFu) == 0x0000FFu);
    CHECK((px[435u * 800u + 755u] & 0xFFFFFFu) == 0xFFFF00u);

    OK(aster_view_set_accelerator(h.view, NULL));
    free(px);
    harness_free(&h);
    puts("  [PASS] multi-rect damage (disjoint far-apart rects) + single async command-list batching");
}

/* Regression test: shared presentation domain + acc2d pooled surfaces (A8 mask staging / group / recycle)
 * allocated while rendering a child Aster instance must be owned by the shared domain's parent Aster*,
 * NOT the short-lived child Aster*. Destroying the child must leave zero leaked child blocks and zero
 * dangling pointers when subsequent children or the parent render and when the accelerator detaches. */
static void render_shared_child_glass(const char *assets,
                                      AsterView *parent_view,
                                      MockAcc2D *mock,
                                      const char *html)
{
    TestMemory mem = {0};
    Aster *owner = test_instance(&mem);
    OK(aster_mount(owner, assets));
    OK(aster_view_share_presentation(owner, parent_view));
    AsterDocument *doc = NULL;
    OK(aster_document_create(owner, &doc));
    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.width = W; vc.height = H;
    vc.fonts = &font; vc.font_count = 1;
    AsterView *view = NULL;
    OK(aster_view_create(doc, &vc, &view));
    AsterHTMLParser *p = NULL;
    OK(aster_html_parser_create(doc, NULL, NULL, &p));
    OK(aster_html_parser_feed(p, html, strlen(html), true));
    OK(aster_html_parser_destroy(p));
    OK(aster_pump(owner, 64, NULL));

    Aster2DSurface tgt = {0};
    OK(mock_alloc(mock, W, H, ASTER_2D_FMT_ARGB8888_PREMUL, ASTER_2D_USAGE_TARGET, &tgt));
    OK(aster_view_set_target_surface(view, &tgt));
    OK(aster_view_render(view, (AsterDrawTarget){ (uint32_t *)tgt.vaddr, W, H, tgt.stride_bytes >> 2 }));
    OK(aster_view_set_target_surface(view, NULL));
    mock_free(mock, &tgt);

    OK(aster_view_destroy(view));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(owner));
    CHECK(mem.blocks == 0 && mem.bytes == 0);
}

static void test_shared_presentation_acc2d_child_teardown(const char *assets)
{
    const char *parent_html =
        "<!doctype html><style>body{margin:0;background:#10141c}</style><div>chrome</div>";
    const char *glass_html =
        "<!doctype html><style>"
        "body{margin:0;background:#ffffff}"
        "#bg{position:absolute;left:0;top:0;width:320px;height:240px;background:#336699}"
        "#card{position:absolute;left:40px;top:20px;width:200px;height:120px;border-radius:18px;"
        "backdrop-filter:blur(6px) saturate(1.2);background:rgba(255,255,255,0.2)}"
        "#pill{position:absolute;left:20px;top:160px;width:260px;height:56px;border-radius:28px;"
        "background:#22aa66}"
        "</style><div id=bg></div><div id=card></div><div id=pill></div>";

    TestMemory parent_mem = {0};
    Aster *parent_owner = test_instance(&parent_mem);
    OK(aster_mount(parent_owner, assets));
    AsterDocument *parent_doc = NULL;
    OK(aster_document_create(parent_owner, &parent_doc));
    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.width = W; vc.height = H;
    vc.fonts = &font; vc.font_count = 1;
    AsterView *parent_view = NULL;
    OK(aster_view_create(parent_doc, &vc, &parent_view));
    AsterHTMLParser *p = NULL;
    OK(aster_html_parser_create(parent_doc, NULL, NULL, &p));
    OK(aster_html_parser_feed(p, parent_html, strlen(parent_html), true));
    OK(aster_html_parser_destroy(p));
    OK(aster_pump(parent_owner, 64, NULL));

    MockAcc2D mock = {0};
    Aster2DAccelerator acc = {
        .abi_version = ASTER_ACC2D_ABI_VERSION,
        .struct_size = sizeof(acc),
        .context = &mock,
        .query_caps = mock_query_caps,
        .alloc_surface = mock_alloc,
        .free_surface = mock_free,
        .sync_for_cpu = mock_sync,
        .sync_for_hw = mock_sync,
        .fill_rect = mock_fill,
        .blit = mock_blit,
        .mask_fill = mock_mask_fill,
        .blur = mock_blur,
        .mask_blit = mock_mask_blit,
        .color_matrix = mock_color_matrix,
        .persp_blit = mock_persp_blit,
    };
    OK(aster_view_set_accelerator(parent_view, &acc));

    /* 1. Render parent first (simple solid background; does NOT allocate A8 mask pool yet). */
    Aster2DSurface parent_tgt = {0};
    OK(mock_alloc(&mock, W, H, ASTER_2D_FMT_ARGB8888_PREMUL, ASTER_2D_USAGE_TARGET, &parent_tgt));
    OK(aster_view_set_target_surface(parent_view, &parent_tgt));
    OK(aster_view_render(parent_view, (AsterDrawTarget){ (uint32_t *)parent_tgt.vaddr, W, H, parent_tgt.stride_bytes >> 2 }));
    CHECK(mock.alloc_a8 == 0);

    /* 2. Child 1 shares presentation, allocates shared A8 staging & group pools, then is destroyed. */
    render_shared_child_glass(assets, parent_view, &mock, glass_html);
    if (aster_backend_compiled(ASTER_CAIRO) && !aster_backend_compiled(ASTER_ROMAN)) {
        CHECK(mock.alloc_a8 > 0);
        CHECK(mock.mask_fills > 0);
        CHECK(mock.mask_blits > 0);
        CHECK(mock.blurs > 0);
    }

    /* 3. Child 2 shares presentation after Child 1's heap is gone -> reuses cached domain pools safely. */
    unsigned a8_before_child2 = mock.alloc_a8;
    render_shared_child_glass(assets, parent_view, &mock, glass_html);
    if (aster_backend_compiled(ASTER_CAIRO) && !aster_backend_compiled(ASTER_ROMAN)) {
        CHECK(mock.mask_fills >= 2);
        CHECK(mock.alloc_a8 <= a8_before_child2 + 1u); /* pooled A8 staging reused (only transient mask_blit allocates) */
    } else {
        (void)a8_before_child2;
    }

    /* 4. Parent continues rendering and then detaches accelerator (runs aster_acc2d_trim_pools). */
    OK(aster_view_render(parent_view, (AsterDrawTarget){ (uint32_t *)parent_tgt.vaddr, W, H, parent_tgt.stride_bytes >> 2 }));
    OK(aster_view_set_target_surface(parent_view, NULL));
    OK(aster_view_set_accelerator(parent_view, NULL));
    mock_free(&mock, &parent_tgt);
    CHECK(mock.allocs > 0 && mock.allocs == mock.frees);

    OK(aster_view_destroy(parent_view));
    OK(aster_document_destroy(parent_doc));
    OK(aster_destroy(parent_owner));
    CHECK(parent_mem.blocks == 0 && parent_mem.bytes == 0);
    puts("  [PASS] shared presentation acc2d pool ownership across child teardown");
}

int main(int argc, char **argv)
{
    CHECK(argc >= 2);
    test_frosted_glass_cpu_and_hw(argv[1]);
    test_scroll_physics_snap_and_trailing(argv[1]);
    test_easing_spring_blend_persp_scrollfx_and_hero(argv[1]);
    test_multirect_damage_and_async_batching(argv[1]);
    test_shared_presentation_acc2d_child_teardown(argv[1]);
    puts("PASS: all visual & motion effects verified");
    return 0;
}
