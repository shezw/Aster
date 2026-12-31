/*
 * Aster | A S T E R
 * Vendor-neutral GPU 2D Renderer Backend (ASTER_GPU) | 2026-12-13
 * Translates AsterDrawNode retained scene graphs into AsterGpuDevice RHI calls
 * (Metal / OpenGL ES 3.0 / OpenGL 3.3 Core / Vulkan 1.1+ / Custom).
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "gpu_internal.h"
#include "internal.h"
#include "../canvas/renderer.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Public GPU Backend Registry & Device Factory
 * ========================================================================= */

bool aster_gpu_backend_compiled(AsterGpuBackendKind kind)
{
    switch (kind) {
    case ASTER_GPU_AUTO:
        return aster_gpu_backend_compiled(ASTER_GPU_METAL) ||
               aster_gpu_backend_compiled(ASTER_GPU_VULKAN) ||
               aster_gpu_backend_compiled(ASTER_GPU_GL) ||
               aster_gpu_backend_compiled(ASTER_GPU_GLES);
#if ASTER_GPU_ENABLE_METAL
    case ASTER_GPU_METAL: return true;
#endif
#if ASTER_GPU_ENABLE_GL
    case ASTER_GPU_GL: return true;
#endif
#if ASTER_GPU_ENABLE_GLES
    case ASTER_GPU_GLES: return true;
#endif
#if ASTER_GPU_ENABLE_VULKAN
    case ASTER_GPU_VULKAN: return true;
#endif
    case ASTER_GPU_CUSTOM: return true;
    default: return false;
    }
}

static AsterGpuBackendKind parse_env_gpu_kind(void)
{
    const char *env = getenv("ASTER_GPU_BACKEND");
    if (!env || !*env) return ASTER_GPU_AUTO;
    if (strcmp(env, "metal") == 0) return ASTER_GPU_METAL;
    if (strcmp(env, "gl") == 0 || strcmp(env, "opengl") == 0) return ASTER_GPU_GL;
    if (strcmp(env, "gles") == 0 || strcmp(env, "gles3") == 0) return ASTER_GPU_GLES;
    if (strcmp(env, "vulkan") == 0 || strcmp(env, "vk") == 0) return ASTER_GPU_VULKAN;
    return ASTER_GPU_AUTO;
}

AsterStatus aster_gpu_device_create(AsterGpuBackendKind kind,
                                    const AsterGpuConfig *config,
                                    AsterGpuDevice *out_device)
{
    if (!out_device) return ASTER_INVALID;
    memset(out_device, 0, sizeof(*out_device));

    if (kind == ASTER_GPU_AUTO) {
        AsterGpuBackendKind env_kind = parse_env_gpu_kind();
        if (env_kind != ASTER_GPU_AUTO) {
            return aster_gpu_device_create(env_kind, config, out_device);
        }
        /* Try industry-standard backends in host-optimal priority order */
        static const AsterGpuBackendKind order[] = {
            ASTER_GPU_METAL, ASTER_GPU_VULKAN, ASTER_GPU_GL, ASTER_GPU_GLES
        };
        for (size_t i = 0u; i < sizeof(order) / sizeof(order[0]); ++i) {
            if (aster_gpu_backend_compiled(order[i]) &&
                aster_gpu_device_create(order[i], config, out_device) == ASTER_OK) {
                return ASTER_OK;
            }
        }
        return ASTER_UNSUPPORTED;
    }

    switch (kind) {
#if ASTER_GPU_ENABLE_METAL
    case ASTER_GPU_METAL:
        return aster_gpu_metal_create(config, out_device);
#endif
#if ASTER_GPU_ENABLE_GL
    case ASTER_GPU_GL:
        return aster_gpu_gl_create(config, out_device);
#endif
#if ASTER_GPU_ENABLE_GLES
    case ASTER_GPU_GLES:
        return aster_gpu_gles_create(config, out_device);
#endif
#if ASTER_GPU_ENABLE_VULKAN
    case ASTER_GPU_VULKAN:
        return aster_gpu_vulkan_create(config, out_device);
#endif
    default:
        return ASTER_UNSUPPORTED;
    }
}

void aster_gpu_device_destroy(AsterGpuDevice *device)
{
    if (!device) return;
    if (device->destroy && device->context) {
        device->destroy(device->context);
    }
    memset(device, 0, sizeof(*device));
}

AsterStatus aster_graphics_set_gpu_device(AsterGraphics *g,
                                          const AsterGpuDevice *device,
                                          bool take_ownership)
{
    if (!g || !g->domain || !device) return ASTER_INVALID;
    if (device->abi_version != ASTER_GPU_ABI_VERSION ||
        device->struct_size != sizeof(AsterGpuDevice) ||
        !device->create_render_target || !device->draw_mesh || !device->readback) {
        return ASTER_INVALID;
    }
    aster_gpu_detach_domain(g->domain);
    g->domain->gpu_device = *device;
    g->domain->gpu_attached = true;
    g->domain->gpu_owned = take_ownership;
    g->target_changed = true;
    return ASTER_OK;
}

AsterStatus aster_graphics_set_gpu_surface(AsterGraphics *g,
                                           void *native_surface,
                                           uint32_t width, uint32_t height);

/* =========================================================================
 * Domain-Shared GPU R8 Glyph Atlas (2048x1024, shelf-packed, hash-cached)
 * ========================================================================= */

enum {
    GPU_ATLAS_W        = 2048u,
    GPU_ATLAS_H        = 1024u,
    GPU_ATLAS_BUCKETS  = 8192u, /* Power of 2, open-addressed linear probing */
    GPU_ATLAS_MAX_ITEM = 256u
};

typedef struct {
    uint64_t key;
    float    u0, v0, u1, v1;
    bool     used;
} GpuAtlasEntry;

typedef struct {
    AsterGpuTexture *tex;
    uint32_t         cursor_x;
    uint32_t         cursor_y;
    uint32_t         row_h;
    uint32_t         gen;
    uint32_t         count;
    uint8_t         *pack_buf;
    size_t           pack_cap;
    GpuAtlasEntry    entries[GPU_ATLAS_BUCKETS];
} GpuGlyphAtlas;

static void gpu_atlas_destroy(AsterGraphicsDomain *domain)
{
    if (!domain || !domain->gpu_atlas) return;
    GpuGlyphAtlas *at = (GpuGlyphAtlas *)domain->gpu_atlas;
    if (at->tex && domain->gpu_attached && domain->gpu_device.destroy_texture) {
        domain->gpu_device.destroy_texture(domain->gpu_device.context, at->tex);
    }
    free(at->pack_buf);
    free(at);
    domain->gpu_atlas = NULL;
}

static AsterStatus gpu_ensure_device(AsterGraphics *g);

AsterStatus aster_gpu_atlas_upload_glyph(AsterGraphics *g, uint64_t key, uint32_t w, uint32_t h,
                                         const uint8_t *alpha, int32_t stride,
                                         float *u0, float *v0, float *u1, float *v1, uint32_t *out_gen)
{
    if (!g || !g->domain || g->backend != ASTER_GPU || !w || !h || !alpha || !u0 || !v0 || !u1 || !v1) {
        return ASTER_INVALID;
    }
    if (w > GPU_ATLAS_MAX_ITEM || h > GPU_ATLAS_MAX_ITEM) return ASTER_LIMIT;
    AsterStatus st = gpu_ensure_device(g);
    if (st != ASTER_OK) return st;

    AsterGpuDevice *dev = &g->domain->gpu_device;
    if (!dev->create_texture || !dev->update_texture) return ASTER_UNSUPPORTED;

    GpuGlyphAtlas *at = (GpuGlyphAtlas *)g->domain->gpu_atlas;
    if (!at) {
        at = (GpuGlyphAtlas *)calloc(1u, sizeof(*at));
        if (!at) return ASTER_NOMEM;
        /* Allocate zero-initialized R8 atlas texture so 1-px gutters are always 0 alpha. */
        uint8_t *zeros = (uint8_t *)calloc((size_t)GPU_ATLAS_W * GPU_ATLAS_H, 1u);
        if (!zeros) { free(at); return ASTER_NOMEM; }
        st = dev->create_texture(dev->context, GPU_ATLAS_W, GPU_ATLAS_H,
                                 ASTER_GPU_FMT_R8, zeros, GPU_ATLAS_W, &at->tex);
        free(zeros);
        if (st != ASTER_OK) { free(at); return st; }
        at->gen = 1u;
        at->cursor_x = 1u;
        at->cursor_y = 1u;
        g->domain->gpu_atlas = at;
    }

    /* Probe open-addressed cache */
    uint32_t mask = GPU_ATLAS_BUCKETS - 1u;
    uint32_t idx = (uint32_t)((key ^ (key >> 33)) * UINT64_C(0xff51afd7ed558ccd) >> 32) & mask;
    for (uint32_t probe = 0u; probe < GPU_ATLAS_BUCKETS; ++probe) {
        GpuAtlasEntry *e = &at->entries[(idx + probe) & mask];
        if (!e->used) {
            /* Shelf pack with 1-px gutter */
            if (at->count >= (GPU_ATLAS_BUCKETS * 3u) / 4u) return ASTER_LIMIT;
            if (at->cursor_x + w + 1u > GPU_ATLAS_W) {
                at->cursor_x = 1u;
                at->cursor_y += at->row_h + 1u;
                at->row_h = 0u;
            }
            if (at->cursor_y + h + 1u > GPU_ATLAS_H) return ASTER_LIMIT;

            uint32_t gx = at->cursor_x;
            uint32_t gy = at->cursor_y;
            at->cursor_x += w + 1u;
            if (h > at->row_h) at->row_h = h;

            const uint8_t *upload_ptr = alpha;
            uint32_t upload_stride = w;
            if (stride != (int32_t)w) {
                size_t need = (size_t)w * (size_t)h;
                if (need > at->pack_cap) {
                    uint8_t *nb = (uint8_t *)realloc(at->pack_buf, need);
                    if (!nb) return ASTER_NOMEM;
                    at->pack_buf = nb;
                    at->pack_cap = need;
                }
                for (uint32_t r = 0u; r < h; ++r) {
                    memcpy(at->pack_buf + (size_t)r * w, alpha + (ptrdiff_t)r * stride, w);
                }
                upload_ptr = at->pack_buf;
            }
            st = dev->update_texture(dev->context, at->tex, gx, gy, w, h, upload_ptr, upload_stride);
            if (st != ASTER_OK) return st;

            float iw = 1.0f / (float)GPU_ATLAS_W;
            float ih = 1.0f / (float)GPU_ATLAS_H;
            e->key = key;
            e->u0 = (float)gx * iw;
            e->v0 = (float)gy * ih;
            e->u1 = (float)(gx + w) * iw;
            e->v1 = (float)(gy + h) * ih;
            e->used = true;
            at->count++;
            *u0 = e->u0; *v0 = e->v0; *u1 = e->u1; *v1 = e->v1;
            if (out_gen) *out_gen = at->gen;
            return ASTER_OK;
        }
        if (e->key == key) {
            *u0 = e->u0; *v0 = e->v0; *u1 = e->u1; *v1 = e->v1;
            if (out_gen) *out_gen = at->gen;
            return ASTER_OK;
        }
    }
    return ASTER_LIMIT;
}

/* =========================================================================
 * GPU Video Surface (Zero-CPU-Convert YUV420P / NV12 / External Surface)
 * ========================================================================= */

struct AsterGpuVideoSurface {
    AsterGraphicsDomain *domain;
    uint32_t             w, h;
    AsterGpuVideoFormat  fmt;
    bool                 full_range;
    AsterGpuTexture     *planes[3];
    bool                 ready;
};

AsterStatus aster_gpu_video_create(AsterGraphics *g, uint32_t width, uint32_t height,
                                   AsterGpuVideoFormat fmt, bool full_range,
                                   AsterGpuVideoSurface **out_video)
{
    if (out_video) *out_video = NULL;
    if (!g || !g->domain || g->backend != ASTER_GPU || !width || !height || !out_video) {
        return ASTER_INVALID;
    }
    AsterStatus st = gpu_ensure_device(g);
    if (st != ASTER_OK) return st;

    AsterGpuVideoSurface *v = (AsterGpuVideoSurface *)calloc(1u, sizeof(*v));
    if (!v) return ASTER_NOMEM;
    v->domain = g->domain;
    v->w = width;
    v->h = height;
    v->fmt = fmt;
    v->full_range = full_range;
    *out_video = v;
    return ASTER_OK;
}

static void video_release_planes(AsterGpuVideoSurface *v)
{
    if (!v || !v->domain) return;
    AsterGpuDevice *dev = v->domain->gpu_attached ? &v->domain->gpu_device : NULL;
    for (int i = 0; i < 3; ++i) {
        if (v->planes[i] && dev && dev->destroy_texture) {
            dev->destroy_texture(dev->context, v->planes[i]);
        }
        v->planes[i] = NULL;
    }
    v->ready = false;
}

AsterStatus aster_gpu_video_update_yuv420(AsterGpuVideoSurface *v,
                                          const uint8_t *y, uint32_t y_stride,
                                          const uint8_t *u, uint32_t u_stride,
                                          const uint8_t *vp, uint32_t v_stride)
{
    if (!v || !v->domain || !v->domain->gpu_attached || v->fmt != ASTER_GPU_VIDEO_YUV420P ||
        !y || !u || !vp) {
        return ASTER_INVALID;
    }
    AsterGpuDevice *dev = &v->domain->gpu_device;
    uint32_t cw = (v->w + 1u) >> 1, ch = (v->h + 1u) >> 1;
    AsterStatus st = ASTER_OK;
    if (!v->planes[0]) {
        st = dev->create_texture(dev->context, v->w, v->h, ASTER_GPU_FMT_R8, y, y_stride ? y_stride : v->w, &v->planes[0]);
        if (st == ASTER_OK) st = dev->create_texture(dev->context, cw, ch, ASTER_GPU_FMT_R8, u, u_stride ? u_stride : cw, &v->planes[1]);
        if (st == ASTER_OK) st = dev->create_texture(dev->context, cw, ch, ASTER_GPU_FMT_R8, vp, v_stride ? v_stride : cw, &v->planes[2]);
        if (st != ASTER_OK) { video_release_planes(v); return st; }
    } else {
        st = dev->update_texture(dev->context, v->planes[0], 0u, 0u, v->w, v->h, y, y_stride ? y_stride : v->w);
        if (st == ASTER_OK) st = dev->update_texture(dev->context, v->planes[1], 0u, 0u, cw, ch, u, u_stride ? u_stride : cw);
        if (st == ASTER_OK) st = dev->update_texture(dev->context, v->planes[2], 0u, 0u, cw, ch, vp, v_stride ? v_stride : cw);
    }
    if (st == ASTER_OK) v->ready = true;
    return st;
}

AsterStatus aster_gpu_video_update_nv12(AsterGpuVideoSurface *v,
                                        const uint8_t *y, uint32_t y_stride,
                                        const uint8_t *uv, uint32_t uv_stride)
{
    if (!v || !v->domain || !v->domain->gpu_attached || v->fmt != ASTER_GPU_VIDEO_NV12 ||
        !y || !uv) {
        return ASTER_INVALID;
    }
    AsterGpuDevice *dev = &v->domain->gpu_device;
    uint32_t cw = (v->w + 1u) >> 1, ch = (v->h + 1u) >> 1;
    AsterStatus st = ASTER_OK;
    if (!v->planes[0]) {
        st = dev->create_texture(dev->context, v->w, v->h, ASTER_GPU_FMT_R8, y, y_stride ? y_stride : v->w, &v->planes[0]);
        if (st == ASTER_OK) st = dev->create_texture(dev->context, cw, ch, ASTER_GPU_FMT_RG8, uv, uv_stride ? uv_stride : cw * 2u, &v->planes[1]);
        if (st != ASTER_OK) { video_release_planes(v); return st; }
    } else {
        st = dev->update_texture(dev->context, v->planes[0], 0u, 0u, v->w, v->h, y, y_stride ? y_stride : v->w);
        if (st == ASTER_OK) st = dev->update_texture(dev->context, v->planes[1], 0u, 0u, cw, ch, uv, uv_stride ? uv_stride : cw * 2u);
    }
    if (st == ASTER_OK) v->ready = true;
    return st;
}

AsterStatus aster_gpu_video_import_external(AsterGpuVideoSurface *v,
                                            const AsterGpuExternalTextureDesc *p0,
                                            const AsterGpuExternalTextureDesc *p1,
                                            const AsterGpuExternalTextureDesc *p2)
{
    if (!v || !v->domain || !v->domain->gpu_attached || !p0) return ASTER_INVALID;
    AsterGpuDevice *dev = &v->domain->gpu_device;
    if (!dev->import_external_texture) return ASTER_UNSUPPORTED;
    video_release_planes(v);
    AsterStatus st = dev->import_external_texture(dev->context, p0, &v->planes[0]);
    if (st == ASTER_OK && p1) st = dev->import_external_texture(dev->context, p1, &v->planes[1]);
    if (st == ASTER_OK && p2) st = dev->import_external_texture(dev->context, p2, &v->planes[2]);
    if (st != ASTER_OK) { video_release_planes(v); return st; }
    v->ready = true;
    return ASTER_OK;
}

void aster_gpu_video_destroy(AsterGpuVideoSurface *v)
{
    if (!v) return;
    video_release_planes(v);
    free(v);
}

typedef struct GpuCtxState GpuCtxState;
static void gpu_release_rts(AsterGraphics *g, GpuCtxState *st, bool keep_surface_rt);

