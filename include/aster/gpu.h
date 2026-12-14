/*
 * Aster | A S T E R
 * Vendor-neutral GPU RHI ABI (Metal / OpenGL ES 3.0 / OpenGL 3.3 / Vulkan 1.1+) | 2026-12-13
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Pure C11 public boundary: zero Metal, OpenGL, EGL, or Vulkan headers leak across this file.
 * Industry-standard GPU implementations live under src/graphics/platform/{metal,gl,vulkan}/.
 */
#ifndef ASTER_GPU_H
#define ASTER_GPU_H

#include "aster.h"
#include "graphics.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ASTER_GPU_ABI_VERSION 1u

typedef enum {
    ASTER_GPU_AUTO   = 0, /* Select best compiled & available GPU backend for this host. */
    ASTER_GPU_METAL  = 1, /* Apple Metal (macOS / iOS). */
    ASTER_GPU_GLES   = 2, /* OpenGL ES 3.0+ (Linux DRM/GBM/Wayland, Android, embedded Mali/Adreno). */
    ASTER_GPU_GL     = 3, /* Desktop OpenGL 3.3+ Core (Linux / macOS / Windows). */
    ASTER_GPU_VULKAN = 4, /* Vulkan 1.1+ (Linux / Android / Windows / MoltenVK). */
    ASTER_GPU_CUSTOM = 5  /* Host-supplied custom AsterGpuDevice vtable. */
} AsterGpuBackendKind;

typedef enum {
    ASTER_GPU_FMT_BGRA8_PREMUL = 0, /* Little-endian 0xAARRGGBB premultiplied (native Aster/Cairo). */
    ASTER_GPU_FMT_RGBA8_PREMUL = 1, /* Little-endian 0xAABBGGRR premultiplied. */
    ASTER_GPU_FMT_R8           = 2, /* Single-channel alpha / glyph / Y-plane texture. */
    ASTER_GPU_FMT_RG8          = 3  /* Two-channel UV plane (NV12 chroma). */
} AsterGpuPixelFormat;

typedef enum {
    ASTER_GPU_FILTER_LINEAR  = 0,
    ASTER_GPU_FILTER_NEAREST = 1
} AsterGpuFilter;

typedef enum {
    ASTER_GPU_WRAP_CLAMP  = 0,
    ASTER_GPU_WRAP_REPEAT = 1
} AsterGpuWrap;

typedef enum {
    ASTER_GPU_SHADER_SOLID_SDF = 0, /* Analytical rounded rect, border, solid/linear/radial gradient, shadow. */
    ASTER_GPU_SHADER_PATH      = 1, /* Tessellated arbitrary vector geometry (solid / gradient brush). */
    ASTER_GPU_SHADER_TEXTURE   = 2, /* Textured quad / R8 glyph or mask tint / color matrix / rounded clip. */
    ASTER_GPU_SHADER_BLUR      = 3, /* Separable 1D Gaussian blur pass (H or V). */
    ASTER_GPU_SHADER_BLEND     = 4, /* Extended CSS blend modes (Multiply/Screen/Overlay/Darken/Lighten) + mask. */
    ASTER_GPU_SHADER_YUV_VIDEO = 5, /* YUV420P or NV12 video plane with rounded corners & BT.601/BT.709 CSC. */
    ASTER_GPU_SHADER_COUNT     = 6
} AsterGpuShaderKind;

typedef enum {
    ASTER_GPU_BLEND_SRC_OVER     = 0, /* Premultiplied Porter-Duff SRC_OVER: src + dst * (1 - sa). */
    ASTER_GPU_BLEND_SRC          = 1, /* Replace: src. */
    ASTER_GPU_BLEND_DEST_OUT     = 2, /* Hole-punch: dst * (1 - sa). */
    ASTER_GPU_BLEND_DEST_IN      = 3, /* Mask intersect: dst * sa. */
    ASTER_GPU_BLEND_PLUS_LIGHTER = 4, /* Additive: min(1, src + dst). */
    ASTER_GPU_BLEND_MULTIPLY     = 5, /* Hardware multiply approximation / fallback. */
    ASTER_GPU_BLEND_SCREEN       = 6, /* Screen: src + dst - src * dst. */
    ASTER_GPU_BLEND_COUNT        = 7
} AsterGpuBlendOp;

