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

void aster_gpu_detach_domain(AsterGraphicsDomain *domain)
{
    if (!domain || !domain->gpu_attached) return;
    if (domain->gpu_owned) {
        aster_gpu_device_destroy(&domain->gpu_device);
    } else {
        memset(&domain->gpu_device, 0, sizeof(domain->gpu_device));
    }
    domain->gpu_attached = false;
    domain->gpu_owned = false;
}

void aster_gpu_release_image(AsterGraphics *g, AsterImage *img)
{
    if (!g || !g->domain || !img || !img->gpu_texture) return;
    if (g->domain->gpu_attached && g->domain->gpu_device.destroy_texture) {
        g->domain->gpu_device.destroy_texture(g->domain->gpu_device.context, img->gpu_texture);
    }
    img->gpu_texture = NULL;
    img->gpu_texture_revision = 0u;
}

/* =========================================================================
 * Per-Context GPU Render State & Offscreen Render Target Pool
 * ========================================================================= */

enum { GPU_MAX_POOL_RTS = 4u };

typedef struct {
    AsterGpuRenderTarget *rt;
    AsterGpuTexture      *tex;
    uint32_t              w, h;
    bool                  in_use;
} GpuPoolSlot;

typedef struct {
    AsterGpuRenderTarget *primary_rt;
    AsterGpuTexture      *primary_tex;
    uint32_t              rt_w, rt_h;
    GpuPoolSlot           pool[GPU_MAX_POOL_RTS];
    AsterGpuMeshBuilder   mesh;
    AsterGpuTexture      *upload_tex;
    uint32_t              upload_w, upload_h;
} GpuCtxState;

typedef struct {
    AsterGraphics        *g;
    GpuCtxState          *st;
    AsterGpuDevice       *dev;
    AsterGpuRenderTarget *cur_rt;
    AsterGpuTexture      *cur_tex;
    uint32_t              vp_w, vp_h;
    bool                  has_scissor;
    AsterPixelRect        scissor;
    bool                  has_round_clip;
    float                 rc_rect[4];
    float                 rc_radii[4];
    AsterStatus           error;
} GpuRenderCtx;

static void gpu_release_rts(AsterGraphics *g, GpuCtxState *st)
{
    if (!g || !g->domain || !st) return;
    AsterGpuDevice *dev = g->domain->gpu_attached ? &g->domain->gpu_device : NULL;
    if (dev && dev->destroy_render_target) {
        if (st->primary_rt) dev->destroy_render_target(dev->context, st->primary_rt);
        for (size_t i = 0u; i < GPU_MAX_POOL_RTS; ++i) {
            if (st->pool[i].rt) dev->destroy_render_target(dev->context, st->pool[i].rt);
        }
    }
    if (dev && dev->destroy_texture && st->upload_tex) {
        dev->destroy_texture(dev->context, st->upload_tex);
    }
    st->primary_rt = NULL;
    st->primary_tex = NULL;
    st->rt_w = st->rt_h = 0u;
    memset(st->pool, 0, sizeof(st->pool));
    st->upload_tex = NULL;
    st->upload_w = st->upload_h = 0u;
}

