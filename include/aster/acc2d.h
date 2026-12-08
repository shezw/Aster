/*
 * Aster | A S T E R
 * Vendor-neutral 2D hardware acceleration ABI (Draft) | 2026-12-01
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_ACC2D_H
#define ASTER_ACC2D_H

#include "aster.h"
#include "graphics.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ASTER_ACC2D_ABI_VERSION 1u

/*
 * Pixel formats supported across Aster core and satellite 2D drivers.
 * Aster's native software pipeline (Cairo/ThorVG) uses native-endian
 * premultiplied ARGB8888 (0xAARRGGBB) and opaque XRGB8888.
 * Bitmask form allows static capability negotiation without dynamic lists.
 */
typedef enum {
    ASTER_2D_FMT_NONE              = 0u,
    ASTER_2D_FMT_ARGB8888_PREMUL   = 1u << 0, /* Native Aster/Cairo 0xAARRGGBB, premultiplied. */
    ASTER_2D_FMT_XRGB8888          = 1u << 1, /* Native Aster opaque 0xFFRRGGBB. */
    ASTER_2D_FMT_ARGB8888_STRAIGHT = 1u << 2, /* Straight (unpremultiplied) 0xAARRGGBB. */
    ASTER_2D_FMT_ABGR8888_PREMUL   = 1u << 3, /* Byte order R,G,B,A on little-endian, premul. */
    ASTER_2D_FMT_BGRA8888_PREMUL   = 1u << 4, /* Byte order A,R,G,B on little-endian, premul. */
    ASTER_2D_FMT_RGB888            = 1u << 5, /* Packed 24-bit RGB. */
    ASTER_2D_FMT_RGB565            = 1u << 6, /* Packed 16-bit RGB565 (common MCU/LCD output). */
    ASTER_2D_FMT_A8                = 1u << 7, /* 8-bit coverage mask (glyphs, shadows, clip masks). */
    ASTER_2D_FMT_L8                = 1u << 8  /* 8-bit luminance / grayscale. */
} Aster2DPixelFormat;

/* Surface allocation hints so satellites can pick SRAM / PSRAM / CMA / DMA-BUF / MMA. */
typedef enum {
    ASTER_2D_USAGE_TARGET         = 1u << 0, /* Primary or offscreen render target. */
    ASTER_2D_USAGE_DISPLAY_TARGET = 1u << 1, /* Host-owned scanout buffer (fbdev/DRM/LTDC). */
    ASTER_2D_USAGE_IMAGE          = 1u << 2, /* Long-lived decoded image bitmap. */
    ASTER_2D_USAGE_LAYER_CACHE    = 1u << 3, /* Compositor motion_layer / paint_cache surface. */
    ASTER_2D_USAGE_MASK           = 1u << 4, /* A8 alpha/coverage mask (shadow or glyph atlas). */
    ASTER_2D_USAGE_STAGING        = 1u << 5  /* Short-lived intermediate surface. */
} Aster2DSurfaceUsage;

/* Explicit CPU <-> HW cache/ownership state tracked by Aster core per surface. */
typedef enum {
    ASTER_2D_DOMAIN_CLEAN     = 0, /* Coherent for both CPU and HW reads. */
    ASTER_2D_DOMAIN_CPU_DIRTY = 1, /* CPU wrote pixels; sync_for_hw() needed before HW reads. */
    ASTER_2D_DOMAIN_HW_DIRTY  = 2  /* HW wrote pixels; wait() + sync_for_cpu() needed before CPU access. */
} Aster2DSurfaceDomain;

typedef enum {
    ASTER_2D_SURFACE_EXTERNAL       = 1u << 0, /* Wrapped host/display buffer; Aster never frees it. */
    ASTER_2D_SURFACE_IMPORTED_VADDR = 1u << 1, /* Imported from Aster heap via import_vaddr(). */
    ASTER_2D_SURFACE_CACHE_COHERENT = 1u << 2, /* No CPU cache clean/invalidate required on this surface. */
    ASTER_2D_SURFACE_OPAQUE         = 1u << 3, /* All pixels have alpha == 0xFF (fast SRC/RGB copy). */
    ASTER_2D_SURFACE_CPU_ONLY       = 1u << 4  /* Fallback heap surface; cannot be passed to HW ops. */
} Aster2DSurfaceFlags;

