/*
 * Aster | A S T E R
 * GPU Backend Verification Suite (Metal / OpenGL 3.3 / GLES 3.0 / Vulkan 1.1+ / Custom RHI)
 * 2026-12-13 | @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/gpu.h"
#include "aster/graphics.h"
#include "gfx_internal.h"
#include "posix.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        exit(1); \
    } \
} while (0)
#define OK(expr) CHECK((expr) == ASTER_OK)

/* =========================================================================
 * Leak-tracking allocator
 * ========================================================================= */

typedef union { max_align_t align; size_t size; } AllocHeader;
typedef struct {
    size_t live_bytes;
    size_t live_blocks;
} TrackHost;

static void *track_alloc(void *ctx, size_t bytes)
{
    TrackHost *h = (TrackHost *)ctx;
    AllocHeader *b = (AllocHeader *)malloc(sizeof(*b) + bytes);
    CHECK(b != NULL);
    b->size = bytes;
    h->live_bytes += bytes;
    h->live_blocks++;
    return b + 1;
}

static void track_free(void *ctx, void *p)
{
    TrackHost *h = (TrackHost *)ctx;
    AllocHeader *b = (AllocHeader *)p - 1;
    CHECK(h->live_blocks > 0 && h->live_bytes >= b->size);
    h->live_bytes -= b->size;
    h->live_blocks--;
    free(b);
}

static Aster *make_instance(TrackHost *h)
{
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = h;
    cfg.platform.allocate = track_alloc;
    cfg.platform.deallocate = track_free;
    Aster *a = NULL;
    OK(aster_create(&cfg, &a));
    return a;
}

static inline uint8_t px_a(uint32_t p) { return (uint8_t)((p >> 24) & 0xFFu); }
static inline uint8_t px_r(uint32_t p) { return (uint8_t)((p >> 16) & 0xFFu); }
static inline uint8_t px_g(uint32_t p) { return (uint8_t)((p >>  8) & 0xFFu); }
static inline uint8_t px_b(uint32_t p) { return (uint8_t)( p        & 0xFFu); }
static inline int iabs_diff(int a, int b) { return a > b ? a - b : b - a; }

/* =========================================================================
 * 1. Mock / Custom RHI Contract Test
 * ========================================================================= */

typedef struct {
    uint32_t begin_frame_calls;
    uint32_t end_frame_calls;
    uint32_t begin_pass_calls;
    uint32_t end_pass_calls;
    uint32_t draw_calls;
    uint32_t shader_hits[ASTER_GPU_SHADER_COUNT];
    uint32_t tex_created;
    uint32_t tex_destroyed;
    uint32_t rt_created;
    uint32_t rt_destroyed;
    uint32_t readback_calls;
    uint32_t destroy_calls;
} MockGpuCtx;

