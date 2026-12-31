/* Aster | Canvas 3D Runtime, Shared X3dDevice & Page Compositor Bridge | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "web3d_internal.h"
#include "../dom/canvas.h"
#include "../image/bitmap_internal.h"
#include <string.h>

/* =========================================================================
 * Public 3D Capability Queries & Budgeted xuper3d Allocator / Shared Device
 * ========================================================================= */

uint32_t aster_3d_compiled_caps(void)
{
    uint32_t caps = 0u;
#if ASTER_WEBGL_ENABLE
    caps |= ASTER_3D_CAP_WEBGL1 | ASTER_3D_CAP_WEBGL2;
#endif
#if ASTER_WEBGPU_ENABLE
    caps |= ASTER_3D_CAP_WEBGPU;
#endif
#if ASTER_CSS3D_ENABLE
    caps |= ASTER_3D_CAP_CSS3D;
#endif
    return caps;
}

#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
static void *x3d_aster_alloc(void *user_data, size_t bytes)
{
    Aster *owner = (Aster *)user_data;
    if (!owner) return NULL;
    return aster_allocate(owner, bytes ? bytes : 1u);
}

static void *x3d_aster_realloc(void *user_data, void *ptr, size_t old_bytes, size_t new_bytes)
{
    (void)old_bytes;
    Aster *owner = (Aster *)user_data;
    if (!owner) return NULL;
    if (new_bytes == 0u) {
        if (ptr) aster_free(owner, ptr);
        return NULL;
    }
    if (!ptr) return aster_allocate(owner, new_bytes);
    return aster_reallocate(owner, ptr, new_bytes);
}

static void x3d_aster_free(void *user_data, void *ptr, size_t bytes)
{
    (void)bytes;
    Aster *owner = (Aster *)user_data;
    if (owner && ptr) aster_free(owner, ptr);
}

X3dAllocator aster_x3d_allocator(Aster *owner)
{
    X3dAllocator a;
    a.user_data  = owner;
    a.alloc      = x3d_aster_alloc;
    a.realloc_fn = x3d_aster_realloc;
    a.free_fn    = x3d_aster_free;
    return a;
}

static void aster_web3d_close_device(Aster *owner)
{
    if (!owner || !owner->web3d_device) return;
    X3dDevice *dev = (X3dDevice *)owner->web3d_device;
    owner->web3d_device = NULL;
    x3d_device_destroy(dev);
}

X3dDevice *aster_web3d_shared_device(Aster *owner)
{
    if (!owner || owner->closed) return NULL;
    if (owner->web3d_device) return (X3dDevice *)owner->web3d_device;

    X3dDeviceConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.preferred_backend = X3D_BACKEND_AUTO;
    cfg.allocator         = aster_x3d_allocator(owner);
    cfg.enable_validation = false;

    X3dDevice *dev = NULL;
    if (x3d_device_create(&cfg, &dev) != X3D_OK || !dev) return NULL;

    owner->web3d_device = dev;
    owner->web3d_close  = aster_web3d_close_device;
    return dev;
}
#endif

bool aster_3d_hardware_available(Aster *instance)
{
#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
    if (!instance || instance->closed) return false;
    return aster_web3d_shared_device(instance) != NULL;
#else
    (void)instance;
    return false;
#endif
}

/* =========================================================================
 * CanvasMux: Exclusive 2D / WebGL1 / WebGL2 / WebGPU Attachment & Lifecycle
 * ========================================================================= */

static void drop_cached_snapshot(DomCanvas3D *c3d)
{
    if (!c3d) return;
    if (c3d->cached_snapshot) {
        aster_bitmap_release(c3d->cached_snapshot);
        c3d->cached_snapshot = NULL;
    }
    c3d->snapshot_dirty = true;
}

