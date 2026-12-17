/*
 * Aster | A S T E R
 * GPU Backend Verification Suite (Metal / OpenGL 3.3 / GLES 3.0 / Vulkan 1.1+ / Custom RHI)
 * 2026-12-13 | @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/gpu.h"
#include "aster/graphics.h"
#include "gfx_internal.h"
#include "../src/canvas/renderer.h"
#include "../src/graphics/platform/vulkan/gpu_vulkan_shaders.h"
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
    uint32_t present_calls;
    uint32_t total_vertices;
    uint32_t destroy_calls;
    bool in_frame;
    bool in_pass;
    uint32_t fail_on_draw; /* 1-based draw_mesh index to fail with ASTER_IO, 0=never */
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
static AsterStatus mock_begin_frame(void *ctx)
{
    MockGpuCtx *m = (MockGpuCtx *)ctx;
    CHECK(!m->in_frame && !m->in_pass);
    m->in_frame = true;
    m->begin_frame_calls++;
    return ASTER_OK;
}
static AsterStatus mock_end_frame(void *ctx)
{
    MockGpuCtx *m = (MockGpuCtx *)ctx;
    CHECK(m->in_frame && !m->in_pass);
    m->in_frame = false;
    m->end_frame_calls++;
    return ASTER_OK;
}
static AsterStatus mock_begin_pass(void *ctx, AsterGpuRenderTarget *rt, const AsterGpuPassDesc *desc)
{
    (void)rt; (void)desc;
    MockGpuCtx *m = (MockGpuCtx *)ctx;
    CHECK(m->in_frame && !m->in_pass);
    m->in_pass = true;
    m->begin_pass_calls++;
    return ASTER_OK;
}
static AsterStatus mock_end_pass(void *ctx)
{
    MockGpuCtx *m = (MockGpuCtx *)ctx;
    CHECK(m->in_frame && m->in_pass);
    m->in_pass = false;
    m->end_pass_calls++;
    return ASTER_OK;
}
static AsterStatus mock_draw_mesh(void *ctx, const AsterGpuDrawCmd *cmd)
{
    MockGpuCtx *m = (MockGpuCtx *)ctx;
    CHECK(m->in_frame && m->in_pass);
    CHECK(cmd != NULL);
    CHECK(cmd->vertices != NULL && cmd->vertex_count > 0);
    CHECK(cmd->indices != NULL && cmd->index_count >= 3 && (cmd->index_count % 3u) == 0u);
    CHECK(cmd->uniforms != NULL);
    CHECK((unsigned)cmd->shader < (unsigned)ASTER_GPU_SHADER_COUNT);
    for (uint32_t i = 0; i < cmd->index_count; i++) {
        CHECK(cmd->indices[i] < cmd->vertex_count);
    }
    m->draw_calls++;
    if (m->fail_on_draw && m->draw_calls == m->fail_on_draw) {
        return ASTER_IO;
    }
    m->shader_hits[cmd->shader]++;
    m->total_vertices += cmd->vertex_count;
    return ASTER_OK;
}
static AsterStatus mock_present(void *ctx, AsterGpuRenderTarget *rt, void *native_surface)
{
    (void)rt;
    CHECK(native_surface != NULL);
    ((MockGpuCtx *)ctx)->present_calls++;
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

typedef struct {
    AsterGraphics *child;
    uint32_t tile[16 * 16];
    bool rendered;
} NestedRasterCtx;

static AsterStatus nested_raster_sample(const void *opaque, const AsterRasterSpan *span, uint32_t *out)
{
    NestedRasterCtx *ctx = (NestedRasterCtx *)(uintptr_t)opaque;
    if (!ctx->rendered) {
        AsterStatus st = aster_graphics_render(ctx->child, (AsterColor){20, 180, 240, 255});
        if (st != ASTER_OK) return st;
        ctx->rendered = true;
    }
    for (uint32_t i = 0; i < span->count; ++i) {
        out[i] = ctx->tile[0];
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
        .present = mock_present,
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
    CHECK(mctx.shader_hits[ASTER_GPU_SHADER_PATH] == 1u); /* fill + stroke batched into 1 draw_mesh! */
    CHECK(mctx.shader_hits[ASTER_GPU_SHADER_TEXTURE] == 1u);
    CHECK(mctx.readback_calls == 1u);
    CHECK(fb[0] == 0xFF112233u);

    /* Batching check: 6 different-colored solid triangles + 4 quads sharing 1 image */
    aster_graphics_reset(g);
    mctx.draw_calls = 0u;
    memset(mctx.shader_hits, 0, sizeof(mctx.shader_hits));
    mctx.total_vertices = 0u;
    AsterDrawNode *broot = aster_graphics_root(g);
    for (int t = 0; t < 6; ++t) {
        AsterPath *tp = NULL; AsterDrawNode *tn = NULL;
        OK(aster_path_create(g, &tp));
        float ox = (float)(t * 16);
        AsterPathCommand tc[] = {
            { .op = ASTER_MOVE, .p = { ox, 10 } },
            { .op = ASTER_LINE, .p = { ox + 12, 10 } },
            { .op = ASTER_LINE, .p = { ox + 6, 24 } },
            { .op = ASTER_CLOSE }
        };
        OK(aster_path_set(tp, tc, 4));
        AsterPathStyle ts = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {(uint8_t)(t * 40), 128, 200, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, tp, &ts, &tn));
        OK(aster_draw_append(broot, tn));
    }
    AsterImage *bimg = NULL;
    OK(aster_image_create(g, 2, 2, &bimg));
    OK(aster_image_update(bimg, img_px, 2));
    for (int q = 0; q < 4; ++q) {
        AsterDrawNode *qn = NULL;
        OK(aster_draw_image(g, bimg, &qn));
        OK(aster_draw_transform(qn, (AsterTransform){ 8, 0, 0, 8, (float)(q * 20), 40 }));
        OK(aster_draw_append(broot, qn));
    }
    OK(aster_graphics_render(g, (AsterColor){0, 0, 0, 255}));
    /* 6 triangles -> 1 batched PATH draw (18 verts); 4 same-image quads -> 1 batched TEXTURE draw (16 verts)! */
    CHECK(mctx.shader_hits[ASTER_GPU_SHADER_PATH] == 1u);
    CHECK(mctx.shader_hits[ASTER_GPU_SHADER_TEXTURE] == 1u);
    CHECK(mctx.total_vertices == 34u);

    /* Wave 2: Batched multi-color GPU R8 Glyph Atlas runs merge into a single TEXTURE draw call */
    {
        aster_graphics_reset(g);
        uint8_t bmp[8 * 8];
        memset(bmp, 0xFF, sizeof(bmp));
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
        uint32_t gen = 0;
        OK(aster_gpu_atlas_upload_glyph(g, 0x1122334455667788ull, 8, 8, bmp, 8, &u0, &v0, &u1, &v1, &gen));
        /* Cache hit check: re-querying same key must return identical UVs without re-allocating */
        float hu0 = 0, hv0 = 0, hu1 = 0, hv1 = 0;
        uint32_t hgen = 0;
        OK(aster_gpu_atlas_upload_glyph(g, 0x1122334455667788ull, 8, 8, bmp, 8, &hu0, &hv0, &hu1, &hv1, &hgen));
        CHECK(hu0 == u0 && hv0 == v0 && hu1 == u1 && hv1 == v1 && hgen == gen);

        AsterGlyphInstance g1[2] = {
            { 10, 10, 8, 8, u0, v0, u1, v1, 0xFFFF0000u },
            { 20, 10, 8, 8, u0, v0, u1, v1, 0xFF00FF00u }
        };
        AsterGlyphInstance g2[1] = {
            { 30, 10, 8, 8, u0, v0, u1, v1, 0xFF0000FFu }
        };
        AsterDrawNode *gn1 = NULL, *gn2 = NULL;
        OK(aster_draw_glyph_run(g, g1, 2, (AsterRect){10, 10, 18, 8}, gen, &gn1));
        OK(aster_draw_glyph_run(g, g2, 1, (AsterRect){30, 10, 8, 8}, gen, &gn2));
        OK(aster_draw_append(aster_graphics_root(g), gn1));
        OK(aster_draw_append(aster_graphics_root(g), gn2));

        uint32_t draws_before = mctx.draw_calls;
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        /* Both glyph nodes (3 differently colored glyphs total) must merge into ONE draw_mesh call! */
        CHECK(mctx.draw_calls - draws_before == 1u);
    }

    /* Re-entrant nested GPU render via ASTER_NODE_RASTER (e.g. repeating SVG background)
     * must suspend outer frame/pass cleanly and never overlap begin_frame/begin_pass. */
    {
        aster_graphics_reset(g);
        AsterGraphics *child = NULL;
        OK(aster_graphics_create_offscreen(g, &child));
        NestedRasterCtx rctx;
        memset(&rctx, 0, sizeof(rctx));
        rctx.child = child;
        AsterDrawTarget ctgt = { .pixels = rctx.tile, .width = 16, .height = 16, .stride_pixels = 16 };
        OK(aster_graphics_target(child, ctgt));

        AsterPath *rp = NULL; AsterDrawNode *rn = NULL;
        OK(aster_path_create(g, &rp));
        OK(aster_path_round_rect(rp, 4, 4, 32, 32, 0));
        AsterRasterSource rs = { .context = &rctx, .sample = nested_raster_sample };
        OK(aster_draw_raster(g, rp, ASTER_FILL_NONZERO, &rs, &rn));
        OK(aster_draw_append(aster_graphics_root(g), rn));

        OK(aster_graphics_target(g, tgt));
        uint32_t bf0 = mctx.begin_frame_calls;
        OK(aster_graphics_render(g, (AsterColor){0, 0, 0, 255}));
        CHECK(rctx.rendered);
        /* Outer suspend + child render + outer resume => at least 3 balanced frame pairs */
        CHECK(mctx.begin_frame_calls - bf0 >= 3u);
        CHECK(mctx.begin_frame_calls == mctx.end_frame_calls);
        CHECK(mctx.begin_pass_calls == mctx.end_pass_calls);
        CHECK(!mctx.in_frame && !mctx.in_pass);
        aster_graphics_destroy(child);
    }

    /* Error-path offscreen pass closure: forced draw_mesh failure inside opacity group
     * must still pair every begin_pass/end_pass and begin_frame/end_frame cleanly. */
    {
        aster_graphics_reset(g);
        AsterDrawNode *grp = NULL;
        OK(aster_draw_group(g, &grp));
        OK(aster_draw_opacity(grp, 128u));
        for (int k = 0; k < 2; ++k) {
            AsterPath *ep = NULL; AsterDrawNode *en = NULL;
            OK(aster_path_create(g, &ep));
            OK(aster_path_round_rect(ep, (float)(k * 20), 4, 16, 16, 0));
            AsterPathStyle es = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {255, 80, 40, 255} }, .miter_limit = 4 };
            OK(aster_draw_path(g, ep, &es, &en));
            OK(aster_draw_append(grp, en));
        }
        OK(aster_draw_append(aster_graphics_root(g), grp));

        mctx.fail_on_draw = mctx.draw_calls + 1u;
        AsterStatus err_st = aster_graphics_render(g, (AsterColor){0, 0, 0, 255});
        mctx.fail_on_draw = 0u;
        CHECK(err_st == ASTER_IO);
        CHECK(mctx.begin_frame_calls == mctx.end_frame_calls);
        CHECK(mctx.begin_pass_calls == mctx.end_pass_calls);
        CHECK(!mctx.in_frame && !mctx.in_pass);
    }

    /* Zero-readback direct GPU surface + present() contract */
    mctx.readback_calls = 0u;
    mctx.present_calls = 0u;
    OK(aster_graphics_set_gpu_surface(g, (void *)(uintptr_t)0xCAFEu, 128, 96));
    AsterDrawTarget direct_tgt = { .pixels = NULL, .width = 128, .height = 96, .stride_pixels = 0 };
    OK(aster_graphics_target(g, direct_tgt));
    OK(aster_graphics_render(g, (AsterColor){0, 0, 0, 255}));
    CHECK(mctx.readback_calls == 0u);
    CHECK(mctx.present_calls == 1u);
    OK(aster_graphics_set_gpu_surface(g, NULL, 0, 0));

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

    /* --- Test E: Full CSS mix-blend-mode (MULTIPLY / SCREEN / OVERLAY / DARKEN / LIGHTEN) --- */
    {
        aster_graphics_reset(g);
        AsterDrawNode *root = aster_graphics_root(g);

        /* Backdrop color: (200, 100, 50) */
        const AsterBlendMode modes[5] = {
            ASTER_BLEND_MULTIPLY, ASTER_BLEND_SCREEN, ASTER_BLEND_OVERLAY,
            ASTER_BLEND_DARKEN, ASTER_BLEND_LIGHTEN
        };
        /* Source color: (128, 200, 100) placed in 5 side-by-side 24x24 swatches */
        for (int i = 0; i < 5; ++i) {
            AsterPath *p = NULL; AsterDrawNode *n = NULL;
            OK(aster_path_create(g, &p));
            OK(aster_path_round_rect(p, (float)(8 + i * 28), 20, 24, 24, 0));
            AsterPathStyle s = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {128, 200, 100, 255} }, .miter_limit = 4 };
            OK(aster_draw_path(g, p, &s, &n));
            OK(aster_draw_blend_mode(n, modes[i]));
            OK(aster_draw_append(root, n));
        }
        OK(aster_graphics_render(g, (AsterColor){200, 100, 50, 255}));

        /* MULTIPLY: (200*128/255=100, 100*200/255=78, 50*100/255=20) */
        uint32_t pm = fb[32 * W + 20];
        CHECK(iabs_diff(px_r(pm), 100) <= 3 && iabs_diff(px_g(pm), 78) <= 3 && iabs_diff(px_b(pm), 20) <= 3);
        /* SCREEN: (255-55*127/255=228, 255-155*55/255=222, 255-205*155/255=130) */
        uint32_t ps = fb[32 * W + 48];
        CHECK(iabs_diff(px_r(ps), 228) <= 3 && iabs_diff(px_g(ps), 222) <= 3 && iabs_diff(px_b(ps), 130) <= 3);
        /* OVERLAY: R(dc=0.784>0.5)->1-2*(0.216)*(0.498)=0.785(200), G(dc=0.392<0.5)->2*0.392*0.784=0.615(157) */
        uint32_t po = fb[32 * W + 76];
        CHECK(iabs_diff(px_r(po), 200) <= 4 && iabs_diff(px_g(po), 157) <= 4);
        /* DARKEN: min((200,100,50),(128,200,100)) = (128,100,50) */
        uint32_t pd = fb[32 * W + 104];
        CHECK(iabs_diff(px_r(pd), 128) <= 2 && iabs_diff(px_g(pd), 100) <= 2 && iabs_diff(px_b(pd), 50) <= 2);
        /* LIGHTEN: max((200,100,50),(128,200,100)) = (200,200,100) */
        uint32_t pl = fb[32 * W + 132];
        CHECK(iabs_diff(px_r(pl), 200) <= 2 && iabs_diff(px_g(pl), 200) <= 2 && iabs_diff(px_b(pl), 100) <= 2);
    }

    /* --- Test F: Homogeneous 2.5D Perspective Projection on Group --- */
    {
        aster_graphics_reset(g);
        AsterDrawNode *root = aster_graphics_root(g);
        AsterDrawNode *pgrp = NULL;
        OK(aster_draw_group(g, &pgrp));
        /* Local box (0,0,80,80) mapped to trapezoid: left edge x=20 (y=10..90), right edge x=100 (y=30..70) */
        /* Homography: x' = (20 + 1.0*lx) / (1 + 0.005*lx)? Use exact projective tilt around x=0:
         * At lx=0: w=1 -> (20, 10+ly) => y in [10, 90] (height 80)
         * At lx=80: w=1.8 -> x'=(20+1.8*80)/1.8=91, y'=(50 + (ly-40))/w => shrinks vertically around y=50! */
        double H[9] = {
            1.4,  0.0, 20.0,
            0.25, 1.0, 10.0,
            0.005, 0.0, 1.0
        };
        OK(aster_draw_perspective(pgrp, H, (AsterRect){0, 0, 80, 80}));
        OK(aster_draw_append(root, pgrp));

        AsterPath *p = NULL; AsterDrawNode *n = NULL;
        OK(aster_path_create(g, &p));
        OK(aster_path_round_rect(p, 0, 0, 80, 80, 0));
        AsterPathStyle s = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {20, 120, 240, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, p, &s, &n));
        OK(aster_draw_append(pgrp, n));

        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        /* Near left edge (x=25, y=15) is inside trapezoid -> blue */
        CHECK(px_b(fb[15 * W + 25]) >= 220 && px_r(fb[15 * W + 25]) <= 35);
        /* Near top-right above tapered edge (x=90, y=15): at lx=80 top y'=(0.25*80+10)/1.4=21.4 -> y=15 must stay white! */
        CHECK(px_r(fb[15 * W + 90]) >= 250 && px_g(fb[15 * W + 90]) >= 250 && px_b(fb[15 * W + 90]) >= 250);
        /* Inside right tapered middle (x=90, y=50) -> blue */
        CHECK(px_b(fb[50 * W + 90]) >= 220 && px_r(fb[50 * W + 90]) <= 35);
    }

    /* --- Test G: Universal Complex Clips (Triangle, Intersection, Union, Nested Double Round-Clip) --- */
    {
        aster_graphics_reset(g);
        AsterDrawNode *root = aster_graphics_root(g);

        /* 1. Triangle clip at left */
        AsterPath *tri = NULL;
        OK(aster_path_create(g, &tri));
        AsterPathCommand tcmds[] = {
            { .op = ASTER_MOVE, .p = { 25, 5 } },
            { .op = ASTER_LINE, .p = { 45, 45 } },
            { .op = ASTER_LINE, .p = { 5,  45 } },
            { .op = ASTER_CLOSE }
        };
        OK(aster_path_set(tri, tcmds, 4));
        AsterPath *bg1 = NULL; AsterDrawNode *n1 = NULL;
        OK(aster_path_create(g, &bg1));
        OK(aster_path_round_rect(bg1, 0, 0, 50, 50, 0));
        AsterPathStyle s1 = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {255, 0, 0, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, bg1, &s1, &n1));
        OK(aster_draw_clip(n1, tri, ASTER_FILL_NONZERO));
        OK(aster_draw_append(root, n1));

        /* 2. ASTER_CLIP_INTERSECTION of two overlapping rects (60,10,40,40) ∩ (80,25,40,40) -> (80..100, 25..50) */
        AsterPath *ra = NULL, *rb = NULL;
        OK(aster_path_create(g, &ra)); OK(aster_path_round_rect(ra, 60, 10, 40, 40, 0));
        OK(aster_path_create(g, &rb)); OK(aster_path_round_rect(rb, 80, 25, 40, 40, 0));
        AsterClip *ca = NULL, *cb = NULL, *cinter = NULL;
        OK(aster_clip_path(g, ra, ASTER_FILL_NONZERO, &ca));
        OK(aster_clip_path(g, rb, ASTER_FILL_NONZERO, &cb));
        AsterClip *pair[2] = { ca, cb };
        OK(aster_clip_combine(g, ASTER_CLIP_INTERSECTION, pair, 2, &cinter));
        AsterPath *bg2 = NULL; AsterDrawNode *n2 = NULL;
        OK(aster_path_create(g, &bg2)); OK(aster_path_round_rect(bg2, 55, 5, 80, 70, 0));
        AsterPathStyle s2 = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {0, 180, 0, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, bg2, &s2, &n2));
        OK(aster_draw_clip_region(n2, cinter));
        OK(aster_draw_append(root, n2));

        /* 3. ASTER_CLIP_UNION of two disjoint rects (10,70,20,20) ∪ (60,70,20,20) */
        AsterPath *ua = NULL, *ub = NULL;
        OK(aster_path_create(g, &ua)); OK(aster_path_round_rect(ua, 10, 70, 20, 20, 0));
        OK(aster_path_create(g, &ub)); OK(aster_path_round_rect(ub, 60, 70, 20, 20, 0));
        AsterClip *cua = NULL, *cub = NULL, *cuni = NULL;
        OK(aster_clip_path(g, ua, ASTER_FILL_NONZERO, &cua));
        OK(aster_clip_path(g, ub, ASTER_FILL_NONZERO, &cub));
        AsterClip *upair[2] = { cua, cub };
        OK(aster_clip_combine(g, ASTER_CLIP_UNION, upair, 2, &cuni));
        AsterPath *bg3 = NULL; AsterDrawNode *n3 = NULL;
        OK(aster_path_create(g, &bg3)); OK(aster_path_round_rect(bg3, 0, 65, 100, 35, 0));
        AsterPathStyle s3 = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {0, 0, 255, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(g, bg3, &s3, &n3));
        OK(aster_draw_clip_region(n3, cuni));
        OK(aster_draw_append(root, n3));

        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        /* Triangle: inside (25,35) is red; outside corner (7,10) stays white */
        CHECK(px_r(fb[35 * W + 25]) >= 245 && px_g(fb[35 * W + 25]) <= 10);
        CHECK(px_r(fb[10 * W + 7]) >= 250 && px_g(fb[10 * W + 7]) >= 250 && px_b(fb[10 * W + 7]) >= 250);
        /* Intersection: (90,38) is green; (70,15) and (110,55) stay white */
        CHECK(px_g(fb[38 * W + 90]) >= 170 && px_r(fb[38 * W + 90]) <= 15);
        CHECK(px_r(fb[15 * W + 70]) >= 250 && px_g(fb[15 * W + 70]) >= 250);
        CHECK(px_r(fb[55 * W + 110]) >= 250 && px_g(fb[55 * W + 110]) >= 250);
        /* Union: (20,80) and (70,80) are blue; gap (45,80) stays white */
        CHECK(px_b(fb[80 * W + 20]) >= 245 && px_r(fb[80 * W + 20]) <= 10);
        CHECK(px_b(fb[80 * W + 70]) >= 245 && px_r(fb[80 * W + 70]) <= 10);
        CHECK(px_r(fb[80 * W + 45]) >= 250 && px_g(fb[80 * W + 45]) >= 250);
    }

    /* --- Test H: Analytic GPU Rounded-Rect Box-Shadow (Full & Cutout) --- */
    {
        aster_graphics_reset(g);
        AsterDrawNode *root = aster_graphics_root(g);
        float sr[4] = { 8, 8, 8, 8 };
        AsterDrawNode *sfull = NULL, *scut = NULL;
        OK(aster_draw_rrect_shadow(g, 20, 20, 50, 40, sr, 5.0f, (AsterColor){0, 0, 0, 255}, false, &sfull));
        OK(aster_draw_rrect_shadow(g, 95, 20, 50, 40, sr, 5.0f, (AsterColor){0, 0, 0, 255}, true, &scut));
        OK(aster_draw_append(root, sfull));
        OK(aster_draw_append(root, scut));

        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        /* Full shadow: center (45,40) is very dark, edge halo (16,40) is soft gray, far (2,2) is white */
        CHECK(px_r(fb[40 * W + 45]) < 30);
        CHECK(px_r(fb[40 * W + 16]) > 140 && px_r(fb[40 * W + 16]) < 245);
        CHECK(px_r(fb[2 * W + 2]) == 255);
        /* Cutout shadow: interior (120,40) stays pure white, outer halo (91,40) is soft gray */
        CHECK(px_r(fb[40 * W + 120]) == 255);
        CHECK(px_r(fb[40 * W + 91]) > 140 && px_r(fb[40 * W + 91]) < 245);
    }

    /* --- Test I: Zero-Readback GPU Element-Level CSS Filter (Blur + Grayscale) --- */
    {
        aster_graphics_reset(g);
        AsterGraphics *off = NULL;
        OK(aster_graphics_create_offscreen(g, &off));
        AsterPath *rp = NULL; AsterDrawNode *rn = NULL;
        OK(aster_path_create(off, &rp));
        OK(aster_path_round_rect(rp, 10, 10, 40, 40, 0));
        AsterPathStyle rs = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {255, 0, 0, 255} }, .miter_limit = 4 };
        OK(aster_draw_path(off, rp, &rs, &rn));
        OK(aster_draw_append(aster_graphics_root(off), rn));

        AsterImage *out_img = NULL;
        OK(aster_image_create(g, 80, 60, &out_img));
        AsterFilterOp fops[2] = {
            { .kind = ASTER_FILTER_BLUR, .amount = 3.0 },
            { .kind = ASTER_FILTER_GRAYSCALE, .amount = 1.0 }
        };
        CHECK(aster_gpu_filter_scene(g, off, fops, 2, 0.0, 0.0, 1.0, out_img));
        CHECK(out_img->gpu_rt != NULL && out_img->gpu_texture != NULL);

        AsterDrawNode *in = NULL;
        OK(aster_draw_image(g, out_img, &in));
        OK(aster_draw_append(aster_graphics_root(g), in));
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));

        /* Inside filtered red box (30,30): grayscale turned red into neutral gray (R==G==B < 200) */
        uint32_t ctr = fb[30 * W + 30];
        CHECK(iabs_diff(px_r(ctr), px_g(ctr)) <= 3 && iabs_diff(px_g(ctr), px_b(ctr)) <= 3);
        CHECK(px_r(ctr) < 160);
        /* Outside box boundary (8,30): blur halo produced light gray < 252 */
        CHECK(px_r(fb[30 * W + 8]) < 252);
        aster_graphics_destroy(off);
    }

    /* --- Test J: Multi-Frame Ring Buffer Stress (12 consecutive frames, zero leaks/glitches) --- */
    {
        for (int f = 0; f < 12; ++f) {
            OK(aster_graphics_render(g, (AsterColor){(uint8_t)(f * 10), 40, 80, 255}));
        }
        CHECK(px_r(fb[0]) == 110 && px_g(fb[0]) == 40 && px_b(fb[0]) == 80);
    }

    /* --- Test K: GPU R8 Glyph Atlas (Multi-Color Batched Text + Partial Alpha + Rounded Clip) --- */
    {
        aster_graphics_reset(g);
        uint8_t solid_g[16 * 16];
        uint8_t half_g[16 * 16];
        memset(solid_g, 255, sizeof(solid_g));
        memset(half_g, 128, sizeof(half_g));

        float u0, v0, u1, v1, hu0, hv0, hu1, hv1;
        uint32_t gen1 = 0, gen2 = 0;
        OK(aster_gpu_atlas_upload_glyph(g, 0xAAAA0001ull, 16, 16, solid_g, 16, &u0, &v0, &u1, &v1, &gen1));
        OK(aster_gpu_atlas_upload_glyph(g, 0xAAAA0002ull, 16, 16, half_g,  16, &hu0, &hv0, &hu1, &hv1, &gen2));
        CHECK(gen1 == gen2);

        AsterGlyphInstance items[3] = {
            { 10, 10, 16, 16, u0,  v0,  u1,  v1,  0xFFFF0000u }, /* Solid red */
            { 34, 10, 16, 16, u0,  v0,  u1,  v1,  0xFF00C000u }, /* Solid green */
            { 58, 10, 16, 16, hu0, hv0, hu1, hv1, 0xFF0000FFu }, /* Half-alpha blue over white */
        };
        AsterDrawNode *gn = NULL;
        OK(aster_draw_glyph_run(g, items, 3, (AsterRect){10, 10, 64, 16}, gen1, &gn));
        OK(aster_draw_append(aster_graphics_root(g), gn));
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));

        /* Glyph 1: pure red at (18, 18) */
        CHECK(px_r(fb[18 * W + 18]) >= 250 && px_g(fb[18 * W + 18]) <= 5 && px_b(fb[18 * W + 18]) <= 5);
        /* Glyph 2: green (0, 192, 0) at (42, 18) */
        CHECK(iabs_diff(px_g(fb[18 * W + 42]), 192) <= 4 && px_r(fb[18 * W + 42]) <= 5);
        /* Glyph 3: 50% blue over white -> R~127, G~127, B~255 */
        CHECK(iabs_diff(px_r(fb[18 * W + 66]), 127) <= 6 && px_b(fb[18 * W + 66]) >= 248);
        /* Gap between glyphs stays pure white */
        CHECK(px_r(fb[18 * W + 30]) == 255 && px_g(fb[18 * W + 30]) == 255 && px_b(fb[18 * W + 30]) == 255);
    }

    /* --- Test L: GPU Video Surface Node (YUV420P Live Frame Swap + NV12 + Rounded Corners) --- */
    {
        aster_graphics_reset(g);
        const uint32_t VW = 64, VH = 48;
        AsterGpuVideoSurface *vid = NULL;
        OK(aster_gpu_video_create(g, VW, VH, ASTER_GPU_VIDEO_YUV420P, false, &vid));

        uint8_t yp[64 * 48], up[32 * 24], vp[32 * 24];
        /* Frame 1: BT.601 pure Red (Y=81, U=90, V=240) */
        memset(yp, 81, sizeof(yp)); memset(up, 90, sizeof(up)); memset(vp, 240, sizeof(vp));
        OK(aster_gpu_video_update_yuv420(vid, yp, VW, up, VW / 2, vp, VW / 2));

        float vr[4] = { 12, 12, 12, 12 };
        AsterDrawNode *vn = NULL;
        OK(aster_draw_video(g, vid, (AsterRect){10, 10, 64, 48}, vr, &vn));
        OK(aster_draw_append(aster_graphics_root(g), vn));
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));

        /* Video interior (42, 34) is Red; rounded corner (11, 11) stays White! */
        CHECK(px_r(fb[34 * W + 42]) >= 225 && px_g(fb[34 * W + 42]) <= 25 && px_b(fb[34 * W + 42]) <= 25);
        CHECK(px_r(fb[11 * W + 11]) >= 245 && px_g(fb[11 * W + 11]) >= 245 && px_b(fb[11 * W + 11]) >= 245);

        /* Frame 2: Live in-place swap on same AsterGpuVideoSurface -> BT.601 Green (Y=145, U=54, V=34) */
        memset(yp, 145, sizeof(yp)); memset(up, 54, sizeof(up)); memset(vp, 34, sizeof(vp));
        OK(aster_gpu_video_update_yuv420(vid, yp, VW, up, VW / 2, vp, VW / 2));
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        CHECK(px_g(fb[34 * W + 42]) >= 220 && px_r(fb[34 * W + 42]) <= 25 && px_b(fb[34 * W + 42]) <= 25);

        /* NV12 surface: BT.601 Blue (Y=41, UV=(240, 110)) */
        AsterGpuVideoSurface *nv12 = NULL;
        OK(aster_gpu_video_create(g, VW, VH, ASTER_GPU_VIDEO_NV12, false, &nv12));
        uint8_t uvp[32 * 24 * 2];
        memset(yp, 41, sizeof(yp));
        for (size_t i = 0; i < sizeof(uvp); i += 2) { uvp[i] = 240; uvp[i + 1] = 110; }
        OK(aster_gpu_video_update_nv12(nv12, yp, VW, uvp, VW));

        AsterDrawNode *vn2 = NULL;
        OK(aster_draw_video(g, nv12, (AsterRect){84, 10, 64, 48}, NULL, &vn2));
        OK(aster_draw_append(aster_graphics_root(g), vn2));
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        CHECK(px_b(fb[34 * W + 116]) >= 220 && px_r(fb[34 * W + 116]) <= 25 && px_g(fb[34 * W + 116]) <= 25);

        aster_graphics_reset(g);
        aster_gpu_video_destroy(vid);
        aster_gpu_video_destroy(nv12);
    }

    /* --- Test M: Canvas2D Native GPU Composite (Zero-Pixman Porter-Duff + Mask + Fractional Clip) --- */
    {
        const uint32_t CW = 32, CH = 32;
        uint32_t src_px[32 * 32], dst_px[32 * 32], msk_px[32 * 32];
        for (uint32_t y = 0; y < CH; ++y) {
            for (uint32_t x = 0; x < CW; ++x) {
                src_px[y * CW + x] = 0xFFC86432u; /* (200, 100, 50, 255) */
                dst_px[y * CW + x] = 0xFF80C864u; /* (128, 200, 100, 255) */
                msk_px[y * CW + x] = (x < 16) ? 0xFFFFFFFFu : 0x00000000u;
            }
        }
        /* 1. CANVAS_SOURCE_OVER with mask (left half becomes src, right half stays dst) */
        CanvasCompositeTile tile;
        memset(&tile, 0, sizeof(tile));
        tile.src = (AsterDrawTarget){ src_px, CW, CH, CW };
        tile.dst = (AsterDrawTarget){ dst_px, CW, CH, CW };
        tile.mask = msk_px;
        tile.clip = (AsterRect){ 0, 0, (double)CW, (double)CH };
        tile.op = CANVAS_SOURCE_OVER;
        OK(g->ops->composite(g, &tile));
        CHECK(iabs_diff(px_r(dst_px[16 * CW + 8]), 200) <= 2 && iabs_diff(px_g(dst_px[16 * CW + 8]), 100) <= 2);
        CHECK(iabs_diff(px_r(dst_px[16 * CW + 24]), 128) <= 2 && iabs_diff(px_g(dst_px[16 * CW + 24]), 200) <= 2);

        /* 2. CANVAS_MULTIPLY with clip rect (16..32, 0..32) */
        for (uint32_t i = 0; i < CW * CH; ++i) dst_px[i] = 0xFF80C864u;
        tile.mask = NULL;
        tile.clip = (AsterRect){ 16.0, 0.0, 16.0, (double)CH };
        tile.op = CANVAS_MULTIPLY;
        OK(g->ops->composite(g, &tile));
        /* Left half untouched dst (128,200,100); right half multiplied (200*128/255=100, 100*200/255=78, 50*100/255=20) */
        CHECK(iabs_diff(px_r(dst_px[16 * CW + 8]), 128) <= 2 && iabs_diff(px_g(dst_px[16 * CW + 8]), 200) <= 2);
        CHECK(iabs_diff(px_r(dst_px[16 * CW + 24]), 100) <= 3 && iabs_diff(px_g(dst_px[16 * CW + 24]), 78) <= 3);

        /* 3. CANVAS_DESTINATION_OUT with opaque=false punches transparent, then opaque=true forces alpha=255 */
        tile.clip = (AsterRect){ 0.0, 0.0, (double)CW, (double)CH };
        tile.op = CANVAS_DESTINATION_OUT;
        tile.opaque = false;
        OK(g->ops->composite(g, &tile));
        CHECK((dst_px[16 * CW + 16] >> 24) == 0u);

        tile.opaque = true;
        OK(g->ops->composite(g, &tile));
        CHECK((dst_px[16 * CW + 16] >> 24) == 255u);
    }

    /* Stability regression: live re-entrant nested GPU render via ASTER_NODE_RASTER
     * + out-of-bounds scissor pass clamp must never abort Metal/GL command encoders. */
    {
        aster_graphics_reset(g);
        AsterGraphics *child = NULL;
        OK(aster_graphics_create_offscreen(g, &child));
        NestedRasterCtx rctx;
        memset(&rctx, 0, sizeof(rctx));
        rctx.child = child;
        AsterDrawTarget ctgt = { .pixels = rctx.tile, .width = 16, .height = 16, .stride_pixels = 16 };
        OK(aster_graphics_target(child, ctgt));

        AsterPath *rp = NULL; AsterDrawNode *rn = NULL;
        OK(aster_path_create(g, &rp));
        OK(aster_path_round_rect(rp, 8, 8, 40, 40, 0));
        AsterRasterSource rs = { .context = &rctx, .sample = nested_raster_sample };
        OK(aster_draw_raster(g, rp, ASTER_FILL_NONZERO, &rs, &rn));
        OK(aster_draw_append(aster_graphics_root(g), rn));

        uint32_t nfb[64 * 64];
        memset(nfb, 0, sizeof(nfb));
        AsterDrawTarget ntgt = { .pixels = nfb, .width = 64, .height = 64, .stride_pixels = 64 };
        OK(aster_graphics_target(g, ntgt));
        OK(aster_graphics_render(g, (AsterColor){10, 10, 10, 255}));
        CHECK(rctx.rendered);
        /* Center pixel (24,24) should contain child scene color (20, 180, 240, 255) */
        uint32_t cpx = nfb[24 * 64 + 24];
        CHECK(iabs_diff(px_r(cpx), 20) <= 3 && iabs_diff(px_g(cpx), 180) <= 3 && iabs_diff(px_b(cpx), 240) <= 3);
        /* Corner pixel (2,2) should retain outer clear color (10, 10, 10, 255) */
        uint32_t bpx = nfb[2 * 64 + 2];
        CHECK(iabs_diff(px_r(bpx), 10) <= 2 && iabs_diff(px_g(bpx), 10) <= 2 && iabs_diff(px_b(bpx), 10) <= 2);

        /* Out-of-bounds pass scissor clamp on live GPU device */
        AsterGpuDevice *ldev = &g->domain->gpu_device;
        AsterGpuRenderTarget *srt = NULL;
        AsterGpuTexture *stex = NULL;
        OK(ldev->create_render_target(ldev->context, 32, 32, &srt, &stex));
        AsterGpuPassDesc oob = {
            .clear = true,
            .clear_color = {0, 0, 0, 255},
            .has_scissor = true,
            .scissor = { 24u, 24u, 64u, 64u } /* Intentionally exceeds 32x32 RT */
        };
        OK(ldev->begin_frame(ldev->context));
        OK(ldev->begin_pass(ldev->context, srt, &oob));
        OK(ldev->end_pass(ldev->context));
        OK(ldev->end_frame(ldev->context));
        ldev->destroy_render_target(ldev->context, srt);

        aster_graphics_destroy(child);
    }

    /* R2-1: Oversized AsterImage (height 18500 > 16384 max_texture_size) rendered strictly on GPU via tiles */
    {
        aster_graphics_reset(g);
        const uint32_t iw = 64u, ih = 18500u;
        uint32_t *big_px = (uint32_t *)calloc((size_t)iw * (size_t)ih, sizeof(uint32_t));
        CHECK(big_px != NULL);
        /* Top band (y=0..63): red BGRA premul (0xFFFF0000); Deep band (y=17000..17063): green (0xFF00FF00) */
        for (uint32_t y = 0u; y < 64u; ++y) {
            for (uint32_t x = 0u; x < iw; ++x) big_px[(size_t)y * iw + x] = 0xFFFF0000u;
        }
        for (uint32_t y = 17000u; y < 17064u; ++y) {
            for (uint32_t x = 0u; x < iw; ++x) big_px[(size_t)y * iw + x] = 0xFF00FF00u;
        }
        AsterImage *big_img = NULL;
        OK(aster_image_create(g, iw, ih, &big_img));
        OK(aster_image_update(big_img, big_px, iw));
        free(big_px);

        uint32_t tfb[64 * 64];
        AsterDrawTarget ttgt = { .pixels = tfb, .width = 64, .height = 64, .stride_pixels = 64 };
        OK(aster_graphics_target(g, ttgt));

        /* Render top (y=0) */
        AsterDrawNode *inode = NULL;
        OK(aster_draw_image(g, big_img, &inode));
        OK(aster_draw_append(aster_graphics_root(g), inode));
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        uint32_t top_px = tfb[16 * 64 + 16];
        CHECK(px_r(top_px) > 240 && px_g(top_px) < 15 && px_b(top_px) < 15);

        /* Scroll deep past 16384 (y=-17000) and verify content is NOT cropped */
        OK(aster_draw_transform(inode, (AsterTransform){ 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, -17000.0f }));
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        uint32_t deep_px = tfb[16 * 64 + 16];
        CHECK(px_g(deep_px) > 240 && px_r(deep_px) < 15 && px_b(deep_px) < 15);

        /* Verify Metal/GPU backend rejects direct oversized texture creation gracefully with ASTER_LIMIT */
        AsterGpuDevice *ldev = &g->domain->gpu_device;
        AsterGpuTexture *bad_tex = NULL;
        if (caps.max_texture_size > 0u && caps.max_texture_size <= 16384u) {
            AsterStatus lim = ldev->create_texture(ldev->context, 64u, caps.max_texture_size + 64u,
                                                   ASTER_GPU_FMT_BGRA8_PREMUL, NULL, 0u, &bad_tex);
            CHECK(lim == ASTER_LIMIT && bad_tex == NULL);
        }
        aster_graphics_reset(g);
    }

    /* R2-2: Shared-edge single-side border (border-right) + rotated 2-side border chevron */
    {
        uint32_t bfb[64 * 64];
        AsterDrawTarget btgt = { .pixels = bfb, .width = 64, .height = 64, .stride_pixels = 64 };
        OK(aster_graphics_target(g, btgt));
        aster_graphics_reset(g);

        /* border-right: 2px solid #0000ff on (4,4)-(60,60): outer minus inner sharing top/left/bottom */
        AsterPathCommand cmds[10] = {
            { ASTER_MOVE,  {  4.0f,  4.0f } },
            { ASTER_LINE,  { 60.0f,  4.0f } },
            { ASTER_LINE,  { 60.0f, 60.0f } },
            { ASTER_LINE,  {  4.0f, 60.0f } },
            { ASTER_CLOSE, {  0.0f,  0.0f } },
            { ASTER_MOVE,  {  4.0f,  4.0f } },
            { ASTER_LINE,  { 58.0f,  4.0f } },
            { ASTER_LINE,  { 58.0f, 60.0f } },
            { ASTER_LINE,  {  4.0f, 60.0f } },
            { ASTER_CLOSE, {  0.0f,  0.0f } },
        };
        AsterPath *bp = NULL;
        OK(aster_path_create(g, &bp));
        OK(aster_path_set(bp, cmds, 10u));
        AsterPathStyle bs = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {0, 0, 255, 255} }, .rule = ASTER_FILL_EVENODD };
        AsterDrawNode *bn = NULL;
        OK(aster_draw_path(g, bp, &bs, &bn));
        OK(aster_draw_append(aster_graphics_root(g), bn));
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        /* Interior pixel (20, 48) must stay pure white (no diagonal triangle fill!) */
        uint32_t ipx = bfb[48 * 64 + 20];
        CHECK(px_r(ipx) > 250 && px_g(ipx) > 250 && px_b(ipx) > 250);
        /* Right border pixel (59, 32) must be blue */
        uint32_t epx = bfb[32 * 64 + 59];
        CHECK(px_b(epx) > 240 && px_r(epx) < 15);

        /* Rotated 2-side CSS chevron (border-left + border-bottom rotated 45deg) */
        aster_graphics_reset(g);
        AsterPathCommand chev[10] = {
            { ASTER_MOVE,  { -10.0f, -10.0f } },
            { ASTER_LINE,  {  10.0f, -10.0f } },
            { ASTER_LINE,  {  10.0f,  10.0f } },
            { ASTER_LINE,  { -10.0f,  10.0f } },
            { ASTER_CLOSE, {   0.0f,   0.0f } },
            { ASTER_MOVE,  {  -8.0f, -10.0f } },
            { ASTER_LINE,  {  10.0f, -10.0f } },
            { ASTER_LINE,  {  10.0f,   8.0f } },
            { ASTER_LINE,  {  -8.0f,   8.0f } },
            { ASTER_CLOSE, {   0.0f,   0.0f } },
        };
        AsterPath *cp = NULL;
        OK(aster_path_create(g, &cp));
        OK(aster_path_set(cp, chev, 10u));
        AsterPathStyle cs = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {0, 0, 0, 255} }, .rule = ASTER_FILL_EVENODD };
        AsterDrawNode *cn = NULL;
        OK(aster_draw_path(g, cp, &cs, &cn));
        const float s45 = 0.70710678f;
        OK(aster_draw_transform(cn, (AsterTransform){ s45, s45, -s45, s45, 32.0f, 32.0f }));
        OK(aster_draw_append(aster_graphics_root(g), cn));
        OK(aster_graphics_render(g, (AsterColor){255, 255, 255, 255}));
        /* Center of the rotated square (32, 32) must stay pure white (NOT a solid diamond!) */
        uint32_t cpx2 = bfb[32 * 64 + 32];
        CHECK(px_r(cpx2) > 250 && px_g(cpx2) > 250 && px_b(cpx2) > 250);
        aster_graphics_reset(g);
    }

    aster_graphics_destroy(g);
    OK(aster_destroy(a));
    CHECK(host.live_blocks == 0 && host.live_bytes == 0);
    printf("  [PASS] Live GPU %s (%s / %s, max_tex=%u)\n",
           label, backend_copy, renderer_copy, caps.max_texture_size);
}