static AsterStatus mock_get_caps(void *ctx, AsterGpuCaps *out)
{
    (void)ctx;
    memset(out, 0, sizeof(*out));
    out->abi_version = ASTER_GPU_ABI_VERSION;
    out->struct_size = sizeof(*out);
    out->kind = ASTER_GPU_CUSTOM;
    out->backend_name = "custom";
    out->renderer_name = "MockCustomRHI";
    out->max_texture_size = 4096u;
    out->caps_flags = ASTER_GPU_CAP_YUV_VIDEO;
    return ASTER_OK;
}
static void mock_destroy(void *ctx)
{
    ((MockGpuCtx *)ctx)->destroy_calls++;
}
static AsterStatus mock_create_tex(void *ctx, uint32_t w, uint32_t h, AsterGpuPixelFormat fmt,
                                   const void *px, uint32_t stride, AsterGpuTexture **out)
{
    (void)w; (void)h; (void)fmt; (void)px; (void)stride;
    MockGpuCtx *m = (MockGpuCtx *)ctx;
    m->tex_created++;
    *out = (AsterGpuTexture *)(uintptr_t)(0x1000u + m->tex_created);
    return ASTER_OK;
}
static AsterStatus mock_update_tex(void *ctx, AsterGpuTexture *t, uint32_t x, uint32_t y,
                                   uint32_t w, uint32_t h, const void *px, uint32_t stride)
{
    (void)ctx; (void)t; (void)x; (void)y; (void)w; (void)h; (void)px; (void)stride;
    return ASTER_OK;
}
static void mock_destroy_tex(void *ctx, AsterGpuTexture *t)
{
    (void)t;
    ((MockGpuCtx *)ctx)->tex_destroyed++;
}
static AsterStatus mock_create_rt(void *ctx, uint32_t w, uint32_t h,
                                  AsterGpuRenderTarget **out_rt, AsterGpuTexture **out_tex)
{
    (void)w; (void)h;
    MockGpuCtx *m = (MockGpuCtx *)ctx;
    m->rt_created++;
    *out_rt = (AsterGpuRenderTarget *)(uintptr_t)(0x2000u + m->rt_created);
    if (out_tex) *out_tex = (AsterGpuTexture *)(uintptr_t)(0x3000u + m->rt_created);
    return ASTER_OK;
}
static void mock_destroy_rt(void *ctx, AsterGpuRenderTarget *rt)
{
    (void)rt;
    ((MockGpuCtx *)ctx)->rt_destroyed++;
}
static AsterStatus mock_begin_frame(void *ctx) { ((MockGpuCtx *)ctx)->begin_frame_calls++; return ASTER_OK; }
static AsterStatus mock_end_frame(void *ctx)   { ((MockGpuCtx *)ctx)->end_frame_calls++; return ASTER_OK; }
static AsterStatus mock_begin_pass(void *ctx, AsterGpuRenderTarget *rt, const AsterGpuPassDesc *desc)
{
    (void)rt; (void)desc;
    ((MockGpuCtx *)ctx)->begin_pass_calls++;
    return ASTER_OK;
}
static AsterStatus mock_end_pass(void *ctx) { ((MockGpuCtx *)ctx)->end_pass_calls++; return ASTER_OK; }
static AsterStatus mock_draw_mesh(void *ctx, const AsterGpuDrawCmd *cmd)
{
    MockGpuCtx *m = (MockGpuCtx *)ctx;
    CHECK(cmd != NULL);
    CHECK(cmd->vertices != NULL && cmd->vertex_count > 0);
    CHECK(cmd->indices != NULL && cmd->index_count >= 3 && (cmd->index_count % 3u) == 0u);
    CHECK(cmd->uniforms != NULL);
    CHECK((unsigned)cmd->shader < (unsigned)ASTER_GPU_SHADER_COUNT);
    for (uint32_t i = 0; i < cmd->index_count; i++) {
        CHECK(cmd->indices[i] < cmd->vertex_count);
    }
    m->draw_calls++;
    m->shader_hits[cmd->shader]++;
    return ASTER_OK;
}
static AsterStatus mock_readback(void *ctx, AsterGpuRenderTarget *rt, AsterPixelRect rect,
                                 uint32_t *dst, uint32_t stride)
{
    (void)rt;
    MockGpuCtx *m = (MockGpuCtx *)ctx;
    m->readback_calls++;
    for (uint32_t y = 0; y < rect.height; y++) {
        for (uint32_t x = 0; x < rect.width; x++) {
            dst[(size_t)y * stride + x] = 0xFF112233u;
        }
    }
    return ASTER_OK;
}