void aster_gpu_detach_domain(AsterGraphicsDomain *domain)
{
    if (!domain) return;
    gpu_atlas_destroy(domain);
    if (!domain->gpu_attached) return;
    for (AsterGraphics *g = domain->contexts; g; g = g->domain_next) {
        if (g->backend != ASTER_GPU || !g->backend_data) continue;
        for (AsterImage *i = g->images; i; i = i->next) {
            if (i->gpu_texture || i->gpu_rt) aster_gpu_release_image(g, i);
        }
        gpu_release_rts(g, (GpuCtxState *)g->backend_data, false);
    }
    if (domain->gpu_owned) {
        aster_gpu_device_destroy(&domain->gpu_device);
    } else {
        memset(&domain->gpu_device, 0, sizeof(domain->gpu_device));
    }
    domain->gpu_attached = false;
    domain->gpu_owned = false;
    domain->gpu_surface = NULL;
    domain->gpu_surface_w = 0u;
    domain->gpu_surface_h = 0u;
}

void aster_gpu_release_image(AsterGraphics *g, AsterImage *img)
{
    if (!g || !g->domain || !img) return;
    if (img->gpu_rt) {
        if (g->domain->gpu_attached && g->domain->gpu_device.destroy_render_target) {
            g->domain->gpu_device.destroy_render_target(g->domain->gpu_device.context, img->gpu_rt);
        }
        img->gpu_rt = NULL;
        img->gpu_texture = NULL;
        img->gpu_texture_revision = 0u;
        return;
    }
    if (!img->gpu_texture) return;
    if (g->domain->gpu_attached && g->domain->gpu_device.destroy_texture) {
        g->domain->gpu_device.destroy_texture(g->domain->gpu_device.context, img->gpu_texture);
    }
    img->gpu_texture = NULL;
    img->gpu_texture_revision = 0u;
}

/* =========================================================================
 * Per-Context GPU Render State, Offscreen RT Pool & Draw Batcher
 * ========================================================================= */

enum {
    GPU_MAX_POOL_RTS   = 16u,
    GPU_BATCH_MAX_V    = 4096u,
    GPU_BATCH_MAX_I    = 12288u
};

typedef struct {
    AsterGpuRenderTarget *rt;
    AsterGpuTexture      *tex;
    uint32_t              w, h;
    bool                  in_use;
} GpuPoolSlot;

typedef struct {
    bool                active;
    AsterGpuShaderKind  shader;
    AsterGpuBlendOp     blend;
    AsterGpuFilter      filter;
    bool                has_scissor;
    AsterPixelRect      scissor;
    AsterGpuTexture    *textures[3];
    AsterGpuUniforms    uniforms;
    AsterGpuVertex      verts[GPU_BATCH_MAX_V];
    uint16_t            indices[GPU_BATCH_MAX_I];
    uint32_t            vcount;
    uint32_t            icount;
} GpuBatch;

struct GpuCtxState {
    /* Persistent window/surface backbuffer RT for direct GPU presentation (pixels == NULL) */
    AsterGpuRenderTarget *surface_rt;
    AsterGpuTexture      *surface_tex;
    uint32_t              surface_w, surface_h;
    void                 *surface_cookie;
    bool                  surface_rt_valid;
    /* Scratch/CPU-readback RT for CPU pixel targets & compositor bitmap caches (pixels != NULL) */
    AsterGpuRenderTarget *primary_rt;
    AsterGpuTexture      *primary_tex;
    uint32_t              rt_w, rt_h;
    bool                  primary_rt_valid;
    GpuPoolSlot           pool[GPU_MAX_POOL_RTS];
    AsterGpuMeshBuilder   mesh;
    AsterGpuTexture      *upload_tex;
    uint32_t              upload_w, upload_h;
    GpuBatch              batch;
};

typedef struct {
    AsterGraphics        *g;
    GpuCtxState          *st;
    AsterGpuDevice       *dev;
    AsterGpuRenderTarget *cur_rt;
    AsterGpuTexture      *cur_tex;
    AsterGpuTexture      *parent_tex;
    uint32_t              vp_w, vp_h;
    uint32_t              max_tex;
    bool                  has_scissor;
    AsterPixelRect        scissor;
    bool                  has_round_clip;
    float                 rc_rect[4];
    float                 rc_radii[4];
    bool                  suppress_blend;
    bool                  suppress_persp;
    bool                  suppress_clip;
    bool                  pass_open;
    AsterStatus           error;
} GpuRenderCtx;

typedef struct {
    GpuRenderCtx *prev_rc;
    bool          was_pass_open;
} GpuSuspendedFrame;

static AsterStatus flush_batch(GpuRenderCtx *rc);

static AsterStatus gpu_open_pass(GpuRenderCtx *rc, AsterGpuRenderTarget *rt, const AsterGpuPassDesc *desc)
{
    AsterStatus st = rc->dev->begin_pass(rc->dev->context, rt, desc);
    if (st == ASTER_OK) rc->pass_open = true;
    return st;
}

static AsterStatus gpu_close_pass(GpuRenderCtx *rc)
{
    if (!rc->pass_open) return ASTER_OK;
    rc->pass_open = false;
    return rc->dev->end_pass(rc->dev->context);
}

static AsterStatus gpu_suspend_active_frame(AsterGraphicsDomain *dom, GpuSuspendedFrame *saved)
{
    saved->prev_rc = NULL;
    saved->was_pass_open = false;
    if (!dom || !dom->gpu_active_rc) return ASTER_OK;
    GpuRenderCtx *outer = (GpuRenderCtx *)dom->gpu_active_rc;
    saved->prev_rc = outer;
    saved->was_pass_open = outer->pass_open;
    AsterStatus st = ASTER_OK;
    if (outer->pass_open) {
        st = flush_batch(outer);
        AsterStatus ep = gpu_close_pass(outer);
        if (st == ASTER_OK) st = ep;
    }
    AsterStatus ef = outer->dev->end_frame(outer->dev->context);
    if (st == ASTER_OK) st = ef;
    dom->gpu_active_rc = NULL;
    return st;
}

static AsterStatus gpu_resume_active_frame(AsterGraphicsDomain *dom, const GpuSuspendedFrame *saved)
{
    if (!dom || !saved || !saved->prev_rc) return ASTER_OK;
    GpuRenderCtx *outer = saved->prev_rc;
    dom->gpu_active_rc = outer;
    AsterStatus st = outer->dev->begin_frame(outer->dev->context);
    if (st == ASTER_OK && saved->was_pass_open && outer->cur_rt) {
        AsterGpuPassDesc resume = {
            .clear = false,
            .has_scissor = outer->has_scissor,
            .scissor = outer->scissor
        };
        st = gpu_open_pass(outer, outer->cur_rt, &resume);
    }
    return st;
}

static AsterStatus flush_batch(GpuRenderCtx *rc)
{
    GpuBatch *b = &rc->st->batch;
    if (!b->active || b->icount == 0u) {
        b->active = false;
        b->vcount = 0u;
        b->icount = 0u;
        return ASTER_OK;
    }
    AsterGpuDrawCmd cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.shader = b->shader;
    cmd.blend = b->blend;
    cmd.filter = b->filter;
    cmd.wrap = ASTER_GPU_WRAP_CLAMP;
    cmd.has_scissor = b->has_scissor;
    cmd.scissor = b->scissor;
    cmd.textures[0] = b->textures[0];
    cmd.textures[1] = b->textures[1];
    cmd.textures[2] = b->textures[2];
    cmd.vertices = b->verts;
    cmd.vertex_count = b->vcount;
    cmd.indices = b->indices;
    cmd.index_count = b->icount;
    cmd.uniforms = &b->uniforms;
    b->active = false;
    b->vcount = 0u;
    b->icount = 0u;
    return rc->dev->draw_mesh(rc->dev->context, &cmd);
}

static AsterStatus submit_mesh(GpuRenderCtx *rc, AsterGpuShaderKind shader, AsterGpuBlendOp blend,
                               AsterGpuFilter filter, AsterGpuTexture *t0, AsterGpuTexture *t1, AsterGpuTexture *t2,
                               const AsterGpuVertex *verts, uint32_t vcount,
                               const uint16_t *indices, uint32_t icount,
                               const AsterGpuUniforms *u)
{
    if (!vcount || !icount) return ASTER_OK;
    /* Batch consecutive identical-state PATH & TEXTURE draws into a single draw_mesh(). */
    bool batchable = (shader == ASTER_GPU_SHADER_PATH || shader == ASTER_GPU_SHADER_TEXTURE) &&
                     vcount <= GPU_BATCH_MAX_V && icount <= GPU_BATCH_MAX_I &&
                     u->color1[3] < 0.5f; /* Keep perspective quads unbatched */
    GpuBatch *b = &rc->st->batch;
    if (!batchable) {
        AsterStatus st = flush_batch(rc);
        if (st != ASTER_OK) return st;
        AsterGpuDrawCmd cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.shader = shader;
        cmd.blend = blend;
        cmd.filter = filter;
        cmd.wrap = ASTER_GPU_WRAP_CLAMP;
        cmd.has_scissor = rc->has_scissor;
        cmd.scissor = rc->scissor;
        cmd.textures[0] = t0; cmd.textures[1] = t1; cmd.textures[2] = t2;
        cmd.vertices = verts; cmd.vertex_count = vcount;
        cmd.indices = indices; cmd.index_count = icount;
        cmd.uniforms = u;
        return rc->dev->draw_mesh(rc->dev->context, &cmd);
    }

    bool compat = b->active &&
                  b->shader == shader && b->blend == blend && b->filter == filter &&
                  b->has_scissor == rc->has_scissor &&
                  (!rc->has_scissor || memcmp(&b->scissor, &rc->scissor, sizeof(AsterPixelRect)) == 0) &&
                  b->textures[0] == t0 && b->textures[1] == t1 && b->textures[2] == t2 &&
                  memcmp(&b->uniforms, u, sizeof(AsterGpuUniforms)) == 0 &&
                  (b->vcount + vcount <= GPU_BATCH_MAX_V) &&
                  (b->icount + icount <= GPU_BATCH_MAX_I);
    if (!compat) {
        AsterStatus st = flush_batch(rc);
        if (st != ASTER_OK) return st;
        b->active = true;
        b->shader = shader;
        b->blend = blend;
        b->filter = filter;
        b->has_scissor = rc->has_scissor;
        b->scissor = rc->scissor;
        b->textures[0] = t0; b->textures[1] = t1; b->textures[2] = t2;
        b->uniforms = *u;
        b->vcount = 0u;
        b->icount = 0u;
    }

    uint16_t base = (uint16_t)b->vcount;
    memcpy(b->verts + b->vcount, verts, (size_t)vcount * sizeof(AsterGpuVertex));
    for (uint32_t i = 0u; i < icount; ++i) {
        b->indices[b->icount + i] = (uint16_t)(base + indices[i]);
    }
    b->vcount += vcount;
    b->icount += icount;
    return ASTER_OK;
}

static void gpu_release_rts(AsterGraphics *g, GpuCtxState *st, bool keep_surface_rt)
{
    if (!g || !g->domain || !st) return;
    AsterGpuDevice *dev = g->domain->gpu_attached ? &g->domain->gpu_device : NULL;
    if (dev && dev->destroy_render_target) {
        if (!keep_surface_rt && st->surface_rt) {
            dev->destroy_render_target(dev->context, st->surface_rt);
            st->surface_rt = NULL;
            st->surface_tex = NULL;
            st->surface_w = st->surface_h = 0u;
            st->surface_cookie = NULL;
            st->surface_rt_valid = false;
        }
        if (st->primary_rt) dev->destroy_render_target(dev->context, st->primary_rt);
        for (size_t i = 0u; i < GPU_MAX_POOL_RTS; ++i) {
            if (st->pool[i].rt) dev->destroy_render_target(dev->context, st->pool[i].rt);
        }
    } else if (!keep_surface_rt) {
        st->surface_rt = NULL;
        st->surface_tex = NULL;
        st->surface_w = st->surface_h = 0u;
        st->surface_cookie = NULL;
        st->surface_rt_valid = false;
    }
    if (dev && dev->destroy_texture && st->upload_tex) {
        dev->destroy_texture(dev->context, st->upload_tex);
    }
    st->primary_rt = NULL;
    st->primary_tex = NULL;
    st->rt_w = st->rt_h = 0u;
    st->primary_rt_valid = false;
    memset(st->pool, 0, sizeof(st->pool));
    st->upload_tex = NULL;
    st->upload_w = st->upload_h = 0u;
}

AsterStatus aster_graphics_set_gpu_surface(AsterGraphics *g,
                                           void *native_surface,
                                           uint32_t width, uint32_t height)
{
    if (!g || !g->domain || g->backend != ASTER_GPU) return ASTER_INVALID;
    bool changed = (g->domain->gpu_surface != native_surface ||
                    g->domain->gpu_surface_w != (native_surface ? width : 0u) ||
                    g->domain->gpu_surface_h != (native_surface ? height : 0u));
    g->domain->gpu_surface = native_surface;
    g->domain->gpu_surface_w = native_surface ? width : 0u;
    g->domain->gpu_surface_h = native_surface ? height : 0u;
    if (changed) {
        GpuCtxState *st = (GpuCtxState *)g->backend_data;
        if (st && !native_surface) {
            gpu_release_rts(g, st, false);
        } else if (st && st->surface_cookie != native_surface) {
            st->surface_rt_valid = false;
        }
        g->target_changed = true;
    }
    if (native_surface) {
        (void)gpu_ensure_device(g);
    }
    return ASTER_OK;
}

static AsterStatus gpu_ensure_device(AsterGraphics *g)
{
    if (!g || !g->domain) return ASTER_INVALID;
    if (g->domain->gpu_attached) return ASTER_OK;
    AsterGpuConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.width = g->target.width ? g->target.width : (g->domain->gpu_surface_w ? g->domain->gpu_surface_w : 64u);
    cfg.height = g->target.height ? g->target.height : (g->domain->gpu_surface_h ? g->domain->gpu_surface_h : 64u);
    AsterStatus st = aster_gpu_device_create(ASTER_GPU_AUTO, &cfg, &g->domain->gpu_device);
    if (st == ASTER_OK) {
        g->domain->gpu_attached = true;
        g->domain->gpu_owned = true;
    }
    return st;
}

AsterStatus aster_gpu_ensure_attached(AsterGraphics *g)
{
    if (!g || g->backend != ASTER_GPU) return ASTER_OK;
    return gpu_ensure_device(g);
}

AsterStatus aster_gpu_flush_present(AsterGraphicsDomain *domain)
{
    if (!domain || !domain->gpu_present_pending) return ASTER_OK;
    AsterGraphics *g = domain->gpu_present_ctx;
    domain->gpu_present_pending = false;
    domain->gpu_present_ctx = NULL;
    if (!g || !domain->gpu_attached || !domain->gpu_surface || !domain->gpu_device.present) {
        return ASTER_OK;
    }
    GpuCtxState *st = (GpuCtxState *)g->backend_data;
    if (!st || !st->surface_rt || !st->surface_rt_valid) return ASTER_OK;
    AsterStatus pst = domain->gpu_device.present(domain->gpu_device.context,
                                                 st->surface_rt, domain->gpu_surface);
    return (pst == ASTER_OK || pst == ASTER_BUSY) ? ASTER_OK : pst;
}

static AsterStatus gpu_acquire_pool_rt(GpuRenderCtx *rc, uint32_t w, uint32_t h, GpuPoolSlot **out_slot)
{
    *out_slot = NULL;
    if (w == 0u) w = 1u;
    if (h == 0u) h = 1u;
    for (size_t i = 0u; i < GPU_MAX_POOL_RTS; ++i) {
        GpuPoolSlot *sl = &rc->st->pool[i];
        if (!sl->in_use && sl->rt && sl->w == w && sl->h == h) {
            sl->in_use = true;
            *out_slot = sl;
            return ASTER_OK;
        }
    }
    for (size_t i = 0u; i < GPU_MAX_POOL_RTS; ++i) {
        GpuPoolSlot *sl = &rc->st->pool[i];
        if (!sl->in_use) {
            if (sl->rt && rc->dev->destroy_render_target) {
                rc->dev->destroy_render_target(rc->dev->context, sl->rt);
                sl->rt = NULL; sl->tex = NULL;
            }
            AsterStatus st = rc->dev->create_render_target(rc->dev->context, w, h, &sl->rt, &sl->tex);
            if (st != ASTER_OK) return st;
            sl->w = w; sl->h = h; sl->in_use = true;
            *out_slot = sl;
            return ASTER_OK;
        }
    }
    return ASTER_LIMIT;
}

static void gpu_release_pool_rt(GpuPoolSlot *sl)
{
    if (sl) sl->in_use = false;
}

/* =========================================================================
 * Transform, Uniform & Geometry Helpers
 * ========================================================================= */

static inline AsterTransform xform_mul(AsterTransform p, AsterTransform c)
{
    return (AsterTransform){
        .a = p.a * c.a + p.c * c.b,
        .b = p.b * c.a + p.d * c.b,
        .c = p.a * c.c + p.c * c.d,
        .d = p.b * c.c + p.d * c.d,
        .e = p.a * c.e + p.c * c.f + p.e,
        .f = p.b * c.e + p.d * c.f + p.f
    };
}

static inline bool xform_is_axis_aligned(AsterTransform m)
{
    return fabsf(m.b) < 1e-5f && fabsf(m.c) < 1e-5f && m.a > 0.0f && m.d > 0.0f;
}