/*
 * Opaque surface descriptor shared across the Aster <-> Satellite boundary.
 * Aster NEVER inspects physical addresses, DMA-BUF fds, GEM handles, or MMA pools;
 * the satellite stores those privately inside hw_handle.
 * Aster requires a valid CPU-accessible vaddr so software fallback (Cairo/ThorVG/
 * FreeType/decoders) can always read/write pixels after sync_for_cpu().
 */
typedef struct {
    void *hw_handle;             /* Satellite-private handle (phys/fd/rga_handle/vg_lite_buf). */
    void *vaddr;                 /* CPU-mapped virtual pointer (row 0, col 0). */
    uint32_t width;              /* Logical width in pixels. */
    uint32_t height;             /* Logical height in pixels. */
    uint32_t stride_bytes;       /* Row stride in bytes (aligned to HW stride_align_bytes). */
    size_t size_bytes;           /* Total backing bytes (reported to Aster memory budget). */
    Aster2DPixelFormat format;   /* Single bit from Aster2DPixelFormat. */
    uint32_t usage;              /* Bitmask of Aster2DSurfaceUsage. */
    uint32_t flags;              /* Bitmask of Aster2DSurfaceFlags. */
    Aster2DSurfaceDomain domain; /* Maintained by Aster core to elide redundant cache syncs. */
} Aster2DSurface;

/* Memory & addressing capabilities declared by the satellite. */
typedef enum {
    ASTER_2D_MEM_ALLOC_SURFACE   = 1u << 0, /* Supports alloc_surface() (CMA/dma_heap/MMA/PSRAM). */
    ASTER_2D_MEM_IMPORT_VADDR    = 1u << 1, /* Zero-copy import_vaddr() via IOMMU (no hidden memcpy). */
    ASTER_2D_MEM_CACHE_COHERENT  = 1u << 2, /* Hardware is globally cache-coherent with CPU. */
    ASTER_2D_MEM_EXTERNAL_TARGET = 1u << 3, /* Satellite can wrap scanout buffer as render target. */
    ASTER_2D_MEM_SYNC_RECT       = 1u << 4  /* sync_for_hw/cpu honors partial dirty rects. */
} Aster2DMemCaps;

/*
 * Fine-grained 2D operation capabilities (uint64_t bitmask, future-proof past 31 bits).
 * Separate flags for combined ops explicitly model split-engine hardware
 * (e.g. ESP32-P4/S31 PPA SRM vs BLEND, BK7258 DMA2D vs ROTT/SCALE, SigmaStar MI_GFX).
 */
