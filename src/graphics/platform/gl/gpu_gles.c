/*
 * Aster | A S T E R
 * OpenGL ES 3.0 + EGL Platform Adapter (src/graphics/platform/gl/gpu_gles.c) | 2026-12-13
 * Dynamically loads libEGL + libGLESv2 (zero link-time EGL/GLES SDK dependency).
 * Supports headless surfaceless/pbuffer EGL, DRM/GBM, Wayland, Android ANativeWindow,
 * host-adopted EGLContext, and EGL_EXT_image_dma_buf_import zero-copy video textures.
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "gpu_gl_common.h"
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

typedef void        *AsterEGLDisplay;
typedef void        *AsterEGLContext;
typedef void        *AsterEGLSurface;
typedef void        *AsterEGLConfig;
typedef void        *AsterEGLImage;
typedef int32_t      AsterEGLint;
typedef unsigned int AsterEGLBoolean;
typedef unsigned int AsterEGLenum;

#define ASTER_EGL_DEFAULT_DISPLAY        ((void *)0)
#define ASTER_EGL_NO_DISPLAY             ((void *)0)
#define ASTER_EGL_NO_CONTEXT             ((void *)0)
#define ASTER_EGL_NO_SURFACE             ((void *)0)
#define ASTER_EGL_NO_IMAGE               ((void *)0)
#define ASTER_EGL_NONE                   0x3038
#define ASTER_EGL_SURFACE_TYPE           0x3033
#define ASTER_EGL_PBUFFER_BIT            0x0001
#define ASTER_EGL_WINDOW_BIT             0x0004
#define ASTER_EGL_RED_SIZE               0x3024
#define ASTER_EGL_GREEN_SIZE             0x3023
#define ASTER_EGL_BLUE_SIZE              0x3022
#define ASTER_EGL_ALPHA_SIZE             0x3021
#define ASTER_EGL_RENDERABLE_TYPE        0x3040
#define ASTER_EGL_OPENGL_ES3_BIT         0x0040
#define ASTER_EGL_OPENGL_ES2_BIT         0x0004
#define ASTER_EGL_OPENGL_ES_API          0x30A0
#define ASTER_EGL_CONTEXT_CLIENT_VERSION 0x3098
#define ASTER_EGL_WIDTH                  0x3057
#define ASTER_EGL_HEIGHT                 0x3056
#define ASTER_EGL_EXTENSIONS             0x3055
#define ASTER_EGL_LINUX_DMA_BUF_EXT      0x3270
#define ASTER_EGL_LINUX_DRM_FOURCC_EXT   0x3271
#define ASTER_EGL_DMA_BUF_PLANE0_FD_EXT     0x3272
#define ASTER_EGL_DMA_BUF_PLANE0_OFFSET_EXT 0x3273
#define ASTER_EGL_DMA_BUF_PLANE0_PITCH_EXT  0x3274

typedef struct {
    void *lib_egl;
    void *lib_gles;

    AsterEGLDisplay (*eglGetDisplay)(void *native_display);
    AsterEGLBoolean (*eglInitialize)(AsterEGLDisplay, AsterEGLint *, AsterEGLint *);
    AsterEGLBoolean (*eglTerminate)(AsterEGLDisplay);
    AsterEGLBoolean (*eglBindAPI)(AsterEGLenum);
    AsterEGLBoolean (*eglChooseConfig)(AsterEGLDisplay, const AsterEGLint *, AsterEGLConfig *, AsterEGLint, AsterEGLint *);
    AsterEGLContext (*eglCreateContext)(AsterEGLDisplay, AsterEGLConfig, AsterEGLContext, const AsterEGLint *);
    AsterEGLBoolean (*eglDestroyContext)(AsterEGLDisplay, AsterEGLContext);
    AsterEGLSurface (*eglCreatePbufferSurface)(AsterEGLDisplay, AsterEGLConfig, const AsterEGLint *);
    AsterEGLSurface (*eglCreateWindowSurface)(AsterEGLDisplay, AsterEGLConfig, void *, const AsterEGLint *);
    AsterEGLBoolean (*eglDestroySurface)(AsterEGLDisplay, AsterEGLSurface);
    AsterEGLBoolean (*eglMakeCurrent)(AsterEGLDisplay, AsterEGLSurface, AsterEGLSurface, AsterEGLContext);
    AsterEGLBoolean (*eglSwapBuffers)(AsterEGLDisplay, AsterEGLSurface);
    const char     *(*eglQueryString)(AsterEGLDisplay, AsterEGLint);
    void           *(*eglGetProcAddress)(const char *);
    AsterEGLImage   (*eglCreateImageKHR)(AsterEGLDisplay, AsterEGLContext, AsterEGLenum, void *, const AsterEGLint *);
    AsterEGLBoolean (*eglDestroyImageKHR)(AsterEGLDisplay, AsterEGLImage);
    void            (*glEGLImageTargetTexture2DOES)(AsterGLenum target, AsterEGLImage image);
    void            (*glGenTextures)(AsterGLsizei, AsterGLuint *);
    void            (*glBindTexture)(AsterGLenum, AsterGLuint);
    void            (*glDeleteTextures)(AsterGLsizei, const AsterGLuint *);

    AsterEGLDisplay display;
    AsterEGLContext context;
    AsterEGLSurface surface;
    bool            own_display;
    bool            own_context;
    bool            own_surface;
} EglGlesHost;

static void *egl_get_proc(void *lctx, const char *name)
{
    EglGlesHost *h = (EglGlesHost *)lctx;
    if (!h) return NULL;
    void *sym = h->eglGetProcAddress ? h->eglGetProcAddress(name) : NULL;
    if (!sym && h->lib_gles) sym = dlsym(h->lib_gles, name);
    return sym;
}

static bool egl_make_current(void *ctx)
{
    EglGlesHost *h = (EglGlesHost *)ctx;
    if (!h || !h->display || !h->context || !h->eglMakeCurrent) return false;
    return h->eglMakeCurrent(h->display, h->surface, h->surface, h->context) != 0u;
}

static void egl_swap_buffers(void *ctx, void *native_surface)
{
    EglGlesHost *h = (EglGlesHost *)ctx;
    if (!h || !h->display || !h->eglSwapBuffers) return;
    AsterEGLSurface surf = native_surface ? (AsterEGLSurface)native_surface : h->surface;
    if (surf != ASTER_EGL_NO_SURFACE) (void)h->eglSwapBuffers(h->display, surf);
}

static AsterStatus egl_import_external(void *ctx, const AsterGpuExternalTextureDesc *desc,
                                       AsterGLuint *out_tex, void **out_ext_handle)
{
    EglGlesHost *h = (EglGlesHost *)ctx;
    if (!h || !desc || !out_tex || !out_ext_handle || !h->glEGLImageTargetTexture2DOES) {
        return ASTER_UNSUPPORTED;
    }
    AsterEGLImage img = ASTER_EGL_NO_IMAGE;
    bool own_img = false;

    if (desc->kind == ASTER_GPU_EXT_EGL_IMAGE) {
        img = (AsterEGLImage)desc->handle;
    } else if (desc->kind == ASTER_GPU_EXT_DMABUF_FD && h->eglCreateImageKHR) {
        int fd = (int)(intptr_t)desc->handle;
        AsterEGLint fourcc = desc->drm_fourcc ? (AsterEGLint)desc->drm_fourcc : 0x34325241; /* AR24 */
        AsterEGLint attrs[] = {
            ASTER_EGL_WIDTH, (AsterEGLint)desc->width,
            ASTER_EGL_HEIGHT, (AsterEGLint)desc->height,
            ASTER_EGL_LINUX_DRM_FOURCC_EXT, fourcc,
            ASTER_EGL_DMA_BUF_PLANE0_FD_EXT, fd,
            ASTER_EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
            ASTER_EGL_DMA_BUF_PLANE0_PITCH_EXT, (AsterEGLint)(desc->stride_bytes ? desc->stride_bytes : desc->width * 4u),
            ASTER_EGL_NONE
        };
        img = h->eglCreateImageKHR(h->display, ASTER_EGL_NO_CONTEXT, ASTER_EGL_LINUX_DMA_BUF_EXT, NULL, attrs);
        own_img = true;
    } else {
        return ASTER_UNSUPPORTED;
    }

    if (img == ASTER_EGL_NO_IMAGE) return ASTER_IO;
    AsterGLuint tid = 0u;
    h->glGenTextures(1, &tid);
    h->glBindTexture(ASTER_GL_TEXTURE_2D, tid);
    h->glEGLImageTargetTexture2DOES(ASTER_GL_TEXTURE_2D, img);
    h->glBindTexture(ASTER_GL_TEXTURE_2D, 0u);
    *out_tex = tid;
    *out_ext_handle = own_img ? img : NULL;
    return ASTER_OK;
}