static inline bool xform_invert(AsterTransform m, AsterTransform *inv)
{
    double det = (double)m.a * (double)m.d - (double)m.b * (double)m.c;
    if (fabs(det) < 1e-12) return false;
    double id = 1.0 / det;
    inv->a = (float)((double)m.d * id);
    inv->b = (float)(-(double)m.b * id);
    inv->c = (float)(-(double)m.c * id);
    inv->d = (float)((double)m.a * id);
    inv->e = (float)(((double)m.c * (double)m.f - (double)m.d * (double)m.e) * id);
    inv->f = (float)(((double)m.b * (double)m.e - (double)m.a * (double)m.f) * id);
    return true;
}

static AsterGpuBlendOp map_blend_mode(uint8_t mode)
{
    switch ((AsterBlendMode)mode) {
    case ASTER_BLEND_DEST_OUT:     return ASTER_GPU_BLEND_DEST_OUT;
    case ASTER_BLEND_PLUS_LIGHTER: return ASTER_GPU_BLEND_PLUS_LIGHTER;
    case ASTER_BLEND_MULTIPLY:     return ASTER_GPU_BLEND_MULTIPLY;
    case ASTER_BLEND_SCREEN:       return ASTER_GPU_BLEND_SCREEN;
    default:                       return ASTER_GPU_BLEND_SRC_OVER;
    }
}

static void init_uniforms(AsterGpuUniforms *u, uint32_t vp_w, uint32_t vp_h, float opacity)
{
    memset(u, 0, sizeof(*u));
    u->viewport[0] = (float)vp_w;
    u->viewport[1] = (float)vp_h;
    u->viewport[2] = vp_w ? (1.0f / (float)vp_w) : 0.0f;
    u->viewport[3] = vp_h ? (1.0f / (float)vp_h) : 0.0f;
    u->params0[3]  = opacity;
    u->cmat[0][0] = 1.0f; u->cmat[1][1] = 1.0f; u->cmat[2][2] = 1.0f; u->cmat[3][3] = 1.0f;
}

static void fill_brush_uniforms(AsterGpuUniforms *u, const AsterBrush *b,
                                AsterTransform dev_xform, float opacity, uint32_t *out_vcol)
{
    u->params0[3] = opacity;
    if (!b || b->kind == ASTER_BRUSH_SOLID) {
        AsterColor c = b ? b->color : (AsterColor){0, 0, 0, 0};
        u->params0[0] = 0.0f;
        /* Solid brush color is carried per-vertex in v.color so multi-color PATH draws batch together. */
        if (out_vcol) *out_vcol = aster_gpu_pack_premul(c, 1.0f);
        return;
    }

    if (out_vcol) *out_vcol = 0xFFFFFFFFu;
    const AsterGradientOptions *opt = b->gradient;
    AsterTransform m = dev_xform;
    if (opt && opt->has_transform) m = xform_mul(dev_xform, opt->transform);

    /* Store inverse transform into cmat[0..1] so fragment shader maps target pixel -> gradient space */
    AsterTransform inv = ASTER_TRANSFORM_IDENTITY;
    (void)xform_invert(m, &inv);
    u->cmat[0][0] = inv.a; u->cmat[0][1] = inv.c; u->cmat[0][2] = inv.e; u->cmat[0][3] = 0.0f;
    u->cmat[1][0] = inv.b; u->cmat[1][1] = inv.d; u->cmat[1][2] = inv.f; u->cmat[1][3] = 0.0f;

    uint32_t nstops = (uint32_t)(b->stop_count > ASTER_GPU_MAX_STOPS ? ASTER_GPU_MAX_STOPS : b->stop_count);
    float spread = (float)(opt ? opt->spread : ASTER_SPREAD_PAD);

    if (b->kind == ASTER_BRUSH_LINEAR) {
        u->params0[0] = 1.0f;
        u->params1[0] = b->x1; u->params1[1] = b->y1;
        u->params1[2] = b->x2; u->params1[3] = b->y2;
        u->params2[0] = spread;
        u->params2[1] = (float)nstops;
    } else {
        u->params0[0] = 2.0f;
        u->params1[0] = b->x1; u->params1[1] = b->y1;
        u->params1[2] = b->radius;
        u->params1[3] = (opt && opt->has_focal) ? 1.0f : 0.0f;
        u->params2[0] = spread;
        u->params2[1] = (float)nstops;
        u->params2[2] = (opt && opt->has_focal) ? opt->focal_x : b->x1;
        u->params2[3] = (opt && opt->has_focal) ? opt->focal_y : b->y1;
        u->cmat_bias[0] = (opt && opt->has_focal) ? opt->focal_radius : 0.0f;
    }

    for (uint32_t i = 0u; i < nstops; ++i) {
        size_t si = (b->stop_count <= ASTER_GPU_MAX_STOPS)
            ? i : (size_t)((i * (b->stop_count - 1u)) / (ASTER_GPU_MAX_STOPS - 1u));
        const AsterColorStop *cs = &b->stops[si];
        u->stop_pos[i >> 2][i & 3u] = cs->offset;
        float a = (float)cs->color.a / 255.0f;
        u->stop_col[i][0] = ((float)cs->color.r / 255.0f) * a;
        u->stop_col[i][1] = ((float)cs->color.g / 255.0f) * a;
        u->stop_col[i][2] = ((float)cs->color.b / 255.0f) * a;
        u->stop_col[i][3] = a;
    }
}

static bool intersect_scissor(AsterPixelRect a, AsterPixelRect b, AsterPixelRect *out)
{
    uint32_t x0 = a.x > b.x ? a.x : b.x;
    uint32_t y0 = a.y > b.y ? a.y : b.y;
    uint32_t ax1 = a.x + a.width, ay1 = a.y + a.height;
    uint32_t bx1 = b.x + b.width, by1 = b.y + b.height;
    uint32_t x1 = ax1 < bx1 ? ax1 : bx1;
    uint32_t y1 = ay1 < by1 ? ay1 : by1;
    if (x1 <= x0 || y1 <= y0) {
        *out = (AsterPixelRect){0, 0, 0, 0};
        return false;
    }
    *out = (AsterPixelRect){ x0, y0, x1 - x0, y1 - y0 };
    return true;
}

static AsterStatus emit_quad(GpuRenderCtx *rc, AsterGpuShaderKind shader, AsterGpuBlendOp blend,
                             AsterGpuFilter filter, AsterGpuTexture *t0, AsterGpuTexture *t1, AsterGpuTexture *t2,
                             const AsterGpuVertex verts[4], const AsterGpuUniforms *u)
{
    static const uint16_t qidx[6] = { 0, 1, 2, 0, 2, 3 };
    return submit_mesh(rc, shader, blend, filter, t0, t1, t2, verts, 4u, qidx, 6u, u);
}

static AsterStatus ensure_image_texture(GpuRenderCtx *rc, AsterImage *img, AsterGpuTexture **out_tex)
{
    *out_tex = NULL;
    if (!img || !img->pixels || !img->width || !img->height) return ASTER_INVALID;
    if (img->gpu_texture && img->gpu_texture_revision == img->revision) {
        *out_tex = img->gpu_texture;
        return ASTER_OK;
    }
    if (img->gpu_texture) {
        AsterStatus st = rc->dev->update_texture(rc->dev->context, img->gpu_texture,
                                                 0u, 0u, img->width, img->height,
                                                 img->pixels, img->width * 4u);
        if (st == ASTER_OK) {
            img->gpu_texture_revision = img->revision;
            *out_tex = img->gpu_texture;
            return ASTER_OK;
        }
        rc->dev->destroy_texture(rc->dev->context, img->gpu_texture);
        img->gpu_texture = NULL;
    }
    AsterStatus st = rc->dev->create_texture(rc->dev->context, img->width, img->height,
                                             ASTER_GPU_FMT_BGRA8_PREMUL, img->pixels,
                                             img->width * 4u, &img->gpu_texture);
    if (st != ASTER_OK) return st;
    img->gpu_texture_revision = img->revision;
    *out_tex = img->gpu_texture;
    return ASTER_OK;
}

/* =========================================================================
 * Node Rendering (Path, Image, Raster, Backdrop, Group)
 * ========================================================================= */

static AsterStatus draw_glyph_run_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->glyphs || !n->glyphs->count) return ASTER_OK;
    GpuGlyphAtlas *at = (GpuGlyphAtlas *)rc->g->domain->gpu_atlas;
    if (!at || !at->tex) return ASTER_OK;

    AsterGpuUniforms u;
    init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
    u.params0[0] = 1.0f; /* R8 alpha-mask mode: tint by per-vertex color v_col */
    if (rc->has_round_clip) {
        u.params0[1] = 1.0f;
        memcpy(u.rect, rc->rc_rect, sizeof(u.rect));
        memcpy(u.radii, rc->rc_radii, sizeof(u.radii));
    }
    bool pixel_aligned = xform_is_axis_aligned(xf) &&
                         fabsf(xf.a - 1.0f) < 1e-3f && fabsf(xf.d - 1.0f) < 1e-3f &&
                         fabsf(xf.e - roundf(xf.e)) < 1e-3f && fabsf(xf.f - roundf(xf.f)) < 1e-3f;
    AsterGpuFilter flt = pixel_aligned ? ASTER_GPU_FILTER_NEAREST : ASTER_GPU_FILTER_LINEAR;
    AsterGpuBlendOp blend = rc->suppress_blend ? ASTER_GPU_BLEND_SRC_OVER : map_blend_mode(n->blend_mode);

    const AsterGlyphRunPayload *gp = n->glyphs;
    for (uint32_t i = 0u; i < gp->count; ++i) {
        const AsterGlyphInstance *gi = &gp->items[i];
        float x0 = gi->x, y0 = gi->y, x1 = gi->x + gi->w, y1 = gi->y + gi->h;
        float lx[4] = { x0, x1, x1, x0 };
        float ly[4] = { y0, y0, y1, y1 };
        float lu[4] = { gi->u0, gi->u1, gi->u1, gi->u0 };
        float lv[4] = { gi->v0, gi->v0, gi->v1, gi->v1 };
        AsterGpuVertex verts[4];
        for (int k = 0; k < 4; ++k) {
            float dx = xf.a * lx[k] + xf.c * ly[k] + xf.e;
            float dy = xf.b * lx[k] + xf.d * ly[k] + xf.f;
            verts[k] = (AsterGpuVertex){ dx, dy, lu[k], lv[k], gi->color };
        }
        AsterStatus st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, blend, flt,
                                   at->tex, NULL, NULL, verts, &u);
        if (st != ASTER_OK) return st;
    }
    return ASTER_OK;
}

static AsterStatus draw_video_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->video || !n->video->surface || !n->video->surface->ready) return ASTER_OK;
    const AsterVideoPayload *vp = n->video;
    const AsterGpuVideoSurface *vs = vp->surface;
    if (!vs->planes[0]) return ASTER_OK;

    float x0 = (float)vp->dst_rect.x, y0 = (float)vp->dst_rect.y;
    float w = (float)vp->dst_rect.width, h = (float)vp->dst_rect.height;
    float lx[4] = { x0, x0 + w, x0 + w, x0 };
    float ly[4] = { y0, y0, y0 + h, y0 + h };
    float lu[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
    float lv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    AsterGpuVertex verts[4];
    for (int k = 0; k < 4; ++k) {
        verts[k] = (AsterGpuVertex){
            xf.a * lx[k] + xf.c * ly[k] + xf.e,
            xf.b * lx[k] + xf.d * ly[k] + xf.f,
            lu[k], lv[k], 0xFFFFFFFFu
        };
    }

    AsterGpuUniforms u;
    init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
    bool has_radii = (vp->radii[0] > 0.0f || vp->radii[1] > 0.0f || vp->radii[2] > 0.0f || vp->radii[3] > 0.0f);
    if (has_radii && xform_is_axis_aligned(xf)) {
        float rscale = 0.5f * (xf.a + xf.d);
        u.params0[1] = 1.0f;
        u.rect[0] = xf.a * x0 + xf.e; u.rect[1] = xf.d * y0 + xf.f;
        u.rect[2] = xf.a * w;         u.rect[3] = xf.d * h;
        for (int i = 0; i < 4; ++i) u.radii[i] = vp->radii[i] * rscale;
    } else if (rc->has_round_clip) {
        u.params0[1] = 1.0f;
        memcpy(u.rect, rc->rc_rect, sizeof(u.rect));
        memcpy(u.radii, rc->rc_radii, sizeof(u.radii));
    }

    AsterGpuBlendOp blend = rc->suppress_blend ? ASTER_GPU_BLEND_SRC_OVER : map_blend_mode(n->blend_mode);
    if (vs->fmt == ASTER_GPU_VIDEO_BGRA) {
        u.params0[0] = 0.0f;
        return emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, blend, ASTER_GPU_FILTER_LINEAR,
                         vs->planes[0], NULL, NULL, verts, &u);
    }
    u.params0[0] = (vs->fmt == ASTER_GPU_VIDEO_NV12) ? 1.0f : 0.0f;
    u.params0[2] = vs->full_range ? 1.0f : 0.0f;
    return emit_quad(rc, ASTER_GPU_SHADER_YUV_VIDEO, blend, ASTER_GPU_FILTER_LINEAR,
                     vs->planes[0], vs->planes[1], vs->planes[2], verts, &u);
}

static AsterStatus render_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform parent_xf, float parent_op);

static AsterStatus draw_path_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->path || !n->path->count) return ASTER_OK;
    AsterGpuBlendOp blend = rc->suppress_blend ? ASTER_GPU_BLEND_SRC_OVER : map_blend_mode(n->blend_mode);

    /* Fast analytical SDF path for axis-aligned rects & rounded rects */
    AsterGpuFastShape fs;
    if (xform_is_axis_aligned(xf) && aster_gpu_detect_fast_shape(n->path, &fs)) {
        float x0 = xf.a * fs.x + xf.e;
        float y0 = xf.d * fs.y + xf.f;
        float w  = xf.a * fs.w;
        float h  = xf.d * fs.h;
        float rscale = 0.5f * (xf.a + xf.d);
        float radii[4] = { fs.r[0] * rscale, fs.r[1] * rscale, fs.r[2] * rscale, fs.r[3] * rscale };
        float max_r = 0.5f * fminf(w, h);
        for (int i = 0; i < 4; ++i) if (radii[i] > max_r) radii[i] = max_r;

        /* 1. Fill */
        if (n->style.fill.kind != ASTER_BRUSH_NONE) {
            bool can_fast_sdf = true;
            float fx0 = x0, fy0 = y0, fw = w, fh = h;
            float fr[4] = { radii[0], radii[1], radii[2], radii[3] };
            if (rc->has_round_clip) {
                if (!fs.is_round_rect) {
                    /* Axis-aligned sharp rect inside a rounded clip: intersect with round-clip box. */
                    float rx0 = fmaxf(fx0, rc->rc_rect[0]);
                    float ry0 = fmaxf(fy0, rc->rc_rect[1]);
                    float rx1 = fminf(fx0 + fw, rc->rc_rect[0] + rc->rc_rect[2]);
                    float ry1 = fminf(fy0 + fh, rc->rc_rect[1] + rc->rc_rect[3]);
                    if (rx1 <= rx0 || ry1 <= ry0) {
                        can_fast_sdf = false;
                        /* Fully clipped away */
                        if (n->style.stroke.kind == ASTER_BRUSH_NONE || n->style.stroke_width <= 0.0f) return ASTER_OK;
                    } else if (fabsf(rx0 - rc->rc_rect[0]) < 0.5f && fabsf(ry0 - rc->rc_rect[1]) < 0.5f &&
                               fabsf(rx1 - (rc->rc_rect[0] + rc->rc_rect[2])) < 0.5f &&
                               fabsf(ry1 - (rc->rc_rect[1] + rc->rc_rect[3])) < 0.5f) {
                        fx0 = rc->rc_rect[0]; fy0 = rc->rc_rect[1];
                        fw  = rc->rc_rect[2]; fh  = rc->rc_rect[3];
                        memcpy(fr, rc->rc_radii, sizeof(fr));
                    } else {
                        can_fast_sdf = false; /* Fall through to fs_path with analytical round clip */
                    }
                } else {
                    /* Rounded rect inside a rounded clip: fall through to fs_path if clip differs */
                    if (fabsf(fx0 - rc->rc_rect[0]) > 0.5f || fabsf(fy0 - rc->rc_rect[1]) > 0.5f ||
                        fabsf(fw  - rc->rc_rect[2]) > 0.5f || fabsf(fh  - rc->rc_rect[3]) > 0.5f) {
                        can_fast_sdf = false;
                    }
                }
            }
            if (can_fast_sdf) {
                AsterGpuUniforms u;
                init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
                uint32_t vcol = 0xFFFFFFFFu;
                fill_brush_uniforms(&u, &n->style.fill, xf, eff_op, &vcol);
                u.rect[0] = fx0; u.rect[1] = fy0; u.rect[2] = fw; u.rect[3] = fh;
                memcpy(u.radii, fr, sizeof(fr));
                u.params0[1] = 0.0f; /* filled SDF */
                float pad = 1.5f;
                AsterGpuVertex q[4] = {
                    { fx0 - pad,      fy0 - pad,      fx0 - pad,      fy0 - pad,      vcol },
                    { fx0 + fw + pad, fy0 - pad,      fx0 + fw + pad, fy0 - pad,      vcol },
                    { fx0 + fw + pad, fy0 + fh + pad, fx0 + fw + pad, fy0 + fh + pad, vcol },
                    { fx0 - pad,      fy0 + fh + pad, fx0 - pad,      fy0 + fh + pad, vcol },
                };
                AsterStatus st = emit_quad(rc, ASTER_GPU_SHADER_SOLID_SDF, blend,
                                           ASTER_GPU_FILTER_LINEAR, NULL, NULL, NULL, q, &u);
                if (st != ASTER_OK) return st;
                /* If stroke is also absent or handled below, skip tessellated fill */
                if (n->style.stroke.kind == ASTER_BRUSH_NONE || n->style.stroke_width <= 0.0f) return ASTER_OK;
            } else {
                goto tess_fill_fallback;
            }
        }
        /* 2. Stroke (analytical border SDF when undashed, else tessellated) */
        if (n->style.stroke.kind != ASTER_BRUSH_NONE && n->style.stroke_width > 0.0f && !n->style.dash && !rc->has_round_clip) {
            float bw = n->style.stroke_width * rscale;
            float hb = 0.5f * bw + 1.5f;
            AsterGpuUniforms u;
            init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
            uint32_t vcol = 0xFFFFFFFFu;
            fill_brush_uniforms(&u, &n->style.stroke, xf, eff_op, &vcol);
            u.rect[0] = x0; u.rect[1] = y0; u.rect[2] = w; u.rect[3] = h;
            memcpy(u.radii, radii, sizeof(radii));
            u.params0[1] = 1.0f; /* stroked border SDF */
            u.params0[2] = bw;
            AsterGpuVertex q[4] = {
                { x0 - hb,     y0 - hb,     x0 - hb,     y0 - hb,     vcol },
                { x0 + w + hb, y0 - hb,     x0 + w + hb, y0 - hb,     vcol },
                { x0 + w + hb, y0 + h + hb, x0 + w + hb, y0 + h + hb, vcol },
                { x0 - hb,     y0 + h + hb, x0 - hb,     y0 + h + hb, vcol },
            };
            return emit_quad(rc, ASTER_GPU_SHADER_SOLID_SDF, blend,
                             ASTER_GPU_FILTER_LINEAR, NULL, NULL, NULL, q, &u);
        }
        if (n->style.stroke.kind == ASTER_BRUSH_NONE || n->style.stroke_width <= 0.0f) {
            return ASTER_OK;
        }
    }