#if ASTER_WEBGL_ENABLE
AsterStatus dom_canvas_3d_attach_webgl(AsterNode *canvas_node, bool is_webgl2,
                                       const X3dGlConfig *cfg, DomCanvas3D **out)
{
    if (out) *out = NULL;
    if (!canvas_node || !dom_is(canvas_node, "canvas") || !canvas_node->document || !out) {
        return ASTER_INVALID;
    }
    if (canvas_node->canvas != NULL) return ASTER_INVALID;

    DomCanvas3DMode want_mode = is_webgl2 ? DOM_CANVAS_3D_WEBGL2 : DOM_CANVAS_3D_WEBGL1;
    if (canvas_node->canvas_3d != NULL) {
        if (canvas_node->canvas_3d->mode == want_mode) {
            *out = canvas_node->canvas_3d;
            return ASTER_OK;
        }
        return ASTER_INVALID;
    }

    Aster *owner = canvas_node->document->owner;
    if (!owner || owner->closed) return ASTER_CLOSED;

    uint32_t cw = dom_canvas_dimension(canvas_node, false);
    uint32_t ch = dom_canvas_dimension(canvas_node, true);
    X3dGlConfig eff;
    if (cfg) {
        eff = *cfg;
    } else {
        x3d_gl_config_init(&eff, is_webgl2, cw, ch);
    }
    eff.is_webgl2 = is_webgl2;
    if (!cfg || (eff.width == 0u && cw > 0u))  eff.width  = cw;
    if (!cfg || (eff.height == 0u && ch > 0u)) eff.height = ch;
    if (!eff.allocator.alloc) eff.allocator = aster_x3d_allocator(owner);
    if (!eff.shared_device)   eff.shared_device = aster_web3d_shared_device(owner);
    if (!eff.shared_device)   return ASTER_UNSUPPORTED;

    DomCanvas3D *c3d = (DomCanvas3D *)aster_allocate(owner, sizeof(*c3d));
    if (!c3d) return ASTER_NOMEM;
    memset(c3d, 0, sizeof(*c3d));

    X3dGlContext *gl = NULL;
    X3dStatus xst = x3d_gl_context_create(&eff, &gl);
    if (xst != X3D_OK || !gl) {
        aster_free(owner, c3d);
        if (xst == X3D_ERR_NOMEM)       return ASTER_NOMEM;
        if (xst == X3D_ERR_UNSUPPORTED) return ASTER_UNSUPPORTED;
        return ASTER_IO;
    }

    c3d->node           = canvas_node;
    c3d->mode           = want_mode;
    c3d->revision       = 1u;
    c3d->gl             = gl;
    c3d->cached_snapshot = NULL;
    c3d->snapshot_dirty = true;
    canvas_node->canvas_3d = c3d;
    dom_canvas_changed(canvas_node);
    *out = c3d;
    return ASTER_OK;
}
#endif

#if ASTER_WEBGPU_ENABLE
AsterStatus dom_canvas_3d_attach_webgpu(AsterNode *canvas_node,
                                        struct AsterWebGpuCanvas *wgpu,
                                        const AsterWebGpuCanvasOps *ops,
                                        DomCanvas3D **out)
{
    if (out) *out = NULL;
    if (!canvas_node || !dom_is(canvas_node, "canvas") || !canvas_node->document || !wgpu || !ops || !out) {
        return ASTER_INVALID;
    }
    if (canvas_node->canvas != NULL) return ASTER_INVALID;
    if (canvas_node->canvas_3d != NULL) {
        if (canvas_node->canvas_3d->mode == DOM_CANVAS_3D_WEBGPU) {
            *out = canvas_node->canvas_3d;
            return ASTER_OK;
        }
        return ASTER_INVALID;
    }

    Aster *owner = canvas_node->document->owner;
    if (!owner || owner->closed) return ASTER_CLOSED;

    DomCanvas3D *c3d = (DomCanvas3D *)aster_allocate(owner, sizeof(*c3d));
    if (!c3d) return ASTER_NOMEM;
    memset(c3d, 0, sizeof(*c3d));

    c3d->node            = canvas_node;
    c3d->mode            = DOM_CANVAS_3D_WEBGPU;
    c3d->revision        = 1u;
    c3d->wgpu            = wgpu;
    c3d->wgpu_ops        = ops;
    c3d->cached_snapshot = NULL;
    c3d->snapshot_dirty  = true;
    canvas_node->canvas_3d = c3d;
    dom_canvas_changed(canvas_node);
    *out = c3d;
    return ASTER_OK;
}
#endif