static void egl_release_external(void *ctx, void *ext_handle)
{
    EglGlesHost *h = (EglGlesHost *)ctx;
    if (h && ext_handle && h->eglDestroyImageKHR) {
        (void)h->eglDestroyImageKHR(h->display, (AsterEGLImage)ext_handle);
    }
}

static void egl_destroy_host(void *ctx)
{
    EglGlesHost *h = (EglGlesHost *)ctx;
    if (!h) return;
    if (h->display && h->eglMakeCurrent) {
        (void)h->eglMakeCurrent(h->display, ASTER_EGL_NO_SURFACE, ASTER_EGL_NO_SURFACE, ASTER_EGL_NO_CONTEXT);
    }
    if (h->own_surface && h->surface && h->eglDestroySurface) h->eglDestroySurface(h->display, h->surface);
    if (h->own_context && h->context && h->eglDestroyContext) h->eglDestroyContext(h->display, h->context);
    if (h->own_display && h->display && h->eglTerminate) h->eglTerminate(h->display);
    if (h->lib_gles) dlclose(h->lib_gles);
    if (h->lib_egl) dlclose(h->lib_egl);
    free(h);
}

static bool load_egl_symbols(EglGlesHost *h)
{
#define EL(fn) do { \
    void *s = dlsym(h->lib_egl, #fn); \
    if (!s) return false; \
    memcpy(&h->fn, &s, sizeof(s)); \
} while (0)
    EL(eglGetDisplay); EL(eglInitialize); EL(eglTerminate); EL(eglBindAPI);
    EL(eglChooseConfig); EL(eglCreateContext); EL(eglDestroyContext);
    EL(eglCreatePbufferSurface); EL(eglCreateWindowSurface); EL(eglDestroySurface);
    EL(eglMakeCurrent); EL(eglSwapBuffers); EL(eglQueryString); EL(eglGetProcAddress);
#undef EL
    void *ci = h->eglGetProcAddress("eglCreateImageKHR");
    void *di = h->eglGetProcAddress("eglDestroyImageKHR");
    void *ti = h->eglGetProcAddress("glEGLImageTargetTexture2DOES");
    if (ci) memcpy(&h->eglCreateImageKHR, &ci, sizeof(ci));
    if (di) memcpy(&h->eglDestroyImageKHR, &di, sizeof(di));
    if (ti) memcpy(&h->glEGLImageTargetTexture2DOES, &ti, sizeof(ti));

    void *gt = egl_get_proc(h, "glGenTextures");
    void *bt = egl_get_proc(h, "glBindTexture");
    void *dt = egl_get_proc(h, "glDeleteTextures");
    if (gt) memcpy(&h->glGenTextures, &gt, sizeof(gt));
    if (bt) memcpy(&h->glBindTexture, &bt, sizeof(bt));
    if (dt) memcpy(&h->glDeleteTextures, &dt, sizeof(dt));
    return true;
}