typedef enum {
    ASTER_GPU_EXT_NONE        = 0,
    ASTER_GPU_EXT_IOSURFACE   = 1, /* macOS IOSurfaceRef */
    ASTER_GPU_EXT_DMABUF_FD   = 2, /* Linux DMA-BUF file descriptor (intptr_t fd) */
    ASTER_GPU_EXT_EGL_IMAGE   = 3, /* EGLImageKHR handle */
    ASTER_GPU_EXT_MTL_TEXTURE = 4, /* id<MTLTexture> */
    ASTER_GPU_EXT_GL_TEXTURE  = 5, /* GLuint texture name (uintptr_t) */
    ASTER_GPU_EXT_VK_IMAGE    = 6  /* VkImage handle */
} AsterGpuExternalKind;

typedef struct {
    AsterGpuExternalKind kind;
    void                *handle;
    uint32_t             width;
    uint32_t             height;
    uint32_t             stride_bytes;
    uint32_t             drm_fourcc; /* Optional DRM fourcc for DMA-BUF import. */
    AsterGpuPixelFormat  format;
} AsterGpuExternalTextureDesc;

/* Compact 20-byte vertex shared across all 4 GPU backends (std140/MSL/GLSL/SPIR-V aligned). */
typedef struct {
    float    x, y;     /* Target pixel space (origin top-left). */
    float    u, v;     /* Local/normalized texture or SDF coordinates. */
    uint32_t color;    /* Premultiplied 0xAARRGGBB (unpacked as B,G,R,A on little-endian). */
} AsterGpuVertex;

/* Maximum gradient stops embedded in the per-draw uniform block (exact 16-byte std140 rows). */
#define ASTER_GPU_MAX_STOPS 8u

/*
 * Fixed-layout uniform block shared byte-for-byte across Metal MSL, GLSL ES 3.00,
 * GLSL 330 Core, and Vulkan SPIR-V. Every member is 16-byte float4-aligned.
 */
typedef struct {
    float viewport[4];       /* (width, height, 1/width, 1/height) */
    float rect[4];           /* SDF/clip rect in target px: (x, y, w, h) */
    float radii[4];          /* Corner radii: (tl, tr, br, bl) */
    float params0[4];        /* Shader-specific: (mode, param1, param2, opacity) */
    float params1[4];        /* Brush/gradient: (p0x, p0y, p1x, p1y) or blur (dx, dy, sigma, taps) */
    float params2[4];        /* Brush/gradient extra: (focal_x, focal_y, focal_r, radius) or spread/count */
    float color0[4];         /* Primary RGBA straight/premul color */
    float color1[4];         /* Secondary / border RGBA color */
    float cmat[4][4];        /* 4x4 color matrix (or projective homography rows) */
    float cmat_bias[4];      /* Color matrix additive offset RGBA */
    float stop_pos[2][4];    /* Up to 8 gradient stop offsets packed as 2x float4 */
    float stop_col[ASTER_GPU_MAX_STOPS][4]; /* Up to 8 premultiplied RGBA stop colors */
} AsterGpuUniforms;

typedef struct AsterGpuTexture      AsterGpuTexture;
typedef struct AsterGpuRenderTarget AsterGpuRenderTarget;

typedef enum {
    ASTER_GPU_CAP_EXTERNAL_TEXTURE = 1u << 0,
    ASTER_GPU_CAP_YUV_VIDEO        = 1u << 1,
    ASTER_GPU_CAP_DIRECT_PRESENT   = 1u << 2,
    ASTER_GPU_CAP_MSAA_4X          = 1u << 3
} AsterGpuCapsFlags;