void dom_canvas_3d_mark_dirty(AsterNode *canvas_node)
{
    if (!canvas_node) return;
#if ASTER_ENABLE_3D
    DomCanvas3D *c3d = canvas_node->canvas_3d;
    if (c3d) {
        drop_cached_snapshot(c3d);
        c3d->composited_since_draw = false;
        ++c3d->revision;
    }
#endif
    dom_canvas_changed(canvas_node);
}

void dom_canvas_3d_on_resize(AsterNode *canvas_node, uint32_t w, uint32_t h)
{
    if (!canvas_node) return;
#if ASTER_ENABLE_3D
    DomCanvas3D *c3d = canvas_node->canvas_3d;
    if (!c3d) return;
    drop_cached_snapshot(c3d);
    c3d->composited_since_draw = false;
#if ASTER_WEBGL_ENABLE
    if ((c3d->mode == DOM_CANVAS_3D_WEBGL1 || c3d->mode == DOM_CANVAS_3D_WEBGL2) && c3d->gl) {
        (void)x3d_gl_resize(c3d->gl, w, h);
    }
#endif
#if ASTER_WEBGPU_ENABLE
    if (c3d->mode == DOM_CANVAS_3D_WEBGPU && c3d->wgpu && c3d->wgpu_ops && c3d->wgpu_ops->resize) {
        c3d->wgpu_ops->resize(c3d->wgpu, w, h);
    }
#endif
    ++c3d->revision;
    dom_canvas_changed(canvas_node);
#else
    (void)w; (void)h;
#endif
}

void dom_canvas_3d_destroy(DomCanvas3D *c3d)
{
    if (!c3d) return;
    Aster *owner = (c3d->node && c3d->node->document) ? c3d->node->document->owner : NULL;
    drop_cached_snapshot(c3d);
#if ASTER_WEBGL_ENABLE
    if (c3d->gl) {
        x3d_gl_context_destroy(c3d->gl);
        c3d->gl = NULL;
    }
#endif
#if ASTER_WEBGPU_ENABLE
    if (c3d->wgpu) {
        if (c3d->wgpu_ops && c3d->wgpu_ops->destroy) {
            c3d->wgpu_ops->destroy(c3d->wgpu);
        }
        c3d->wgpu = NULL;
        c3d->wgpu_ops = NULL;
    }
#endif
    if (owner) aster_free(owner, c3d);
}

/* =========================================================================
 * Unified Canvas Queries, Snapshot Readback & Zero-Copy GPU Texture Export
 * ========================================================================= */

uint64_t dom_canvas_any_revision(const AsterNode *canvas_node)
{
    if (!canvas_node) return 0u;
    if (canvas_node->canvas) return canvas_paint_info(canvas_node->canvas).revision;
#if ASTER_ENABLE_3D
    if (canvas_node->canvas_3d) return canvas_node->canvas_3d->revision;
#endif
    return 0u;
}

bool dom_canvas_any_lost(const AsterNode *canvas_node)
{
    if (!canvas_node) return true;
    if (canvas_node->canvas) return canvas_paint_info(canvas_node->canvas).lost;
#if ASTER_ENABLE_3D
    if (canvas_node->canvas_3d) {
#if ASTER_WEBGL_ENABLE
        const DomCanvas3D *c3d = canvas_node->canvas_3d;
        if ((c3d->mode == DOM_CANVAS_3D_WEBGL1 || c3d->mode == DOM_CANVAS_3D_WEBGL2) && c3d->gl) {
            return x3d_gl_is_context_lost(c3d->gl);
        }
#endif
        return false;
    }
#endif
    return false;
}

bool dom_canvas_has_any_context(const AsterNode *canvas_node)
{
    if (!canvas_node) return false;
    if (canvas_node->canvas != NULL) return true;
#if ASTER_ENABLE_3D
    if (canvas_node->canvas_3d != NULL) return true;
#endif
    return false;
}

static AsterStatus alloc_blank_bitmap(Aster *owner, uint32_t w, uint32_t h, AsterBitmap **out_bitmap)
{
    if (!owner || !w || !h) return ASTER_INVALID;
    AsterBitmap *b = (AsterBitmap *)aster_allocate(owner, sizeof(*b));
    if (!b) return ASTER_NOMEM;
    *b = (AsterBitmap){
        .owner = owner, .width = w, .height = h,
        .natural_width = w, .natural_height = h, .references = 1u
    };
    if (!aster_bitmap_alloc_pixels(b, w, h, 1u << 2, true)) {
        aster_free(owner, b);
        return ASTER_NOMEM;
    }
    aster_bitmap_mark_cpu_dirty(b);
    *out_bitmap = b;
    return ASTER_OK;
}