static AsterStatus gpu_ensure_device(AsterGraphics *g)
{
    if (g->domain->gpu_attached) return ASTER_OK;
    AsterGpuConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.width = g->target.width ? g->target.width : 64u;
    cfg.height = g->target.height ? g->target.height : 64u;
    AsterStatus st = aster_gpu_device_create(ASTER_GPU_AUTO, &cfg, &g->domain->gpu_device);
    if (st == ASTER_OK) {
        g->domain->gpu_attached = true;
        g->domain->gpu_owned = true;
    }
    return st;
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
        float a = (float)c.a / 255.0f;
        u->color0[0] = ((float)c.r / 255.0f) * a;
        u->color0[1] = ((float)c.g / 255.0f) * a;
        u->color0[2] = ((float)c.b / 255.0f) * a;
        u->color0[3] = a;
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
    AsterGpuDrawCmd cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.shader = shader;
    cmd.blend = blend;
    cmd.filter = filter;
    cmd.wrap = ASTER_GPU_WRAP_CLAMP;
    cmd.has_scissor = rc->has_scissor;
    cmd.scissor = rc->scissor;
    cmd.textures[0] = t0;
    cmd.textures[1] = t1;
    cmd.textures[2] = t2;
    cmd.vertices = verts;
    cmd.vertex_count = 4u;
    cmd.indices = qidx;
    cmd.index_count = 6u;
    cmd.uniforms = u;
    return rc->dev->draw_mesh(rc->dev->context, &cmd);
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

static AsterStatus render_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform parent_xf, float parent_op);

static AsterStatus draw_path_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->path || !n->path->count) return ASTER_OK;
    AsterGpuBlendOp blend = map_blend_mode(n->blend_mode);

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
            AsterGpuDrawCmd cmd;
            memset(&cmd, 0, sizeof(cmd));
            cmd.shader = ASTER_GPU_SHADER_PATH;
            cmd.blend = blend;
            cmd.has_scissor = rc->has_scissor;
            cmd.scissor = rc->scissor;
            cmd.vertices = rc->st->mesh.verts;
            cmd.vertex_count = rc->st->mesh.vert_count;
            cmd.indices = rc->st->mesh.indices;
            cmd.index_count = rc->st->mesh.index_count;
            cmd.uniforms = &u;
            st = rc->dev->draw_mesh(rc->dev->context, &cmd);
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
            AsterGpuDrawCmd cmd;
            memset(&cmd, 0, sizeof(cmd));
            cmd.shader = ASTER_GPU_SHADER_PATH;
            cmd.blend = blend;
            cmd.has_scissor = rc->has_scissor;
            cmd.scissor = rc->scissor;
            cmd.vertices = rc->st->mesh.verts;
            cmd.vertex_count = rc->st->mesh.vert_count;
            cmd.indices = rc->st->mesh.indices;
            cmd.index_count = rc->st->mesh.index_count;
            cmd.uniforms = &u;
            st = rc->dev->draw_mesh(rc->dev->context, &cmd);
            if (st != ASTER_OK) return st;
        }
    }
    return ASTER_OK;
}

static AsterStatus draw_image_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->image) return ASTER_OK;
    AsterGpuTexture *tex = NULL;
    AsterStatus st = ensure_image_texture(rc, n->image, &tex);
    if (st != ASTER_OK) return st;

    float w = (float)n->image->width;
    float h = (float)n->image->height;
    float cx[4] = { 0.0f, w, w, 0.0f };
    float cy[4] = { 0.0f, 0.0f, h, h };
    float u0[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
    float v0[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

    AsterGpuVertex verts[4];
    for (int i = 0; i < 4; ++i) {
        float lx = cx[i], ly = cy[i];
        if (n->persp) {
            const double *H = n->persp->h;
            double pw = H[6] * lx + H[7] * ly + H[8];
            if (fabs(pw) > 1e-9) {
                double px = (H[0] * lx + H[1] * ly + H[2]) / pw;
                double py = (H[3] * lx + H[4] * ly + H[5]) / pw;
                lx = (float)px; ly = (float)py;
            }
        }
        float dx = xf.a * lx + xf.c * ly + xf.e;
        float dy = xf.b * lx + xf.d * ly + xf.f;
        verts[i] = (AsterGpuVertex){ dx, dy, u0[i], v0[i], 0xFFFFFFFFu };
    }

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
    return emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, map_blend_mode(n->blend_mode),
                     flt, tex, NULL, NULL, verts, &u);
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
    st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, map_blend_mode(n->blend_mode),
                   ASTER_GPU_FILTER_LINEAR, tex, NULL, NULL, verts, &u);
    rc->dev->destroy_texture(rc->dev->context, tex);
    return st;
}