typedef uint64_t Aster2DOpCaps;
#define ASTER_2D_CAP_SOLID_FILL             (1ull << 0)  /* Opaque rectangle clear / fill (SRC). */
#define ASTER_2D_CAP_SOLID_FILL_BLEND       (1ull << 1)  /* Translucent solid rect fill (SRC_OVER). */
#define ASTER_2D_CAP_COPY_BLIT              (1ull << 2)  /* 1:1 rectangle copy (same format). */
#define ASTER_2D_CAP_FORMAT_CONVERT         (1ull << 3)  /* Blit with pixel format conversion (e.g. ARGB->RGB565). */
#define ASTER_2D_CAP_BLEND_PREMUL_SRCOVER   (1ull << 4)  /* True premultiplied SRC_OVER: out = src + dst*(1-sa). */
#define ASTER_2D_CAP_BLEND_STRAIGHT_SRCOVER (1ull << 5)  /* Straight-alpha SRC_OVER: out = src*sa + dst*(1-sa). */
#define ASTER_2D_CAP_GLOBAL_ALPHA           (1ull << 6)  /* Constant plane opacity on opaque/copy blit. */
#define ASTER_2D_CAP_MULTI_ALPHA            (1ull << 7)  /* Combined per-pixel alpha * global opacity. */
#define ASTER_2D_CAP_PORTER_DUFF_EXT        (1ull << 8)  /* Extended Porter-Duff modes (CLEAR/SRC_IN/DST_OVER). */
#define ASTER_2D_CAP_SCALE_NEAREST          (1ull << 9)  /* Nearest-neighbor scaling. */
#define ASTER_2D_CAP_SCALE_BILINEAR         (1ull << 10) /* Bilinear/bicubic scaling. */
#define ASTER_2D_CAP_ROTATE_90_180_270      (1ull << 11) /* Orthogonal 90/180/270-degree rotation. */
#define ASTER_2D_CAP_MIRROR_XY              (1ull << 12) /* Horizontal / vertical flip. */
#define ASTER_2D_CAP_AFFINE_2D              (1ull << 13) /* Arbitrary 2D affine matrix (NeoChrom/VGLite/DAVE2D/GPU). */
#define ASTER_2D_CAP_SCALE_WITH_BLEND       (1ull << 14) /* Single-pass scale + alpha blend. */
#define ASTER_2D_CAP_ROTATE_WITH_BLEND      (1ull << 15) /* Single-pass rotate + alpha blend. */
#define ASTER_2D_CAP_SCALE_WITH_MIRROR      (1ull << 16) /* Single-pass scale + mirror (false on some MI_GFX). */
#define ASTER_2D_CAP_CLIP_RECT              (1ull << 17) /* Hardware scissor / clip rect on destination. */
#define ASTER_2D_CAP_MASK_A8_FILL           (1ull << 18) /* Solid color modulated by A8 coverage mask onto dst. */
#define ASTER_2D_CAP_GAUSSIAN_BLUR          (1ull << 19) /* Hardware Gaussian blur (e.g. RK3506 RGA2-Lite2). */
#define ASTER_2D_CAP_ASYNC_BATCH            (1ull << 20) /* Async command queue / display list / fence execution. */
#define ASTER_2D_CAP_PRESENT                (1ull << 21) /* Hardware scanout copy / flip via present(). */
#define ASTER_2D_CAP_BLEND_MODES_EXT        (1ull << 22) /* Extended blend modes: PLUS_LIGHTER, SCREEN, MULTIPLY. */
#define ASTER_2D_CAP_COLOR_MATRIX           (1ull << 23) /* 4x5 RGBA color matrix filter via color_matrix(). */
#define ASTER_2D_CAP_MASK_BLIT              (1ull << 24) /* Source image modulated by A8 mask via mask_blit(). */
#define ASTER_2D_CAP_PERSPECTIVE            (1ull << 25) /* 2.5D projective quad blit via persp_blit(). */
#define ASTER_2D_CAP_DECODE_JPEG            (1ull << 26) /* Hardware JPEG decode via decode_image() (e.g. BK7258, ESP32-P4). */
#define ASTER_2D_CAP_DECODE_PNG             (1ull << 27) /* Hardware PNG decode via decode_image(). */
#define ASTER_2D_CAP_HW_CURSOR              (1ull << 28) /* Dedicated HW cursor plane / sprite layer via set_cursor(). */

/* Static capability & hardware constraint descriptor queried once at attach time. */
typedef struct {
    uint32_t abi_version;        /* Must equal ASTER_ACC2D_ABI_VERSION. */
    size_t struct_size;          /* Must equal sizeof(Aster2DCaps). */
    const char *driver_name;     /* Diagnostic identifier, e.g. "rk3506-rga2-lite2". */

    uint32_t mem_caps;           /* Bitmask of Aster2DMemCaps. */
    uint64_t op_caps;            /* Bitmask of Aster2DOpCaps. */
    uint32_t src_formats;        /* Bitmask of Aster2DPixelFormat accepted as source. */
    uint32_t dst_formats;        /* Bitmask of Aster2DPixelFormat accepted as destination. */

    /* Hardware alignment requirements (0 or 1 means no special alignment). */
    uint32_t addr_align_bytes;   /* Base address alignment (e.g. 32 for CM7, 64/128 for ESP32-P4). */
    uint32_t stride_align_bytes; /* Row stride alignment in bytes (e.g. 4, 16, 32, 64). */
    uint32_t size_align_bytes;   /* Allocation size alignment (required by ESP32-P4 cache msync). */
    uint16_t rect_x_align;       /* Source/dst rect x alignment in pixels (1 or 2). */
    uint16_t rect_y_align;       /* Source/dst rect y alignment in pixels (1 or 2). */
    uint16_t rect_w_align;       /* Source/dst rect width alignment in pixels (1 or 2). */
    uint16_t rect_h_align;       /* Source/dst rect height alignment in pixels (1 or 2). */

    /* Hardware dimension & scaling limits (0 means unspecified/unbounded). */
    uint32_t min_width;          /* e.g. 2 for Rockchip RGA2. */
    uint32_t min_height;         /* e.g. 2 for Rockchip RGA2. */
    uint32_t max_src_width;      /* e.g. 1280 for RK3506 RGA2-Lite2, 2048 for H618 G2D. */
    uint32_t max_src_height;     /* e.g. 8192 for RK3506 RGA2-Lite2. */
    uint32_t max_dst_width;      /* e.g. 1280 for RK3506 RGA2-Lite2, 4096 for RV1126. */
    uint32_t max_dst_height;     /* e.g. 4096 for RK3506 RGA2-Lite2. */
    uint32_t min_scale_q16;      /* Q16.16 min scale ratio (e.g. 0x00001000 = 1/16x). */
    uint32_t max_scale_q16;      /* Q16.16 max scale ratio (e.g. 0x00100000 = 16x). */

    /* Platform-tuned CPU-vs-HW dispatch thresholds (in pixels; 0 uses Aster default). */
    uint32_t min_fill_area_px;   /* Below this area, CPU fill avoids ioctl/cache overhead. */
    uint32_t min_blit_area_px;   /* Below this area, CPU copy/blit is preferred. */
    uint32_t min_blend_area_px;  /* Below this area, CPU alpha blend is preferred. */
} Aster2DCaps;