AsterStatus aster_gpu_gles_create(const AsterGpuConfig *cfg, AsterGpuDevice *out_dev)
{
    if (!out_dev) return ASTER_INVALID;
    EglGlesHost *h = (EglGlesHost *)calloc(1u, sizeof(*h));
    if (!h) return ASTER_NOMEM;

    h->lib_egl = dlopen("libEGL.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!h->lib_egl) h->lib_egl = dlopen("libEGL.so", RTLD_LAZY | RTLD_LOCAL);
    if (!h->lib_egl) h->lib_egl = dlopen("libEGL.dylib", RTLD_LAZY | RTLD_LOCAL);

    h->lib_gles = dlopen("libGLESv2.so.2", RTLD_LAZY | RTLD_LOCAL);
    if (!h->lib_gles) h->lib_gles = dlopen("libGLESv2.so", RTLD_LAZY | RTLD_LOCAL);
    if (!h->lib_gles) h->lib_gles = dlopen("libGLESv2.dylib", RTLD_LAZY | RTLD_LOCAL);

    if (!h->lib_egl || !h->lib_gles || !load_egl_symbols(h)) {
        egl_destroy_host(h);
        return ASTER_UNSUPPORTED;
    }

    h->display = h->eglGetDisplay((cfg && cfg->native_display) ? cfg->native_display : ASTER_EGL_DEFAULT_DISPLAY);
    if (h->display == ASTER_EGL_NO_DISPLAY) {
        egl_destroy_host(h);
        return ASTER_UNSUPPORTED;
    }
    AsterEGLint maj = 0, min = 0;
    if (!h->eglInitialize(h->display, &maj, &min)) {
        egl_destroy_host(h);
        return ASTER_IO;
    }
    h->own_display = !(cfg && cfg->native_display);
    (void)h->eglBindAPI(ASTER_EGL_OPENGL_ES_API);

    if (cfg && cfg->native_device) {
        h->context = (AsterEGLContext)cfg->native_device;
        h->own_context = false;
    } else {
        AsterEGLint cfg_attrs[] = {
            ASTER_EGL_SURFACE_TYPE, (cfg && cfg->native_window) ? ASTER_EGL_WINDOW_BIT : ASTER_EGL_PBUFFER_BIT,
            ASTER_EGL_RENDERABLE_TYPE, ASTER_EGL_OPENGL_ES3_BIT,
            ASTER_EGL_RED_SIZE, 8, ASTER_EGL_GREEN_SIZE, 8, ASTER_EGL_BLUE_SIZE, 8, ASTER_EGL_ALPHA_SIZE, 8,
            ASTER_EGL_NONE
        };
        AsterEGLConfig ecfg = NULL;
        AsterEGLint ncfg = 0;
        if (!h->eglChooseConfig(h->display, cfg_attrs, &ecfg, 1, &ncfg) || ncfg == 0) {
            egl_destroy_host(h);
            return ASTER_UNSUPPORTED;
        }
        AsterEGLint ctx_attrs[] = { ASTER_EGL_CONTEXT_CLIENT_VERSION, 3, ASTER_EGL_NONE };
        h->context = h->eglCreateContext(h->display, ecfg, ASTER_EGL_NO_CONTEXT, ctx_attrs);
        if (h->context == ASTER_EGL_NO_CONTEXT) {
            egl_destroy_host(h);
            return ASTER_UNSUPPORTED;
        }
        h->own_context = true;

        if (cfg && cfg->native_window) {
            h->surface = h->eglCreateWindowSurface(h->display, ecfg, cfg->native_window, NULL);
            h->own_surface = (h->surface != ASTER_EGL_NO_SURFACE);
        } else {
            const char *exts = h->eglQueryString(h->display, ASTER_EGL_EXTENSIONS);
            if (!exts || !strstr(exts, "EGL_KHR_surfaceless_context")) {
                AsterEGLint pb_attrs[] = { ASTER_EGL_WIDTH, 16, ASTER_EGL_HEIGHT, 16, ASTER_EGL_NONE };
                h->surface = h->eglCreatePbufferSurface(h->display, ecfg, pb_attrs);
                h->own_surface = (h->surface != ASTER_EGL_NO_SURFACE);
            }
        }
    }

    AsterGlHostHooks hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.host_ctx = h;
    hooks.is_gles = true;
    hooks.has_bgra = false; /* Safe ES 3.0 core default (swizzle handled in gl_common) */
    hooks.make_current = egl_make_current;
    hooks.swap_buffers = (cfg && cfg->native_window) ? egl_swap_buffers : NULL;
    hooks.import_external = h->glEGLImageTargetTexture2DOES ? egl_import_external : NULL;
    hooks.release_external = egl_release_external;
    hooks.destroy_host = egl_destroy_host;

    return aster_gpu_gl_common_init(ASTER_GPU_GLES, egl_get_proc, h, &hooks, out_dev);
}