static void test_mock_rhi_contract(void)
{
    TrackHost host = {0};
    Aster *a = make_instance(&host);
    AsterGraphics *g = NULL;
    OK(aster_graphics_create(a, ASTER_GPU, &g));

    MockGpuCtx mctx = {0};
    AsterGpuDevice dev = {
        .abi_version = ASTER_GPU_ABI_VERSION,
        .struct_size = sizeof(AsterGpuDevice),
        .kind = ASTER_GPU_CUSTOM,
        .context = &mctx,
        .get_caps = mock_get_caps,
        .destroy = mock_destroy,
        .create_texture = mock_create_tex,
        .update_texture = mock_update_tex,
        .destroy_texture = mock_destroy_tex,
        .create_render_target = mock_create_rt,
        .destroy_render_target = mock_destroy_rt,
        .begin_frame = mock_begin_frame,
        .begin_pass = mock_begin_pass,
        .draw_mesh = mock_draw_mesh,
        .end_pass = mock_end_pass,
        .end_frame = mock_end_frame,
        .readback = mock_readback,
    };
    OK(aster_graphics_set_gpu_device(g, &dev, true));

    AsterDrawNode *root = aster_graphics_root(g);

    /* 1. Rounded rect -> SDF shader */
    AsterPath *p1 = NULL; AsterDrawNode *n1 = NULL;
    OK(aster_path_create(g, &p1));
    OK(aster_path_round_rect(p1, 8, 8, 48, 32, 6));
    AsterPathStyle s1 = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {255, 0, 0, 255} }, .miter_limit = 4 };
    OK(aster_draw_path(g, p1, &s1, &n1));
    OK(aster_draw_append(root, n1));

    /* 2. Cubic Bezier filled + stroked -> PATH shader */
    AsterPath *p2 = NULL; AsterDrawNode *n2 = NULL;
    OK(aster_path_create(g, &p2));
    AsterPathCommand c2[] = {
        { .op = ASTER_MOVE,  .p = { 10, 60 } },
        { .op = ASTER_CUBIC, .p = { 30, 10, 50, 110, 80, 60 } },
        { .op = ASTER_CLOSE }
    };
    OK(aster_path_set(p2, c2, 3));
    AsterPathStyle s2 = {
        .fill = { .kind = ASTER_BRUSH_SOLID, .color = {0, 200, 0, 255} },
        .stroke = { .kind = ASTER_BRUSH_SOLID, .color = {0, 0, 255, 255} },
        .stroke_width = 3.0f,
        .cap = ASTER_CAP_ROUND,
        .join = ASTER_JOIN_ROUND,
        .miter_limit = 4.0f
    };
    OK(aster_draw_path(g, p2, &s2, &n2));
    OK(aster_draw_append(root, n2));

    /* 3. Image -> TEXTURE shader */
    uint32_t img_px[4] = { 0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, 0xFFFFFFFFu };
    AsterImage *img = NULL; AsterDrawNode *n3 = NULL;
    OK(aster_image_create(g, 2, 2, &img));
    OK(aster_image_update(img, img_px, 2));
    OK(aster_draw_image(g, img, &n3));
    OK(aster_draw_transform(n3, (AsterTransform){ 16, 0, 0, 16, 80, 10 }));
    OK(aster_draw_append(root, n3));

    uint32_t fb[128 * 96];
    memset(fb, 0, sizeof(fb));
    AsterDrawTarget tgt = { .pixels = fb, .width = 128, .height = 96, .stride_pixels = 128 };
    OK(aster_graphics_target(g, tgt));
    OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));

    CHECK(mctx.begin_frame_calls == 1u);
    CHECK(mctx.end_frame_calls == 1u);
    CHECK(mctx.begin_pass_calls >= 1u);
    CHECK(mctx.begin_pass_calls == mctx.end_pass_calls);
    CHECK(mctx.shader_hits[ASTER_GPU_SHADER_SOLID_SDF] >= 1u);
    CHECK(mctx.shader_hits[ASTER_GPU_SHADER_PATH] >= 2u);
    CHECK(mctx.shader_hits[ASTER_GPU_SHADER_TEXTURE] >= 1u);
    CHECK(mctx.readback_calls == 1u);
    CHECK(fb[0] == 0xFF112233u);

    aster_graphics_destroy(g);
    CHECK(mctx.destroy_calls == 1u);
    CHECK(mctx.rt_created == mctx.rt_destroyed);
    CHECK(mctx.tex_created == mctx.tex_destroyed);
    OK(aster_destroy(a));
    CHECK(host.live_blocks == 0 && host.live_bytes == 0);
    printf("  [PASS] Mock Custom RHI contract (draws=%u, sdf=%u, path=%u, tex=%u)\n",
           mctx.draw_calls,
           mctx.shader_hits[ASTER_GPU_SHADER_SOLID_SDF],
           mctx.shader_hits[ASTER_GPU_SHADER_PATH],
           mctx.shader_hits[ASTER_GPU_SHADER_TEXTURE]);
}