tess_fill_fallback:
    /* General tessellated vector fill */
    if (n->style.fill.kind != ASTER_BRUSH_NONE) {
        AsterGpuUniforms u;
        init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
        uint32_t vcol = 0xFFFFFFFFu;
        fill_brush_uniforms(&u, &n->style.fill, xf, eff_op, &vcol);
        if (rc->has_round_clip) {
            u.params0[1] = 1.0f;
            memcpy(u.rect, rc->rc_rect, sizeof(u.rect));
            memcpy(u.radii, rc->rc_radii, sizeof(u.radii));
        }
        aster_gpu_mesh_reset(&rc->st->mesh);
        AsterStatus st = aster_gpu_tessellate_fill(rc->g->owner, n->path, n->style.rule, xf, vcol, &rc->st->mesh);
        if (st != ASTER_OK) return st;
        if (rc->st->mesh.index_count > 0u) {
            st = submit_mesh(rc, ASTER_GPU_SHADER_PATH, blend, ASTER_GPU_FILTER_LINEAR,
                             NULL, NULL, NULL,
                             rc->st->mesh.verts, rc->st->mesh.vert_count,
                             rc->st->mesh.indices, rc->st->mesh.index_count, &u);
            if (st != ASTER_OK) return st;
        }
    }

    /* General tessellated stroke */
    if (n->style.stroke.kind != ASTER_BRUSH_NONE && n->style.stroke_width > 0.0f) {
        AsterGpuUniforms u;
        init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
        uint32_t vcol = 0xFFFFFFFFu;
        fill_brush_uniforms(&u, &n->style.stroke, xf, eff_op, &vcol);
        if (rc->has_round_clip) {
            u.params0[1] = 1.0f;
            memcpy(u.rect, rc->rc_rect, sizeof(u.rect));
            memcpy(u.radii, rc->rc_radii, sizeof(u.radii));
        }
        aster_gpu_mesh_reset(&rc->st->mesh);
        AsterStatus st = aster_gpu_tessellate_stroke(rc->g->owner, n->path, &n->style, xf, vcol, &rc->st->mesh);
        if (st != ASTER_OK) return st;
        if (rc->st->mesh.index_count > 0u) {
            st = submit_mesh(rc, ASTER_GPU_SHADER_PATH, blend, ASTER_GPU_FILTER_LINEAR,
                             NULL, NULL, NULL,
                             rc->st->mesh.verts, rc->st->mesh.vert_count,
                             rc->st->mesh.indices, rc->st->mesh.index_count, &u);
            if (st != ASTER_OK) return st;
        }
    }
    return ASTER_OK;
}

static AsterStatus draw_image_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->image) return ASTER_OK;
    AsterImage *img = n->image;
    if (!img->width || !img->height) return ASTER_OK;

    AsterGpuUniforms u;
    init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
    u.params0[0] = 0.0f; /* standard premul texture */
    if (rc->has_round_clip) {
        u.params0[1] = 1.0f;
        memcpy(u.rect, rc->rc_rect, sizeof(u.rect));
        memcpy(u.radii, rc->rc_radii, sizeof(u.radii));
    }
    AsterGpuFilter flt = (n->image_sampling == ASTER_IMAGE_NEAREST)
        ? ASTER_GPU_FILTER_NEAREST : ASTER_GPU_FILTER_LINEAR;
    AsterGpuBlendOp blend = rc->suppress_blend ? ASTER_GPU_BLEND_SRC_OVER : map_blend_mode(n->blend_mode);

    uint32_t max_tex = rc->max_tex ? rc->max_tex : 16384u;
    if (img->width <= max_tex && img->height <= max_tex) {
        AsterGpuTexture *tex = NULL;
        AsterStatus st = ensure_image_texture(rc, img, &tex);
        if (st != ASTER_OK) return st;

        float w = (float)img->width;
        float h = (float)img->height;
        float cx[4] = { 0.0f, w, w, 0.0f };
        float cy[4] = { 0.0f, 0.0f, h, h };
        float u0[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
        float v0[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

        AsterGpuVertex verts[4];
        for (int i = 0; i < 4; ++i) {
            float lx = cx[i], ly = cy[i];
            float dx = xf.a * lx + xf.c * ly + xf.e;
            float dy = xf.b * lx + xf.d * ly + xf.f;
            verts[i] = (AsterGpuVertex){ dx, dy, u0[i], v0[i], 0xFFFFFFFFu };
        }
        return emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, blend, flt, tex, NULL, NULL, verts, &u);
    }

    /* Oversized image (> max_texture_size in either dimension, e.g. long code/text surfaces > 16384px):
     * render strictly on GPU via viewport-culled tiles without cropping or CPU fallback. */
    if (!img->pixels) return ASTER_INVALID;
    uint32_t tile_dim = max_tex < 4096u ? max_tex : 4096u;
    float clip_x0 = rc->has_scissor ? (float)rc->scissor.x : 0.0f;
    float clip_y0 = rc->has_scissor ? (float)rc->scissor.y : 0.0f;
    float clip_x1 = rc->has_scissor ? (float)(rc->scissor.x + rc->scissor.width) : (float)rc->vp_w;
    float clip_y1 = rc->has_scissor ? (float)(rc->scissor.y + rc->scissor.height) : (float)rc->vp_h;

    for (uint32_t ty = 0u; ty < img->height; ty += tile_dim) {
        uint32_t th = (img->height - ty < tile_dim) ? (img->height - ty) : tile_dim;
        for (uint32_t tx = 0u; tx < img->width; tx += tile_dim) {
            uint32_t tw = (img->width - tx < tile_dim) ? (img->width - tx) : tile_dim;
            float lx[4] = { (float)tx, (float)(tx + tw), (float)(tx + tw), (float)tx };
            float ly[4] = { (float)ty, (float)ty, (float)(ty + th), (float)(ty + th) };
            static const float tu[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
            static const float tv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

            AsterGpuVertex verts[4];
            float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
            for (int i = 0; i < 4; ++i) {
                float dx = xf.a * lx[i] + xf.c * ly[i] + xf.e;
                float dy = xf.b * lx[i] + xf.d * ly[i] + xf.f;
                if (dx < minx) minx = dx;
                if (dx > maxx) maxx = dx;
                if (dy < miny) miny = dy;
                if (dy > maxy) maxy = dy;
                verts[i] = (AsterGpuVertex){ dx, dy, tu[i], tv[i], 0xFFFFFFFFu };
            }
            if (maxx <= clip_x0 || minx >= clip_x1 || maxy <= clip_y0 || miny >= clip_y1) {
                continue;
            }

            const uint32_t *tile_px = img->pixels + (size_t)ty * (size_t)img->width + (size_t)tx;
            AsterGpuTexture *tile_tex = NULL;
            AsterStatus st = rc->dev->create_texture(rc->dev->context, tw, th,
                                                     ASTER_GPU_FMT_BGRA8_PREMUL,
                                                     tile_px, img->width * 4u, &tile_tex);
            if (st != ASTER_OK) return st;

            st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, blend, flt, tile_tex, NULL, NULL, verts, &u);
            AsterStatus fl = (st == ASTER_OK) ? flush_batch(rc) : ASTER_OK;
            rc->dev->destroy_texture(rc->dev->context, tile_tex);
            if (st != ASTER_OK) return st;
            if (fl != ASTER_OK) return fl;
        }
    }
    return ASTER_OK;
}

static AsterStatus draw_shadow_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->shadow || !xform_is_axis_aligned(xf)) return ASTER_OK;
    const AsterShadowPayload *sp = n->shadow;
    float x0 = xf.a * sp->x + xf.e;
    float y0 = xf.d * sp->y + xf.f;
    float w  = xf.a * sp->w;
    float h  = xf.d * sp->h;
    float rscale = 0.5f * (xf.a + xf.d);
    float sigma = sp->sigma * rscale;
    float pad = ceilf(sigma * 3.0f) + 2.0f;

    AsterGpuUniforms u;
    init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
    u.params0[0] = 0.0f; /* solid vertex color */
    u.params0[1] = sp->cutout ? 3.0f : 2.0f; /* analytic rounded-box Gaussian shadow */
    u.params0[2] = sigma;
    u.rect[0] = x0; u.rect[1] = y0; u.rect[2] = w; u.rect[3] = h;
    float max_r = 0.5f * fminf(w, h);
    for (int i = 0; i < 4; ++i) {
        float r = sp->radii[i] * rscale;
        u.radii[i] = r > max_r ? max_r : r;
    }
    uint32_t vcol = aster_gpu_pack_premul(sp->color, 1.0f);
    AsterGpuVertex q[4] = {
        { x0 - pad,     y0 - pad,     x0 - pad,     y0 - pad,     vcol },
        { x0 + w + pad, y0 - pad,     x0 + w + pad, y0 - pad,     vcol },
        { x0 + w + pad, y0 + h + pad, x0 + w + pad, y0 + h + pad, vcol },
        { x0 - pad,     y0 + h + pad, x0 - pad,     y0 + h + pad, vcol },
    };
    AsterGpuBlendOp blend = rc->suppress_blend ? ASTER_GPU_BLEND_SRC_OVER : map_blend_mode(n->blend_mode);
    return emit_quad(rc, ASTER_GPU_SHADER_SOLID_SDF, blend,
                     ASTER_GPU_FILTER_LINEAR, NULL, NULL, NULL, q, &u);
}

static AsterStatus draw_raster_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->raster || !n->raster->sample || !n->path) return ASTER_OK;
    AsterBounds lb = aster_path_bounds(n->path);
    if (!lb.valid) return ASTER_OK;

    /* Compute device-space bounding box */
    double corners[4][2] = {
        { lb.x1, lb.y1 }, { lb.x2, lb.y1 }, { lb.x2, lb.y2 }, { lb.x1, lb.y2 }
    };
    double minx = 1e30, miny = 1e30, maxx = -1e30, maxy = -1e30;
    for (int i = 0; i < 4; ++i) {
        double dx = xf.a * corners[i][0] + xf.c * corners[i][1] + xf.e;
        double dy = xf.b * corners[i][0] + xf.d * corners[i][1] + xf.f;
        if (dx < minx) minx = dx;
        if (dx > maxx) maxx = dx;
        if (dy < miny) miny = dy;
        if (dy > maxy) maxy = dy;
    }
    int32_t ix0 = (int32_t)floor(minx), iy0 = (int32_t)floor(miny);
    int32_t ix1 = (int32_t)ceil(maxx),  iy1 = (int32_t)ceil(maxy);
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > (int32_t)rc->vp_w) ix1 = (int32_t)rc->vp_w;
    if (iy1 > (int32_t)rc->vp_h) iy1 = (int32_t)rc->vp_h;
    if (ix1 <= ix0 || iy1 <= iy0) return ASTER_OK;

    uint32_t rw = (uint32_t)(ix1 - ix0), rh = (uint32_t)(iy1 - iy0);
    AsterTransform inv;
    if (!xform_invert(xf, &inv)) return ASTER_OK;

    uint32_t *buf = (uint32_t *)aster_allocate(rc->g->owner, (size_t)rw * (size_t)rh * sizeof(uint32_t));
    if (!buf) return ASTER_NOMEM;

    AsterStatus st = ASTER_OK;
    for (uint32_t row = 0u; row < rh && st == ASTER_OK; ++row) {
        double py = (double)(iy0 + (int32_t)row) + 0.5;
        uint32_t col = 0u;
        while (col < rw && st == ASTER_OK) {
            uint32_t chunk = (rw - col > 256u) ? 256u : (rw - col);
            double px = (double)(ix0 + (int32_t)col) + 0.5;
            AsterRasterSpan span = {
                .x = (double)inv.a * px + (double)inv.c * py + (double)inv.e,
                .y = (double)inv.b * px + (double)inv.d * py + (double)inv.f,
                .dx = (double)inv.a, .dy = (double)inv.b,
                .ex = (double)inv.c, .ey = (double)inv.d,
                .count = chunk
            };
            st = n->raster->sample(n->raster->context, &span, buf + (size_t)row * rw + col);
            col += chunk;
        }
    }

    AsterGpuTexture *tex = NULL;
    if (st == ASTER_OK) {
        st = rc->dev->create_texture(rc->dev->context, rw, rh, ASTER_GPU_FMT_BGRA8_PREMUL, buf, rw * 4u, &tex);
    }
    aster_free(rc->g->owner, buf);
    if (st != ASTER_OK) return st;

    AsterGpuUniforms u;
    init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
    u.params0[0] = 0.0f;
    AsterGpuFastShape fs;
    if (xform_is_axis_aligned(xf) && aster_gpu_detect_fast_shape(n->path, &fs) && fs.is_round_rect) {
        float rscale = 0.5f * (xf.a + xf.d);
        u.params0[1] = 1.0f;
        u.rect[0] = xf.a * fs.x + xf.e; u.rect[1] = xf.d * fs.y + xf.f;
        u.rect[2] = xf.a * fs.w;        u.rect[3] = xf.d * fs.h;
        for (int i = 0; i < 4; ++i) u.radii[i] = fs.r[i] * rscale;
    }
    AsterGpuVertex verts[4] = {
        { (float)ix0, (float)iy0, 0.0f, 0.0f, 0xFFFFFFFFu },
        { (float)ix1, (float)iy0, 1.0f, 0.0f, 0xFFFFFFFFu },
        { (float)ix1, (float)iy1, 1.0f, 1.0f, 0xFFFFFFFFu },
        { (float)ix0, (float)iy1, 0.0f, 1.0f, 0xFFFFFFFFu },
    };
    AsterGpuBlendOp blend = rc->suppress_blend ? ASTER_GPU_BLEND_SRC_OVER : map_blend_mode(n->blend_mode);
    st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, blend,
                   ASTER_GPU_FILTER_LINEAR, tex, NULL, NULL, verts, &u);
    AsterStatus fl = flush_batch(rc);
    rc->dev->destroy_texture(rc->dev->context, tex);
    return (st == ASTER_OK) ? fl : st;
}

static void cmat_identity(float m[20])
{
    memset(m, 0, 20u * sizeof(float));
    m[0] = 1.0f; m[6] = 1.0f; m[12] = 1.0f; m[18] = 1.0f;
}

/* Compose CSS 4x5 color matrix: out = next * cur */
static void cmat_compose(float cur[20], const float next[20])
{
    float out[20];
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            out[r * 5 + c] =
                next[r * 5 + 0] * cur[0 * 5 + c] +
                next[r * 5 + 1] * cur[1 * 5 + c] +
                next[r * 5 + 2] * cur[2 * 5 + c] +
                next[r * 5 + 3] * cur[3 * 5 + c];
        }
        out[r * 5 + 4] =
            next[r * 5 + 0] * cur[0 * 5 + 4] +
            next[r * 5 + 1] * cur[1 * 5 + 4] +
            next[r * 5 + 2] * cur[2 * 5 + 4] +
            next[r * 5 + 3] * cur[3 * 5 + 4] +
            next[r * 5 + 4];
    }
    memcpy(cur, out, sizeof(out));
}

/* Run 2-pass separable Gaussian blur from src_tex into pong->rt (using ping->rt as scratch).
 * Caller must NOT have an active render pass open. */