typedef struct {
    uint32_t            abi_version;
    size_t              struct_size;
    AsterGpuBackendKind kind;
    const char         *backend_name;   /* e.g. "metal", "gles3", "gl33", "vulkan" */
    const char         *renderer_name;  /* Hardware GPU string, e.g. "Apple M3", "Mali-G52" */
    uint32_t            max_texture_size;
    uint32_t            caps_flags;     /* Bitmask of AsterGpuCapsFlags. */
} AsterGpuCaps;

typedef struct {
    AsterGpuShaderKind  shader;
    AsterGpuBlendOp     blend;
    AsterGpuFilter      filter;
    AsterGpuWrap        wrap;
    bool                has_scissor;
    AsterPixelRect      scissor;
    AsterGpuTexture    *textures[3];    /* Slot 0: main/Y, Slot 1: U/UV/mask/dst, Slot 2: V */
    const AsterGpuVertex   *vertices;
    uint32_t                vertex_count;
    const uint16_t         *indices;
    uint32_t                index_count;
    const AsterGpuUniforms *uniforms;
} AsterGpuDrawCmd;

typedef struct {
    bool           clear;
    AsterColor     clear_color;
    bool           has_scissor;
    AsterPixelRect scissor;
} AsterGpuPassDesc;

typedef struct {
    void               *native_display; /* Optional EGLDisplay / WLDisplay / X11 Display / VkInstance. */
    void               *native_window;  /* Optional CAMetalLayer / EGLNativeWindowType / VkSurfaceKHR. */
    void               *native_device;  /* Optional id<MTLDevice> / EGLContext / VkDevice. */
    uint32_t            width;
    uint32_t            height;
    bool                enable_validation;
} AsterGpuConfig;

typedef struct {
    uint32_t            abi_version;
    size_t              struct_size;
    AsterGpuBackendKind kind;
    void               *context;

    AsterStatus (*get_caps)(void *ctx, AsterGpuCaps *out_caps);
    void        (*destroy)(void *ctx);

    /* Texture & external zero-copy surface management */
    AsterStatus (*create_texture)(void *ctx, uint32_t width, uint32_t height,
                                  AsterGpuPixelFormat fmt, const void *initial_pixels,
                                  uint32_t stride_bytes, AsterGpuTexture **out_tex);
    AsterStatus (*update_texture)(void *ctx, AsterGpuTexture *tex,
                                  uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                                  const void *pixels, uint32_t stride_bytes);
    AsterStatus (*import_external_texture)(void *ctx, const AsterGpuExternalTextureDesc *desc,
                                           AsterGpuTexture **out_tex);
    void        (*destroy_texture)(void *ctx, AsterGpuTexture *tex);

    /* Offscreen / primary render target management */
    AsterStatus (*create_render_target)(void *ctx, uint32_t width, uint32_t height,
                                        AsterGpuRenderTarget **out_rt,
                                        AsterGpuTexture **out_color_tex);
    void        (*destroy_render_target)(void *ctx, AsterGpuRenderTarget *rt);

    /* Frame & pass encoding */
    AsterStatus (*begin_frame)(void *ctx);
    AsterStatus (*begin_pass)(void *ctx, AsterGpuRenderTarget *rt, const AsterGpuPassDesc *desc);
    AsterStatus (*draw_mesh)(void *ctx, const AsterGpuDrawCmd *cmd);
    AsterStatus (*end_pass)(void *ctx);
    AsterStatus (*end_frame)(void *ctx);

    /* Optional direct window/layer presentation (zero CPU readback) */
    AsterStatus (*present)(void *ctx, AsterGpuRenderTarget *rt, void *native_surface);

    /* Readback into native premultiplied ARGB8888 (0xAARRGGBB) CPU buffer */
    AsterStatus (*readback)(void *ctx, AsterGpuRenderTarget *rt,
                            AsterPixelRect rect, uint32_t *dst_pixels, uint32_t dst_stride_pixels);
} AsterGpuDevice;