typedef enum {
    ASTER_2D_BLEND_SRC               = 0, /* Replace destination (no blending). */
    ASTER_2D_BLEND_SRC_OVER_PREMUL   = 1, /* out = src + dst * (1 - src_a). */
    ASTER_2D_BLEND_SRC_OVER_STRAIGHT = 2, /* out = src * src_a + dst * (1 - src_a). */
    ASTER_2D_BLEND_CLEAR             = 3, /* out = 0. */
    ASTER_2D_BLEND_SRC_IN            = 4, /* out = src * dst_a. */
    ASTER_2D_BLEND_DST_OVER_PREMUL   = 5, /* out = dst + src * (1 - dst_a). */
    ASTER_2D_BLEND_PLUS_LIGHTER      = 6, /* out = clamp(src + dst, 0, 1). */
    ASTER_2D_BLEND_SCREEN            = 7, /* out = src + dst - src * dst (premul). */
    ASTER_2D_BLEND_MULTIPLY          = 8  /* out = src * dst + dst * (1 - src_a) (premul). */
} Aster2DBlendMode;

typedef enum {
    ASTER_2D_XFORM_NONE   = 0u,
    ASTER_2D_XFORM_ROT90  = 1u << 0, /* 90 degrees clockwise. */
    ASTER_2D_XFORM_ROT180 = 1u << 1, /* 180 degrees. */
    ASTER_2D_XFORM_ROT270 = 1u << 2, /* 270 degrees clockwise. */
    ASTER_2D_XFORM_FLIP_H = 1u << 3, /* Horizontal mirror. */
    ASTER_2D_XFORM_FLIP_V = 1u << 4, /* Vertical mirror. */
    ASTER_2D_XFORM_AFFINE = 1u << 5  /* Use Aster2DBlitOp.affine matrix instead of flags. */
} Aster2DTransformFlags;

typedef struct {
    Aster2DSurface *dst;
    AsterPixelRect rect;         /* Destination rectangle in pixels. */
    const AsterPixelRect *clip;  /* Optional destination scissor rect (NULL = unclipped). */
    AsterColor color;            /* Straight RGBA8888 color (driver converts as needed). */
    Aster2DBlendMode blend;      /* SRC (opaque fill) or SRC_OVER_*. */
} Aster2DFillOp;

typedef struct {
    const Aster2DSurface *src;
    AsterPixelRect src_rect;
    Aster2DSurface *dst;
    AsterPixelRect dst_rect;
    const AsterPixelRect *clip;  /* Optional destination scissor rect (NULL = unclipped). */
    Aster2DBlendMode blend;
    uint8_t global_alpha;        /* 0..255 (255 = opaque plane). */
    AsterImageSampling sampling; /* ASTER_IMAGE_BILINEAR or ASTER_IMAGE_NEAREST. */
    uint32_t transform_flags;    /* Bitmask of Aster2DTransformFlags. */
    AsterTransform affine;       /* Valid only when ASTER_2D_XFORM_AFFINE is set. */
} Aster2DBlitOp;