static AsterStatus gpu_run_separable_blur(GpuRenderCtx *rc, AsterGpuTexture *src_tex,
                                          uint32_t w, uint32_t h, float sigma,
                                          GpuPoolSlot *ping, GpuPoolSlot *pong)
{
    AsterGpuPassDesc load_pass = { .clear = false, .has_scissor = false };
    AsterGpuVertex full_q[4] = {
        { 0.0f,     0.0f,     0.0f, 0.0f, 0xFFFFFFFFu },
        { (float)w, 0.0f,     1.0f, 0.0f, 0xFFFFFFFFu },
        { (float)w, (float)h, 1.0f, 1.0f, 0xFFFFFFFFu },
        { 0.0f,     (float)h, 0.0f, 1.0f, 0xFFFFFFFFu },
    };
    bool saved_sc = rc->has_scissor;
    rc->has_scissor = false;

    /* For large blur radii (sigma > 5.0), scale tap stride so 16 taps always span +/-3*sigma. */
    float stride = (sigma > 5.3f) ? (sigma * 3.0f / 16.0f) : 1.0f;
    float eff_sigma = sigma / stride;
    float taps = fminf(16.0f, ceilf(eff_sigma * 3.0f));
    if (taps < 1.0f) taps = 1.0f;

    /* Pass 1: Horizontal -> ping */
    AsterGpuUniforms uh;
    init_uniforms(&uh, w, h, 1.0f);
    uh.params1[0] = stride / (float)w; uh.params1[1] = 0.0f;
    uh.params1[2] = eff_sigma;         uh.params1[3] = taps;
    AsterStatus st = gpu_open_pass(rc, ping->rt, &load_pass);
    if (st == ASTER_OK) {
        st = emit_quad(rc, ASTER_GPU_SHADER_BLUR, ASTER_GPU_BLEND_SRC,
                       ASTER_GPU_FILTER_LINEAR, src_tex, NULL, NULL, full_q, &uh);
        if (st == ASTER_OK) st = flush_batch(rc);
        AsterStatus ep = gpu_close_pass(rc);
        if (st == ASTER_OK) st = ep;
    }

    /* Pass 2: Vertical -> pong */
    AsterGpuUniforms uv;
    init_uniforms(&uv, w, h, 1.0f);
    uv.params1[0] = 0.0f;      uv.params1[1] = stride / (float)h;
    uv.params1[2] = eff_sigma; uv.params1[3] = taps;
    if (st == ASTER_OK) {
        st = gpu_open_pass(rc, pong->rt, &load_pass);
        if (st == ASTER_OK) {
            st = emit_quad(rc, ASTER_GPU_SHADER_BLUR, ASTER_GPU_BLEND_SRC,
                           ASTER_GPU_FILTER_LINEAR, ping->tex, NULL, NULL, full_q, &uv);
            if (st == ASTER_OK) st = flush_batch(rc);
            AsterStatus ep = gpu_close_pass(rc);
            if (st == ASTER_OK) st = ep;
        }
    }

    rc->has_scissor = saved_sc;
    return st;
}

static AsterStatus draw_backdrop_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->backdrop) return ASTER_OK;
    const AsterBackdropPayload *bp = n->backdrop;
    AsterGpuTexture *src_tex = (bp->use_parent_surface && rc->parent_tex) ? rc->parent_tex : rc->cur_tex;
    if (!src_tex) return ASTER_OK;
    double sigma = 0.0;
    float cmat[20];
    cmat_identity(cmat);
    bool has_cmat = false;
    for (size_t i = 0u; i < bp->op_count; ++i) {
        if (bp->ops[i].kind == ASTER_FILTER_BLUR && bp->ops[i].amount > sigma) {
            sigma = bp->ops[i].amount;
        } else {
            float op_m[20];
            if (aster_filter_op_matrix(bp->ops[i], op_m)) {
                cmat_compose(cmat, op_m);
                has_cmat = true;
            }
        }
    }

    float lx[4] = {
        (float)bp->bounds.x,
        (float)(bp->bounds.x + bp->bounds.width),
        (float)(bp->bounds.x + bp->bounds.width),
        (float)bp->bounds.x
    };
    float ly[4] = {
        (float)bp->bounds.y,
        (float)bp->bounds.y,
        (float)(bp->bounds.y + bp->bounds.height),
        (float)(bp->bounds.y + bp->bounds.height)
    };
    float dx[4], dy[4];
    float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
    for (int i = 0; i < 4; ++i) {
        dx[i] = xf.a * lx[i] + xf.c * ly[i] + xf.e;
        dy[i] = xf.b * lx[i] + xf.d * ly[i] + xf.f;
        if (dx[i] < minx) minx = dx[i];
        if (dx[i] > maxx) maxx = dx[i];
        if (dy[i] < miny) miny = dy[i];
        if (dy[i] > maxy) maxy = dy[i];
    }
    if (maxx - minx <= 0.5f || maxy - miny <= 0.5f) return ASTER_OK;
    float clip_x0 = rc->has_scissor ? (float)rc->scissor.x : 0.0f;
    float clip_y0 = rc->has_scissor ? (float)rc->scissor.y : 0.0f;
    float clip_x1 = rc->has_scissor ? (float)(rc->scissor.x + rc->scissor.width) : (float)rc->vp_w;
    float clip_y1 = rc->has_scissor ? (float)(rc->scissor.y + rc->scissor.height) : (float)rc->vp_h;
    if (maxx <= clip_x0 || minx >= clip_x1 || maxy <= clip_y0 || miny >= clip_y1) return ASTER_OK;

    GpuPoolSlot *ping = NULL, *pong = NULL;
    AsterStatus st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &ping);
    if (st != ASTER_OK) return st;
    st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &pong);
    if (st != ASTER_OK) { gpu_release_pool_rt(ping); return st; }

    /* Flush & end current pass so src_tex can be sampled as source */
    st = flush_batch(rc);
    {
        AsterStatus ep = gpu_close_pass(rc);
        if (st == ASTER_OK) st = ep;
    }

    if (st == ASTER_OK && sigma > 0.25) {
        st = gpu_run_separable_blur(rc, src_tex, rc->vp_w, rc->vp_h, (float)sigma, ping, pong);
    } else if (st == ASTER_OK) {
        AsterGpuPassDesc load_pass = { .clear = false, .has_scissor = false };
        AsterGpuVertex full_q[4] = {
            { 0.0f,            0.0f,            0.0f, 0.0f, 0xFFFFFFFFu },
            { (float)rc->vp_w, 0.0f,            1.0f, 0.0f, 0xFFFFFFFFu },
            { (float)rc->vp_w, (float)rc->vp_h, 1.0f, 1.0f, 0xFFFFFFFFu },
            { 0.0f,            (float)rc->vp_h, 0.0f, 1.0f, 0xFFFFFFFFu },
        };
        bool saved_sc = rc->has_scissor;
        rc->has_scissor = false;
        AsterGpuUniforms uc;
        init_uniforms(&uc, rc->vp_w, rc->vp_h, 1.0f);
        st = gpu_open_pass(rc, pong->rt, &load_pass);
        if (st == ASTER_OK) {
            st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, ASTER_GPU_BLEND_SRC,
                           ASTER_GPU_FILTER_LINEAR, src_tex, NULL, NULL, full_q, &uc);
            if (st == ASTER_OK) st = flush_batch(rc);
            AsterStatus ep = gpu_close_pass(rc);
            if (st == ASTER_OK) st = ep;
        }
        rc->has_scissor = saved_sc;
    }

    /* Resume target pass and composite filtered backdrop clipped to node rect/rounded clip */
    if (st == ASTER_OK) {
        AsterGpuPassDesc resume = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
        st = gpu_open_pass(rc, rc->cur_rt, &resume);
    }
    if (st == ASTER_OK) {
        AsterGpuUniforms u;
        init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
        u.params0[0] = has_cmat ? 2.0f : 0.0f;
        if (has_cmat) {
            for (int r = 0; r < 4; ++r) {
                u.cmat[r][0] = cmat[r * 5 + 0]; u.cmat[r][1] = cmat[r * 5 + 1];
                u.cmat[r][2] = cmat[r * 5 + 2]; u.cmat[r][3] = cmat[r * 5 + 3];
                u.cmat_bias[r] = cmat[r * 5 + 4];
            }
        }
        AsterGpuFastShape fs;
        if (n->clip && xform_is_axis_aligned(xf) && aster_gpu_detect_fast_shape(n->clip, &fs)) {
            float rscale = 0.5f * (xf.a + xf.d);
            u.params0[1] = 1.0f;
            u.rect[0] = xf.a * fs.x + xf.e; u.rect[1] = xf.d * fs.y + xf.f;
            u.rect[2] = xf.a * fs.w;        u.rect[3] = xf.d * fs.h;
            for (int i = 0; i < 4; ++i) u.radii[i] = fs.r[i] * rscale;
        } else if (rc->has_round_clip) {
            u.params0[1] = 1.0f;
            memcpy(u.rect, rc->rc_rect, sizeof(u.rect));
            memcpy(u.radii, rc->rc_radii, sizeof(u.radii));
        }
        float inv_w = 1.0f / (float)rc->vp_w, inv_h = 1.0f / (float)rc->vp_h;
        AsterGpuVertex q[4];
        for (int i = 0; i < 4; ++i) {
            q[i] = (AsterGpuVertex){ dx[i], dy[i], dx[i] * inv_w, dy[i] * inv_h, 0xFFFFFFFFu };
        }
        st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, ASTER_GPU_BLEND_SRC_OVER,
                       ASTER_GPU_FILTER_LINEAR, pong->tex, NULL, NULL, q, &u);
        AsterStatus fl = flush_batch(rc);
        if (st == ASTER_OK) st = fl;
    }

    gpu_release_pool_rt(pong);
    gpu_release_pool_rt(ping);
    return st;
}

/* =========================================================================
 * Universal Complex Clip Masking (Path / Transform / Union / Intersection)
 * ========================================================================= */

static AsterStatus draw_clip_path_into_active(GpuRenderCtx *rc, const AsterPath *path,
                                              AsterFillRule rule, AsterTransform xf)
{
    if (!path || !path->count) return ASTER_OK;
    AsterGpuFastShape fs;
    if (xform_is_axis_aligned(xf) && aster_gpu_detect_fast_shape(path, &fs)) {
        float x0 = xf.a * fs.x + xf.e;
        float y0 = xf.d * fs.y + xf.f;
        float w  = xf.a * fs.w;
        float h  = xf.d * fs.h;
        float rscale = 0.5f * (xf.a + xf.d);
        AsterGpuUniforms u;
        init_uniforms(&u, rc->vp_w, rc->vp_h, 1.0f);
        u.rect[0] = x0; u.rect[1] = y0; u.rect[2] = w; u.rect[3] = h;
        float max_r = 0.5f * fminf(w, h);
        for (int i = 0; i < 4; ++i) {
            float r = fs.r[i] * rscale;
            u.radii[i] = r > max_r ? max_r : r;
        }
        float pad = 1.5f;
        AsterGpuVertex q[4] = {
            { x0 - pad,     y0 - pad,     x0 - pad,     y0 - pad,     0xFFFFFFFFu },
            { x0 + w + pad, y0 - pad,     x0 + w + pad, y0 - pad,     0xFFFFFFFFu },
            { x0 + w + pad, y0 + h + pad, x0 + w + pad, y0 + h + pad, 0xFFFFFFFFu },
            { x0 - pad,     y0 + h + pad, x0 - pad,     y0 + h + pad, 0xFFFFFFFFu },
        };
        return emit_quad(rc, ASTER_GPU_SHADER_SOLID_SDF, ASTER_GPU_BLEND_SRC_OVER,
                         ASTER_GPU_FILTER_LINEAR, NULL, NULL, NULL, q, &u);
    }

    AsterGpuUniforms u;
    init_uniforms(&u, rc->vp_w, rc->vp_h, 1.0f);
    aster_gpu_mesh_reset(&rc->st->mesh);
    AsterStatus st = aster_gpu_tessellate_fill(rc->g->owner, path, rule, xf, 0xFFFFFFFFu, &rc->st->mesh);
    if (st != ASTER_OK || rc->st->mesh.index_count == 0u) return st;
    return submit_mesh(rc, ASTER_GPU_SHADER_PATH, ASTER_GPU_BLEND_SRC_OVER, ASTER_GPU_FILTER_LINEAR,
                       NULL, NULL, NULL,
                       rc->st->mesh.verts, rc->st->mesh.vert_count,
                       rc->st->mesh.indices, rc->st->mesh.index_count, &u);
}

/* Render arbitrary AsterClip DAG into dst_slot (already cleared to transparent; no active pass). */
static AsterStatus render_clip_dag_into(GpuRenderCtx *rc, const AsterClip *clip, AsterTransform xf,
                                        GpuPoolSlot *dst_slot)
{
    if (!clip) return ASTER_OK;
    if (clip->kind == ASTER_CLIP_TRANSFORM_NODE && clip->count == 1u) {
        return render_clip_dag_into(rc, clip->children[0], xform_mul(xf, clip->transform), dst_slot);
    }
    if (clip->kind == ASTER_CLIP_PATH_NODE) {
        AsterGpuPassDesc load = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
        AsterStatus st = gpu_open_pass(rc, dst_slot->rt, &load);
        if (st == ASTER_OK) {
            st = draw_clip_path_into_active(rc, clip->path, clip->rule, xf);
            if (st == ASTER_OK) st = flush_batch(rc);
            AsterStatus ep = gpu_close_pass(rc);
            if (st == ASTER_OK) st = ep;
        }
        return st;
    }
    if (clip->kind == ASTER_CLIP_UNION_NODE) {
        AsterStatus st = ASTER_OK;
        for (size_t i = 0u; i < clip->count && st == ASTER_OK; ++i) {
            st = render_clip_dag_into(rc, clip->children[i], xf, dst_slot);
        }
        return st;
    }
    if (clip->kind == ASTER_CLIP_INTERSECTION_NODE) {
        if (clip->count == 0u) return ASTER_OK;
        AsterStatus st = render_clip_dag_into(rc, clip->children[0], xf, dst_slot);
        if (st != ASTER_OK || clip->count == 1u) return st;

        GpuPoolSlot *sub = NULL;
        st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &sub);
        if (st != ASTER_OK) return st;

        AsterGpuVertex full_q[4] = {
            { 0.0f,            0.0f,            0.0f, 0.0f, 0xFFFFFFFFu },
            { (float)rc->vp_w, 0.0f,            1.0f, 0.0f, 0xFFFFFFFFu },
            { (float)rc->vp_w, (float)rc->vp_h, 1.0f, 1.0f, 0xFFFFFFFFu },
            { 0.0f,            (float)rc->vp_h, 0.0f, 1.0f, 0xFFFFFFFFu },
        };
        for (size_t i = 1u; i < clip->count && st == ASTER_OK; ++i) {
            AsterGpuPassDesc clr = { .clear = true, .clear_color = {0, 0, 0, 0},
                                     .has_scissor = rc->has_scissor, .scissor = rc->scissor };
            st = gpu_open_pass(rc, sub->rt, &clr);
            if (st == ASTER_OK) st = gpu_close_pass(rc);
            if (st == ASTER_OK) st = render_clip_dag_into(rc, clip->children[i], xf, sub);
            if (st == ASTER_OK) {
                AsterGpuPassDesc load = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
                AsterGpuUniforms u;
                init_uniforms(&u, rc->vp_w, rc->vp_h, 1.0f);
                st = gpu_open_pass(rc, dst_slot->rt, &load);
                if (st == ASTER_OK) {
                    st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, ASTER_GPU_BLEND_DEST_IN,
                                   ASTER_GPU_FILTER_NEAREST, sub->tex, NULL, NULL, full_q, &u);
                    if (st == ASTER_OK) st = flush_batch(rc);
                    AsterStatus ep = gpu_close_pass(rc);
                    if (st == ASTER_OK) st = ep;
                }
            }
        }
        gpu_release_pool_rt(sub);
        return st;
    }
    return ASTER_OK;
}

/* =========================================================================
 * Homogeneous 2.5D Perspective Node Rendering
 * ========================================================================= */