AsterStatus dom_canvas_any_snapshot(AsterNode *canvas_node, bool mark_composited, AsterBitmap **out_bitmap)
{
    if (!out_bitmap) return ASTER_INVALID;
    *out_bitmap = NULL;
    if (!canvas_node || !dom_is(canvas_node, "canvas") || !canvas_node->document) return ASTER_INVALID;

    Aster *owner = canvas_node->document->owner;
    if (canvas_node->canvas) {
        AsterStatus st = canvas_paint_snapshot(canvas_node->canvas, out_bitmap);
        if (st != ASTER_OK || *out_bitmap || mark_composited) return st;
        return alloc_blank_bitmap(owner, dom_canvas_dimension(canvas_node, false),
                                  dom_canvas_dimension(canvas_node, true), out_bitmap);
    }

#if ASTER_ENABLE_3D
    DomCanvas3D *c3d = canvas_node->canvas_3d;
    if (c3d) {
#if ASTER_WEBGL_ENABLE
        if ((c3d->mode == DOM_CANVAS_3D_WEBGL1 || c3d->mode == DOM_CANVAS_3D_WEBGL2) && c3d->gl) {
            if (x3d_gl_is_context_lost(c3d->gl)) return ASTER_IO;
            const X3dGlConfig *cfg = x3d_gl_get_config(c3d->gl);
            bool preserve = cfg && cfg->preserve_drawing_buffer;
            uint32_t w = 0u, h = 0u;
            x3d_gl_get_drawing_buffer_size(c3d->gl, &w, &h);
            if (!w || !h) return ASTER_INVALID;
            /* WebGL 1/2 spec: non-compositor JS reads (toDataURL / drawImage / texImage2D) after
             * composition without a new draw see a cleared drawing buffer when preserveDrawingBuffer:false,
             * whereas pure DOM/selection repaints (mark_composited == true) retain the last presented frame. */
            if (!mark_composited && !preserve && c3d->composited_since_draw) {
                AsterStatus bst = alloc_blank_bitmap(owner, w, h, out_bitmap);
                if (bst == ASTER_OK && *out_bitmap && cfg && !cfg->alpha) {
                    size_t npx = (size_t)w * (size_t)h;
                    for (size_t i = 0u; i < npx; ++i) (*out_bitmap)->pixels[i] = 0xFF000000u;
                    aster_bitmap_mark_cpu_dirty(*out_bitmap);
                }
                return bst;
            }
            if (!c3d->snapshot_dirty && c3d->cached_snapshot && (!mark_composited || preserve)) {
                AsterStatus rst = aster_bitmap_retain(c3d->cached_snapshot);
                if (rst != ASTER_OK) return rst;
                *out_bitmap = c3d->cached_snapshot;
                return ASTER_OK;
            }
            AsterBitmap *b = (AsterBitmap *)aster_allocate(owner, sizeof(*b));
            if (!b) return ASTER_NOMEM;
            *b = (AsterBitmap){
                .owner = owner, .width = w, .height = h,
                .natural_width = w, .natural_height = h, .references = 1u
            };
            if (!aster_bitmap_alloc_pixels(b, w, h, 1u << 2, false)) {
                aster_free(owner, b);
                return ASTER_NOMEM;
            }
            X3dStatus xst = x3d_gl_present_readback_argb(c3d->gl, b->pixels, w, mark_composited);
            if (xst != X3D_OK) {
                aster_bitmap_release(b);
                return xst == X3D_ERR_NOMEM ? ASTER_NOMEM : ASTER_IO;
            }
            aster_bitmap_mark_cpu_dirty(b);
            drop_cached_snapshot(c3d);
            if (!mark_composited || preserve) {
                if (aster_bitmap_retain(b) == ASTER_OK) {
                    c3d->cached_snapshot = b;
                    c3d->snapshot_dirty  = false;
                }
            } else {
                c3d->composited_since_draw = true;
            }
            *out_bitmap = b;
            return ASTER_OK;
        }
#endif
#if ASTER_WEBGPU_ENABLE
        if (c3d->mode == DOM_CANVAS_3D_WEBGPU && c3d->wgpu && c3d->wgpu_ops && c3d->wgpu_ops->snapshot) {
            return c3d->wgpu_ops->snapshot(c3d->wgpu, owner, mark_composited, out_bitmap);
        }
#endif
        return ASTER_INVALID;
    }
#endif

    return alloc_blank_bitmap(owner, dom_canvas_dimension(canvas_node, false),
                              dom_canvas_dimension(canvas_node, true), out_bitmap);
}