/* Query whether a specific industry-standard GPU backend was compiled in. */
bool aster_gpu_backend_compiled(AsterGpuBackendKind kind);

/* Create a GPU device using a compiled backend under src/graphics/platform/{metal,gl,vulkan}. */
AsterStatus aster_gpu_device_create(AsterGpuBackendKind kind,
                                    const AsterGpuConfig *config,
                                    AsterGpuDevice *out_device);

void aster_gpu_device_destroy(AsterGpuDevice *device);

/* Bind an explicit or custom GPU device to an ASTER_GPU graphics context (takes non-owning copy
 * unless take_ownership=true, in which case Aster destroys the device with the graphics domain). */
AsterStatus aster_graphics_set_gpu_device(AsterGraphics *graphics,
                                          const AsterGpuDevice *device,
                                          bool take_ownership);

/* Convenience helper binding an explicit or custom GPU device to an AsterView's graphics domain. */
typedef struct AsterView AsterView;
AsterStatus aster_view_set_gpu_device(AsterView *view,
                                      const AsterGpuDevice *device,
                                      bool take_ownership);

/* Bind an optional native presentation surface (e.g. CAMetalLayer*, EGLSurface) for
 * zero-readback GPU presentation. Passing native_surface=NULL detaches it. */
AsterStatus aster_graphics_set_gpu_surface(AsterGraphics *graphics,
                                           void *native_surface,
                                           uint32_t width, uint32_t height);
AsterStatus aster_view_set_gpu_surface(AsterView *view,
                                       void *native_surface,
                                       uint32_t width, uint32_t height);

/* Present the latest rendered ASTER_GPU primary render target directly to the bound native surface. */
AsterStatus aster_graphics_gpu_present(AsterGraphics *graphics);
AsterStatus aster_view_gpu_present(AsterView *view);

/* =========================================================================
 * GPU Video Surface (Zero-CPU-Convert YUV420P / NV12 / External DMA-BUF/IOSurface)
 * ========================================================================= */

typedef struct AsterGpuVideoSurface AsterGpuVideoSurface;
typedef struct AsterDrawNode AsterDrawNode;

typedef enum {
    ASTER_GPU_VIDEO_YUV420P = 0, /* 3-plane: Y (R8 full), U (R8 half), V (R8 half). */
    ASTER_GPU_VIDEO_NV12    = 1, /* 2-plane: Y (R8 full), UV (RG8 half). */
    ASTER_GPU_VIDEO_BGRA    = 2  /* 1-plane: BGRA8/RGBA8 external surface. */
} AsterGpuVideoFormat;

AsterStatus aster_gpu_video_create(AsterGraphics *graphics,
                                   uint32_t width, uint32_t height,
                                   AsterGpuVideoFormat format,
                                   bool full_range,
                                   AsterGpuVideoSurface **out_video);

AsterStatus aster_gpu_video_update_yuv420(AsterGpuVideoSurface *video,
                                          const uint8_t *y_plane, uint32_t y_stride,
                                          const uint8_t *u_plane, uint32_t u_stride,
                                          const uint8_t *v_plane, uint32_t v_stride);

AsterStatus aster_gpu_video_update_nv12(AsterGpuVideoSurface *video,
                                        const uint8_t *y_plane, uint32_t y_stride,
                                        const uint8_t *uv_plane, uint32_t uv_stride);

AsterStatus aster_gpu_video_import_external(AsterGpuVideoSurface *video,
                                            const AsterGpuExternalTextureDesc *plane0,
                                            const AsterGpuExternalTextureDesc *plane1,
                                            const AsterGpuExternalTextureDesc *plane2);

void aster_gpu_video_destroy(AsterGpuVideoSurface *video);

/* Attach a GPU video surface to the retained scene graph with optional analytical rounded corners. */
AsterStatus aster_draw_video(AsterGraphics *graphics,
                             AsterGpuVideoSurface *video,
                             AsterRect dst_rect,
                             const float radii[4],
                             AsterDrawNode **out);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_GPU_H */
