/* Aster | A S T E R | 2026-12-01
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/acc2d.h"
#include "aster/graphics.h"
#include "posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

typedef struct {
    Aster2DCaps caps;
    bool force_unsupported;
    int alloc_count;
    int free_count;
    int import_count;
    int release_import_count;
    int sync_hw_count;
    int sync_cpu_count;
    int batch_begins;
    int batch_submits;
    int waits;
    int fill_calls;
    int blit_calls;
} Mock2D;

static uint32_t premul_over(uint32_t src, uint32_t dst)
{
    uint32_t sa = src >> 24;
    uint32_t inv = 255u - sa;
    uint32_t oa = sa + (((dst >> 24) * inv + 127u) / 255u);
    uint32_t or_ = ((src >> 16) & 0xFFu) + ((((dst >> 16) & 0xFFu) * inv + 127u) / 255u);
    uint32_t og = ((src >> 8) & 0xFFu) + ((((dst >> 8) & 0xFFu) * inv + 127u) / 255u);
    uint32_t ob = (src & 0xFFu) + (((dst & 0xFFu) * inv + 127u) / 255u);
    if (oa > 255u) oa = 255u;
    if (or_ > 255u) or_ = 255u;
    if (og > 255u) og = 255u;
    if (ob > 255u) ob = 255u;
    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static uint32_t pack_premul(AsterColor c)
{
    uint32_t r = (c.r * c.a + 127u) / 255u;
    uint32_t g = (c.g * c.a + 127u) / 255u;
    uint32_t b = (c.b * c.a + 127u) / 255u;
    return ((uint32_t)c.a << 24) | (r << 16) | (g << 8) | b;
}

static AsterStatus mock_query_caps(void *ctx, Aster2DCaps *out)
{
    Mock2D *m = ctx;
    *out = m->caps;
    return ASTER_OK;
}

static AsterStatus mock_alloc(void *ctx, uint32_t w, uint32_t h, Aster2DPixelFormat fmt,
                              uint32_t usage, Aster2DSurface *out)
{
    Mock2D *m = ctx;
    size_t sz = (size_t)w * (size_t)h * 4u;
    void *p = calloc(1, sz);
    if (!p) return ASTER_NOMEM;
    m->alloc_count++;
    *out = (Aster2DSurface){
        .hw_handle = p,
        .vaddr = p,
        .width = w,
        .height = h,
        .stride_bytes = w * 4u,
        .size_bytes = sz,
        .format = fmt,
        .usage = usage,
        .domain = ASTER_2D_DOMAIN_CPU_DIRTY,
    };
    return ASTER_OK;
}

static void mock_free(void *ctx, Aster2DSurface *s)
{
    Mock2D *m = ctx;
    m->free_count++;
    free(s->hw_handle);
    s->hw_handle = s->vaddr = NULL;
}

static AsterStatus mock_import(void *ctx, void *vaddr, uint32_t w, uint32_t h,
                               uint32_t stride, size_t sz, Aster2DPixelFormat fmt,
                               Aster2DSurface *out)
{
    Mock2D *m = ctx;
    m->import_count++;
    *out = (Aster2DSurface){
        .hw_handle = vaddr,
        .vaddr = vaddr,
        .width = w,
        .height = h,
        .stride_bytes = stride,
        .size_bytes = sz,
        .format = fmt,
        .flags = ASTER_2D_SURFACE_IMPORTED_VADDR,
        .domain = ASTER_2D_DOMAIN_CPU_DIRTY,
    };
    return ASTER_OK;
}

static void mock_release_import(void *ctx, Aster2DSurface *s)
{
    Mock2D *m = ctx;
    m->release_import_count++;
    s->hw_handle = NULL;
}

static AsterStatus mock_sync_hw(void *ctx, Aster2DSurface *s, const AsterPixelRect *r)
{
    (void)s; (void)r;
    ((Mock2D *)ctx)->sync_hw_count++;
    return ASTER_OK;
}

static AsterStatus mock_sync_cpu(void *ctx, Aster2DSurface *s, const AsterPixelRect *r)
{
    (void)s; (void)r;
    ((Mock2D *)ctx)->sync_cpu_count++;
    return ASTER_OK;
}

static AsterStatus mock_begin(void *ctx) { ((Mock2D *)ctx)->batch_begins++; return ASTER_OK; }
static AsterStatus mock_submit(void *ctx) { ((Mock2D *)ctx)->batch_submits++; return ASTER_OK; }
static AsterStatus mock_wait(void *ctx, uint64_t t) { (void)t; ((Mock2D *)ctx)->waits++; return ASTER_OK; }

static AsterStatus mock_fill(void *ctx, const Aster2DFillOp *op)
{
    Mock2D *m = ctx;
    if (m->force_unsupported) return ASTER_UNSUPPORTED;
    m->fill_calls++;
    uint32_t px = pack_premul(op->color);
    uint32_t *dst = (uint32_t *)op->dst->vaddr;
    uint32_t stride = op->dst->stride_bytes / 4u;
    for (uint32_t y = op->rect.y; y < op->rect.y + op->rect.height; ++y) {
        for (uint32_t x = op->rect.x; x < op->rect.x + op->rect.width; ++x) {
            if (op->blend == ASTER_2D_BLEND_SRC) dst[y * stride + x] = px;
            else dst[y * stride + x] = premul_over(px, dst[y * stride + x]);
        }
    }
    return ASTER_OK;
}

static AsterStatus mock_blit(void *ctx, const Aster2DBlitOp *op)
{
    Mock2D *m = ctx;
    if (m->force_unsupported) return ASTER_UNSUPPORTED;
    m->blit_calls++;
    const uint32_t *src = (const uint32_t *)op->src->vaddr;
    uint32_t *dst = (uint32_t *)op->dst->vaddr;
    uint32_t s_stride = op->src->stride_bytes / 4u;
    uint32_t d_stride = op->dst->stride_bytes / 4u;
    for (uint32_t y = 0; y < op->dst_rect.height; ++y) {
        uint32_t sy = op->src_rect.y + (uint32_t)((uint64_t)y * op->src_rect.height / op->dst_rect.height);
        uint32_t dy = op->dst_rect.y + y;
        for (uint32_t x = 0; x < op->dst_rect.width; ++x) {
            uint32_t sx = op->src_rect.x + (uint32_t)((uint64_t)x * op->src_rect.width / op->dst_rect.width);
            uint32_t dx = op->dst_rect.x + x;
            if (op->clip && (dx < op->clip->x || dx >= op->clip->x + op->clip->width ||
                             dy < op->clip->y || dy >= op->clip->y + op->clip->height))
                continue;
            uint32_t sp = src[sy * s_stride + sx];
            if (op->global_alpha < 255u) {
                uint32_t ga = op->global_alpha;
                uint32_t a = ((sp >> 24) * ga + 127u) / 255u;
                uint32_t r = (((sp >> 16) & 0xFFu) * ga + 127u) / 255u;
                uint32_t g = (((sp >> 8) & 0xFFu) * ga + 127u) / 255u;
                uint32_t b = ((sp & 0xFFu) * ga + 127u) / 255u;
                sp = (a << 24) | (r << 16) | (g << 8) | b;
            }
            if (op->blend == ASTER_2D_BLEND_SRC) dst[dy * d_stride + dx] = sp;
            else dst[dy * d_stride + dx] = premul_over(sp, dst[dy * d_stride + dx]);
        }
    }
    return ASTER_OK;
}

static void assert_pixels_close(const uint32_t *a, const uint32_t *b, size_t n, int max_diff)
{
    for (size_t i = 0; i < n; ++i) {
        uint32_t pa = a[i], pb = b[i];
        for (int shift = 0; shift < 32; shift += 8) {
            int ca = (int)((pa >> shift) & 0xFFu);
            int cb = (int)((pb >> shift) & 0xFFu);
            int d = ca > cb ? ca - cb : cb - ca;
            if (d > max_diff) {
                fprintf(stderr, "pixel mismatch at %zu: hw=%08X ref=%08X (diff=%d)\n", i, pa, pb, d);
                abort();
            }
        }
    }
}

static Aster2DAccelerator make_acc(Mock2D *m, bool with_batch)
{
    return (Aster2DAccelerator){
        .abi_version = ASTER_ACC2D_ABI_VERSION,
        .struct_size = sizeof(Aster2DAccelerator),
        .context = m,
        .query_caps = mock_query_caps,
        .alloc_surface = (m->caps.mem_caps & ASTER_2D_MEM_ALLOC_SURFACE) ? mock_alloc : NULL,
        .free_surface = (m->caps.mem_caps & ASTER_2D_MEM_ALLOC_SURFACE) ? mock_free : NULL,
        .import_vaddr = (m->caps.mem_caps & ASTER_2D_MEM_IMPORT_VADDR) ? mock_import : NULL,
        .release_import = (m->caps.mem_caps & ASTER_2D_MEM_IMPORT_VADDR) ? mock_release_import : NULL,
        .sync_for_hw = mock_sync_hw,
        .sync_for_cpu = mock_sync_cpu,
        .begin_batch = with_batch ? mock_begin : NULL,
        .submit_batch = with_batch ? mock_submit : NULL,
        .wait = with_batch ? mock_wait : NULL,
        .fill_rect = mock_fill,
        .blit = mock_blit,
    };
}

static void render_scene(AsterGraphics *g, bool rounded_clip, uint8_t img_opacity,
                         float scale, bool opaque_img)
{
    aster_graphics_reset(g);
    AsterDrawNode *root = aster_graphics_root(g);

    /* Background path (forces CPU Cairo draw before HW blit) */
    AsterPath *bg_path = NULL;
    CHECK(aster_path_create(g, &bg_path) == ASTER_OK);
    CHECK(aster_path_round_rect(bg_path, 10, 10, 280, 280, 0) == ASTER_OK);
    AsterPathStyle bg_style = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {32, 128, 192, 255} } };
    AsterDrawNode *bg_node = NULL;
    CHECK(aster_draw_path(g, bg_path, &bg_style, &bg_node) == ASTER_OK);
    CHECK(aster_draw_append(root, bg_node) == ASTER_OK);

    /* 160x160 image (> 128x128 threshold) */
    AsterImage *img = NULL;
    CHECK(aster_image_create(g, 160, 160, &img) == ASTER_OK);
    uint32_t *src = malloc(160u * 160u * 4u);
    CHECK(src != NULL);
    for (size_t i = 0; i < 160u * 160u; ++i)
        src[i] = opaque_img ? 0xFF336699u : 0x80604020u;
    CHECK(aster_image_update(img, src, 160) == ASTER_OK);
    free(src);

    AsterDrawNode *img_node = NULL;
    CHECK(aster_draw_image(g, img, &img_node) == ASTER_OK);
    CHECK(aster_draw_transform(img_node, (AsterTransform){scale, 0, 0, scale, 40, 40}) == ASTER_OK);
    CHECK(aster_draw_opacity(img_node, img_opacity) == ASTER_OK);
    if (rounded_clip) {
        AsterPath *clip_p = NULL;
        CHECK(aster_path_create(g, &clip_p) == ASTER_OK);
        CHECK(aster_path_round_rect(clip_p, 0, 0, 160, 160, 24) == ASTER_OK);
        CHECK(aster_draw_clip(img_node, clip_p, ASTER_FILL_NONZERO) == ASTER_OK);
    }
    CHECK(aster_draw_append(root, img_node) == ASTER_OK);

    /* Foreground CPU path (forces HW -> CPU sync_for_cpu transition!) */
    AsterPath *fg_path = NULL;
    CHECK(aster_path_create(g, &fg_path) == ASTER_OK);
    CHECK(aster_path_round_rect(fg_path, 60, 60, 40, 40, 6) == ASTER_OK);
    AsterPathStyle fg_style = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = {220, 80, 40, 180} } };
    AsterDrawNode *fg_node = NULL;
    CHECK(aster_draw_path(g, fg_path, &fg_style, &fg_node) == ASTER_OK);
    CHECK(aster_draw_append(root, fg_node) == ASTER_OK);

    CHECK(aster_graphics_render(g, (AsterColor){240, 240, 240, 255}) == ASTER_OK);
    CHECK(aster_graphics_sync_target_cpu(g) == ASTER_OK);
}