static AsterStatus draw_backdrop_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform xf, float eff_op)
{
    if (!n->backdrop || !rc->cur_tex) return ASTER_OK;
    const AsterBackdropPayload *bp = n->backdrop;
    double sigma = 0.0;
    float cmat[20] = { 1,0,0,0,0, 0,1,0,0,0, 0,0,1,0,0, 0,0,0,1,0 };
    bool has_cmat = false;
    for (size_t i = 0u; i < bp->op_count; ++i) {
        if (bp->ops[i].kind == ASTER_FILTER_BLUR && bp->ops[i].amount > sigma) {
            sigma = bp->ops[i].amount * (bp->filter_scale > 0.0 ? bp->filter_scale : 1.0);
        } else if (bp->ops[i].kind != ASTER_FILTER_BLUR && bp->ops[i].kind != ASTER_FILTER_DROP_SHADOW) {
            has_cmat = true;
            if (bp->ops[i].kind == ASTER_FILTER_BRIGHTNESS) {
                float s = (float)bp->ops[i].amount;
                cmat[0] *= s; cmat[6] *= s; cmat[12] *= s;
            } else if (bp->ops[i].kind == ASTER_FILTER_SATURATE) {
                float s = (float)bp->ops[i].amount;
                float r = 0.2126f * (1.0f - s), gv = 0.7152f * (1.0f - s), b = 0.0722f * (1.0f - s);
                cmat[0] = r + s; cmat[1] = gv;    cmat[2] = b;
                cmat[5] = r;     cmat[6] = gv + s; cmat[7] = b;
                cmat[10] = r;    cmat[11] = gv;   cmat[12] = b + s;
            }
        }
    }

    float bx0 = xf.a * (float)bp->bounds.x + xf.e;
    float by0 = xf.d * (float)bp->bounds.y + xf.f;
    float bw  = xf.a * (float)bp->bounds.width;
    float bh  = xf.d * (float)bp->bounds.height;
    if (bw <= 0.5f || bh <= 0.5f) return ASTER_OK;

    GpuPoolSlot *ping = NULL, *pong = NULL;
    AsterStatus st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &ping);
    if (st != ASTER_OK) return st;
    st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &pong);
    if (st != ASTER_OK) { gpu_release_pool_rt(ping); return st; }

    /* End current pass so rc->cur_tex can be sampled as source */
    st = rc->dev->end_pass(rc->dev->context);
    AsterGpuPassDesc load_pass = { .clear = false, .has_scissor = false };
    AsterGpuVertex full_q[4] = {
        { 0.0f,            0.0f,            0.0f, 0.0f, 0xFFFFFFFFu },
        { (float)rc->vp_w, 0.0f,            1.0f, 0.0f, 0xFFFFFFFFu },
        { (float)rc->vp_w, (float)rc->vp_h, 1.0f, 1.0f, 0xFFFFFFFFu },
        { 0.0f,            (float)rc->vp_h, 0.0f, 1.0f, 0xFFFFFFFFu },
    };

    if (st == ASTER_OK && sigma > 0.25) {
        float taps = fminf(16.0f, ceilf((float)sigma * 2.5f));
        if (taps < 1.0f) taps = 1.0f;
        /* Pass 1: Horizontal Gaussian Blur -> ping */
        AsterGpuUniforms uh;
        init_uniforms(&uh, rc->vp_w, rc->vp_h, 1.0f);
        uh.params1[0] = 1.0f / (float)rc->vp_w; uh.params1[1] = 0.0f;
        uh.params1[2] = (float)sigma;           uh.params1[3] = taps;
        st = rc->dev->begin_pass(rc->dev->context, ping->rt, &load_pass);
        if (st == ASTER_OK) st = emit_quad(rc, ASTER_GPU_SHADER_BLUR, ASTER_GPU_BLEND_SRC,
                                           ASTER_GPU_FILTER_LINEAR, rc->cur_tex, NULL, NULL, full_q, &uh);
        if (st == ASTER_OK) st = rc->dev->end_pass(rc->dev->context);

        /* Pass 2: Vertical Gaussian Blur -> pong */
        AsterGpuUniforms uv;
        init_uniforms(&uv, rc->vp_w, rc->vp_h, 1.0f);
        uv.params1[0] = 0.0f;         uv.params1[1] = 1.0f / (float)rc->vp_h;
        uv.params1[2] = (float)sigma; uv.params1[3] = taps;
        if (st == ASTER_OK) st = rc->dev->begin_pass(rc->dev->context, pong->rt, &load_pass);
        if (st == ASTER_OK) st = emit_quad(rc, ASTER_GPU_SHADER_BLUR, ASTER_GPU_BLEND_SRC,
                                           ASTER_GPU_FILTER_LINEAR, ping->tex, NULL, NULL, full_q, &uv);
        if (st == ASTER_OK) st = rc->dev->end_pass(rc->dev->context);
    } else if (st == ASTER_OK) {
        AsterGpuUniforms uc;
        init_uniforms(&uc, rc->vp_w, rc->vp_h, 1.0f);
        st = rc->dev->begin_pass(rc->dev->context, pong->rt, &load_pass);
        if (st == ASTER_OK) st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, ASTER_GPU_BLEND_SRC,
                                           ASTER_GPU_FILTER_LINEAR, rc->cur_tex, NULL, NULL, full_q, &uc);
        if (st == ASTER_OK) st = rc->dev->end_pass(rc->dev->context);
    }

    /* Resume target pass and composite filtered backdrop clipped to node rect/rounded clip */
    if (st == ASTER_OK) {
        AsterGpuPassDesc resume = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
        st = rc->dev->begin_pass(rc->dev->context, rc->cur_rt, &resume);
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
        }
        float inv_w = 1.0f / (float)rc->vp_w, inv_h = 1.0f / (float)rc->vp_h;
        AsterGpuVertex q[4] = {
            { bx0,      by0,      bx0 * inv_w,        by0 * inv_h,        0xFFFFFFFFu },
            { bx0 + bw, by0,      (bx0 + bw) * inv_w, by0 * inv_h,        0xFFFFFFFFu },
            { bx0 + bw, by0 + bh, (bx0 + bw) * inv_w, (by0 + bh) * inv_h, 0xFFFFFFFFu },
            { bx0,      by0 + bh, bx0 * inv_w,        (by0 + bh) * inv_h, 0xFFFFFFFFu },
        };
        st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, ASTER_GPU_BLEND_SRC_OVER,
                       ASTER_GPU_FILTER_LINEAR, pong->tex, NULL, NULL, q, &u);
    }

    gpu_release_pool_rt(pong);
    gpu_release_pool_rt(ping);
    return st;
}