typedef struct {
    const Aster2DSurface *mask;  /* Must be ASTER_2D_FMT_A8. */
    AsterPixelRect mask_rect;
    Aster2DSurface *dst;
    AsterPixelRect dst_rect;     /* Same dimensions as mask_rect unless scaling supported. */
    const AsterPixelRect *clip;  /* Optional destination scissor rect. */
    AsterColor color;            /* Straight RGBA8888 fill color modulated by mask coverage. */
    Aster2DBlendMode blend;      /* Usually ASTER_2D_BLEND_SRC_OVER_PREMUL. */
} Aster2DMaskFillOp;

typedef struct {
    const Aster2DSurface *src;
    AsterPixelRect src_rect;
    Aster2DSurface *dst;
    AsterPixelRect dst_rect;
    float radius_x;              /* CSS blur-radius in device pixels. */
    float radius_y;
} Aster2DBlurOp;

typedef struct {
    const Aster2DSurface *src;
    AsterPixelRect src_rect;
    const Aster2DSurface *mask;  /* Must be ASTER_2D_FMT_A8. */
    AsterPixelRect mask_rect;
    Aster2DSurface *dst;
    AsterPixelRect dst_rect;
    const AsterPixelRect *clip;  /* Optional destination scissor rect. */
    Aster2DBlendMode blend;
    uint8_t global_alpha;
    AsterImageSampling sampling;
} Aster2DMaskBlitOp;

typedef struct {
    const Aster2DSurface *src;
    AsterPixelRect src_rect;
    Aster2DSurface *dst;
    AsterPixelRect dst_rect;
    /* Row-major 4x5 RGBA color matrix on straight [0..1] RGBA:
     * out[r] = m[r*5+0]*R + m[r*5+1]*G + m[r*5+2]*B + m[r*5+3]*A + m[r*5+4]. */
    float matrix[20];
} Aster2DColorMatrixOp;

typedef struct {
    const Aster2DSurface *src;
    AsterPixelRect src_rect;
    Aster2DSurface *dst;
    /* Destination quad corners in device pixels (TL, TR, BL, BR) + projective w. */
    float dst_xy[8];
    float dst_w[4];
    const AsterPixelRect *clip;
    Aster2DBlendMode blend;
    uint8_t global_alpha;
    AsterImageSampling sampling;
} Aster2DPerspBlitOp;

typedef struct {
    const Aster2DSurface *src;         /* Completed render target surface. */
    const AsterPixelRect *dirty_rects; /* Optional dirty rects (NULL/0 = full frame). */
    size_t dirty_count;
    bool wait_vsync;
} Aster2DPresentOp;

typedef enum {
    ASTER_2D_DECODE_JPEG = 0,
    ASTER_2D_DECODE_PNG  = 1
} Aster2DDecodeFormat;

/*
 * Hardware image decode request (e.g. BK7258 HW JPEG decoder, ESP32-P4 JPEG,
 * RK VPU/MPP JPEG, or platform image accelerator).
 * Drivers decode directly into a HW-backed Aster2DSurface (zero intermediate
 * CPU copy) and return ASTER_UNSUPPORTED on any unsupported sub-format
 * (progressive/CMYK/EXIF rotation/interlaced/oversized) so Aster falls back
 * seamlessly to libjpeg-turbo / libpng.
 */
typedef struct {
    const void *data;               /* Encoded JPEG/PNG byte stream. */
    size_t size;                    /* Encoded byte length. */
    Aster2DDecodeFormat format;     /* ASTER_2D_DECODE_JPEG or ASTER_2D_DECODE_PNG. */
    uint32_t max_width;             /* Optional downscale hint (0 = full natural size). */
    uint32_t max_height;            /* Optional downscale hint (0 = full natural size). */
    uint8_t orientation;            /* EXIF orientation 1..8 (0 or 1 = normal upright). */
    Aster2DPixelFormat dst_format;  /* Requested pixel format (typically ARGB8888_PREMUL). */
    uint32_t usage;                 /* Aster2DSurfaceUsage bitmask (typically IMAGE). */
} Aster2DDecodeOp;

typedef struct {
    Aster2DSurface surface;         /* Driver-allocated surface (freed via free_surface). */
    uint32_t natural_width;         /* Original image width before optional downscale. */
    uint32_t natural_height;        /* Original image height before optional downscale. */
    bool downsampled;               /* True if decoded smaller than natural dimensions. */
    bool opaque;                    /* True if all decoded pixels have alpha == 0xFF. */
} Aster2DDecodeResult;