bool dom_canvas_3d_export_gpu_texture(AsterNode *canvas_node, bool mark_composited,
                                      AsterGpuExternalTextureDesc *out_ext)
{
    if (out_ext) memset(out_ext, 0, sizeof(*out_ext));
    if (!canvas_node || !out_ext) return false;
#if ASTER_ENABLE_3D
    DomCanvas3D *c3d = canvas_node->canvas_3d;
    if (!c3d) return false;
#if ASTER_WEBGL_ENABLE
    if ((c3d->mode == DOM_CANVAS_3D_WEBGL1 || c3d->mode == DOM_CANVAS_3D_WEBGL2) && c3d->gl) {
        if (x3d_gl_is_context_lost(c3d->gl)) return false;
        const X3dGlConfig *cfg = x3d_gl_get_config(c3d->gl);
        /* alpha:false enforces A=1.0 in hardware on FBO 0 (already premultiplied opaque);
         * alpha:true requires premultipliedAlpha:true for direct zero-copy compositing. */
        if (!cfg || (cfg->alpha && !cfg->premultiplied_alpha)) return false;

        X3dExternalSurfaceDesc surf;
        if (x3d_gl_present_export_surface(c3d->gl, &surf, mark_composited) != X3D_OK ||
            !surf.handle || !surf.width || !surf.height) {
            return false;
        }
        AsterGpuExternalKind ekind = ASTER_GPU_EXT_NONE;
        switch (surf.kind) {
        case X3D_EXT_SURFACE_IOSURFACE:   ekind = ASTER_GPU_EXT_IOSURFACE;   break;
        case X3D_EXT_SURFACE_DMABUF_FD:   ekind = ASTER_GPU_EXT_DMABUF_FD;   break;
        case X3D_EXT_SURFACE_MTL_TEXTURE: ekind = ASTER_GPU_EXT_MTL_TEXTURE; break;
        case X3D_EXT_SURFACE_VK_IMAGE:    ekind = ASTER_GPU_EXT_VK_IMAGE;    break;
        case X3D_EXT_SURFACE_GL_TEXTURE:  ekind = ASTER_GPU_EXT_GL_TEXTURE;  break;
        default: return false;
        }
        AsterGpuPixelFormat efmt;
        if (surf.format == X3D_FMT_BGRA8_UNORM || surf.format == X3D_FMT_BGRA8_UNORM_SRGB) {
            efmt = ASTER_GPU_FMT_BGRA8_PREMUL;
        } else if (surf.format == X3D_FMT_RGBA8_UNORM || surf.format == X3D_FMT_RGBA8_UNORM_SRGB) {
            efmt = ASTER_GPU_FMT_RGBA8_PREMUL;
        } else {
            return false;
        }
        if (mark_composited && !cfg->preserve_drawing_buffer) {
            drop_cached_snapshot(c3d);
            c3d->composited_since_draw = true;
        }
        out_ext->kind         = ekind;
        out_ext->handle       = surf.handle;
        out_ext->width        = surf.width;
        out_ext->height       = surf.height;
        out_ext->stride_bytes = surf.stride_bytes;
        out_ext->drm_fourcc   = surf.drm_fourcc;
        out_ext->format       = efmt;
        return true;
    }
#endif
#if ASTER_WEBGPU_ENABLE
    if (c3d->mode == DOM_CANVAS_3D_WEBGPU && c3d->wgpu && c3d->wgpu_ops && c3d->wgpu_ops->export_gpu) {
        return c3d->wgpu_ops->export_gpu(c3d->wgpu, mark_composited, out_ext);
    }
#endif
#else
    (void)mark_composited;
#endif
    return false;
}