int main(void)
{
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = 32u * 1024u * 1024u;
    Aster *a = NULL;
    CHECK(aster_create(&cfg, &a) == ASTER_OK);
    AsterGraphics *g = NULL;
    CHECK(aster_graphics_create(a, ASTER_CAIRO, &g) == ASTER_OK);

    uint32_t *ref = calloc(320u * 320u, 4u);
    CHECK(ref != NULL);
    AsterDrawTarget ref_target = { ref, 320, 320, 320 };

    /* 1. RK3506 profile: NONE_MMU, alloc_surface only, SOLID_FILL=0, MULTI_ALPHA=0, SCALE_WITH_BLEND=1 */
    {
        Mock2D m = {
            .caps = {
                .abi_version = ASTER_ACC2D_ABI_VERSION,
                .struct_size = sizeof(Aster2DCaps),
                .driver_name = "mock-rk3506",
                .mem_caps = ASTER_2D_MEM_ALLOC_SURFACE,
                .op_caps = ASTER_2D_CAP_COPY_BLIT | ASTER_2D_CAP_BLEND_PREMUL_SRCOVER |
                           ASTER_2D_CAP_BLEND_STRAIGHT_SRCOVER | ASTER_2D_CAP_GLOBAL_ALPHA |
                           ASTER_2D_CAP_SCALE_NEAREST | ASTER_2D_CAP_SCALE_BILINEAR |
                           ASTER_2D_CAP_SCALE_WITH_BLEND,
                .src_formats = ASTER_2D_FMT_ARGB8888_PREMUL | ASTER_2D_FMT_XRGB8888,
                .dst_formats = ASTER_2D_FMT_ARGB8888_PREMUL | ASTER_2D_FMT_XRGB8888,
                .min_width = 2, .min_height = 2,
                .max_src_width = 1280, .max_src_height = 1280,
                .max_dst_width = 1280, .max_dst_height = 1280,
                .min_blit_area_px = 16384,
                .min_blend_area_px = 16384,
            },
        };
        Aster2DAccelerator acc = make_acc(&m, false);

        /* Pure Cairo reference */
        CHECK(aster_graphics_target(g, ref_target) == ASTER_OK);
        render_scene(g, false, 255, 1.0f, false);

        /* HW-accelerated pass */
        Aster2DSurface hw_tgt = {0};
        CHECK(mock_alloc(&m, 320, 320, ASTER_2D_FMT_ARGB8888_PREMUL, ASTER_2D_USAGE_TARGET, &hw_tgt) == ASTER_OK);
        CHECK(aster_graphics_set_accelerator(g, &acc) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, &hw_tgt) == ASTER_OK);
        render_scene(g, false, 255, 1.0f, false);

        CHECK(m.fill_calls == 0); /* SOLID_FILL disabled on RK3506 */
        CHECK(m.blit_calls == 1); /* 160x160 premul image hit RGA! */
        CHECK(m.sync_hw_count >= 2); /* src + dst flushed before HW blit */
        CHECK(m.sync_cpu_count >= 1); /* dst invalidated before fg CPU path */
        assert_pixels_close((const uint32_t *)hw_tgt.vaddr, ref, 320u * 320u, 1);

        /* Rounded clip MUST fall back to Cairo! */
        CHECK(aster_graphics_set_accelerator(g, NULL) == ASTER_OK);
        CHECK(aster_graphics_target(g, ref_target) == ASTER_OK);
        render_scene(g, true, 255, 1.0f, false);

        CHECK(aster_graphics_set_accelerator(g, &acc) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, &hw_tgt) == ASTER_OK);
        int blits_before = m.blit_calls;
        render_scene(g, true, 255, 1.0f, false);
        CHECK(m.blit_calls == blits_before); /* Rounded clip bypassed HW! */
        assert_pixels_close((const uint32_t *)hw_tgt.vaddr, ref, 320u * 320u, 0);

        /* Translucent image + opacity < 255 MUST fall back when MULTI_ALPHA=0! */
        CHECK(aster_graphics_set_accelerator(g, NULL) == ASTER_OK);
        CHECK(aster_graphics_target(g, ref_target) == ASTER_OK);
        render_scene(g, false, 128, 1.0f, false);

        CHECK(aster_graphics_set_accelerator(g, &acc) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, &hw_tgt) == ASTER_OK);
        blits_before = m.blit_calls;
        render_scene(g, false, 128, 1.0f, false);
        CHECK(m.blit_calls == blits_before);
        assert_pixels_close((const uint32_t *)hw_tgt.vaddr, ref, 320u * 320u, 0);

        /* Scaled 1.5x premul image MUST hit HW! */
        blits_before = m.blit_calls;
        render_scene(g, false, 255, 1.5f, false);
        CHECK(m.blit_calls == blits_before + 1);
        CHECK(aster_graphics_acc2d_stats(g).hw_scaled_blits == 1);

        /* Runtime UNSUPPORTED fallback MUST produce identical pixels! */
        m.force_unsupported = true;
        CHECK(aster_graphics_set_accelerator(g, NULL) == ASTER_OK);
        CHECK(aster_graphics_target(g, ref_target) == ASTER_OK);
        render_scene(g, false, 255, 1.0f, false);
        CHECK(aster_graphics_set_accelerator(g, &acc) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, &hw_tgt) == ASTER_OK);
        render_scene(g, false, 255, 1.0f, false);
        CHECK(aster_graphics_acc2d_stats(g).cpu_fallbacks >= 1);
        assert_pixels_close((const uint32_t *)hw_tgt.vaddr, ref, 320u * 320u, 0);

        CHECK(aster_graphics_set_accelerator(g, NULL) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, NULL) == ASTER_OK);
        aster_graphics_reset(g);
        mock_free(&m, &hw_tgt);
        CHECK(m.alloc_count == m.free_count);
    }

    /* 2. STM32H7 DMA2D profile: Straight-alpha only (BLEND_PREMUL=0), SOLID_FILL=1, NO scale */
    {
        Mock2D m = {
            .caps = {
                .abi_version = ASTER_ACC2D_ABI_VERSION,
                .struct_size = sizeof(Aster2DCaps),
                .driver_name = "mock-stm32h7-dma2d",
                .mem_caps = ASTER_2D_MEM_ALLOC_SURFACE,
                .op_caps = ASTER_2D_CAP_SOLID_FILL | ASTER_2D_CAP_COPY_BLIT |
                           ASTER_2D_CAP_BLEND_STRAIGHT_SRCOVER | ASTER_2D_CAP_GLOBAL_ALPHA,
                .src_formats = ASTER_2D_FMT_ARGB8888_PREMUL | ASTER_2D_FMT_XRGB8888,
                .dst_formats = ASTER_2D_FMT_ARGB8888_PREMUL | ASTER_2D_FMT_XRGB8888,
            },
        };
        Aster2DAccelerator acc = make_acc(&m, false);
        Aster2DSurface hw_tgt = {0};
        CHECK(mock_alloc(&m, 320, 320, ASTER_2D_FMT_ARGB8888_PREMUL, ASTER_2D_USAGE_TARGET, &hw_tgt) == ASTER_OK);
        CHECK(aster_graphics_set_accelerator(g, &acc) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, &hw_tgt) == ASTER_OK);
        render_scene(g, false, 255, 1.0f, false);
        CHECK(m.fill_calls >= 1); /* Opaque clear + solid rect hit DMA2D */
        CHECK(m.blit_calls == 0); /* Premul translucent image blocked from Straight-only DMA2D! */

        CHECK(aster_graphics_set_accelerator(g, NULL) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, NULL) == ASTER_OK);
        aster_graphics_reset(g);
        mock_free(&m, &hw_tgt);
        CHECK(m.alloc_count == m.free_count);
    }

    /* 3. ESP32-P4 split-engine profile (SCALE=1, BLEND_PREMUL=1, SCALE_WITH_BLEND=0) + Command-List Batch + IOMMU import */
    {
        Mock2D m = {
            .caps = {
                .abi_version = ASTER_ACC2D_ABI_VERSION,
                .struct_size = sizeof(Aster2DCaps),
                .driver_name = "mock-esp32p4-split-batch",
                .mem_caps = ASTER_2D_MEM_IMPORT_VADDR,
                .op_caps = ASTER_2D_CAP_SOLID_FILL | ASTER_2D_CAP_COPY_BLIT |
                           ASTER_2D_CAP_BLEND_PREMUL_SRCOVER | ASTER_2D_CAP_SCALE_BILINEAR |
                           ASTER_2D_CAP_ASYNC_BATCH,
                .src_formats = ASTER_2D_FMT_ARGB8888_PREMUL,
                .dst_formats = ASTER_2D_FMT_ARGB8888_PREMUL,
            },
        };
        Aster2DAccelerator acc = make_acc(&m, true);
        uint32_t *buf = calloc(320u * 320u, 4u);
        CHECK(buf != NULL);
        Aster2DSurface ext_tgt = {
            .hw_handle = buf, .vaddr = buf, .width = 320, .height = 320,
            .stride_bytes = 320u * 4u, .size_bytes = 320u * 320u * 4u,
            .format = ASTER_2D_FMT_ARGB8888_PREMUL, .flags = ASTER_2D_SURFACE_EXTERNAL,
        };
        CHECK(aster_graphics_set_accelerator(g, &acc) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, &ext_tgt) == ASTER_OK);
        /* Scaled + translucent -> rejected by SCALE_WITH_BLEND=0 */
        render_scene(g, false, 255, 1.5f, false);
        CHECK(m.fill_calls >= 1);
        CHECK(m.blit_calls == 0);
        CHECK(m.batch_begins >= 1 && m.batch_submits >= 1 && m.waits >= 1);
        /* 1:1 translucent -> imported via import_vaddr and blitted! */
        render_scene(g, false, 255, 1.0f, false);
        CHECK(m.import_count >= 1);
        CHECK(m.blit_calls == 1);

        CHECK(aster_graphics_set_accelerator(g, NULL) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, NULL) == ASTER_OK);
        aster_graphics_reset(g);
        CHECK(m.import_count == m.release_import_count);
        free(buf);
    }

    /* 4. MULTI_ALPHA + HW-backed Opacity Group (container opacity < 255 with path + image) */
    {
        Mock2D m = {
            .caps = {
                .abi_version = ASTER_ACC2D_ABI_VERSION,
                .struct_size = sizeof(Aster2DCaps),
                .driver_name = "mock-rk3506-multi-alpha",
                .mem_caps = ASTER_2D_MEM_ALLOC_SURFACE,
                .op_caps = ASTER_2D_CAP_COPY_BLIT | ASTER_2D_CAP_BLEND_PREMUL_SRCOVER |
                           ASTER_2D_CAP_BLEND_STRAIGHT_SRCOVER | ASTER_2D_CAP_GLOBAL_ALPHA |
                           ASTER_2D_CAP_MULTI_ALPHA | ASTER_2D_CAP_SCALE_NEAREST |
                           ASTER_2D_CAP_SCALE_BILINEAR | ASTER_2D_CAP_SCALE_WITH_BLEND,
                .src_formats = ASTER_2D_FMT_ARGB8888_PREMUL | ASTER_2D_FMT_XRGB8888,
                .dst_formats = ASTER_2D_FMT_ARGB8888_PREMUL | ASTER_2D_FMT_XRGB8888,
                .min_width = 2, .min_height = 2,
                .max_src_width = 1280, .max_src_height = 1280,
                .max_dst_width = 1280, .max_dst_height = 1280,
                .min_blit_area_px = 4096,
                .min_blend_area_px = 2048,
            },
        };
        Aster2DAccelerator acc = make_acc(&m, false);
        Aster2DSurface hw_tgt = {0};
        CHECK(mock_alloc(&m, 320, 320, ASTER_2D_FMT_ARGB8888_PREMUL, ASTER_2D_USAGE_TARGET, &hw_tgt) == ASTER_OK);

        /* Render a group with opacity=128 containing BOTH a solid path AND a 160x160 translucent image. */
        for (int pass = 0; pass < 2; ++pass) {
            if (pass == 0) {
                CHECK(aster_graphics_set_accelerator(g, NULL) == ASTER_OK);
                CHECK(aster_graphics_target(g, ref_target) == ASTER_OK);
            } else {
                CHECK(aster_graphics_set_accelerator(g, &acc) == ASTER_OK);
                CHECK(aster_graphics_target_surface(g, &hw_tgt) == ASTER_OK);
            }
            aster_graphics_reset(g);
            AsterDrawNode *root = aster_graphics_root(g);

            AsterDrawNode *grp = NULL;
            CHECK(aster_draw_group(g, &grp) == ASTER_OK);
            CHECK(aster_draw_opacity(grp, 128) == ASTER_OK);
            CHECK(aster_draw_append(root, grp) == ASTER_OK);

            /* Child 1: opaque vector rect inside the opacity group */
            AsterPath *rp = NULL;
            CHECK(aster_path_create(g, &rp) == ASTER_OK);
            CHECK(aster_path_round_rect(rp, 20, 20, 200, 200, 0) == ASTER_OK);
            AsterDrawNode *pn = NULL;
            AsterPathStyle st = { .fill = { .kind = ASTER_BRUSH_SOLID, .color = { 40, 120, 200, 255 } } };
            CHECK(aster_draw_path(g, rp, &st, &pn) == ASTER_OK);
            CHECK(aster_draw_append(grp, pn) == ASTER_OK);

            /* Child 2: 160x160 translucent image inside the opacity group */
            AsterImage *img = NULL;
            CHECK(aster_image_create(g, 160, 160, &img) == ASTER_OK);
            uint32_t *px = calloc(160u * 160u, 4u);
            CHECK(px != NULL);
            uint32_t fill_px = pack_premul((AsterColor){ 220, 100, 60, 180 });
            for (size_t k = 0; k < 160u * 160u; ++k) px[k] = fill_px;
            CHECK(aster_image_update(img, px, 160) == ASTER_OK);
            free(px);
            AsterDrawNode *in = NULL;
            CHECK(aster_draw_image(g, img, &in) == ASTER_OK);
            CHECK(aster_draw_transform(in, (AsterTransform){ 1, 0, 0, 1, 40, 40 }) == ASTER_OK);
            CHECK(aster_draw_append(grp, in) == ASTER_OK);

            CHECK(aster_graphics_render(g, (AsterColor){ 20, 24, 30, 255 }) == ASTER_OK);
            if (pass == 1) CHECK(aster_graphics_sync_target_cpu(g) == ASTER_OK);
        }

        /* Expect 2 hardware blits: (1) inner image -> group surface, (2) group surface -> target (MULTI_ALPHA)! */
        CHECK(m.blit_calls == 2);
        assert_pixels_close((const uint32_t *)hw_tgt.vaddr, ref, 320u * 320u, 2);

        CHECK(aster_graphics_set_accelerator(g, NULL) == ASTER_OK);
        CHECK(aster_graphics_target_surface(g, NULL) == ASTER_OK);
        aster_graphics_reset(g);
        mock_free(&m, &hw_tgt);
        CHECK(m.alloc_count == m.free_count);
    }

    free(ref);
    aster_graphics_destroy(g);
    aster_destroy(a);
    puts("aster_graphics_acc2d_test: PASS");
    return 0;
}