/*
 * Display provider cursor contract.
 * - Providers with a dedicated hardware cursor plane (DRM cursor plane, OS compositor,
 *   display controller sprite layer) advertise ASTER_2D_CAP_HW_CURSOR and implement
 *   set_cursor() to position/hide the pointer without touching the scene framebuffer.
 * - Providers without a hardware cursor plane (e.g. single-plane VOP0 on RK3506, fbdev,
 *   SPI/RGB LCD) leave ASTER_2D_CAP_HW_CURSOR unset (or return ASTER_UNSUPPORTED) and
 *   fall back to a minimal-cost pre-present software overlay: restore the previous cursor
 *   dirty rect and save-under + draw the new cursor rect immediately before scanout/flip.
 */
typedef struct {
    bool visible;                   /* True to show pointer, false to hide. */
    int32_t x;                      /* Display-space X of pointer hotspot. */
    int32_t y;                      /* Display-space Y of pointer hotspot. */
    int32_t hotspot_x;              /* Hotspot X offset inside sprite (0 for default arrow). */
    int32_t hotspot_y;              /* Hotspot Y offset inside sprite (0 for default arrow). */
    const Aster2DSurface *sprite;   /* Optional custom ARGB8888 sprite (NULL = default arrow). */
} Aster2DCursorOp;

/*
 * Satellite-implemented 2D hardware accelerator contract.
 * Rules:
 * 1. Owner-thread only (matches Aster's single-thread runtime model).
 * 2. Every operation callback is optional (NULL = unsupported).
 * 3. Any operation callback MAY return ASTER_UNSUPPORTED at runtime for edge cases
 *    (unaligned rect, unsupported blend/scale combo, HW busy); Aster immediately
 *    runs sync_for_cpu() and falls back to Cairo/ThorVG software rendering.
 * 4. Drivers MUST NOT hide per-op CPU staging memcpy behind HW ops; reject with
 *    ASTER_UNSUPPORTED instead so Aster's scheduler makes the cost decision.
 */
typedef struct {
    uint32_t abi_version; /* Must equal ASTER_ACC2D_ABI_VERSION. */
    size_t struct_size;   /* Must equal sizeof(Aster2DAccelerator). */
    void *context;        /* Satellite driver context; outlives attached AsterGraphics. */

    /* Mandatory: report static capabilities and hardware constraints. */
    AsterStatus (*query_caps)(void *context, Aster2DCaps *out_caps);

    /* Surface memory management (alloc/free required when ASTER_2D_MEM_ALLOC_SURFACE is set). */
    AsterStatus (*alloc_surface)(void *context,
                                 uint32_t width,
                                 uint32_t height,
                                 Aster2DPixelFormat format,
                                 uint32_t usage,
                                 Aster2DSurface *out_surface);
    void (*free_surface)(void *context, Aster2DSurface *surface);

    /* Optional zero-copy import of existing CPU memory (IOMMU-capable hardware only). */
    AsterStatus (*import_vaddr)(void *context,
                                void *vaddr,
                                uint32_t width,
                                uint32_t height,
                                uint32_t stride_bytes,
                                size_t size_bytes,
                                Aster2DPixelFormat format,
                                Aster2DSurface *out_surface);
    void (*release_import)(void *context, Aster2DSurface *surface);

    /*
     * Optional CPU <-> HW cache maintenance hooks (NULL if globally cache-coherent).
     * rect == NULL means synchronize the full surface.
     * - sync_for_hw:  clean/flush CPU cache lines so HW DMA observes CPU writes.
     * - sync_for_cpu: invalidate CPU cache lines after wait() so CPU observes HW writes.
     */
    AsterStatus (*sync_for_hw)(void *context,
                               Aster2DSurface *surface,
                               const AsterPixelRect *rect);
    AsterStatus (*sync_for_cpu)(void *context,
                                Aster2DSurface *surface,
                                const AsterPixelRect *rect);

    /*
     * Optional batch / command-list / async fence hooks.
     * - Synchronous drivers leave begin_batch/submit_batch/wait NULL.
     * - Queue/display-list drivers (CMDQ, MI_GFX, NeoChrom, D/AVE 2D, VGLite, DRM)
     *   record ops between begin_batch() and submit_batch(), and synchronize in wait().
     */
    AsterStatus (*begin_batch)(void *context);
    AsterStatus (*submit_batch)(void *context);
    AsterStatus (*wait)(void *context, uint64_t timeout_ns);

    /* Optional 2D primitives (return ASTER_UNSUPPORTED to trigger seamless CPU fallback). */
    AsterStatus (*fill_rect)(void *context, const Aster2DFillOp *op);
    AsterStatus (*blit)(void *context, const Aster2DBlitOp *op);
    AsterStatus (*mask_fill)(void *context, const Aster2DMaskFillOp *op);
    AsterStatus (*blur)(void *context, const Aster2DBlurOp *op);
    AsterStatus (*present)(void *context, const Aster2DPresentOp *op);
    /* Optional extended effect primitives (trailing for v1 struct_size prefix compatibility). */
    AsterStatus (*mask_blit)(void *context, const Aster2DMaskBlitOp *op);
    AsterStatus (*color_matrix)(void *context, const Aster2DColorMatrixOp *op);
    AsterStatus (*persp_blit)(void *context, const Aster2DPerspBlitOp *op);
    AsterStatus (*decode_image)(void *context, const Aster2DDecodeOp *op, Aster2DDecodeResult *out);
    AsterStatus (*set_cursor)(void *context, const Aster2DCursorOp *op);
} Aster2DAccelerator;