static AsterStatus render_node(GpuRenderCtx *rc, AsterDrawNode *n, AsterTransform parent_xf, float parent_op)
{
    if (!n || n->opacity == 0u) return ASTER_OK;
    AsterTransform xf = xform_mul(parent_xf, n->transform);
    float node_op = (float)n->opacity / 255.0f;
    float eff_op = parent_op * node_op;

    bool saved_scissor = rc->has_scissor;
    AsterPixelRect saved_sc_rect = rc->scissor;
    bool saved_rc = rc->has_round_clip;
    float saved_rc_rect[4], saved_rc_radii[4];
    memcpy(saved_rc_rect, rc->rc_rect, sizeof(saved_rc_rect));
    memcpy(saved_rc_radii, rc->rc_radii, sizeof(saved_rc_radii));

    /* Clip handling: axis-aligned rect -> hardware scissor; rounded rect -> analytical SDF clip */
    AsterPath *clip_path = n->clip;
    AsterTransform clip_xf = xf;
    if (!clip_path && n->clip_region) {
        AsterFillRule cr = ASTER_FILL_NONZERO;
        AsterTransform ct = ASTER_TRANSFORM_IDENTITY;
        if (aster_clip_simple(n->clip_region, &clip_path, &cr, &ct)) {
            clip_xf = xform_mul(xf, ct);
        }
    }
    if (clip_path && xform_is_axis_aligned(clip_xf)) {
        AsterGpuFastShape cfs;
        if (aster_gpu_detect_fast_shape(clip_path, &cfs)) {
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
                rc->has_round_clip = true;
                rc->rc_rect[0] = cx0; rc->rc_rect[1] = cy0; rc->rc_rect[2] = cw; rc->rc_rect[3] = ch;
                for (int i = 0; i < 4; ++i) rc->rc_radii[i] = cfs.r[i] * rscale;
            }
        }
    }

    AsterStatus st = ASTER_OK;
    if (n->kind == ASTER_NODE_GROUP) {
        bool has_mask = (n->first && n->first->mask_source);
        bool needs_offscreen = has_mask || (n->opacity < 255u && n->first && n->first->next) ||
                               (n->persp != NULL);
        if (needs_offscreen) {
            GpuPoolSlot *slot = NULL;
            st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &slot);
            if (st == ASTER_OK) {
                GpuPoolSlot *mask_slot = NULL;
                if (has_mask) st = gpu_acquire_pool_rt(rc, rc->vp_w, rc->vp_h, &mask_slot);
                if (st == ASTER_OK) st = rc->dev->end_pass(rc->dev->context);

                AsterGpuRenderTarget *prev_rt = rc->cur_rt;
                AsterGpuTexture *prev_tex = rc->cur_tex;
                AsterGpuPassDesc clr = { .clear = true, .clear_color = {0, 0, 0, 0},
                                         .has_scissor = rc->has_scissor, .scissor = rc->scissor };

                if (st == ASTER_OK && has_mask && mask_slot) {
                    rc->cur_rt = mask_slot->rt; rc->cur_tex = mask_slot->tex;
                    st = rc->dev->begin_pass(rc->dev->context, mask_slot->rt, &clr);
                    if (st == ASTER_OK) st = render_node(rc, n->first, xf, 1.0f);
                    if (st == ASTER_OK) st = rc->dev->end_pass(rc->dev->context);
                }
                if (st == ASTER_OK) {
                    rc->cur_rt = slot->rt; rc->cur_tex = slot->tex;
                    st = rc->dev->begin_pass(rc->dev->context, slot->rt, &clr);
                    AsterDrawNode *child = has_mask ? n->first->next : n->first;
                    for (; child && st == ASTER_OK; child = child->next) {
                        st = render_node(rc, child, n->persp ? ASTER_TRANSFORM_IDENTITY : xf, 1.0f);
                    }
                    if (st == ASTER_OK) st = rc->dev->end_pass(rc->dev->context);
                }

                rc->cur_rt = prev_rt; rc->cur_tex = prev_tex;
                if (st == ASTER_OK) {
                    AsterGpuPassDesc resume = { .clear = false, .has_scissor = rc->has_scissor, .scissor = rc->scissor };
                    st = rc->dev->begin_pass(rc->dev->context, prev_rt, &resume);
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
                    if (has_mask && mask_slot) {
                        u.params0[0] = 0.0f; /* coverage mask mode */
                        st = emit_quad(rc, ASTER_GPU_SHADER_BLEND, map_blend_mode(n->blend_mode),
                                       ASTER_GPU_FILTER_LINEAR, slot->tex, mask_slot->tex, NULL, q, &u);
                    } else {
                        if (rc->has_round_clip) {
                            u.params0[1] = 1.0f;
                            memcpy(u.rect, rc->rc_rect, sizeof(u.rect));
                            memcpy(u.radii, rc->rc_radii, sizeof(u.radii));
                        }
                        st = emit_quad(rc, ASTER_GPU_SHADER_TEXTURE, map_blend_mode(n->blend_mode),
                                       ASTER_GPU_FILTER_LINEAR, slot->tex, NULL, NULL, q, &u);
                    }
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
    }

    rc->has_scissor = saved_scissor;
    rc->scissor = saved_sc_rect;
    rc->has_round_clip = saved_rc;
    memcpy(rc->rc_rect, saved_rc_rect, sizeof(rc->rc_rect));
    memcpy(rc->rc_radii, saved_rc_radii, sizeof(rc->rc_radii));
    return st;
}

/* =========================================================================
 * AsterGraphicsBackend Ops (create / render / reset / destroy / composite)
 * ========================================================================= */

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
    gpu_release_rts(g, st);
    aster_gpu_mesh_reset(&st->mesh);
    g->target_changed = true;
}