static AsterStatus render_persp_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    const AsterPerspPayload *pp = n->persp;
    if (!pp || pp->bounds.width <= 0.0 || pp->bounds.height <= 0.0) return ASTER_OK;

    double sx = hypot((double)xf.a, (double)xf.b);
    double sy = hypot((double)xf.c, (double)xf.d);
    if (sx < 1e-3 || sy < 1e-3) return ASTER_OK;
    uint32_t sw = (uint32_t)ceil(pp->bounds.width * sx);
    uint32_t sh = (uint32_t)ceil(pp->bounds.height * sy);
    if (sw < 1u || sh < 1u || sw > 4096u || sh > 4096u) return ASTER_OK;

    /* Compute combined 3x3 homography M = CTM(xf) * H(pp->h) mapping local (lx,ly,1) -> device (px,py,pw). */
    const double *H = pp->h;
    double M[9];
    M[0] = xf.a * H[0] + xf.c * H[3] + xf.e * H[6];
    M[1] = xf.a * H[1] + xf.c * H[4] + xf.e * H[7];
    M[2] = xf.a * H[2] + xf.c * H[5] + xf.e * H[8];
    M[3] = xf.b * H[0] + xf.d * H[3] + xf.f * H[6];
    M[4] = xf.b * H[1] + xf.d * H[4] + xf.f * H[7];
    M[5] = xf.b * H[2] + xf.d * H[5] + xf.f * H[8];
    M[6] = H[6];
    M[7] = H[7];
    M[8] = H[8];

    double lx[4] = { pp->bounds.x, pp->bounds.x + pp->bounds.width,
                     pp->bounds.x + pp->bounds.width, pp->bounds.x };
    double ly[4] = { pp->bounds.y, pp->bounds.y,
                     pp->bounds.y + pp->bounds.height, pp->bounds.y + pp->bounds.height };
    for (int i = 0; i < 4; ++i) {
        double pw = M[6] * lx[i] + M[7] * ly[i] + M[8];
        if (pw <= 1e-4) return ASTER_OK; /* Behind camera plane */
    }

    /* Pad offscreen layer by a 1px transparent gutter on all 4 sides so hardware
     * bilinear sampling antialiases every perspective-projected CSS 3D outer edge. */
    uint32_t pad = (sw <= 4094u && sh <= 4094u) ? 1u : 0u;
    if (pad > 0u) {
        double pad_x = (double)pad / sx, pad_y = (double)pad / sy;
        double eff_w = (double)sw / sx, eff_h = (double)sh / sy;
        double plx[4] = { pp->bounds.x - pad_x, pp->bounds.x + eff_w + pad_x,
                          pp->bounds.x + eff_w + pad_x, pp->bounds.x - pad_x };
        double ply[4] = { pp->bounds.y - pad_y, pp->bounds.y - pad_y,
                          pp->bounds.y + eff_h + pad_y, pp->bounds.y + eff_h + pad_y };
        bool pad_ok = true;
        for (int i = 0; i < 4; ++i) {
            if (M[6] * plx[i] + M[7] * ply[i] + M[8] <= 1e-4) { pad_ok = false; break; }
        }
        if (pad_ok) {
            memcpy(lx, plx, sizeof(lx));
            memcpy(ly, ply, sizeof(ly));
        } else {
            pad = 0u;
        }
    }
    uint32_t rw = sw + pad * 2u;
    uint32_t rh = sh + pad * 2u;

    GpuPoolSlot *slot = NULL;
    AsterStatus st = gpu_acquire_pool_rt(rc, rw, rh, &slot);
    if (st != ASTER_OK) return st;

    st = flush_batch(rc);
    {
        AsterStatus ep = gpu_close_pass(rc);
        if (st == ASTER_OK) st = ep;
    }

    AsterGpuRenderTarget *prev_rt = rc->cur_rt;
    AsterGpuTexture *prev_tex = rc->cur_tex;
    uint32_t prev_vw = rc->vp_w, prev_vh = rc->vp_h;
    bool prev_sc = rc->has_scissor;
    AsterPixelRect prev_sc_rect = rc->scissor;
    bool prev_rc = rc->has_round_clip;

    rc->cur_rt = slot->rt; rc->cur_tex = slot->tex;
    rc->vp_w = rw; rc->vp_h = rh;
    rc->has_scissor = false;
    rc->has_round_clip = false;

    AsterGpuPassDesc clr = { .clear = true, .clear_color = {0, 0, 0, 0}, .has_scissor = false };
    if (st == ASTER_OK) st = gpu_open_pass(rc, slot->rt, &clr);
    if (st == ASTER_OK) {
        AsterTransform local_xf = {
            (float)sx, 0.0f, 0.0f, (float)sy,
            (float)(-pp->bounds.x * sx + (double)pad), (float)(-pp->bounds.y * sy + (double)pad)
        };
        bool prev_sp = rc->suppress_persp;
        bool prev_sb = rc->suppress_blend;
        rc->suppress_persp = true;
        rc->suppress_blend = true;
        if (n->kind == ASTER_NODE_GROUP) {
            for (AsterDrawNode *c = n->first; c && st == ASTER_OK; c = c->next) {
                st = render_node(rc, c, local_xf, 1.0f);
            }
        } else {
            /* Render leaf node with identity node transform already accounted in local_xf */
            AsterTransform saved_nt = n->transform;
            n->transform = ASTER_TRANSFORM_IDENTITY;
            st = render_node(rc, n, local_xf, 1.0f);
            n->transform = saved_nt;
        }
        rc->suppress_persp = prev_sp;
        rc->suppress_blend = prev_sb;
        if (st == ASTER_OK) st = flush_batch(rc);
        AsterStatus ep = gpu_close_pass(rc);
        if (st == ASTER_OK) st = ep;
    }

    rc->cur_rt = prev_rt; rc->cur_tex = prev_tex;
    rc->vp_w = prev_vw; rc->vp_h = prev_vh;
    rc->has_scissor = prev_sc; rc->scissor = prev_sc_rect;
    rc->has_round_clip = prev_rc;

    if (st == ASTER_OK) {
        AsterGpuPassDesc resume = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
        st = gpu_open_pass(rc, prev_rt, &resume);
    }
    if (st == ASTER_OK) {
        AsterGpuUniforms u;
        init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
        u.params0[0] = 0.0f;
        if (rc->has_round_clip) {
            u.params0[1] = 1.0f;
            memcpy(u.rect, rc->rc_rect, sizeof(u.rect));
            memcpy(u.radii, rc->rc_radii, sizeof(u.radii));
        }
        /* Homogeneous 3x3 perspective matrix in vs_main (u.color1.w = 1.0) */
        u.params1[0] = (float)M[0]; u.params1[1] = (float)M[1]; u.params1[2] = (float)M[2]; u.params1[3] = (float)M[3];
        u.params2[0] = (float)M[4]; u.params2[1] = (float)M[5]; u.params2[2] = (float)M[6]; u.params2[3] = (float)M[7];
        u.color1[0]  = (float)M[8];
        u.color1[3]  = 1.0f;

        AsterGpuVertex q[4] = {
            { (float)lx[0], (float)ly[0], 0.0f, 0.0f, 0xFFFFFFFFu },
            { (float)lx[1], (float)ly[1], 1.0f, 0.0f, 0xFFFFFFFFu },
            { (float)lx[2], (float)ly[2], 1.0f, 1.0f, 0xFFFFFFFFu },
            { (float)lx[3], (float)ly[3], 0.0f, 1.0f, 0xFFFFFFFFu },
        };
        AsterGpuBlendOp blend = rc->suppress_blend ? ASTER_GPU_BLEND_SRC_OVER : map_blend_mode(n->blend_mode);
        st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, blend, ASTER_GPU_FILTER_LINEAR,
                       slot->tex, NULL, NULL, q, &u);
        AsterStatus fl = flush_batch(rc);
        if (st == ASTER_OK) st = fl;
    }

    gpu_release_pool_rt(slot);
    return st;
}

static AsterStatus render_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform parent_xf, float parent_op)
{
    if (!n || n->opacity == 0u) return ASTER_OK;
    AsterTransform xf = xform_mul(parent_xf, n->transform);
    float node_op = (float)n->opacity / 255.0f;
    float eff_op = parent_op * node_op;

    /* 1. Full shader mix-blend-mode wrapper (MULTIPLY / SCREEN / OVERLAY / DARKEN / LIGHTEN) */
    bool is_shader_blend = !rc->suppress_blend &&
                           (n->blend_mode >= ASTER_BLEND_MULTIPLY && n->blend_mode <= ASTER_BLEND_LIGHTEN);
    if (is_shader_blend && rc->cur_tex) {
        GpuPoolSlot *src_slot = NULL, *dst_slot = NULL;
        AsterStatus st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &src_slot);
        if (st != ASTER_OK) return st;
        st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &dst_slot);
        if (st != ASTER_OK) { gpu_release_pool_rt(src_slot); return st; }

        st = flush_batch(rc);
        {
            AsterStatus ep = gpu_close_pass(rc);
            if (st == ASTER_OK) st = ep;
        }

        AsterGpuRenderTarget *prev_rt = rc->cur_rt;
        AsterGpuTexture *prev_tex = rc->cur_tex;
        AsterGpuVertex full_q[4] = {
            { 0.0f,            0.0f,            0.0f, 0.0f, 0xFFFFFFFFu },
            { (float)rc->vp_w, 0.0f,            1.0f, 0.0f, 0xFFFFFFFFu },
            { (float)rc->vp_w, (float)rc->vp_h, 1.0f, 1.0f, 0xFFFFFFFFu },
            { 0.0f,            (float)rc->vp_h, 0.0f, 1.0f, 0xFFFFFFFFu },
        };

        /* Snapshot current backdrop into dst_slot to avoid read/write texture hazard */
        if (st == ASTER_OK) {
            bool saved_sc = rc->has_scissor;
            rc->has_scissor = false;
            AsterGpuPassDesc cp = { .clear = false, .has_scissor = false };
            AsterGpuUniforms uc;
            init_uniforms(&uc, rc->vp_w, rc->vp_h, 1.0f);
            st = gpu_open_pass(rc, dst_slot->rt, &cp);
            if (st == ASTER_OK) {
                st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, ASTER_GPU_BLEND_SRC,
                               ASTER_GPU_FILTER_NEAREST, prev_tex, NULL, NULL, full_q, &uc);
                if (st == ASTER_OK) st = flush_batch(rc);
                AsterStatus ep = gpu_close_pass(rc);
                if (st == ASTER_OK) st = ep;
            }
            rc->has_scissor = saved_sc;
        }

        /* Render node itself into transparent src_slot with SRC_OVER */
        if (st == ASTER_OK) {
            AsterGpuPassDesc clr = { .clear = true, .clear_color = {0, 0, 0, 0},
                                     .has_scissor = rc->has_scissor, .scissor = rc->scissor };
            AsterGpuTexture *prev_parent = rc->parent_tex;
            rc->parent_tex = dst_slot->tex;
            rc->cur_rt = src_slot->rt; rc->cur_tex = src_slot->tex;
            rc->suppress_blend = true;
            st = gpu_open_pass(rc, src_slot->rt, &clr);
            if (st == ASTER_OK) {
                st = render_node(rc, n, parent_xf, 1.0f);
                if (st == ASTER_OK) st = flush_batch(rc);
                AsterStatus ep = gpu_close_pass(rc);
                if (st == ASTER_OK) st = ep;
            }
            rc->suppress_blend = false;
            rc->cur_rt = prev_rt; rc->cur_tex = prev_tex;
            rc->parent_tex = prev_parent;
        }

        /* Composite src_slot over dst_slot with exact CSS mix-blend-mode shader */
        if (st == ASTER_OK) {
            AsterGpuPassDesc resume = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
            st = gpu_open_pass(rc, prev_rt, &resume);
            if (st == ASTER_OK) {
                AsterGpuUniforms ub;
                init_uniforms(&ub, rc->vp_w, rc->vp_h, parent_op);
                ub.params0[0] = (float)n->blend_mode; /* 1=mul, 2=screen, 3=overlay, 4=darken, 5=lighten */
                st = emit_quad(rc, ASTER_GPU_SHADER_BLEND, ASTER_GPU_BLEND_SRC,
                               ASTER_GPU_FILTER_NEAREST, src_slot->tex, dst_slot->tex, NULL, full_q, &ub);
                AsterStatus fl = flush_batch(rc);
                if (st == ASTER_OK) st = fl;
            }
        }
        gpu_release_pool_rt(dst_slot);
        gpu_release_pool_rt(src_slot);
        return st;
    }

    bool saved_scissor = rc->has_scissor;
    AsterPixelRect saved_sc_rect = rc->scissor;
    bool saved_rc = rc->has_round_clip;
    float saved_rc_rect[4], saved_rc_radii[4];
    memcpy(saved_rc_rect, rc->rc_rect, sizeof(saved_rc_rect));
    memcpy(saved_rc_radii, rc->rc_radii, sizeof(saved_rc_radii));

    /* 2. Clip classification: fast axis-aligned rect/single-round-rect vs universal mask RT */
    bool needs_complex_clip = false;
    AsterPath *clip_path = (!rc->suppress_clip && n->kind != ASTER_NODE_BACKDROP) ? n->clip : NULL;
    const AsterClip *clip_dag = (!rc->suppress_clip && !clip_path && n->kind != ASTER_NODE_BACKDROP) ? n->clip_region : NULL;
    AsterTransform clip_xf = xf;
    if (clip_dag) {
        AsterFillRule cr = ASTER_FILL_NONZERO;
        AsterTransform ct = ASTER_TRANSFORM_IDENTITY;
        if (aster_clip_simple(clip_dag, &clip_path, &cr, &ct)) {
            clip_xf = xform_mul(xf, ct);
            clip_dag = NULL;
        } else {
            needs_complex_clip = true;
        }
    }
    if (clip_path && !needs_complex_clip) {
        AsterGpuFastShape cfs;
        if (xform_is_axis_aligned(clip_xf) && aster_gpu_detect_fast_shape(clip_path, &cfs)) {
            float cx0 = clip_xf.a * cfs.x + clip_xf.e;
            float cy0 = clip_xf.d * cfs.y + clip_xf.f;
            float cw  = clip_xf.a * cfs.w;
            float ch  = clip_xf.d * cfs.h;
            int32_t sx0 = (int32_t)floorf(cx0), sy0 = (int32_t)floorf(cy0);
            int32_t sx1 = (int32_t)ceilf(cx0 + cw), sy1 = (int32_t)ceilf(cy0 + ch);
            if (sx0 < 0) sx0 = 0;
            if (sy0 < 0) sy0 = 0;
            if (sx1 > (int32_t)rc->vp_w) sx1 = (int32_t)rc->vp_w;
            if (sy1 > (int32_t)rc->vp_h) sy1 = (int32_t)rc->vp_h;
            if (sx1 <= sx0 || sy1 <= sy0) return ASTER_OK;
            AsterPixelRect next_sc = { (uint32_t)sx0, (uint32_t)sy0, (uint32_t)(sx1 - sx0), (uint32_t)(sy1 - sy0) };
            if (rc->has_scissor && !intersect_scissor(rc->scissor, next_sc, &next_sc)) return ASTER_OK;
            rc->has_scissor = true;
            rc->scissor = next_sc;
            if (cfs.is_round_rect) {
                float rscale = 0.5f * (clip_xf.a + clip_xf.d);
                float nr[4] = { cfs.r[0] * rscale, cfs.r[1] * rscale, cfs.r[2] * rscale, cfs.r[3] * rscale };
                bool need_promote = false;
                if (rc->has_round_clip) {
                    /* Check if inner rounded box is strictly contained inside outer rounded clip (or identical). */
                    float ox0 = rc->rc_rect[0], oy0 = rc->rc_rect[1];
                    float ow  = rc->rc_rect[2], oh  = rc->rc_rect[3];
                    bool same = fabsf(cx0 - ox0) < 0.5f && fabsf(cy0 - oy0) < 0.5f &&
                                fabsf(cw  - ow)  < 0.5f && fabsf(ch  - oh)  < 0.5f &&
                                fabsf(nr[0] - rc->rc_radii[0]) < 0.5f && fabsf(nr[1] - rc->rc_radii[1]) < 0.5f &&
                                fabsf(nr[2] - rc->rc_radii[2]) < 0.5f && fabsf(nr[3] - rc->rc_radii[3]) < 0.5f;
                    if (!same) {
                        float hx = ow * 0.5f, hy = oh * 0.5f;
                        float ocx = ox0 + hx, ocy = oy0 + hy;
                        float pts[4][2] = { {cx0, cy0}, {cx0 + cw, cy0}, {cx0 + cw, cy0 + ch}, {cx0, cy0 + ch} };
                        bool inside_all = true;
                        for (int k = 0; k < 4; ++k) {
                            float px = pts[k][0] - ocx, py = pts[k][1] - ocy;
                            float orad = (px > 0.0f) ? ((py > 0.0f) ? rc->rc_radii[2] : rc->rc_radii[1])
                                                     : ((py > 0.0f) ? rc->rc_radii[3] : rc->rc_radii[0]);
                            float mr = fminf(hx, hy);
                            if (orad > mr) orad = mr;
                            float qx = fabsf(px) - hx + orad;
                            float qy = fabsf(py) - hy + orad;
                            float d = fminf(fmaxf(qx, qy), 0.0f) + hypotf(fmaxf(qx, 0.0f), fmaxf(qy, 0.0f)) - orad;
                            if (d > -0.5f) { inside_all = false; break; }
                        }
                        if (!inside_all) need_promote = true;
                    }
                }
                if (need_promote) {
                    needs_complex_clip = true;
                } else {
                    rc->has_round_clip = true;
                    rc->rc_rect[0] = cx0; rc->rc_rect[1] = cy0; rc->rc_rect[2] = cw; rc->rc_rect[3] = ch;
                    memcpy(rc->rc_radii, nr, sizeof(nr));
                }
            }
        } else {
            /* Arbitrary polygon/Bezier/rotated/even-odd clip path */
            needs_complex_clip = true;
        }
    }

    if (needs_complex_clip) {
        GpuPoolSlot *content_slot = NULL, *mask_slot = NULL;
        AsterStatus st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &content_slot);
        if (st == ASTER_OK) st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &mask_slot);
        if (st == ASTER_OK) {
            st = flush_batch(rc);
            AsterStatus ep = gpu_close_pass(rc);
            if (st == ASTER_OK) st = ep;
        }

        AsterGpuRenderTarget *prev_rt = rc->cur_rt;
        AsterGpuTexture *prev_tex = rc->cur_tex;
        AsterGpuTexture *prev_parent = rc->parent_tex;
        AsterGpuPassDesc clr = { .clear = true, .clear_color = {0, 0, 0, 0},
                                 .has_scissor = rc->has_scissor, .scissor = rc->scissor };

        /* Render clip shape / DAG into mask_slot */
        if (st == ASTER_OK) {
            rc->cur_rt = mask_slot->rt; rc->cur_tex = mask_slot->tex;
            st = gpu_open_pass(rc, mask_slot->rt, &clr);
            if (st == ASTER_OK) st = gpu_close_pass(rc);
            if (st == ASTER_OK) {
                if (clip_dag) {
                    st = render_clip_dag_into(rc, clip_dag, xf, mask_slot);
                } else if (clip_path) {
                    AsterGpuPassDesc lp = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
                    st = gpu_open_pass(rc, mask_slot->rt, &lp);
                    if (st == ASTER_OK) {
                        st = draw_clip_path_into_active(rc, clip_path, n->clip_rule, clip_xf);
                        if (st == ASTER_OK) st = flush_batch(rc);
                        AsterStatus ep = gpu_close_pass(rc);
                        if (st == ASTER_OK) st = ep;
                    }
                }
            }
        }
        /* Render node content without this clip into content_slot */
        if (st == ASTER_OK) {
            rc->parent_tex = prev_tex;
            rc->cur_rt = content_slot->rt; rc->cur_tex = content_slot->tex;
            bool prev_sc_flag = rc->suppress_clip;
            rc->suppress_clip = true;
            st = gpu_open_pass(rc, content_slot->rt, &clr);
            if (st == ASTER_OK) {
                st = render_node(rc, n, parent_xf, 1.0f);
                if (st == ASTER_OK) st = flush_batch(rc);
                AsterStatus ep = gpu_close_pass(rc);
                if (st == ASTER_OK) st = ep;
            }
            rc->suppress_clip = prev_sc_flag;
        }
        /* Composite content * mask.a back to prev_rt */
        rc->cur_rt = prev_rt; rc->cur_tex = prev_tex; rc->parent_tex = prev_parent;
        if (st == ASTER_OK) {
            AsterGpuPassDesc resume = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
            st = gpu_open_pass(rc, prev_rt, &resume);
            if (st == ASTER_OK) {
                AsterGpuUniforms u;
                init_uniforms(&u, rc->vp_w, rc->vp_h, parent_op);
                u.params0[0] = 0.0f; /* coverage mask mode: src * mask.a * opacity */
                AsterGpuVertex q[4] = {
                    { 0.0f,            0.0f,            0.0f, 0.0f, 0xFFFFFFFFu },
                    { (float)rc->vp_w, 0.0f,            1.0f, 0.0f, 0xFFFFFFFFu },
                    { (float)rc->vp_w, (float)rc->vp_h, 1.0f, 1.0f, 0xFFFFFFFFu },
                    { 0.0f,            (float)rc->vp_h, 0.0f, 1.0f, 0xFFFFFFFFu },
                };
                AsterGpuBlendOp blend = rc->suppress_blend ? ASTER_GPU_BLEND_SRC_OVER : map_blend_mode(n->blend_mode);
                st = emit_quad(rc, ASTER_GPU_SHADER_BLEND, blend, ASTER_GPU_FILTER_NEAREST,
                               content_slot->tex, mask_slot->tex, NULL, q, &u);
                AsterStatus fl = flush_batch(rc);
                if (st == ASTER_OK) st = fl;
            }
        }
        if (mask_slot) gpu_release_pool_rt(mask_slot);
        if (content_slot) gpu_release_pool_rt(content_slot);

        rc->has_scissor = saved_scissor;
        rc->scissor = saved_sc_rect;
        rc->has_round_clip = saved_rc;
        memcpy(rc->rc_rect, saved_rc_rect, sizeof(rc->rc_rect));
        memcpy(rc->rc_radii, saved_rc_radii, sizeof(rc->rc_radii));
        return st;
    }

    /* 3. True homogeneous 2.5D perspective wrapper */
    if (n->persp && !rc->suppress_persp) {
        AsterStatus st = render_persp_node(rc, n, xf, eff_op);
        rc->has_scissor = saved_scissor;
        rc->scissor = saved_sc_rect;
        rc->has_round_clip = saved_rc;
        memcpy(rc->rc_rect, saved_rc_rect, sizeof(rc->rc_rect));
        memcpy(rc->rc_radii, saved_rc_radii, sizeof(rc->rc_radii));
        return st;
    }

    AsterStatus st = ASTER_OK;
    if (n->kind == ASTER_NODE_GROUP) {
        bool has_mask = (n->first && n->first->mask_source);
        bool needs_offscreen = has_mask || (n->opacity < 255u && n->first && n->first->next);
        if (needs_offscreen) {
            GpuPoolSlot *slot = NULL;
            st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &slot);
            if (st == ASTER_OK) {
                GpuPoolSlot *mask_slot = NULL;
                if (has_mask) st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &mask_slot);
                if (st == ASTER_OK) {
                    st = flush_batch(rc);
                    AsterStatus ep = gpu_close_pass(rc);
                    if (st == ASTER_OK) st = ep;
                }

                AsterGpuRenderTarget *prev_rt = rc->cur_rt;
                AsterGpuTexture *prev_tex = rc->cur_tex;
                AsterGpuTexture *prev_parent = rc->parent_tex;
                AsterGpuPassDesc clr = { .clear = true, .clear_color = {0, 0, 0, 0},
                                         .has_scissor = rc->has_scissor, .scissor = rc->scissor };

                if (st == ASTER_OK && has_mask && mask_slot) {
                    rc->cur_rt = mask_slot->rt; rc->cur_tex = mask_slot->tex;
                    st = gpu_open_pass(rc, mask_slot->rt, &clr);
                    if (st == ASTER_OK) {
                        st = render_node(rc, n->first, xf, 1.0f);
                        if (st == ASTER_OK) st = flush_batch(rc);
                        AsterStatus ep = gpu_close_pass(rc);
                        if (st == ASTER_OK) st = ep;
                    }
                }
                if (st == ASTER_OK) {
                    rc->parent_tex = prev_tex;
                    rc->cur_rt = slot->rt; rc->cur_tex = slot->tex;
                    st = gpu_open_pass(rc, slot->rt, &clr);
                    if (st == ASTER_OK) {
                        AsterDrawNode *child = has_mask ? n->first->next : n->first;
                        for (; child && st == ASTER_OK; child = child->next) {
                            st = render_node(rc, child, xf, 1.0f);
                        }
                        if (st == ASTER_OK) st = flush_batch(rc);
                        AsterStatus ep = gpu_close_pass(rc);
                        if (st == ASTER_OK) st = ep;
                    }
                }

                rc->cur_rt = prev_rt; rc->cur_tex = prev_tex;
                rc->parent_tex = prev_parent;
                if (st == ASTER_OK) {
                    AsterGpuPassDesc resume = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
                    st = gpu_open_pass(rc, prev_rt, &resume);
                }
                if (st == ASTER_OK) {
                    AsterGpuUniforms u;
                    init_uniforms(&u, rc->vp_w, rc->vp_h, eff_op);
                    AsterGpuVertex q[4] = {
                        { 0.0f,            0.0f,            0.0f, 0.0f, 0xFFFFFFFFu },
                        { (float)rc->vp_w, 0.0f,            1.0f, 0.0f, 0xFFFFFFFFu },
                        { (float)rc->vp_w, (float)rc->vp_h, 1.0f, 1.0f, 0xFFFFFFFFu },
                        { 0.0f,            (float)rc->vp_h, 0.0f, 1.0f, 0xFFFFFFFFu },
                    };
                    AsterGpuBlendOp blend = rc->suppress_blend ? ASTER_GPU_BLEND_SRC_OVER : map_blend_mode(n->blend_mode);
                    if (has_mask && mask_slot) {
                        u.params0[0] = 0.0f; /* coverage mask mode */
                        st = emit_quad(rc, ASTER_GPU_SHADER_BLEND, blend,
                                       ASTER_GPU_FILTER_LINEAR, slot->tex, mask_slot->tex, NULL, q, &u);
                    } else {
                        if (rc->has_round_clip) {
                            u.params0[1] = 1.0f;
                            memcpy(u.rect, rc->rc_rect, sizeof(u.rect));
                            memcpy(u.radii, rc->rc_radii, sizeof(u.radii));
                        }
                        st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, blend,
                                       ASTER_GPU_FILTER_LINEAR, slot->tex, NULL, NULL, q, &u);
                    }
                    AsterStatus fl = flush_batch(rc);
                    if (st == ASTER_OK) st = fl;
                }
                if (mask_slot) gpu_release_pool_rt(mask_slot);
                gpu_release_pool_rt(slot);
            }
        } else {
            for (AsterDrawNode *c = n->first; c && st == ASTER_OK; c = c->next) {
                st = render_node(rc, c, xf, eff_op);
            }
        }
    } else if (n->kind == ASTER_NODE_PATH) {
        st = draw_path_node(rc, n, xf, eff_op);
    } else if (n->kind == ASTER_NODE_IMAGE) {
        st = draw_image_node(rc, n, xf, eff_op);
    } else if (n->kind == ASTER_NODE_RASTER) {
        st = draw_raster_node(rc, n, xf, eff_op);
    } else if (n->kind == ASTER_NODE_BACKDROP) {
        st = draw_backdrop_node(rc, n, xf, eff_op);
    } else if (n->kind == ASTER_NODE_SHADOW) {
        st = draw_shadow_node(rc, n, xf, eff_op);
    } else if (n->kind == ASTER_NODE_GLYPHS) {
        st = draw_glyph_run_node(rc, n, xf, eff_op);
    } else if (n->kind == ASTER_NODE_VIDEO) {
        st = draw_video_node(rc, n, xf, eff_op);
    }

    rc->has_scissor = saved_scissor;
    rc->scissor = saved_sc_rect;
    rc->has_round_clip = saved_rc;
    memcpy(rc->rc_rect, saved_rc_rect, sizeof(rc->rc_rect));
    memcpy(rc->rc_radii, saved_rc_radii, sizeof(rc->rc_radii));
    return st;
}