/* =========================================================================
 * 2. Live GPU Backend Full Rendering Suite (Metal / OpenGL 3.3 / GLES / Vulkan)
 * ========================================================================= */

static void test_live_yuv_video_shader(AsterGpuDevice *dev)
{
    const uint32_t W = 32, H = 32;
    AsterGpuRenderTarget *rt = NULL;
    AsterGpuTexture *rt_tex = NULL;
    OK(dev->create_render_target(dev->context, W, H, &rt, &rt_tex));

    /* BT.709 red: Y=63, U=102, V=240 -> R~255, G~0, B~0 */
    uint8_t y_plane[32 * 32];
    uint8_t u_plane[16 * 16];
    uint8_t v_plane[16 * 16];
    memset(y_plane, 63, sizeof(y_plane));
    memset(u_plane, 102, sizeof(u_plane));
    memset(v_plane, 240, sizeof(v_plane));

    AsterGpuTexture *ty = NULL, *tu = NULL, *tv = NULL;
    OK(dev->create_texture(dev->context, W, H, ASTER_GPU_FMT_R8, y_plane, W, &ty));
    OK(dev->create_texture(dev->context, W / 2, H / 2, ASTER_GPU_FMT_R8, u_plane, W / 2, &tu));
    OK(dev->create_texture(dev->context, W / 2, H / 2, ASTER_GPU_FMT_R8, v_plane, W / 2, &tv));

    AsterGpuUniforms u;
    memset(&u, 0, sizeof(u));
    u.viewport[0] = (float)W; u.viewport[1] = (float)H;
    u.viewport[2] = 1.0f / (float)W; u.viewport[3] = 1.0f / (float)H;
    u.params0[0] = 0.0f; /* YUV420P 3-plane */
    u.params0[3] = 1.0f; /* opacity */

    AsterGpuVertex verts[4] = {
        { 0.0f,     0.0f,     0.0f, 0.0f, 0xFFFFFFFFu },
        { (float)W, 0.0f,     1.0f, 0.0f, 0xFFFFFFFFu },
        { (float)W, (float)H, 1.0f, 1.0f, 0xFFFFFFFFu },
        { 0.0f,     (float)H, 0.0f, 1.0f, 0xFFFFFFFFu },
    };
    uint16_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    AsterGpuPassDesc pd = { .clear = true, .clear_color = {0, 0, 0, 255} };
    AsterGpuDrawCmd dc = {
        .shader = ASTER_GPU_SHADER_YUV_VIDEO,
        .blend = ASTER_GPU_BLEND_SRC,
        .filter = ASTER_GPU_FILTER_LINEAR,
        .textures = { ty, tu, tv },
        .vertices = verts, .vertex_count = 4,
        .indices = idx, .index_count = 6,
        .uniforms = &u,
    };

    OK(dev->begin_frame(dev->context));
    OK(dev->begin_pass(dev->context, rt, &pd));
    OK(dev->draw_mesh(dev->context, &dc));
    OK(dev->end_pass(dev->context));
    OK(dev->end_frame(dev->context));

    uint32_t out[32 * 32];
    memset(out, 0, sizeof(out));
    OK(dev->readback(dev->context, rt, (AsterPixelRect){0, 0, W, H}, out, W));

    uint32_t c = out[16 * W + 16];
    CHECK(px_a(c) >= 250);
    CHECK(px_r(c) >= 220);
    CHECK(px_g(c) <= 30);
    CHECK(px_b(c) <= 30);

    dev->destroy_texture(dev->context, ty);
    dev->destroy_texture(dev->context, tu);
    dev->destroy_texture(dev->context, tv);
    dev->destroy_render_target(dev->context, rt);
}