static void gpu_destroy(AsterGraphics *g)
{
    GpuCtxState *st = (GpuCtxState *)g->backend_data;
    if (!st) return;
    for (AsterImage *i = g->images; i; i = i->next) {
        if (i->gpu_texture) aster_gpu_release_image(g, i);
    }
    gpu_release_rts(g, st);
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
    uint32_t w = g->target.width, h = g->target.height;
    if (!st->primary_rt || st->rt_w != w || st->rt_h != h) {
        if (st->primary_rt && dev->destroy_render_target) {
            dev->destroy_render_target(dev->context, st->primary_rt);
            st->primary_rt = NULL; st->primary_tex = NULL;
        }
        err = dev->create_render_target(dev->context, w, h, &st->primary_rt, &st->primary_tex);
        if (err != ASTER_OK) return err;
        st->rt_w = w; st->rt_h = h;
    }

    AsterPixelRect dirty = (g->region.width && g->region.height)
        ? g->region : (AsterPixelRect){ 0u, 0u, w, h };

    err = dev->begin_frame(dev->context);
    if (err != ASTER_OK) return err;

    /* For render_over (!clear_target) or partial region, upload existing CPU target pixels first */
    if (!clear_target) {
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
        .clear = clear_target,
        .clear_color = clear,
        .has_scissor = (g->region.width && g->region.height),
        .scissor = dirty
    };
    if (err == ASTER_OK) err = dev->begin_pass(dev->context, st->primary_rt, &pdesc);

    GpuRenderCtx rc = {
        .g = g, .st = st, .dev = dev,
        .cur_rt = st->primary_rt, .cur_tex = st->primary_tex,
        .vp_w = w, .vp_h = h,
        .has_scissor = pdesc.has_scissor, .scissor = dirty,
        .error = ASTER_OK
    };

    if (err == ASTER_OK && !clear_target && st->upload_tex) {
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
    AsterStatus end_p = dev->end_pass(dev->context);
    AsterStatus end_f = dev->end_frame(dev->context);
    if (err == ASTER_OK) err = end_p;
    if (err == ASTER_OK) err = end_f;

    if (err == ASTER_OK && g->target.pixels && dev->readback) {
        err = dev->readback(dev->context, st->primary_rt, dirty,
                            g->target.pixels + (size_t)dirty.y * g->target.stride_pixels + dirty.x,
                            g->target.stride_pixels);
    }
    return err;
}

static AsterStatus gpu_composite(AsterGraphics *g, const struct CanvasCompositeTile *tile)
{
#if ASTER_BACKEND_CAIRO || ASTER_BACKEND_THORVG
    return aster_pixels_composite(g, tile);
#else
    (void)g;
    (void)tile;
    return ASTER_UNSUPPORTED;
#endif
}

const AsterGraphicsBackend aster_gpu_backend = {
    .create = gpu_create,
    .render = gpu_render,
    .reset = gpu_reset,
    .destroy = gpu_destroy,
    .composite = gpu_composite
};
