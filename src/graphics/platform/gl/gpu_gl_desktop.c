/*
 * Aster | A S T E R
 * Desktop OpenGL 3.3+ Core Platform Adapter (src/graphics/platform/gl/gpu_gl_desktop.c) | 2026-12-13
 * - macOS: native CGL Core Profile (3.2/4.1 Core) + dynamic OpenGL.framework lookup
 * - Linux/POSIX: dynamic libGL.so.1 + glXGetProcAddress (supports host-current context or headless GLX)
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "gpu_gl_common.h"
#include <stdlib.h>
#include <string.h>

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/OpenGL.h>
#include <dlfcn.h>

typedef struct {
    CGLContextObj cgl;
    bool          owned;
    void         *gl_lib;
} MacGlHost;

static void *mac_gl_get_proc(void *lctx, const char *name)
{
    MacGlHost *h = (MacGlHost *)lctx;
    return h && h->gl_lib ? dlsym(h->gl_lib, name) : NULL;
}

static bool mac_gl_make_current(void *ctx)
{
    MacGlHost *h = (MacGlHost *)ctx;
    return h && h->cgl && CGLSetCurrentContext(h->cgl) == kCGLNoError;
}

static void mac_gl_destroy(void *ctx)
{
    MacGlHost *h = (MacGlHost *)ctx;
    if (!h) return;
    if (h->owned && h->cgl) {
        if (CGLGetCurrentContext() == h->cgl) CGLSetCurrentContext(NULL);
        CGLDestroyContext(h->cgl);
    }
    if (h->gl_lib) dlclose(h->gl_lib);
    free(h);
}

AsterStatus aster_gpu_gl_create(const AsterGpuConfig *cfg, AsterGpuDevice *out_dev)
{
    if (!out_dev) return ASTER_INVALID;
    MacGlHost *h = (MacGlHost *)calloc(1u, sizeof(*h));
    if (!h) return ASTER_NOMEM;

    h->gl_lib = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY | RTLD_LOCAL);
    if (!h->gl_lib) { free(h); return ASTER_UNSUPPORTED; }

    if (cfg && cfg->native_device) {
        h->cgl = (CGLContextObj)cfg->native_device;
        h->owned = false;
    } else {
        CGLPixelFormatAttribute attrs[] = {
            kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
            kCGLPFAColorSize, (CGLPixelFormatAttribute)24,
            kCGLPFAAlphaSize, (CGLPixelFormatAttribute)8,
            kCGLPFAAccelerated,
            kCGLPFAAllowOfflineRenderers,
            (CGLPixelFormatAttribute)0
        };
        CGLPixelFormatObj pf = NULL;
        GLint npix = 0;
        if (CGLChoosePixelFormat(attrs, &pf, &npix) != kCGLNoError || !pf) {
            /* Software renderer fallback if headless CI has no HW GL pixel format */
            CGLPixelFormatAttribute sw_attrs[] = {
                kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
                kCGLPFAColorSize, (CGLPixelFormatAttribute)24,
                kCGLPFAAlphaSize, (CGLPixelFormatAttribute)8,
                (CGLPixelFormatAttribute)0
            };
            if (CGLChoosePixelFormat(sw_attrs, &pf, &npix) != kCGLNoError || !pf) {
                mac_gl_destroy(h);
                return ASTER_UNSUPPORTED;
            }
        }
        CGLError cerr = CGLCreateContext(pf, NULL, &h->cgl);
        CGLDestroyPixelFormat(pf);
        if (cerr != kCGLNoError || !h->cgl) {
            mac_gl_destroy(h);
            return ASTER_IO;
        }
        h->owned = true;
    }

    AsterGlHostHooks hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.host_ctx = h;
    hooks.is_gles = false;
    hooks.has_bgra = true;
    hooks.make_current = mac_gl_make_current;
    hooks.destroy_host = mac_gl_destroy;

    return aster_gpu_gl_common_init(ASTER_GPU_GL, mac_gl_get_proc, h, &hooks, out_dev);
}

#else /* Linux / POSIX Desktop OpenGL 3.3 Core via dynamic libGL.so.1 */
#include <dlfcn.h>

typedef void *(*GlxGetProcFn)(const unsigned char *);

typedef struct {
    void        *libgl;
    GlxGetProcFn glx_get_proc;
} PosixGlHost;

static void *posix_gl_get_proc(void *lctx, const char *name)
{
    PosixGlHost *h = (PosixGlHost *)lctx;
    if (!h) return NULL;
    void *sym = h->glx_get_proc ? h->glx_get_proc((const unsigned char *)name) : NULL;
    if (!sym && h->libgl) sym = dlsym(h->libgl, name);
    return sym;
}

static void posix_gl_destroy(void *ctx)
{
    PosixGlHost *h = (PosixGlHost *)ctx;
    if (!h) return;
    if (h->libgl) dlclose(h->libgl);
    free(h);
}

AsterStatus aster_gpu_gl_create(const AsterGpuConfig *cfg, AsterGpuDevice *out_dev)
{
    (void)cfg;
    if (!out_dev) return ASTER_INVALID;
    PosixGlHost *h = (PosixGlHost *)calloc(1u, sizeof(*h));
    if (!h) return ASTER_NOMEM;

    h->libgl = dlopen("libGL.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!h->libgl) h->libgl = dlopen("libGL.so", RTLD_LAZY | RTLD_LOCAL);
    if (!h->libgl) { free(h); return ASTER_UNSUPPORTED; }

    void *gp = dlsym(h->libgl, "glXGetProcAddressARB");
    if (!gp) gp = dlsym(h->libgl, "glXGetProcAddress");
    if (gp) memcpy(&h->glx_get_proc, &gp, sizeof(gp));

    /* Verify an active GL context exists (host window / GLX / SDL / GLFW) */
    void *(*glx_cur)(void) = NULL;
    void *cur_sym = dlsym(h->libgl, "glXGetCurrentContext");
    if (cur_sym) {
        memcpy(&glx_cur, &cur_sym, sizeof(cur_sym));
        if (!glx_cur()) {
            posix_gl_destroy(h);
            return ASTER_UNSUPPORTED;
        }
    }

    AsterGlHostHooks hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.host_ctx = h;
    hooks.is_gles = false;
    hooks.has_bgra = true;
    hooks.destroy_host = posix_gl_destroy;

    return aster_gpu_gl_common_init(ASTER_GPU_GL, posix_gl_get_proc, h, &hooks, out_dev);
}
#endif