/* =========================================================================
 * GPU Element-Level CSS Filter Pipeline (Zero CPU Readback)
 * ========================================================================= */

bool aster_gpu_filter_scene(AsterGraphics *dst_gfx, AsterGraphics *source,
                            const AsterFilterOp *ops, size_t count,
                            double box_x, double box_y, double scale, AsterImage *output)
{
    if (!dst_gfx || !source || !ops || !count || !output ||
        dst_gfx->backend != ASTER_GPU || source->backend != ASTER_GPU) {
        return false;
    }
    /* Support blur + all CSS color-matrix ops (drop-shadow falls back cleanly to CPU tile path). */
    for (size_t i = 0u; i < count; ++i) {
        if (ops[i].kind == ASTER_FILTER_BLUR) continue;
        float tmp[20];
        if (!aster_filter_op_matrix(ops[i], tmp)) return false;
    }
    uint32_t w = output->width, h = output->height;
    if (w < 1u || h < 1u || w > 4096u || h > 4096u) return false;
    if (gpu_ensure_device(dst_gfx) != ASTER_OK) return false;

    GpuCtxState *st = (GpuCtxState *)dst_gfx->backend_data;
    if (!st) return false;
    AsterGpuDevice *dev = &dst_gfx->domain->gpu_device;

    GpuSuspendedFrame suspended;
    AsterStatus susp_err = gpu_suspend_active_frame(dst_gfx->domain, &suspended);
    if (susp_err != ASTER_OK) {
        (void)gpu_resume_active_frame(dst_gfx->domain, &suspended);
        return false;
    }

    /* Create dedicated GPU render target owned by `output` so later draw_image uses it zero-copy. */
    AsterGpuRenderTarget *out_rt = NULL;
    AsterGpuTexture *out_tex = NULL;
    if (dev->create_render_target(dev->context, w, h, &out_rt, &out_tex) != ASTER_OK) {
        (void)gpu_resume_active_frame(dst_gfx->domain, &suspended);
        return false;
    }

    GpuRenderCtx rc;
    memset(&rc, 0, sizeof(rc));
    rc.g = source;
    rc.st = st;
    rc.dev = dev;
    rc.vp_w = w;
    rc.vp_h = h;

    GpuPoolSlot *src_slot = NULL, *ping = NULL, *pong = NULL;
    bool frame_open = false;
    AsterStatus err = gpu_acquire_pool_rt(&rc, w, h, &src_slot);
    if (err == ASTER_OK) err = gpu_acquire_pool_rt(&rc, w, h, &ping);
    if (err == ASTER_OK) err = gpu_acquire_pool_rt(&rc, w, h, &pong);
    if (err == ASTER_OK) {
        err = dev->begin_frame(dev->context);
        if (err == ASTER_OK) frame_open = true;
    }

    /* 1. Render `source` scene into src_slot */
    if (err == ASTER_OK) {
        AsterGpuPassDesc clr = { .clear = true, .clear_color = {0, 0, 0, 0}, .has_scissor = false };
        rc.cur_rt = src_slot->rt; rc.cur_tex = src_slot->tex;
        err = gpu_open_pass(&rc, src_slot->rt, &clr);
        if (err == ASTER_OK) {
            dst_gfx->domain->gpu_active_rc = &rc;
            AsterTransform xform = { (float)scale, 0.0f, 0.0f, (float)scale, (float)-box_x, (float)-box_y };
            err = render_node(&rc, source->root, xform, 1.0f);
            dst_gfx->domain->gpu_active_rc = NULL;
            if (err == ASTER_OK) err = flush_batch(&rc);
            AsterStatus ep = gpu_close_pass(&rc);
            if (err == ASTER_OK) err = ep;
        }
    }

    /* 2. Apply filter ops sequentially in GPU ping/pong RTs */
    AsterGpuTexture *cur_tex = src_slot ? src_slot->tex : NULL;
    AsterGpuVertex full_q[4] = {
        { 0.0f,     0.0f,     0.0f, 0.0f, 0xFFFFFFFFu },
        { (float)w, 0.0f,     1.0f, 0.0f, 0xFFFFFFFFu },
        { (float)w, (float)h, 1.0f, 1.0f, 0xFFFFFFFFu },
        { 0.0f,     (float)h, 0.0f, 1.0f, 0xFFFFFFFFu },
    };
    for (size_t i = 0u; i < count && err == ASTER_OK; ++i) {
        if (ops[i].kind == ASTER_FILTER_BLUR) {
            float sigma = (float)ops[i].amount;
            if (sigma > 0.25f) {
                err = gpu_run_separable_blur(&rc, cur_tex, w, h, sigma, ping, pong);
                if (err == ASTER_OK) {
                    cur_tex = pong->tex;
                    /* Swap pong/src_slot if another blur follows */
                    GpuPoolSlot *tmp = src_slot; src_slot = pong; pong = tmp;
                }
            }
        } else {
            float m[20];
            if (aster_filter_op_matrix(ops[i], m)) {
                AsterGpuUniforms u;
                init_uniforms(&u, w, h, 1.0f);
                u.params0[0] = 2.0f; /* ColorMatrix mode */
                for (int r = 0; r < 4; ++r) {
                    u.cmat[r][0] = m[r * 5 + 0]; u.cmat[r][1] = m[r * 5 + 1];
                    u.cmat[r][2] = m[r * 5 + 2]; u.cmat[r][3] = m[r * 5 + 3];
                    u.cmat_bias[r] = m[r * 5 + 4];
                }
                AsterGpuPassDesc lp = { .clear = false, .has_scissor = false };
                err = gpu_open_pass(&rc, pong->rt, &lp);
                if (err == ASTER_OK) {
                    err = emit_quad(&rc, ASTER_GPU_SHADER_TEXTURE, ASTER_GPU_BLEND_SRC,
                                    ASTER_GPU_FILTER_NEAREST, cur_tex, NULL, NULL, full_q, &u);
                    if (err == ASTER_OK) err = flush_batch(&rc);
                    AsterStatus ep = gpu_close_pass(&rc);
                    if (err == ASTER_OK) err = ep;
                }
                if (err == ASTER_OK) {
                    cur_tex = pong->tex;
                    GpuPoolSlot *tmp = src_slot; src_slot = pong; pong = tmp;
                }
            }
        }
    }

    /* 3. Blit final filtered texture into output's persistent GPU RT */
    if (err == ASTER_OK && cur_tex) {
        AsterGpuPassDesc lp = { .clear = false, .has_scissor = false };
        AsterGpuUniforms u;
        init_uniforms(&u, w, h, 1.0f);
        err = gpu_open_pass(&rc, out_rt, &lp);
        if (err == ASTER_OK) {
            err = emit_quad(&rc, ASTER_GPU_SHADER_TEXTURE, ASTER_GPU_BLEND_SRC,
                            ASTER_GPU_FILTER_NEAREST, cur_tex, NULL, NULL, full_q, &u);
            if (err == ASTER_OK) err = flush_batch(&rc);
            AsterStatus ep = gpu_close_pass(&rc);
            if (err == ASTER_OK) err = ep;
        }
    }

    if (frame_open) {
        AsterStatus ep = gpu_close_pass(&rc);
        if (err == ASTER_OK) err = ep;
        AsterStatus ef = dev->end_frame(dev->context);
        if (err == ASTER_OK) err = ef;
    }
    if (pong) gpu_release_pool_rt(pong);
    if (ping) gpu_release_pool_rt(ping);
    if (src_slot) gpu_release_pool_rt(src_slot);
    (void)gpu_resume_active_frame(dst_gfx->domain, &suspended);

    if (err != ASTER_OK) {
        dev->destroy_render_target(dev->context, out_rt);
        return false;
    }
    aster_gpu_release_image(dst_gfx, output);
    output->gpu_rt = out_rt;
    output->gpu_texture = out_tex;
    output->gpu_texture_revision = output->revision;
    return true;
}

/* =========================================================================
 * AsterGraphicsBackend Ops (create / render / reset / destroy / present)
 * ========================================================================= */

AsterStatus aster_graphics_gpu_present(AsterGraphics *g)
{
    if (!g || !g->domain || g->backend != ASTER_GPU) return ASTER_UNSUPPORTED;
    GpuCtxState *st = (GpuCtxState *)g->backend_data;
    if (!st || !g->domain->gpu_attached) return ASTER_INVALID;
    AsterGpuRenderTarget *rt = st->surface_rt ? st->surface_rt : st->primary_rt;
    if (!rt) return ASTER_INVALID;
    AsterGpuDevice *dev = &g->domain->gpu_device;
    if (!dev->present || !g->domain->gpu_surface) return ASTER_UNSUPPORTED;
    return dev->present(dev->context, rt, g->domain->gpu_surface);
}