/* Diagnostic counters for verifying HW offload coverage vs CPU fallback. */
typedef struct {
    uint64_t hw_fills;
    uint64_t hw_blits;
    uint64_t hw_scaled_blits;
    uint64_t hw_mask_fills;
    uint64_t hw_blurs;
    uint64_t hw_mask_blits;
    uint64_t hw_color_matrices;
    uint64_t hw_persp_blits;
    uint64_t hw_image_decodes;
    uint64_t hw_batches;
    uint64_t hw_waits;
    uint64_t cpu_fallbacks;
    uint64_t sync_for_hw_calls;
    uint64_t sync_for_cpu_calls;
    uint64_t hw_surface_allocs;
    size_t hw_surface_live_bytes;
    size_t hw_surface_peak_bytes;
} Aster2DStats;

typedef struct AsterView AsterView;

/*
 * AsterGraphics / AsterView integration hooks:
 *
 * - aster_graphics_set_accelerator() / aster_view_set_accelerator():
 *   Attach or detach a satellite 2D accelerator on the graphics domain.
 *   Passing NULL reverts to pure software rendering.
 * - aster_graphics_target_surface() / aster_view_set_target_surface():
 *   Bind a satellite-owned/wrapped Aster2DSurface as the render target.
 *   Existing aster_graphics_target(AsterDrawTarget) remains valid for pure-CPU hosts.
 * - aster_graphics_sync_target_cpu() / aster_view_sync_target_cpu():
 *   Ensure pending HW writes on the target surface are visible to CPU reads
 *   (e.g. before CPU fbdev copy_region or screenshot readback).
 */
AsterStatus aster_graphics_set_accelerator(AsterGraphics *graphics,
                                           const Aster2DAccelerator *accelerator);
AsterStatus aster_graphics_target_surface(AsterGraphics *graphics,
                                          Aster2DSurface *surface);
AsterStatus aster_graphics_sync_target_cpu(AsterGraphics *graphics);
AsterStatus aster_graphics_present(AsterGraphics *graphics,
                                   const AsterPixelRect *dirty_rects,
                                   size_t dirty_count,
                                   bool wait_vsync);
AsterStatus aster_graphics_set_cursor(AsterGraphics *graphics,
                                      const Aster2DCursorOp *op);
Aster2DStats aster_graphics_acc2d_stats(const AsterGraphics *graphics);

AsterStatus aster_view_set_accelerator(AsterView *view,
                                       const Aster2DAccelerator *accelerator);
AsterStatus aster_view_set_target_surface(AsterView *view,
                                          Aster2DSurface *surface);
AsterStatus aster_view_swap_target_surface(AsterView *view,
                                           Aster2DSurface *surface);
AsterStatus aster_view_sync_target_cpu(AsterView *view);
AsterStatus aster_view_present_acc2d(AsterView *view, bool wait_vsync);
AsterStatus aster_view_set_cursor(AsterView *view, const Aster2DCursorOp *op);
Aster2DStats aster_view_acc2d_stats(const AsterView *view);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_ACC2D_H */