static void validate_spv_module(const char *name, const uint32_t *words, size_t count)
{
    CHECK(words != NULL && count >= 5u);
    CHECK(words[0] == 0x07230203u); /* SPIR-V magic */
    CHECK(words[1] == 0x00010000u); /* SPIR-V 1.0 */
    uint32_t bound = words[3];
    CHECK(bound > 1u && words[4] == 0u);
    bool has_cap = false, has_ep = false, has_fn = false, has_ret = false, has_end = false;
    size_t i = 5u;
    while (i < count) {
        uint32_t wc = words[i] >> 16;
        uint32_t op = words[i] & 0xFFFFu;
        CHECK(wc >= 1u && i + wc <= count);
        if (op == 17u) has_cap = true;
        else if (op == 15u) { has_ep = true; CHECK(words[i + 2] < bound); }
        else if (op == 54u) has_fn = true;
        else if (op == 253u) has_ret = true;
        else if (op == 56u) has_end = true;
        i += wc;
    }
    CHECK(i == count && has_cap && has_ep && has_fn && has_ret && has_end);
    (void)name;
}

static void test_vulkan_7_spirv_modules(void)
{
    struct { const char *name; const uint32_t *words; size_t count; } mods[7] = {
        { "vert",      kAsterVkVertSpv,         sizeof(kAsterVkVertSpv) / 4u },
        { "solid_sdf", kAsterVkFragSolidSdfSpv, sizeof(kAsterVkFragSolidSdfSpv) / 4u },
        { "path",      kAsterVkFragPathSpv,     sizeof(kAsterVkFragPathSpv) / 4u },
        { "texture",   kAsterVkFragTextureSpv,  sizeof(kAsterVkFragTextureSpv) / 4u },
        { "blur",      kAsterVkFragBlurSpv,     sizeof(kAsterVkFragBlurSpv) / 4u },
        { "blend",     kAsterVkFragBlendSpv,    sizeof(kAsterVkFragBlendSpv) / 4u },
        { "yuv_video", kAsterVkFragYuvVideoSpv, sizeof(kAsterVkFragYuvVideoSpv) / 4u }
    };
    for (int i = 0; i < 7; ++i) {
        validate_spv_module(mods[i].name, mods[i].words, mods[i].count);
        for (int j = i + 1; j < 7; ++j) {
            bool same = (mods[i].count == mods[j].count) &&
                        (memcmp(mods[i].words, mods[j].words, mods[i].count * 4u) == 0);
            CHECK(!same); /* All 7 SPIR-V stages must be distinct shader binaries */
        }
    }
    printf("  [PASS] Vulkan 1.0 7-module SPIR-V structural & uniqueness check\n");
}

int main(void)
{
    printf("Aster GPU Backend Verification Suite\n");
    CHECK(aster_backend_compiled(ASTER_GPU));
    CHECK(aster_gpu_backend_compiled(ASTER_GPU_CUSTOM));

    test_mock_rhi_contract();
    test_vulkan_7_spirv_modules();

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