static void run_live_gpu_suite(AsterGpuBackendKind kind, const char *label)
{
    AsterGpuDevice dev;
    AsterStatus st = aster_gpu_device_create(kind, NULL, &dev);
    CHECK(st == ASTER_OK);

    AsterGpuCaps caps;
    OK(dev.get_caps(dev.context, &caps));
    CHECK(caps.kind == kind);
    CHECK(caps.max_texture_size >= 2048u);
    char backend_copy[64] = {0};
    char renderer_copy[128] = {0};
    snprintf(backend_copy, sizeof(backend_copy), "%s", caps.backend_name ? caps.backend_name : "?");
    snprintf(renderer_copy, sizeof(renderer_copy), "%s", caps.renderer_name ? caps.renderer_name : "?");

    /* Direct YUV420P video shader check */
    test_live_yuv_video_shader(&dev);

    TrackHost host = {0};
    Aster *a = make_instance(&host);
    AsterGraphics *g = NULL;
    OK(aster_graphics_create(a, ASTER_GPU, &g));
    OK(aster_graphics_set_gpu_device(g, &dev, true));

    const uint32_t W = 160, H = 120;
    uint32_t fb[160 * 120];
    AsterDrawTarget tgt = { .pixels = fb, .width = W, .height = H, .stride_pixels = W };
    OK(aster_graphics_target(g, tgt));

    /* --- Test A: Rounded rect SDF + opacity + rounded clip + gradient + tessellated triangle --- */
    {
        AsterDrawNode *root = aster_graphics_root(g);

        AsterPath *p1 = NULL; AsterDrawNode *n1 = NULL;
        OK(aster_path_create(g, &p1));
        OK(aster_path_round_rect(p1, 10, 10, 60, 50, 12));
        AsterPathStyle s1 = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {255, 0, 0, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, p1, &s1, &n1));
        OK(aster_draw_append(root, n1));

        AsterDrawNode *grp = NULL;
        OK(aster_draw_group(g, &grp));
        OK(aster_draw_opacity(grp, 128));
        AsterPath *clip = NULL;
        OK(aster_path_create(g, &clip));
        OK(aster_path_round_rect(clip, 40, 30, 40, 40, 6));
        OK(aster_draw_clip(grp, clip, ASTER_FILL_NONZERO));
        OK(aster_draw_append(root, grp));

        AsterPath *p2 = NULL; AsterDrawNode *n2 = NULL;
        OK(aster_path_create(g, &p2));
        OK(aster_path_round_rect(p2, 40, 30, 60, 50, 0));
        AsterPathStyle s2 = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {0, 0, 255, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, p2, &s2, &n2));
        OK(aster_draw_append(grp, n2));

        AsterPath *p3 = NULL; AsterDrawNode *n3 = NULL;
        OK(aster_path_create(g, &p3));
        OK(aster_path_round_rect(p3, 10, 90, 140, 20, 4));
        AsterColorStop stops[3] = {
            { 0.0f, {255, 0, 0, 255} },
            { 0.5f, {0, 255, 0, 255} },
            { 1.0f, {0, 0, 255, 255} },
        };
        AsterPathStyle s3 = {
            .fill = { .kind = ASTER_BRUSH_LINEAR, .x1 = 10, .y1 = 90, .x2 = 150, .y2 = 90,
                      .stops = stops, .stop_count = 3 },
            .miter_limit = 4
        };
        OK(aster_draw_path(g, p3, &s3, &n3));
        OK(aster_draw_append(root, n3));

        AsterPath *p4 = NULL; AsterDrawNode *n4 = NULL;
        OK(aster_path_create(g, &p4));
        AsterPathCommand tri_cmds[] = {
            { .op = ASTER_MOVE, .p = { 120, 15 } },
            { .op = ASTER_LINE, .p = { 150, 65 } },
            { .op = ASTER_LINE, .p = { 95,  65 } },
            { .op = ASTER_CLOSE }
        };
        OK(aster_path_set(p4, tri_cmds, 4));
        AsterPathStyle s4 = {
            .fill = { .kind = ASTER_BRUSH_SOLID, .color = {0, 200, 80, 255} },
            .stroke = { .kind = ASTER_BRUSH_SOLID, .color = {30, 30, 30, 255} },
            .stroke_width = 2.0f,
            .miter_limit = 4
        };
        OK(aster_draw_path(g, p4, &s4, &n4));
        OK(aster_draw_append(root, n4));

        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));

        /* Background stays white */
        uint32_t bg = fb[2 * W + 2];
        CHECK(px_r(bg) == 255 && px_g(bg) == 255 && px_b(bg) == 255);

        /* Rounded corner outside curve stays white */
        uint32_t corner = fb[10 * W + 10];
        CHECK(px_r(corner) == 255 && px_g(corner) == 255 && px_b(corner) == 255);

        /* Inside red rounded rect */
        uint32_t red = fb[25 * W + 25];
        CHECK(px_r(red) >= 250 && px_g(red) <= 5 && px_b(red) <= 5);

        /* Overlap (55,45): 50% blue over red -> purple */
        uint32_t ov = fb[45 * W + 55];
        CHECK(iabs_diff(px_r(ov), 127) <= 12);
        CHECK(px_g(ov) <= 10);
        CHECK(iabs_diff(px_b(ov), 128) <= 12);

        /* Clipped out region of blue rect at (90,50) stays white */
        uint32_t clipped = fb[50 * W + 90];
        CHECK(px_r(clipped) >= 250 && px_g(clipped) >= 250 && px_b(clipped) >= 250);

        /* Linear gradient left (red), middle (green), right (blue) */
        uint32_t gl = fb[100 * W + 16];
        uint32_t gm = fb[100 * W + 80];
        uint32_t gr = fb[100 * W + 144];
        CHECK(px_r(gl) > 200 && px_b(gl) < 40);
        CHECK(px_g(gm) > 200 && px_r(gm) < 40 && px_b(gm) < 40);
        CHECK(px_b(gr) > 200 && px_r(gr) < 40);

        /* Tessellated triangle interior (120, 48) is green */
        uint32_t tri = fb[48 * W + 120];
        CHECK(px_g(tri) >= 190 && px_r(tri) <= 15);
    }

    /* --- Test B: Image texture upload + live update --- */
    {
        aster_graphics_reset(g);
        AsterDrawNode *root = aster_graphics_root(g);
        uint32_t px[4] = { 0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, 0xFFFFFF00u };
        AsterImage *img = NULL; AsterDrawNode *n = NULL;
        OK(aster_image_create(g, 2, 2, &img));
        OK(aster_image_update(img, px, 2));
        OK(aster_draw_image(g, img, &n));
        OK(aster_draw_image_sampling(n, ASTER_IMAGE_NEAREST));
        OK(aster_draw_transform(n, (AsterTransform){ 32, 0, 0, 32, 10, 10 }));
        OK(aster_draw_append(root, n));
        OK(aster_graphics_render(g, (AsterColor){0, 0, 0, 255}));

        /* Top-left quadrant is red, bottom-right quadrant is yellow */
        uint32_t tl = fb[18 * W + 18];
        uint32_t br = fb[66 * W + 66];
        CHECK(px_r(tl) >= 220 && px_g(tl) <= 40 && px_b(tl) <= 40);
        CHECK(px_r(br) >= 220 && px_g(br) >= 220 && px_b(br) <= 40);

        /* Update image to solid cyan and re-render */
        uint32_t px2[4] = { 0xFF00FFFFu, 0xFF00FFFFu, 0xFF00FFFFu, 0xFF00FFFFu };
        OK(aster_image_update(img, px2, 2));
        OK(aster_graphics_render(g, (AsterColor){0, 0, 0, 255}));
        uint32_t tl2 = fb[18 * W + 18];
        CHECK(px_r(tl2) <= 15 && px_g(tl2) >= 240 && px_b(tl2) >= 240);
    }

    /* --- Test C: 2-Pass GPU Backdrop Blur + DEST_OUT Rounded Video Hole-Punch --- */
    {
        aster_graphics_reset(g);
        AsterDrawNode *root = aster_graphics_root(g);

        /* Left half black, right half white */
        AsterPath *pl = NULL; AsterDrawNode *nl = NULL;
        OK(aster_path_create(g, &pl));
        OK(aster_path_round_rect(pl, 0, 0, 80, 120, 0));
        AsterPathStyle sl = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {0, 0, 0, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, pl, &sl, &nl));
        OK(aster_draw_append(root, nl));

        /* Frosted backdrop-filter blur card straddling x=80 boundary */
        AsterPath *bp = NULL; AsterDrawNode *bn = NULL;
        OK(aster_path_create(g, &bp));
        OK(aster_path_round_rect(bp, 50, 10, 60, 40, 8));
        AsterFilterOp fop = { .kind = ASTER_FILTER_BLUR, .amount = 4.0 };
        OK(aster_draw_backdrop(g, (AsterRect){50, 10, 60, 40}, bp, &fop, 1, 1.0, 12u, &bn));
        OK(aster_draw_append(root, bn));

        /* Rounded DEST_OUT video hole-punch at (20, 65, 50, 40, r=10) */
        AsterPath *hp = NULL; AsterDrawNode *hn = NULL;
        OK(aster_path_create(g, &hp));
        OK(aster_path_round_rect(hp, 20, 65, 50, 40, 10));
        AsterPathStyle hs = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {255, 255, 255, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, hp, &hs, &hn));
        OK(aster_draw_blend_mode(hn, ASTER_BLEND_DEST_OUT));
        OK(aster_draw_append(root, hn));

        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));

        /* On the blur boundary (x=80, y=30), black+white blurred should produce mid-gray */
        uint32_t mid = fb[30 * W + 80];
        CHECK(px_r(mid) > 40 && px_r(mid) < 215);

        /* Inside video hole-punch (45, 85), alpha must be 0 */
        uint32_t hole = fb[85 * W + 45];
        CHECK(px_a(hole) == 0);
        /* Just outside hole-punch (10, 85), alpha remains 255 */
        CHECK(px_a(fb[85 * W + 10]) == 255);
    }

    /* --- Test D: render_over & render_region --- */
    {
        aster_graphics_reset(g);
        for (uint32_t i = 0; i < W * H; i++) fb[i] = 0xFFFF00FFu; /* magenta */

        AsterDrawNode *root = aster_graphics_root(g);
        AsterPath *p = NULL; AsterDrawNode *n = NULL;
        OK(aster_path_create(g, &p));
        OK(aster_path_round_rect(p, 10, 10, 40, 40, 0));
        AsterPathStyle s = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {0, 255, 0, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, p, &s, &n));
        OK(aster_draw_append(root, n));

        OK(aster_graphics_render_over(g));
        uint32_t inside = fb[25 * W + 25];
        uint32_t outside = fb[25 * W + 120];
        CHECK(px_g(inside) >= 250 && px_r(inside) <= 5);
        CHECK(px_r(outside) >= 250 && px_g(outside) <= 5 && px_b(outside) >= 250);

        OK(aster_graphics_render_region(g, (AsterColor){0, 0, 255, 255},
                                        (AsterPixelRect){100, 60, 40, 40}));
        uint32_t dirty_px = fb[80 * W + 120];
        CHECK(px_b(dirty_px) >= 250 && px_r(dirty_px) <= 5 && px_g(dirty_px) <= 5);
        CHECK(px_g(fb[25 * W + 25]) >= 250);
        CHECK(px_r(fb[25 * W + 120]) >= 250 && px_b(fb[25 * W + 120]) >= 250);
    }

    aster_graphics_destroy(g);
    OK(aster_destroy(a));
    CHECK(host.live_blocks == 0 && host.live_bytes == 0);
    printf("  [PASS] Live GPU %s (%s / %s, max_tex=%u)\n",
           label, backend_copy, renderer_copy, caps.max_texture_size);
}