static AsterStatus gpu_create(AsterGraphics *g)
{
    GpuCtxState *st = (GpuCtxState *)aster_allocate(g->owner, sizeof(*st));
    if (!st) return ASTER_NOMEM;
    memset(st, 0, sizeof(*st));
    g->backend_data = st;
    return ASTER_OK;
}

static void gpu_reset(AsterGraphics *g)
{
    GpuCtxState *st = (GpuCtxState *)g->backend_data;
    if (!st) return;
    /* Preserve st->surface_rt across aster_graphics_clear_scene() and offscreen CPU cache
     * captures so partial-damage repaints (e.g. text selection) retain all prior window pixels. */
    bool keep_surf = (g->domain && g->domain->gpu_surface != NULL);
    gpu_release_rts(g, st, keep_surf);
    aster_gpu_mesh_reset(&st->mesh);
    g->target_changed = true;
}

static void gpu_destroy(AsterGraphics *g)
{
    if (g && g->domain && g->domain->gpu_present_ctx == g) {
        g->domain->gpu_present_ctx = NULL;
        g->domain->gpu_present_pending = false;
    }
    GpuCtxState *st = (GpuCtxState *)g->backend_data;
    if (!st) return;
    for (AsterImage *i = g->images; i; i = i->next) {
        if (i->gpu_texture || i->gpu_rt) aster_gpu_release_image(g, i);
    }
    gpu_release_rts(g, st, false);
    aster_gpu_mesh_free(g->owner, &st->mesh);
    aster_free(g->owner, st);
    g->backend_data = NULL;
}

static AsterStatus gpu_render(AsterGraphics *g, AsterColor clear, bool clear_target)
{
    GpuCtxState *st = (GpuCtxState *)g->backend_data;
    if (!st) return ASTER_INVALID;
    AsterStatus err = gpu_ensure_device(g);
    if (err != ASTER_OK) return err;

    AsterGpuDevice *dev = &g->domain->gpu_device;
    bool direct_surface = (!g->target.pixels && g->domain->gpu_surface != NULL);
    uint32_t w = g->target.width ? g->target.width : g->domain->gpu_surface_w;
    uint32_t h = g->target.height ? g->target.height : g->domain->gpu_surface_h;
    if (!w || !h) return ASTER_INVALID;

    AsterGpuRenderTarget *target_rt = NULL;
    AsterGpuTexture *target_tex = NULL;
    bool target_rt_valid = false;

    if (direct_surface) {
        if (!st->surface_rt || st->surface_w != w || st->surface_h != h ||
            st->surface_cookie != g->domain->gpu_surface) {
            if (st->surface_rt && dev->destroy_render_target) {
                dev->destroy_render_target(dev->context, st->surface_rt);
                st->surface_rt = NULL; st->surface_tex = NULL;
            }
            st->surface_rt_valid = false;
            err = dev->create_render_target(dev->context, w, h, &st->surface_rt, &st->surface_tex);
            if (err != ASTER_OK) return err;
            st->surface_w = w; st->surface_h = h;
            st->surface_cookie = g->domain->gpu_surface;
        }
        target_rt = st->surface_rt;
        target_tex = st->surface_tex;
        target_rt_valid = st->surface_rt_valid;
    } else {
        if (!st->primary_rt || st->rt_w != w || st->rt_h != h) {
            if (st->primary_rt && dev->destroy_render_target) {
                dev->destroy_render_target(dev->context, st->primary_rt);
                st->primary_rt = NULL; st->primary_tex = NULL;
            }
            st->primary_rt_valid = false;
            err = dev->create_render_target(dev->context, w, h, &st->primary_rt, &st->primary_tex);
            if (err != ASTER_OK) return err;
            st->rt_w = w; st->rt_h = h;
        }
        target_rt = st->primary_rt;
        target_tex = st->primary_tex;
        target_rt_valid = st->primary_rt_valid;
    }

    bool has_region = (g->region.width > 0u && g->region.height > 0u);
    AsterPixelRect dirty = { 0u, 0u, w, h };
    if (has_region) {
        uint32_t dx = g->region.x < w ? g->region.x : w;
        uint32_t dy = g->region.y < h ? g->region.y : h;
        uint32_t dw = (g->region.width <= w - dx) ? g->region.width : (w - dx);
        uint32_t dh = (g->region.height <= h - dy) ? g->region.height : (h - dy);
        if (dw == 0u || dh == 0u) return ASTER_OK;
        dirty = (AsterPixelRect){ dx, dy, dw, dh };
    }
    bool is_partial = has_region && (dirty.x > 0u || dirty.y > 0u || dirty.width < w || dirty.height < h);
    /* Metal MTLLoadActionClear and Vulkan full-extent rp_clear wipe the entire render target
     * ignoring scissor. When target_rt already holds prior frame pixels and damage is partial,
     * load existing pixels and emit a scissored BLEND_SRC clear quad strictly over `dirty`. */
    bool use_partial_quad_clear = clear_target && is_partial && target_rt_valid;

    GpuSuspendedFrame suspended;
    err = gpu_suspend_active_frame(g->domain, &suspended);
    if (err != ASTER_OK) {
        (void)gpu_resume_active_frame(g->domain, &suspended);
        return err;
    }

    err = dev->begin_frame(dev->context);
    if (err != ASTER_OK) {
        (void)gpu_resume_active_frame(g->domain, &suspended);
        return err;
    }

    /* For render_over (!clear_target) with a CPU pixel target, upload existing pixels first.
     * In direct GPU surface mode (pixels == NULL), primary_rt already retains previous frame pixels! */
    if (!clear_target && g->target.pixels) {
        if (!st->upload_tex || st->upload_w != w || st->upload_h != h) {
            if (st->upload_tex && dev->destroy_texture) dev->destroy_texture(dev->context, st->upload_tex);
            err = dev->create_texture(dev->context, w, h, ASTER_GPU_FMT_BGRA8_PREMUL,
                                      g->target.pixels, g->target.stride_pixels * 4u, &st->upload_tex);
            st->upload_w = w; st->upload_h = h;
        } else {
            err = dev->update_texture(dev->context, st->upload_tex, 0u, 0u, w, h,
                                      g->target.pixels, g->target.stride_pixels * 4u);
        }
    }

    AsterGpuPassDesc pdesc = {
        .clear = clear_target && !use_partial_quad_clear,
        .clear_color = clear,
        .has_scissor = is_partial,
        .scissor = dirty
    };

    uint32_t max_tex = 16384u;
    if (dev->get_caps) {
        AsterGpuCaps caps;
        memset(&caps, 0, sizeof(caps));
        if (dev->get_caps(dev->context, &caps) == ASTER_OK && caps.max_texture_size >= 64u) {
            max_tex = caps.max_texture_size;
        }
    }

    GpuRenderCtx rc = {
        .g = g, .st = st, .dev = dev,
        .cur_rt = target_rt, .cur_tex = target_tex,
        .parent_tex = NULL,
        .vp_w = w, .vp_h = h,
        .max_tex = max_tex,
        .has_scissor = pdesc.has_scissor, .scissor = dirty,
        .pass_open = false,
        .error = ASTER_OK
    };
    st->batch.active = false;
    st->batch.vcount = 0u;
    st->batch.icount = 0u;

    if (err == ASTER_OK) err = gpu_open_pass(&rc, target_rt, &pdesc);
    g->domain->gpu_active_rc = &rc;

    if (err == ASTER_OK && use_partial_quad_clear) {
        AsterGpuUniforms uclr;
        init_uniforms(&uclr, w, h, 1.0f);
        uclr.params0[0] = 0.0f;
        uint32_t pcol = aster_gpu_pack_premul(clear, 1.0f);
        float x0 = (float)dirty.x, y0 = (float)dirty.y;
        float x1 = (float)(dirty.x + dirty.width), y1 = (float)(dirty.y + dirty.height);
        AsterGpuVertex cq[4] = {
            { x0, y0, 0.0f, 0.0f, pcol },
            { x1, y0, 0.0f, 0.0f, pcol },
            { x1, y1, 0.0f, 0.0f, pcol },
            { x0, y1, 0.0f, 0.0f, pcol },
        };
        err = emit_quad(&rc, ASTER_GPU_SHADER_PATH, ASTER_GPU_BLEND_SRC,
                        ASTER_GPU_FILTER_NEAREST, NULL, NULL, NULL, cq, &uclr);
    }

    if (err == ASTER_OK && !clear_target && g->target.pixels && st->upload_tex) {
        AsterGpuUniforms uu;
        init_uniforms(&uu, w, h, 1.0f);
        AsterGpuVertex q[4] = {
            { 0.0f,     0.0f,     0.0f, 0.0f, 0xFFFFFFFFu },
            { (float)w, 0.0f,     1.0f, 0.0f, 0xFFFFFFFFu },
            { (float)w, (float)h, 1.0f, 1.0f, 0xFFFFFFFFu },
            { 0.0f,     (float)h, 0.0f, 1.0f, 0xFFFFFFFFu },
        };
        err = emit_quad(&rc, ASTER_GPU_SHADER_TEXTURE, ASTER_GPU_BLEND_SRC,
                        ASTER_GPU_FILTER_NEAREST, st->upload_tex, NULL, NULL, q, &uu);
    }

    if (err == ASTER_OK) {
        err = render_node(&rc, g->root, ASTER_TRANSFORM_IDENTITY, 1.0f);
    }
    g->domain->gpu_active_rc = NULL;
    if (err == ASTER_OK) err = flush_batch(&rc);
    AsterStatus end_p = gpu_close_pass(&rc);
    AsterStatus end_f = dev->end_frame(dev->context);
    if (err == ASTER_OK) err = end_p;
    if (err == ASTER_OK) err = end_f;

    if (err == ASTER_OK) {
        if (direct_surface) st->surface_rt_valid = true;
        else st->primary_rt_valid = true;
    }

    /* Readback ONLY when caller supplied a CPU pixel buffer; direct GPU surfaces skip readback! */
    if (err == ASTER_OK && g->target.pixels && dev->readback) {
        err = dev->readback(dev->context, target_rt, dirty,
                            g->target.pixels + (size_t)dirty.y * g->target.stride_pixels + dirty.x,
                            g->target.stride_pixels);
    } else if (err == ASTER_OK && direct_surface && dev->present) {
        if (g->domain->acc2d_frame_depth > 0u) {
            /* Coalesce swapchain presentation across multi-cluster dirty regions within one frame. */
            g->domain->gpu_present_ctx = g;
            g->domain->gpu_present_pending = true;
        } else {
            AsterStatus pst = dev->present(dev->context, target_rt, g->domain->gpu_surface);
            /* Transient swapchain exhaustion during live window resize drops only the swapchain blit. */
            if (pst != ASTER_OK && pst != ASTER_BUSY) err = pst;
        }
    }
    AsterStatus res_err = gpu_resume_active_frame(g->domain, &suspended);
    if (err == ASTER_OK) err = res_err;
    return err;
}

static AsterStatus gpu_composite(AsterGraphics *g, const struct CanvasCompositeTile *tile)
{
    if (!g || !g->domain || !tile || !tile->dst.pixels || !tile->dst.width || !tile->dst.height) {
        return ASTER_INVALID;
    }
    AsterStatus err = gpu_ensure_device(g);
    if (err != ASTER_OK) return err;
    GpuCtxState *st = (GpuCtxState *)g->backend_data;
    if (!st) return ASTER_INVALID;

    AsterGpuDevice *dev = &g->domain->gpu_device;
    uint32_t w = tile->dst.width, h = tile->dst.height;
    uint32_t sw = tile->src.pixels ? tile->src.width : w;
    uint32_t sh = tile->src.pixels ? tile->src.height : h;
    if (sw != w || sh != h) return ASTER_INVALID;

    AsterGpuTexture *src_tex = NULL, *dst_tex = NULL, *mask_tex = NULL;
    AsterGpuRenderTarget *out_rt = NULL;
    AsterGpuTexture *out_tex = NULL;

    /* Upload src (or transparent 1x1 if src is NULL), dst, and optional mask */
    uint32_t zero_px = 0u;
    if (tile->src.pixels) {
        err = dev->create_texture(dev->context, w, h, ASTER_GPU_FMT_BGRA8_PREMUL,
                                  tile->src.pixels, tile->src.stride_pixels * 4u, &src_tex);
    } else {
        err = dev->create_texture(dev->context, 1u, 1u, ASTER_GPU_FMT_BGRA8_PREMUL,
                                  &zero_px, 4u, &src_tex);
    }
    if (err == ASTER_OK) {
        err = dev->create_texture(dev->context, w, h, ASTER_GPU_FMT_BGRA8_PREMUL,
                                  tile->dst.pixels, tile->dst.stride_pixels * 4u, &dst_tex);
    }
    if (err == ASTER_OK && tile->mask) {
        uint32_t mstride = tile->src.stride_pixels ? tile->src.stride_pixels * 4u : w * 4u;
        err = dev->create_texture(dev->context, w, h, ASTER_GPU_FMT_BGRA8_PREMUL,
                                  tile->mask, mstride, &mask_tex);
    }
    if (err == ASTER_OK) {
        err = dev->create_render_target(dev->context, w, h, &out_rt, &out_tex);
    }

    if (err == ASTER_OK) {
        AsterGpuUniforms u;
        init_uniforms(&u, w, h, 1.0f);
        u.params0[0] = 10.0f + (float)(int)tile->op; /* Canvas Porter-Duff / Blend op */
        bool has_clip = tile->clip.x > 0.0 || tile->clip.y > 0.0 ||
                        tile->clip.x + tile->clip.width < (double)w ||
                        tile->clip.y + tile->clip.height < (double)h;
        if (tile->mask) {
            u.params0[1] = 2.0f; /* Sample tex2.a as mask */
        } else if (has_clip) {
            u.params0[1] = 1.0f; /* Analytical fractional clip rect coverage */
            u.rect[0] = (float)tile->clip.x;
            u.rect[1] = (float)tile->clip.y;
            u.rect[2] = (float)tile->clip.width;
            u.rect[3] = (float)tile->clip.height;
        }
        AsterGpuVertex q[4] = {
            { 0.0f,     0.0f,     0.0f, 0.0f, 0xFFFFFFFFu },
            { (float)w, 0.0f,     1.0f, 0.0f, 0xFFFFFFFFu },
            { (float)w, (float)h, 1.0f, 1.0f, 0xFFFFFFFFu },
            { 0.0f,     (float)h, 0.0f, 1.0f, 0xFFFFFFFFu },
        };
        static const uint16_t qidx[6] = { 0, 1, 2, 0, 2, 3 };
        AsterGpuPassDesc pd = { .clear = false, .has_scissor = false };
        AsterGpuDrawCmd dc;
        memset(&dc, 0, sizeof(dc));
        dc.shader = ASTER_GPU_SHADER_BLEND;
        dc.blend = ASTER_GPU_BLEND_SRC;
        dc.filter = ASTER_GPU_FILTER_NEAREST;
        dc.wrap = ASTER_GPU_WRAP_CLAMP;
        dc.textures[0] = src_tex;
        dc.textures[1] = dst_tex;
        dc.textures[2] = mask_tex;
        dc.vertices = q;
        dc.vertex_count = 4u;
        dc.indices = qidx;
        dc.index_count = 6u;
        dc.uniforms = &u;

        GpuSuspendedFrame suspended;
        err = gpu_suspend_active_frame(g->domain, &suspended);
        bool frame_open = false;
        bool pass_open = false;
        if (err == ASTER_OK) {
            err = dev->begin_frame(dev->context);
            if (err == ASTER_OK) frame_open = true;
        }
        if (err == ASTER_OK) {
            err = dev->begin_pass(dev->context, out_rt, &pd);
            if (err == ASTER_OK) pass_open = true;
        }
        if (err == ASTER_OK) err = dev->draw_mesh(dev->context, &dc);
        if (pass_open) {
            AsterStatus ep = dev->end_pass(dev->context);
            if (err == ASTER_OK) err = ep;
        }
        if (frame_open) {
            AsterStatus ef = dev->end_frame(dev->context);
            if (err == ASTER_OK) err = ef;
        }
        if (err == ASTER_OK && dev->readback) {
            err = dev->readback(dev->context, out_rt, (AsterPixelRect){0u, 0u, w, h},
                                tile->dst.pixels, tile->dst.stride_pixels);
        }
        AsterStatus res_err = gpu_resume_active_frame(g->domain, &suspended);
        if (err == ASTER_OK) err = res_err;
        /* Canvas2D opaque backing rule: force destination alpha to 255 if requested */
        if (err == ASTER_OK && tile->opaque) {
            for (uint32_t row = 0u; row < h; ++row) {
                uint32_t *p = tile->dst.pixels + (size_t)row * tile->dst.stride_pixels;
                for (uint32_t col = 0u; col < w; ++col) p[col] |= 0xFF000000u;
            }
        }
    }

    if (out_rt && dev->destroy_render_target) dev->destroy_render_target(dev->context, out_rt);
    if (mask_tex && dev->destroy_texture) dev->destroy_texture(dev->context, mask_tex);
    if (dst_tex && dev->destroy_texture) dev->destroy_texture(dev->context, dst_tex);
    if (src_tex && dev->destroy_texture) dev->destroy_texture(dev->context, src_tex);
    return err;
}

const AsterGraphicsBackend aster_gpu_backend = {
    .create = gpu_create,
    .render = gpu_render,
    .reset = gpu_reset,
    .destroy = gpu_destroy,
    .composite = gpu_composite
};