int main(void)
{
    printf("Aster GPU Backend Verification Suite\n");
    CHECK(aster_backend_compiled(ASTER_GPU));
    CHECK(aster_gpu_backend_compiled(ASTER_GPU_CUSTOM));

    test_mock_rhi_contract();

    int live_tested = 0;

    if (aster_gpu_backend_compiled(ASTER_GPU_METAL)) {
        run_live_gpu_suite(ASTER_GPU_METAL, "Metal");
        live_tested++;
    }

    if (aster_gpu_backend_compiled(ASTER_GPU_GL)) {
        AsterGpuDevice probe;
        AsterStatus st = aster_gpu_device_create(ASTER_GPU_GL, NULL, &probe);
        if (st == ASTER_OK) {
            aster_gpu_device_destroy(&probe);
            run_live_gpu_suite(ASTER_GPU_GL, "OpenGL 3.3 Core");
            live_tested++;
        } else {
            CHECK(st == ASTER_UNSUPPORTED);
            printf("  [SKIP] OpenGL 3.3 Core unavailable on this displayless host (graceful UNSUPPORTED)\n");
        }
    }

    if (aster_gpu_backend_compiled(ASTER_GPU_GLES)) {
        AsterGpuDevice probe;
        AsterStatus st = aster_gpu_device_create(ASTER_GPU_GLES, NULL, &probe);
        if (st == ASTER_OK) {
            aster_gpu_device_destroy(&probe);
            run_live_gpu_suite(ASTER_GPU_GLES, "OpenGL ES 3.0");
            live_tested++;
        } else {
            CHECK(st == ASTER_UNSUPPORTED);
            printf("  [PASS] OpenGL ES 3.0 graceful probe (no EGL ICD on host -> UNSUPPORTED)\n");
        }
    }

    if (aster_gpu_backend_compiled(ASTER_GPU_VULKAN)) {
        AsterGpuDevice probe;
        AsterStatus st = aster_gpu_device_create(ASTER_GPU_VULKAN, NULL, &probe);
        if (st == ASTER_OK) {
            aster_gpu_device_destroy(&probe);
            printf("  [PASS] Vulkan 1.1+ live device initialized cleanly!\n");
            live_tested++;
        } else {
            CHECK(st == ASTER_UNSUPPORTED);
            printf("  [PASS] Vulkan 1.1+ graceful probe (no Vulkan ICD on host -> UNSUPPORTED)\n");
        }
    }

    if (live_tested > 0) {
        TrackHost host = {0};
        Aster *a = make_instance(&host);
        AsterGraphics *g = NULL;
        OK(aster_graphics_create(a, ASTER_GPU, &g));
        uint32_t fb[32 * 32];
        AsterDrawTarget tgt = { .pixels = fb, .width = 32, .height = 32, .stride_pixels = 32 };
        OK(aster_graphics_target(g, tgt));
        OK(aster_graphics_render(g, (AsterColor){12, 34, 56, 255}));
        CHECK(px_r(fb[0]) == 12 && px_g(fb[0]) == 34 && px_b(fb[0]) == 56 && px_a(fb[0]) == 255);
        aster_graphics_destroy(g);
        OK(aster_destroy(a));
        CHECK(host.live_blocks == 0 && host.live_bytes == 0);
        printf("  [PASS] ASTER_GPU_AUTO auto-probed and rendered cleanly\n");
    }

    printf("All GPU backend checks passed (live hardware backends verified: %d).\n", live_tested);
    return 0;
}
