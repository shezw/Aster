/* Aster | WebGPU 1.0 Render & Compute XJS Bindings (xuper3d RHI + WGSL) | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "web3d_internal.h"

#if ASTER_WEBGPU_ENABLE

#include "qjs_modules.h"
#include "canvas.h"
#include "bitmap_internal.h"
#include "../core/internal.h"
#include "webgpu_bytecode.inc"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Bridge opcodes (synchronized 1:1 with src/script/webgpu.js) */
enum {
    WGPU_OP_PREFERRED_FORMAT        = 1,
    WGPU_OP_QUERY_ADAPTER           = 2,
    WGPU_OP_CREATE_DEVICE           = 3,
    WGPU_OP_DESTROY_DEVICE          = 4,
    WGPU_OP_TAKE_ERROR              = 5,

    WGPU_OP_CREATE_BUFFER           = 10,
    WGPU_OP_BUF_MAP_PREPARE         = 11,
    WGPU_OP_BUF_MAP_COMMIT          = 12,
    WGPU_OP_BUF_GET_MAPPED_RANGE    = 13,
    WGPU_OP_BUF_UNMAP               = 14,
    WGPU_OP_BUF_DESTROY             = 15,
    WGPU_OP_BUF_STATE               = 16,

    WGPU_OP_CREATE_TEXTURE          = 20,
    WGPU_OP_TEX_DESTROY             = 21,
    WGPU_OP_CREATE_TEXTURE_VIEW     = 22,
    WGPU_OP_CREATE_SAMPLER          = 23,

    WGPU_OP_CREATE_SHADER_MODULE    = 30,
    WGPU_OP_CREATE_BGL              = 31,
    WGPU_OP_CREATE_PIPELINE_LAYOUT  = 32,
    WGPU_OP_CREATE_BIND_GROUP       = 33,
    WGPU_OP_CREATE_RENDER_PIPELINE  = 34,
    WGPU_OP_CREATE_COMPUTE_PIPELINE = 35,
    WGPU_OP_PIPELINE_GET_BGL        = 36,

    WGPU_OP_CREATE_QUERY_SET        = 40,
    WGPU_OP_QUERY_SET_DESTROY       = 41,

    WGPU_OP_CREATE_COMMAND_ENCODER  = 50,
    WGPU_OP_ENC_BEGIN_RENDER_PASS   = 51,
    WGPU_OP_ENC_BEGIN_COMPUTE_PASS  = 52,
    WGPU_OP_ENC_COPY_B2B            = 53,
    WGPU_OP_ENC_COPY_B2T            = 54,
    WGPU_OP_ENC_COPY_T2B            = 55,
    WGPU_OP_ENC_COPY_T2T            = 56,
    WGPU_OP_ENC_CLEAR_BUFFER        = 57,
    WGPU_OP_ENC_RESOLVE_QUERY_SET   = 58,
    WGPU_OP_ENC_WRITE_TIMESTAMP     = 59,
    WGPU_OP_ENC_DEBUG_GROUP         = 60,
    WGPU_OP_ENC_FINISH              = 61,

    WGPU_OP_RPASS_SET_PIPELINE      = 70,
    WGPU_OP_RPASS_SET_BIND_GROUP    = 71,
    WGPU_OP_RPASS_SET_VERTEX_BUFFER = 72,
    WGPU_OP_RPASS_SET_INDEX_BUFFER  = 73,
    WGPU_OP_RPASS_SET_VIEWPORT      = 74,
    WGPU_OP_RPASS_SET_SCISSOR       = 75,
    WGPU_OP_RPASS_SET_BLEND_CONST   = 76,
    WGPU_OP_RPASS_SET_STENCIL_REF   = 77,
    WGPU_OP_RPASS_OCCLUSION_QUERY   = 78,
    WGPU_OP_RPASS_DRAW              = 79,
    WGPU_OP_RPASS_DRAW_INDEXED      = 80,
    WGPU_OP_RPASS_DRAW_INDIRECT     = 81,
    WGPU_OP_RPASS_END               = 82,

    WGPU_OP_CPASS_SET_PIPELINE      = 90,
    WGPU_OP_CPASS_SET_BIND_GROUP    = 91,
    WGPU_OP_CPASS_DISPATCH          = 92,
    WGPU_OP_CPASS_DISPATCH_INDIRECT = 93,
    WGPU_OP_CPASS_END               = 94,

    WGPU_OP_QUEUE_SUBMIT            = 100,
    WGPU_OP_QUEUE_WRITE_BUFFER      = 101,
    WGPU_OP_QUEUE_WRITE_TEXTURE     = 102,
    WGPU_OP_QUEUE_COPY_EXT_IMAGE    = 103,
    WGPU_OP_QUEUE_WAIT_IDLE         = 104,

    WGPU_OP_CANVAS_CONFIGURE        = 110,
    WGPU_OP_CANVAS_UNCONFIGURE      = 111,
    WGPU_OP_CANVAS_GET_CURRENT_TEX  = 112
};

/* WebGPU bitmask constants */
enum {
    WGPU_BUF_USAGE_MAP_READ      = 0x0001u,
    WGPU_BUF_USAGE_MAP_WRITE     = 0x0002u,
    WGPU_BUF_USAGE_COPY_SRC      = 0x0004u,
    WGPU_BUF_USAGE_COPY_DST      = 0x0008u,
    WGPU_BUF_USAGE_INDEX         = 0x0010u,
    WGPU_BUF_USAGE_VERTEX        = 0x0020u,
    WGPU_BUF_USAGE_UNIFORM       = 0x0040u,
    WGPU_BUF_USAGE_STORAGE       = 0x0080u,
    WGPU_BUF_USAGE_INDIRECT      = 0x0100u,
    WGPU_BUF_USAGE_QUERY_RESOLVE = 0x0200u,
    WGPU_BUF_USAGE_ALL_VALID     = 0x03FFu
};

enum {
    WGPU_TEX_USAGE_COPY_SRC          = 0x01u,
    WGPU_TEX_USAGE_COPY_DST          = 0x02u,
    WGPU_TEX_USAGE_TEXTURE_BINDING   = 0x04u,
    WGPU_TEX_USAGE_STORAGE_BINDING   = 0x08u,
    WGPU_TEX_USAGE_RENDER_ATTACHMENT = 0x10u,
    WGPU_TEX_USAGE_ALL_VALID         = 0x1Fu
};

enum {
    WGPU_MAP_MODE_READ  = 0x0001u,
    WGPU_MAP_MODE_WRITE = 0x0002u
};

enum {
    WGPU_ERR_NONE       = 0,
    WGPU_ERR_VALIDATION = 1,
    WGPU_ERR_OOM        = 2,
    WGPU_ERR_INTERNAL   = 3
};

enum {
    WGPU_FEAT_DEPTH32F_STENCIL8 = 1u << 0,
    WGPU_FEAT_FLOAT32_FILTER    = 1u << 1,
    WGPU_FEAT_TIMESTAMP_QUERY   = 1u << 2,
    WGPU_FEAT_BC                = 1u << 3,
    WGPU_FEAT_ETC2              = 1u << 4,
    WGPU_FEAT_ASTC              = 1u << 5,
    WGPU_FEAT_BGRA8_STORAGE     = 1u << 6
};

typedef enum {
    WGPU_OBJ_DEVICE = 1,
    WGPU_OBJ_BUFFER,
    WGPU_OBJ_TEXTURE,
    WGPU_OBJ_TEXTURE_VIEW,
    WGPU_OBJ_SAMPLER,
    WGPU_OBJ_SHADER_MODULE,
    WGPU_OBJ_BGL,
    WGPU_OBJ_PIPELINE_LAYOUT,
    WGPU_OBJ_BIND_GROUP,
    WGPU_OBJ_RENDER_PIPELINE,
    WGPU_OBJ_COMPUTE_PIPELINE,
    WGPU_OBJ_COMMAND_ENCODER,
    WGPU_OBJ_RENDER_PASS,
    WGPU_OBJ_COMPUTE_PASS,
    WGPU_OBJ_COMMAND_BUFFER,
    WGPU_OBJ_QUERY_SET,
    WGPU_OBJ_CANVAS_CTX
} WgpuObjKind;

struct WebGpuState;
struct WgpuCanvasCtx;

typedef struct WgpuSurfaceTex {
    uint32_t                 ref_count;
    Aster                   *owner;
    X3dDevice               *rhi_dev;
    X3dTexture              *rhi_tex;
    X3dTextureDesc           desc;
    struct AsterWebGpuCanvas *canvas_owner;
} WgpuSurfaceTex;

typedef struct WgpuObjHeader {
    WgpuObjKind           kind;
    uint32_t              ref_count;
    Aster                *owner;
    struct WebGpuState   *state;
    struct WgpuObjHeader *prev;
    struct WgpuObjHeader *next;
} WgpuObjHeader;

typedef struct {
    WgpuObjHeader hdr;
    X3dDevice    *rhi_dev;
    uint32_t      enabled_features;
    bool          destroyed;
} WgpuDevice;

typedef struct {
    JSValue  ab;
    uint64_t offset;
    uint64_t size;
} WgpuMappedRange;

typedef struct {
    WgpuObjHeader    hdr;
    WgpuDevice      *dev;
    X3dBuffer       *rhi_buf;
    uint64_t         size;
    uint32_t         usage;
    uint8_t          map_state; /* 0=unmapped, 1=pending, 2=mapped */
    uint8_t          map_mode;
    bool             mapped_at_creation;
    bool             invalid;
    bool             destroyed;
    uint32_t         map_serial;
    uint64_t         map_offset;
    uint64_t         map_size;
    uint8_t         *shadow;
    WgpuMappedRange *ranges;
    uint32_t         range_count;
    uint32_t         range_cap;
} WgpuBuffer;

typedef struct {
    WgpuObjHeader   hdr;
    WgpuDevice     *dev;
    X3dTexture     *rhi_tex;
    WgpuSurfaceTex *surf;
    X3dTextureDesc  desc;
    uint32_t        wgpu_usage;
    uint8_t         wgpu_dim; /* 1=1d, 2=2d, 3=3d */
    bool            invalid;
    bool            destroyed;
} WgpuTexture;

typedef struct {
    WgpuObjHeader    hdr;
    WgpuDevice      *dev;
    WgpuTexture     *tex;
    X3dTextureFormat format;
    uint8_t          view_dim;
    uint8_t          aspect;
    uint32_t         base_mip;
    uint32_t         mip_count;
    uint32_t         base_layer;
    uint32_t         layer_count;
    bool             invalid;
} WgpuTextureView;

typedef struct {
    WgpuObjHeader hdr;
    WgpuDevice   *dev;
    X3dSampler   *rhi_smp;
    bool          is_comparison;
    bool          invalid;
} WgpuSampler;

typedef struct {
    WgpuObjHeader hdr;
    WgpuDevice   *dev;
    char         *wgsl_code;
    size_t        wgsl_len;
    bool          invalid;
} WgpuShaderModule;

typedef struct {
    uint32_t         binding;
    uint32_t         visibility;
    uint8_t          kind;     /* 1=buffer, 2=sampler, 3=texture, 4=storageTexture */
    uint8_t          sub_type; /* buf: 0=uniform,1=storage,2=ro_storage */
    bool             has_dynamic_offset;
    bool             from_auto_layout;
    uint64_t         min_binding_size;
    X3dTextureFormat storage_fmt;
} WgpuBglEntry;

typedef struct {
    WgpuObjHeader hdr;
    WgpuDevice   *dev;
    WgpuBglEntry *entries;
    uint32_t      entry_count;
    uint32_t      dyn_offset_count;
    bool          invalid;
} WgpuBindGroupLayout;

typedef struct {
    WgpuObjHeader        hdr;
    WgpuDevice          *dev;
    WgpuBindGroupLayout *bgls[4];
    uint32_t             bgl_count;
    bool                 invalid;
} WgpuPipelineLayout;

typedef struct {
    uint32_t         binding;
    uint8_t          kind; /* 1=buffer, 2=sampler, 3=textureView */
    uint8_t          buf_sub_type;
    bool             has_dynamic_offset;
    WgpuBuffer      *buf;
    uint64_t         buf_offset;
    uint64_t         buf_size;
    WgpuSampler     *sampler;
    WgpuTextureView *view;
} WgpuBgEntry;

typedef struct {
    WgpuObjHeader        hdr;
    WgpuDevice          *dev;
    WgpuBindGroupLayout *layout;
    WgpuBgEntry         *entries;
    uint32_t             entry_count;
    uint32_t             dyn_offset_count;
    bool                 invalid;
} WgpuBindGroup;

typedef struct {
    uint32_t group;
    uint32_t binding;
    uint32_t visibility;
    uint8_t  kind;     /* 1=buffer, 2=sampler, 3=texture */
    uint8_t  sub_type; /* 0=uniform, 1=storage, 2=ro_storage */
    uint32_t slot;     /* RHI texture_slot or sampler_slot */
    uint32_t min_size;
} WgpuReflEntry;

typedef struct {
    WgpuObjHeader       hdr;
    WgpuDevice         *dev;
    X3dShader          *vs;
    X3dShader          *fs;
    X3dRenderPipeline  *rhi_pipe;
    WgpuPipelineLayout *explicit_layout;
    WgpuReflEntry      *refl;
    uint32_t            refl_count;
    uint32_t            color_count;
    X3dTextureFormat    color_fmts[X3D_MAX_COLOR_ATTACHMENTS];
    X3dTextureFormat    ds_fmt;
    uint32_t            sample_count;
    bool                invalid;
} WgpuRenderPipeline;

typedef struct {
    WgpuObjHeader        hdr;
    WgpuDevice          *dev;
    X3dShader           *cs;
    X3dComputePipeline  *rhi_pipe;
    WgpuPipelineLayout  *explicit_layout;
    WgpuReflEntry       *refl;
    uint32_t             refl_count;
    bool                 invalid;
} WgpuComputePipeline;

typedef struct {
    WgpuObjHeader hdr;
    WgpuDevice   *dev;
    X3dQuerySet  *rhi_qs;
    X3dQueryType  type;
    uint32_t      count;
    bool          invalid;
    bool          destroyed;
} WgpuQuerySet;

typedef struct WgpuCanvasCtx {
    WgpuObjHeader             hdr;
    struct AsterWebGpuCanvas *wgpu;
} WgpuCanvasCtx;

struct AsterWebGpuCanvas {
    Aster            *owner;
    AsterNode        *canvas_node;
    X3dDevice        *rhi_dev;
    WgpuCanvasCtx    *js_cctx;
    WgpuSurfaceTex   *surf;
    X3dTextureFormat  format;
    uint32_t          wgpu_usage;
    uint32_t          width;
    uint32_t          height;
    bool              alpha_opaque;
    bool              configured;
    bool              presented_current_tex;
    bool              js_tex_handed_out;
};

/* Recorded GPUCommandEncoder / GPUCommandBuffer command stream */
typedef enum {
    WGPU_CMD_BEGIN_RENDER_PASS = 1,
    WGPU_CMD_END_RENDER_PASS,
    WGPU_CMD_SET_RENDER_PIPELINE,
    WGPU_CMD_SET_BIND_GROUP,
    WGPU_CMD_SET_VERTEX_BUFFER,
    WGPU_CMD_SET_INDEX_BUFFER,
    WGPU_CMD_SET_VIEWPORT,
    WGPU_CMD_SET_SCISSOR,
    WGPU_CMD_SET_BLEND_CONST,
    WGPU_CMD_SET_STENCIL_REF,
    WGPU_CMD_BEGIN_OCCLUSION_QUERY,
    WGPU_CMD_END_OCCLUSION_QUERY,
    WGPU_CMD_DRAW,
    WGPU_CMD_DRAW_INDEXED,
    WGPU_CMD_DRAW_INDIRECT,
    WGPU_CMD_DRAW_INDEXED_INDIRECT,

    WGPU_CMD_BEGIN_COMPUTE_PASS,
    WGPU_CMD_END_COMPUTE_PASS,
    WGPU_CMD_SET_COMPUTE_PIPELINE,
    WGPU_CMD_DISPATCH,
    WGPU_CMD_DISPATCH_INDIRECT,

    WGPU_CMD_COPY_B2B,
    WGPU_CMD_COPY_B2T,
    WGPU_CMD_COPY_T2B,
    WGPU_CMD_COPY_T2T,
    WGPU_CMD_CLEAR_BUFFER,
    WGPU_CMD_RESOLVE_QUERY_SET,
    WGPU_CMD_WRITE_TIMESTAMP
} WgpuCmdKind;

typedef struct {
    WgpuTextureView *view;
    WgpuTextureView *resolve_view;
    X3dLoadOp        load_op;
    X3dStoreOp       store_op;
    float            clear_color[4];
    uint32_t         depth_slice;
    bool             has_depth_slice;
} WgpuPassColorRec;

typedef struct {
    WgpuCmdKind kind;
    union {
        struct {
            uint32_t         color_count;
            WgpuPassColorRec colors[X3D_MAX_COLOR_ATTACHMENTS];
            bool             has_ds;
            WgpuTextureView *ds_view;
            X3dLoadOp        depth_load;
            X3dStoreOp       depth_store;
            float            depth_clear;
            X3dLoadOp        stencil_load;
            X3dStoreOp       stencil_store;
            uint32_t         stencil_clear;
            WgpuQuerySet    *occlusion_qs;
            WgpuQuerySet    *ts_qs;
            int32_t          ts_begin_idx;
            int32_t          ts_end_idx;
        } begin_rp;
        struct {
            WgpuQuerySet *ts_qs;
            int32_t       ts_begin_idx;
            int32_t       ts_end_idx;
        } begin_cp;
        struct {
            WgpuRenderPipeline *pipe;
        } set_rp;
        struct {
            WgpuComputePipeline *pipe;
        } set_cp;
        struct {
            uint32_t       group_idx;
            WgpuBindGroup *bg;
            uint32_t       dyn_count;
            uint32_t       dyn_offsets[12];
        } set_bg;
        struct {
            uint32_t    slot;
            WgpuBuffer *buf;
            uint64_t    offset;
        } set_vb;
        struct {
            WgpuBuffer    *buf;
            X3dIndexFormat fmt;
            uint64_t       offset;
        } set_ib;
        struct {
            float x, y, w, h, min_d, max_d;
        } viewport;
        struct {
            int32_t  x, y;
            uint32_t w, h;
        } scissor;
        struct {
            float rgba[4];
        } blend_const;
        struct {
            uint32_t ref_val;
        } stencil_ref;
        struct {
            uint32_t query_idx;
        } query;
        struct {
            uint32_t vert_count, inst_count, first_vert, first_inst;
        } draw;
        struct {
            uint32_t idx_count, inst_count, first_idx, first_inst;
            int32_t  base_vert;
        } draw_indexed;
        struct {
            WgpuBuffer *buf;
            uint64_t    offset;
        } indirect;
        struct {
            uint32_t x, y, z;
        } dispatch;
        struct {
            WgpuBuffer *src;
            uint64_t    src_off;
            WgpuBuffer *dst;
            uint64_t    dst_off;
            uint64_t    size;
        } copy_b2b;
        struct {
            WgpuBuffer  *buf;
            uint64_t     buf_off;
            uint32_t     bpr, rpi;
            WgpuTexture *tex;
            uint32_t     mip, ox, oy, oz;
            uint32_t     w, h, d;
        } copy_bt;
        struct {
            WgpuTexture *src;
            uint32_t     src_mip, sx, sy, sz;
            WgpuTexture *dst;
            uint32_t     dst_mip, dx, dy, dz;
            uint32_t     w, h, d;
        } copy_t2t;
        struct {
            WgpuBuffer *buf;
            uint64_t    offset;
            uint64_t    size;
        } clear_buf;
        struct {
            WgpuQuerySet *qs;
            uint32_t      first, count;
            WgpuBuffer   *dst;
            uint64_t      dst_off;
        } resolve_qs;
        struct {
            WgpuQuerySet *qs;
            uint32_t      idx;
        } write_ts;
    } u;
} WgpuCmd;

typedef struct {
    WgpuObjHeader hdr;
    WgpuDevice   *dev;
    WgpuCmd      *cmds;
    uint32_t      cmd_count;
    uint32_t      cmd_cap;
    uint32_t      debug_depth;
    uint8_t       state_mode; /* 0=open, 1=locked_pass, 2=finished, 3=invalid */
    bool          has_error;
} WgpuCommandEncoder;

typedef struct {
    WgpuObjHeader       hdr;
    WgpuDevice         *dev;
    WgpuCommandEncoder *enc;
    WgpuQuerySet       *occlusion_qs;
    WgpuQuerySet       *ts_qs;
    int32_t             ts_end_idx;
    uint32_t            debug_depth;
    uint32_t            pass_w;
    uint32_t            pass_h;
    bool                occlusion_active;
    bool                ended;
    bool                invalid;
} WgpuRenderPass;

typedef struct {
    WgpuObjHeader       hdr;
    WgpuDevice         *dev;
    WgpuCommandEncoder *enc;
    WgpuQuerySet       *ts_qs;
    int32_t             ts_end_idx;
    uint32_t            debug_depth;
    bool                ended;
    bool                invalid;
} WgpuComputePass;

typedef struct {
    WgpuObjHeader hdr;
    WgpuDevice   *dev;
    WgpuCmd      *cmds;
    uint32_t      cmd_count;
    bool          consumed;
    bool          invalid;
} WgpuCommandBuffer;

enum { WGPU_ERR_QUEUE_CAP = 16 };

typedef struct WebGpuState {
    AsterScript   *script;
    Aster         *owner;
    X3dDevice     *rhi_dev;
    JSValue        canvas_ctx_factory;
    WgpuObjHeader *objs_head;
    struct {
        int  kind;
        char msg[384];
    } err_q[WGPU_ERR_QUEUE_CAP];
    uint32_t       err_head;
    uint32_t       err_count;
} WebGpuState;

static JSClassID wgpu_handle_class;

static void wgpu_push_err(WebGpuState *st, int kind, const char *fmt, ...) __js_printf_like(3, 4);
static void wgpu_push_err(WebGpuState *st, int kind, const char *fmt, ...)
{
    if (!st || st->err_count >= WGPU_ERR_QUEUE_CAP) return;
    uint32_t slot = (st->err_head + st->err_count) % WGPU_ERR_QUEUE_CAP;
    st->err_q[slot].kind = kind;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(st->err_q[slot].msg, sizeof(st->err_q[slot].msg), fmt, ap);
    va_end(ap);
    st->err_count++;
}

static JSValue wgpu_take_err_js(JSContext *ctx, WebGpuState *st)
{
    if (!st || st->err_count == 0u) return JS_NULL;
    uint32_t slot = st->err_head;
    st->err_head = (st->err_head + 1u) % WGPU_ERR_QUEUE_CAP;
    st->err_count--;
    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) return arr;
    JS_DefinePropertyValueUint32(ctx, arr, 0u, JS_NewInt32(ctx, st->err_q[slot].kind), JS_PROP_C_W_E);
    JS_DefinePropertyValueUint32(ctx, arr, 1u, JS_NewString(ctx, st->err_q[slot].msg), JS_PROP_C_W_E);
    return arr;
}

static X3dDevice *wgpu_ensure_rhi(WebGpuState *st)
{
    if (!st || !st->owner) return NULL;
    if (!st->rhi_dev) {
        st->rhi_dev = aster_web3d_shared_device(st->owner);
    }
    return st->rhi_dev;
}

/* Shared surface texture lifecycle */
static void wgpu_surface_tex_retain(WgpuSurfaceTex *surf)
{
    if (surf) surf->ref_count++;
}

static void wgpu_surface_tex_kill_rhi(WgpuSurfaceTex *surf)
{
    if (surf && surf->rhi_tex && surf->rhi_dev) {
        surf->rhi_dev->ops->destroy_texture(surf->rhi_dev, surf->rhi_tex);
        surf->rhi_tex = NULL;
    }
}

static void wgpu_surface_tex_release(WgpuSurfaceTex *surf)
{
    if (!surf) return;
    if (--surf->ref_count == 0u) {
        wgpu_surface_tex_kill_rhi(surf);
        aster_free(surf->owner, surf);
    }
}

static X3dTexture *wgpu_tex_rhi(const WgpuTexture *tex)
{
    if (!tex || tex->invalid || tex->destroyed) return NULL;
    if (tex->surf) return tex->surf->rhi_tex;
    return tex->rhi_tex;
}

static void wgpu_tex_mark_canvas_dirty(const WgpuTexture *tex)
{
    if (tex && tex->surf && tex->surf->canvas_owner && tex->surf->canvas_owner->canvas_node) {
        dom_canvas_3d_mark_dirty(tex->surf->canvas_owner->canvas_node);
    }
}

/* Object refcounting & teardown */
static void wgpu_obj_retain(void *ptr)
{
    if (!ptr) return;
    WgpuObjHeader *h = (WgpuObjHeader *)ptr;
    h->ref_count++;
}

static void wgpu_obj_release(void *ptr);

static void *wgpu_obj_alloc(WebGpuState *st, WgpuObjKind kind, size_t bytes)
{
    if (!st || !st->owner) return NULL;
    WgpuObjHeader *h = (WgpuObjHeader *)aster_allocate(st->owner, bytes);
    if (!h) return NULL;
    memset(h, 0, bytes);
    h->kind = kind;
    h->ref_count = 1u;
    h->owner = st->owner;
    h->state = st;
    h->next = st->objs_head;
    if (st->objs_head) st->objs_head->prev = h;
    st->objs_head = h;
    return h;
}

static void wgpu_buf_release_ranges(JSContext *ctx, JSRuntime *rt, WgpuBuffer *b, bool detach)
{
    if (!b->ranges) return;
    for (uint32_t i = 0u; i < b->range_count; ++i) {
        if (!JS_IsUndefined(b->ranges[i].ab)) {
            if (detach && ctx) JS_DetachArrayBuffer(ctx, b->ranges[i].ab);
            if (ctx) JS_FreeValue(ctx, b->ranges[i].ab);
            else if (rt) JS_FreeValueRT(rt, b->ranges[i].ab);
            b->ranges[i].ab = JS_UNDEFINED;
        }
    }
    aster_free(b->hdr.owner, b->ranges);
    b->ranges = NULL;
    b->range_count = 0u;
    b->range_cap = 0u;
}

static void wgpu_cmd_release_refs(const WgpuCmd *c)
{
    switch (c->kind) {
        case WGPU_CMD_BEGIN_RENDER_PASS:
            for (uint32_t i = 0u; i < c->u.begin_rp.color_count; ++i) {
                wgpu_obj_release(c->u.begin_rp.colors[i].view);
                wgpu_obj_release(c->u.begin_rp.colors[i].resolve_view);
            }
            wgpu_obj_release(c->u.begin_rp.ds_view);
            wgpu_obj_release(c->u.begin_rp.occlusion_qs);
            wgpu_obj_release(c->u.begin_rp.ts_qs);
            break;
        case WGPU_CMD_BEGIN_COMPUTE_PASS:
            wgpu_obj_release(c->u.begin_cp.ts_qs);
            break;
        case WGPU_CMD_SET_RENDER_PIPELINE:
            wgpu_obj_release(c->u.set_rp.pipe);
            break;
        case WGPU_CMD_SET_COMPUTE_PIPELINE:
            wgpu_obj_release(c->u.set_cp.pipe);
            break;
        case WGPU_CMD_SET_BIND_GROUP:
            wgpu_obj_release(c->u.set_bg.bg);
            break;
        case WGPU_CMD_SET_VERTEX_BUFFER:
            wgpu_obj_release(c->u.set_vb.buf);
            break;
        case WGPU_CMD_SET_INDEX_BUFFER:
            wgpu_obj_release(c->u.set_ib.buf);
            break;
        case WGPU_CMD_DRAW_INDIRECT:
        case WGPU_CMD_DRAW_INDEXED_INDIRECT:
        case WGPU_CMD_DISPATCH_INDIRECT:
            wgpu_obj_release(c->u.indirect.buf);
            break;
        case WGPU_CMD_COPY_B2B:
            wgpu_obj_release(c->u.copy_b2b.src);
            wgpu_obj_release(c->u.copy_b2b.dst);
            break;
        case WGPU_CMD_COPY_B2T:
        case WGPU_CMD_COPY_T2B:
            wgpu_obj_release(c->u.copy_bt.buf);
            wgpu_obj_release(c->u.copy_bt.tex);
            break;
        case WGPU_CMD_COPY_T2T:
            wgpu_obj_release(c->u.copy_t2t.src);
            wgpu_obj_release(c->u.copy_t2t.dst);
            break;
        case WGPU_CMD_CLEAR_BUFFER:
            wgpu_obj_release(c->u.clear_buf.buf);
            break;
        case WGPU_CMD_RESOLVE_QUERY_SET:
            wgpu_obj_release(c->u.resolve_qs.qs);
            wgpu_obj_release(c->u.resolve_qs.dst);
            break;
        case WGPU_CMD_WRITE_TIMESTAMP:
            wgpu_obj_release(c->u.write_ts.qs);
            break;
        default:
            break;
    }
}

static void wgpu_obj_teardown_rhi_and_js(WgpuObjHeader *hdr, JSContext *ctx, JSRuntime *rt)
{
    if (!hdr) return;
    switch (hdr->kind) {
        case WGPU_OBJ_BUFFER: {
            WgpuBuffer *b = (WgpuBuffer *)hdr;
            wgpu_buf_release_ranges(ctx, rt, b, ctx != NULL);
            if (b->shadow) {
                aster_free(hdr->owner, b->shadow);
                b->shadow = NULL;
            }
            if (b->rhi_buf && b->dev && b->dev->rhi_dev) {
                b->dev->rhi_dev->ops->destroy_buffer(b->dev->rhi_dev, b->rhi_buf);
                b->rhi_buf = NULL;
            }
            b->map_state = 0u;
            b->destroyed = true;
            break;
        }
        case WGPU_OBJ_TEXTURE: {
            WgpuTexture *t = (WgpuTexture *)hdr;
            if (t->rhi_tex && t->dev && t->dev->rhi_dev) {
                t->dev->rhi_dev->ops->destroy_texture(t->dev->rhi_dev, t->rhi_tex);
                t->rhi_tex = NULL;
            }
            if (t->surf) {
                wgpu_surface_tex_release(t->surf);
                t->surf = NULL;
            }
            t->destroyed = true;
            break;
        }
        case WGPU_OBJ_SAMPLER: {
            WgpuSampler *s = (WgpuSampler *)hdr;
            if (s->rhi_smp && s->dev && s->dev->rhi_dev) {
                s->dev->rhi_dev->ops->destroy_sampler(s->dev->rhi_dev, s->rhi_smp);
                s->rhi_smp = NULL;
            }
            break;
        }
        case WGPU_OBJ_RENDER_PIPELINE: {
            WgpuRenderPipeline *rp = (WgpuRenderPipeline *)hdr;
            X3dDevice *rhi = (rp->dev && rp->dev->rhi_dev) ? rp->dev->rhi_dev : NULL;
            if (rp->rhi_pipe && rhi) {
                rhi->ops->destroy_render_pipeline(rhi, rp->rhi_pipe);
                rp->rhi_pipe = NULL;
            }
            if (rp->vs && rhi) {
                rhi->ops->destroy_shader(rhi, rp->vs);
                rp->vs = NULL;
            }
            if (rp->fs && rhi) {
                rhi->ops->destroy_shader(rhi, rp->fs);
                rp->fs = NULL;
            }
            break;
        }
        case WGPU_OBJ_COMPUTE_PIPELINE: {
            WgpuComputePipeline *cp = (WgpuComputePipeline *)hdr;
            X3dDevice *rhi = (cp->dev && cp->dev->rhi_dev) ? cp->dev->rhi_dev : NULL;
            if (cp->rhi_pipe && rhi) {
                rhi->ops->destroy_compute_pipeline(rhi, cp->rhi_pipe);
                cp->rhi_pipe = NULL;
            }
            if (cp->cs && rhi) {
                rhi->ops->destroy_shader(rhi, cp->cs);
                cp->cs = NULL;
            }
            break;
        }
        case WGPU_OBJ_QUERY_SET: {
            WgpuQuerySet *qs = (WgpuQuerySet *)hdr;
            if (qs->rhi_qs && qs->dev && qs->dev->rhi_dev) {
                qs->dev->rhi_dev->ops->destroy_query_set(qs->dev->rhi_dev, qs->rhi_qs);
                qs->rhi_qs = NULL;
            }
            qs->destroyed = true;
            break;
        }
        case WGPU_OBJ_CANVAS_CTX: {
            WgpuCanvasCtx *cc = (WgpuCanvasCtx *)hdr;
            if (cc->wgpu) {
                cc->wgpu->js_cctx = NULL;
                cc->wgpu = NULL;
            }
            break;
        }
        default:
            break;
    }
}

static void wgpu_obj_release_full(WgpuObjHeader *hdr, JSRuntime *rt)
{
    if (!hdr) return;
    if (--hdr->ref_count > 0u) return;

    if (hdr->state) {
        if (hdr->prev) hdr->prev->next = hdr->next;
        else hdr->state->objs_head = hdr->next;
        if (hdr->next) hdr->next->prev = hdr->prev;
        hdr->state = NULL;
    }

    wgpu_obj_teardown_rhi_and_js(hdr, NULL, rt);
    Aster *owner = hdr->owner;

    switch (hdr->kind) {
        case WGPU_OBJ_DEVICE:
            break;
        case WGPU_OBJ_BUFFER: {
            WgpuBuffer *b = (WgpuBuffer *)hdr;
            wgpu_obj_release(b->dev);
            break;
        }
        case WGPU_OBJ_TEXTURE: {
            WgpuTexture *t = (WgpuTexture *)hdr;
            wgpu_obj_release(t->dev);
            break;
        }
        case WGPU_OBJ_TEXTURE_VIEW: {
            WgpuTextureView *v = (WgpuTextureView *)hdr;
            wgpu_obj_release(v->tex);
            wgpu_obj_release(v->dev);
            break;
        }
        case WGPU_OBJ_SAMPLER: {
            WgpuSampler *s = (WgpuSampler *)hdr;
            wgpu_obj_release(s->dev);
            break;
        }
        case WGPU_OBJ_SHADER_MODULE: {
            WgpuShaderModule *sm = (WgpuShaderModule *)hdr;
            if (sm->wgsl_code) aster_free(owner, sm->wgsl_code);
            wgpu_obj_release(sm->dev);
            break;
        }
        case WGPU_OBJ_BGL: {
            WgpuBindGroupLayout *bgl = (WgpuBindGroupLayout *)hdr;
            if (bgl->entries) aster_free(owner, bgl->entries);
            wgpu_obj_release(bgl->dev);
            break;
        }
        case WGPU_OBJ_PIPELINE_LAYOUT: {
            WgpuPipelineLayout *pl = (WgpuPipelineLayout *)hdr;
            for (uint32_t i = 0u; i < pl->bgl_count; ++i) wgpu_obj_release(pl->bgls[i]);
            wgpu_obj_release(pl->dev);
            break;
        }
        case WGPU_OBJ_BIND_GROUP: {
            WgpuBindGroup *bg = (WgpuBindGroup *)hdr;
            if (bg->entries) {
                for (uint32_t i = 0u; i < bg->entry_count; ++i) {
                    wgpu_obj_release(bg->entries[i].buf);
                    wgpu_obj_release(bg->entries[i].sampler);
                    wgpu_obj_release(bg->entries[i].view);
                }
                aster_free(owner, bg->entries);
            }
            wgpu_obj_release(bg->layout);
            wgpu_obj_release(bg->dev);
            break;
        }
        case WGPU_OBJ_RENDER_PIPELINE: {
            WgpuRenderPipeline *rp = (WgpuRenderPipeline *)hdr;
            if (rp->refl) aster_free(owner, rp->refl);
            wgpu_obj_release(rp->explicit_layout);
            wgpu_obj_release(rp->dev);
            break;
        }
        case WGPU_OBJ_COMPUTE_PIPELINE: {
            WgpuComputePipeline *cp = (WgpuComputePipeline *)hdr;
            if (cp->refl) aster_free(owner, cp->refl);
            wgpu_obj_release(cp->explicit_layout);
            wgpu_obj_release(cp->dev);
            break;
        }
        case WGPU_OBJ_QUERY_SET: {
            WgpuQuerySet *qs = (WgpuQuerySet *)hdr;
            wgpu_obj_release(qs->dev);
            break;
        }
        case WGPU_OBJ_COMMAND_ENCODER: {
            WgpuCommandEncoder *enc = (WgpuCommandEncoder *)hdr;
            if (enc->cmds) {
                for (uint32_t i = 0u; i < enc->cmd_count; ++i) wgpu_cmd_release_refs(&enc->cmds[i]);
                aster_free(owner, enc->cmds);
            }
            wgpu_obj_release(enc->dev);
            break;
        }
        case WGPU_OBJ_RENDER_PASS: {
            WgpuRenderPass *rp = (WgpuRenderPass *)hdr;
            wgpu_obj_release(rp->occlusion_qs);
            wgpu_obj_release(rp->ts_qs);
            wgpu_obj_release(rp->enc);
            wgpu_obj_release(rp->dev);
            break;
        }
        case WGPU_OBJ_COMPUTE_PASS: {
            WgpuComputePass *cp = (WgpuComputePass *)hdr;
            wgpu_obj_release(cp->ts_qs);
            wgpu_obj_release(cp->enc);
            wgpu_obj_release(cp->dev);
            break;
        }
        case WGPU_OBJ_COMMAND_BUFFER: {
            WgpuCommandBuffer *cb = (WgpuCommandBuffer *)hdr;
            if (cb->cmds) {
                for (uint32_t i = 0u; i < cb->cmd_count; ++i) wgpu_cmd_release_refs(&cb->cmds[i]);
                aster_free(owner, cb->cmds);
            }
            wgpu_obj_release(cb->dev);
            break;
        }
        case WGPU_OBJ_CANVAS_CTX:
            break;
    }
    aster_free(owner, hdr);
}

static void wgpu_obj_release(void *ptr)
{
    wgpu_obj_release_full((WgpuObjHeader *)ptr, NULL);
}

static void wgpu_handle_finalizer(JSRuntime *rt, JSValue val)
{
    WgpuObjHeader *hdr = (WgpuObjHeader *)JS_GetOpaque(val, wgpu_handle_class);
    if (hdr) {
        JS_SetOpaque(val, NULL);
        wgpu_obj_release_full(hdr, rt);
    }
}

static void wgpu_handle_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func)
{
    WgpuObjHeader *hdr = (WgpuObjHeader *)JS_GetOpaque(val, wgpu_handle_class);
    if (!hdr) return;
    if (hdr->kind == WGPU_OBJ_BUFFER) {
        WgpuBuffer *b = (WgpuBuffer *)hdr;
        for (uint32_t i = 0u; i < b->range_count; ++i) {
            if (!JS_IsUndefined(b->ranges[i].ab)) {
                JS_MarkValue(rt, b->ranges[i].ab, mark_func);
            }
        }
    }
}

static JSValue wgpu_wrap_obj(JSContext *ctx, void *obj_ptr)
{
    if (!obj_ptr) return JS_ThrowOutOfMemory(ctx);
    JSValue h = JS_NewObjectClass(ctx, (int)wgpu_handle_class);
    if (JS_IsException(h)) {
        wgpu_obj_release(obj_ptr);
        return h;
    }
    JS_SetOpaque(h, obj_ptr);
    return h;
}

static void *wgpu_unwrap_obj(JSValueConst val, WgpuObjKind expected)
{
    if (!JS_IsObject(val)) return NULL;
    WgpuObjHeader *hdr = (WgpuObjHeader *)JS_GetOpaque(val, wgpu_handle_class);
    if (!hdr || hdr->kind != expected) return NULL;
    return hdr;
}

/* Format, Usage & Dimension Helpers */
static uint32_t wgpu_mip_dim(uint32_t base, uint32_t mip)
{
    uint32_t v = base >> (mip < 31u ? mip : 31u);
    return v ? v : 1u;
}

static bool wgpu_fmt_block_info(X3dTextureFormat fmt, uint32_t *out_bw, uint32_t *out_bh, uint32_t *out_bbytes)
{
    switch (fmt) {
        case X3D_FMT_BC1_RGBA_UNORM:
        case X3D_FMT_BC1_RGBA_UNORM_SRGB:
        case X3D_FMT_ETC2_RGB8_UNORM:
        case X3D_FMT_ETC2_RGB8_UNORM_SRGB:
            *out_bw = 4u; *out_bh = 4u; *out_bbytes = 8u;
            return true;
        case X3D_FMT_BC2_RGBA_UNORM:
        case X3D_FMT_BC3_RGBA_UNORM:
        case X3D_FMT_BC7_RGBA_UNORM:
        case X3D_FMT_ETC2_RGBA8_UNORM:
        case X3D_FMT_ETC2_RGBA8_UNORM_SRGB:
        case X3D_FMT_ASTC_4X4_UNORM:
        case X3D_FMT_ASTC_4X4_UNORM_SRGB:
            *out_bw = 4u; *out_bh = 4u; *out_bbytes = 16u;
            return true;
        default: {
            uint32_t bpp = x3d_format_bytes_per_pixel(fmt);
            if (!bpp) return false;
            *out_bw = 1u; *out_bh = 1u; *out_bbytes = bpp;
            return true;
        }
    }
}

static uint32_t wgpu_map_buf_usage(uint32_t u)
{
    uint32_t out = 0u;
    if (u & WGPU_BUF_USAGE_VERTEX)        out |= X3D_BUF_VERTEX;
    if (u & WGPU_BUF_USAGE_INDEX)         out |= X3D_BUF_INDEX;
    if (u & WGPU_BUF_USAGE_UNIFORM)       out |= X3D_BUF_UNIFORM;
    if (u & WGPU_BUF_USAGE_STORAGE)       out |= X3D_BUF_STORAGE;
    if (u & WGPU_BUF_USAGE_COPY_SRC)      out |= X3D_BUF_COPY_SRC;
    if (u & WGPU_BUF_USAGE_COPY_DST)      out |= X3D_BUF_COPY_DST;
    if (u & WGPU_BUF_USAGE_MAP_READ)      out |= X3D_BUF_MAP_READ;
    if (u & WGPU_BUF_USAGE_MAP_WRITE)     out |= X3D_BUF_MAP_WRITE;
    if (u & WGPU_BUF_USAGE_QUERY_RESOLVE) out |= X3D_BUF_QUERY_RESOLVE;
    if (u & WGPU_BUF_USAGE_INDIRECT)      out |= X3D_BUF_COPY_SRC;
    return out;
}

static X3dTargetLang wgpu_rhi_target_lang(const X3dDevice *rhi)
{
    if (!rhi) return X3D_TARGET_MSL;
    if (rhi->kind == X3D_BACKEND_VULKAN) return X3D_TARGET_SPIRV;
    if (rhi->kind == X3D_BACKEND_GLES) return X3D_TARGET_GLSL_ES3;
    if (rhi->kind == X3D_BACKEND_GL) return X3D_TARGET_GLSL_330;
    return X3D_TARGET_MSL;
}

static uint32_t wgpu_map_tex_usage(uint32_t u)
{
    uint32_t out = 0u;
    if (u & WGPU_TEX_USAGE_COPY_SRC)          out |= X3D_TEX_COPY_SRC;
    if (u & WGPU_TEX_USAGE_COPY_DST)          out |= X3D_TEX_COPY_DST;
    if (u & WGPU_TEX_USAGE_TEXTURE_BINDING)   out |= X3D_TEX_SAMPLED;
    if (u & WGPU_TEX_USAGE_STORAGE_BINDING)   out |= X3D_TEX_STORAGE;
    if (u & WGPU_TEX_USAGE_RENDER_ATTACHMENT) out |= X3D_TEX_RENDER_ATTACHMENT;
    return out;
}

/* WGSL Pre-scanner & Diagnostics */
static bool wgpu_is_ident_ch(unsigned char c, bool first)
{
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') return true;
    return !first && (c >= '0' && c <= '9');
}

static size_t wgpu_skip_ws_and_comments(const char *s, size_t len, size_t i)
{
    while (i < len) {
        unsigned char c = (unsigned char)s[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f') {
            i++;
            continue;
        }
        if (c == '/' && i + 1u < len && s[i + 1u] == '/') {
            i += 2u;
            while (i < len && s[i] != '\n' && s[i] != '\r') i++;
            continue;
        }
        if (c == '/' && i + 1u < len && s[i + 1u] == '*') {
            uint32_t depth = 1u;
            i += 2u;
            while (i < len && depth > 0u) {
                if (s[i] == '/' && i + 1u < len && s[i + 1u] == '*') { depth++; i += 2u; }
                else if (s[i] == '*' && i + 1u < len && s[i + 1u] == '/') { depth--; i += 2u; }
                else i++;
            }
            continue;
        }
        break;
    }
    return i;
}

static bool wgpu_find_first_wgsl_entry(const char *src, size_t len,
                                       X3dShaderStage *out_stage, char out_name[128])
{
    size_t i = 0u;
    bool have_stage = false;
    X3dShaderStage pending_stage = X3D_STAGE_VERTEX;

    while ((i = wgpu_skip_ws_and_comments(src, len, i)) < len) {
        if (src[i] == '@') {
            i = wgpu_skip_ws_and_comments(src, len, i + 1u);
            size_t st = i;
            while (i < len && wgpu_is_ident_ch((unsigned char)src[i], i == st)) i++;
            size_t alen = i - st;
            if (alen == 6u && memcmp(src + st, "vertex", 6u) == 0) {
                have_stage = true;
                pending_stage = X3D_STAGE_VERTEX;
            } else if (alen == 8u && memcmp(src + st, "fragment", 8u) == 0) {
                have_stage = true;
                pending_stage = X3D_STAGE_FRAGMENT;
            } else if (alen == 7u && memcmp(src + st, "compute", 7u) == 0) {
                have_stage = true;
                pending_stage = X3D_STAGE_COMPUTE;
            }
            i = wgpu_skip_ws_and_comments(src, len, i);
            if (i < len && src[i] == '(') {
                uint32_t pd = 1u;
                i++;
                while (i < len && pd > 0u) {
                    if (src[i] == '(') pd++;
                    else if (src[i] == ')') pd--;
                    i++;
                }
            }
            continue;
        }
        if (wgpu_is_ident_ch((unsigned char)src[i], true)) {
            size_t st = i;
            while (i < len && wgpu_is_ident_ch((unsigned char)src[i], false)) i++;
            size_t ilen = i - st;
            if (ilen == 2u && memcmp(src + st, "fn", 2u) == 0) {
                i = wgpu_skip_ws_and_comments(src, len, i);
                size_t fn_st = i;
                while (i < len && wgpu_is_ident_ch((unsigned char)src[i], i == fn_st)) i++;
                size_t fn_len = i - fn_st;
                if (have_stage && fn_len > 0u && fn_len < 127u) {
                    memcpy(out_name, src + fn_st, fn_len);
                    out_name[fn_len] = '\0';
                    *out_stage = pending_stage;
                    return true;
                }
                have_stage = false;
            } else {
                have_stage = false;
            }
            continue;
        }
        if (src[i] == ';' || src[i] == '{' || src[i] == '}') have_stage = false;
        i++;
    }
    return false;
}

static void wgpu_line_span(const char *src, size_t len, uint32_t target_line,
                           uint32_t *out_offset, uint32_t *out_line_len)
{
    uint32_t cur_line = 1u;
    size_t i = 0u;
    while (i < len && cur_line < target_line) {
        if (src[i] == '\r') {
            i++;
            if (i < len && src[i] == '\n') i++;
            cur_line++;
        } else if (src[i] == '\n') {
            i++;
            cur_line++;
        } else {
            i++;
        }
    }
    size_t start = i;
    while (i < len && src[i] != '\n' && src[i] != '\r') i++;
    *out_offset = (uint32_t)start;
    *out_line_len = (uint32_t)(i - start);
}

static JSValue wgpu_build_diagnostics_js(JSContext *ctx, const char *src, size_t src_len,
                                         const char *info_log, bool had_error)
{
    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) return arr;
    if (!info_log || !info_log[0]) {
        if (had_error) {
            JSValue m = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, m, "message", JS_NewString(ctx, "WGSL compilation failed"));
            JS_SetPropertyStr(ctx, m, "type", JS_NewString(ctx, "error"));
            JS_SetPropertyStr(ctx, m, "lineNum", JS_NewUint32(ctx, 1u));
            JS_SetPropertyStr(ctx, m, "linePos", JS_NewUint32(ctx, 1u));
            JS_SetPropertyStr(ctx, m, "offset", JS_NewUint32(ctx, 0u));
            JS_SetPropertyStr(ctx, m, "length", JS_NewUint32(ctx, 0u));
            JS_DefinePropertyValueUint32(ctx, arr, 0u, m, JS_PROP_C_W_E);
        }
        return arr;
    }

    uint32_t idx = 0u;
    const char *p = info_log;
    while (*p) {
        const char *eol = p;
        while (*eol && *eol != '\n' && *eol != '\r') eol++;
        size_t llen = (size_t)(eol - p);
        if (llen > 0u) {
            uint32_t line_num = 1u;
            const char *msg_start = p;
            size_t msg_len = llen;
            const char *type_str = "error";

            if (llen > 5u && memcmp(p, "WGSL:", 5u) == 0) {
                const char *q = p + 5u;
                uint32_t parsed = 0u;
                while (q < eol && *q >= '0' && *q <= '9') {
                    parsed = parsed * 10u + (uint32_t)(*q - '0');
                    q++;
                }
                if (parsed > 0u) line_num = parsed;
                if (q < eol && *q == ':') q++;
                while (q < eol && *q == ' ') q++;
                if ((size_t)(eol - q) >= 7u && memcmp(q, "error: ", 7u) == 0) {
                    q += 7u;
                    type_str = "error";
                } else if ((size_t)(eol - q) >= 9u && memcmp(q, "warning: ", 9u) == 0) {
                    q += 9u;
                    type_str = "warning";
                }
                msg_start = q;
                msg_len = (size_t)(eol - q);
            }

            uint32_t off = 0u, span = 0u;
            wgpu_line_span(src, src_len, line_num, &off, &span);

            JSValue m = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, m, "message", JS_NewStringLen(ctx, msg_start, msg_len));
            JS_SetPropertyStr(ctx, m, "type", JS_NewString(ctx, type_str));
            JS_SetPropertyStr(ctx, m, "lineNum", JS_NewUint32(ctx, line_num));
            JS_SetPropertyStr(ctx, m, "linePos", JS_NewUint32(ctx, 1u));
            JS_SetPropertyStr(ctx, m, "offset", JS_NewUint32(ctx, off));
            JS_SetPropertyStr(ctx, m, "length", JS_NewUint32(ctx, span));
            JS_DefinePropertyValueUint32(ctx, arr, idx++, m, JS_PROP_C_W_E);
        }
        p = eol;
        while (*p == '\n' || *p == '\r') p++;
    }
    return arr;
}

static bool wgpu_merge_reflection(Aster *owner, WgpuReflEntry **io_entries, uint32_t *io_count,
                                  const X3dShaderReflection *refl, uint32_t stage_bit)
{
    if (!refl) return true;
    uint32_t max_add = refl->block_count + refl->uniform_count;
    if (max_add == 0u) return true;

    uint32_t cur_n = *io_count;
    WgpuReflEntry *buf = (WgpuReflEntry *)aster_allocate(
        owner, (size_t)(cur_n + max_add) * sizeof(WgpuReflEntry));
    if (!buf) return false;
    if (cur_n > 0u && *io_entries) {
        memcpy(buf, *io_entries, (size_t)cur_n * sizeof(WgpuReflEntry));
        aster_free(owner, *io_entries);
    }
    *io_entries = buf;

    for (uint32_t b = 0u; b < refl->block_count; ++b) {
        const X3dReflBlock *blk = &refl->blocks[b];
        uint8_t sub = blk->is_storage ? (blk->read_only ? 2u : 1u) : 0u;
        bool merged = false;
        for (uint32_t i = 0u; i < cur_n; ++i) {
            if (buf[i].group == blk->group && buf[i].binding == blk->binding && buf[i].kind == 1u) {
                buf[i].visibility |= stage_bit;
                if (blk->byte_size > buf[i].min_size) buf[i].min_size = blk->byte_size;
                if (sub == 1u) buf[i].sub_type = 1u;
                merged = true;
                break;
            }
        }
        if (!merged) {
            buf[cur_n++] = (WgpuReflEntry){
                .group = blk->group, .binding = blk->binding, .visibility = stage_bit,
                .kind = 1u, .sub_type = sub, .slot = 0u, .min_size = blk->byte_size
            };
        }
    }

    for (uint32_t u = 0u; u < refl->uniform_count; ++u) {
        const X3dReflUniform *ru = &refl->uniforms[u];
        if (ru->ubo_index >= 0) continue;
        uint8_t kind = 0u;
        uint32_t slot = 0u;
        if (ru->type == X3D_REFL_SAMPLER_ONLY && ru->sampler_slot >= 0) {
            kind = 2u;
            slot = (uint32_t)ru->sampler_slot;
        } else if (ru->texture_slot >= 0) {
            kind = 3u;
            slot = (uint32_t)ru->texture_slot;
        } else {
            continue;
        }
        bool merged = false;
        for (uint32_t i = 0u; i < cur_n; ++i) {
            if (buf[i].group == ru->group && buf[i].binding == ru->binding && buf[i].kind == kind) {
                buf[i].visibility |= stage_bit;
                merged = true;
                break;
            }
        }
        if (!merged) {
            buf[cur_n++] = (WgpuReflEntry){
                .group = ru->group, .binding = ru->binding, .visibility = stage_bit,
                .kind = kind, .sub_type = 0u, .slot = slot, .min_size = 0u
            };
        }
    }

    *io_count = cur_n;
    return true;
}

/* Adapter & Device Operations */
static JSValue wgpu_op_query_adapter(JSContext *ctx, WebGpuState *st)
{
    X3dDevice *dev = wgpu_ensure_rhi(st);
    if (!dev) return JS_NULL;

    X3dDeviceCaps caps;
    memset(&caps, 0, sizeof(caps));
    if (dev->ops->get_caps(dev, &caps) != X3D_OK) return JS_NULL;

    JSValue out = JS_NewObject(ctx);
    if (JS_IsException(out)) return out;

    JSValue feats = JS_NewArray(ctx);
    uint32_t fi = 0u;
    if (caps.supports_depth32f_stencil8)
        JS_DefinePropertyValueUint32(ctx, feats, fi++, JS_NewString(ctx, "depth32float-stencil8"), JS_PROP_C_W_E);
    if (caps.supports_float32_filterable)
        JS_DefinePropertyValueUint32(ctx, feats, fi++, JS_NewString(ctx, "float32-filterable"), JS_PROP_C_W_E);
    if (caps.supports_timestamp_query)
        JS_DefinePropertyValueUint32(ctx, feats, fi++, JS_NewString(ctx, "timestamp-query"), JS_PROP_C_W_E);
    if (caps.supports_bc_compression)
        JS_DefinePropertyValueUint32(ctx, feats, fi++, JS_NewString(ctx, "texture-compression-bc"), JS_PROP_C_W_E);
    if (caps.supports_etc2_compression)
        JS_DefinePropertyValueUint32(ctx, feats, fi++, JS_NewString(ctx, "texture-compression-etc2"), JS_PROP_C_W_E);
    if (caps.supports_astc_compression)
        JS_DefinePropertyValueUint32(ctx, feats, fi++, JS_NewString(ctx, "texture-compression-astc"), JS_PROP_C_W_E);
    if (dev->kind == X3D_BACKEND_METAL || dev->kind == X3D_BACKEND_VULKAN)
        JS_DefinePropertyValueUint32(ctx, feats, fi++, JS_NewString(ctx, "bgra8unorm-storage"), JS_PROP_C_W_E);
    JS_DefinePropertyValueUint32(ctx, feats, fi++, JS_NewString(ctx, "rg11b10ufloat-renderable"), JS_PROP_C_W_E);
    JS_SetPropertyStr(ctx, out, "features", feats);

    JSValue lim = JS_NewObject(ctx);
    uint32_t max2d = caps.max_texture_2d ? caps.max_texture_2d : 8192u;
    uint32_t max3d = caps.max_texture_3d ? caps.max_texture_3d : 2048u;
    uint32_t max_layers = caps.max_array_layers ? caps.max_array_layers : 256u;
    uint32_t max_ca = caps.max_color_attachments ? caps.max_color_attachments : 8u;
    if (max_ca > X3D_MAX_COLOR_ATTACHMENTS) max_ca = X3D_MAX_COLOR_ATTACHMENTS;
    uint32_t max_vb = caps.max_vertex_buffers ? caps.max_vertex_buffers : 8u;
    if (max_vb > X3D_MAX_VERTEX_BUFFERS) max_vb = X3D_MAX_VERTEX_BUFFERS;
    uint32_t max_va = caps.max_vertex_attribs ? caps.max_vertex_attribs : 16u;
    if (max_va > X3D_MAX_VERTEX_ATTRIBS) max_va = X3D_MAX_VERTEX_ATTRIBS;
    uint32_t max_ubo = caps.max_uniform_block_bytes ? caps.max_uniform_block_bytes : 65536u;
    double max_ssbo = caps.max_storage_buffer_bytes ? (double)caps.max_storage_buffer_bytes : 134217728.0;
    double max_buf = max_ssbo > 268435456.0 ? max_ssbo : 268435456.0;

    JS_SetPropertyStr(ctx, lim, "maxTextureDimension1D", JS_NewUint32(ctx, max2d));
    JS_SetPropertyStr(ctx, lim, "maxTextureDimension2D", JS_NewUint32(ctx, max2d));
    JS_SetPropertyStr(ctx, lim, "maxTextureDimension3D", JS_NewUint32(ctx, max3d));
    JS_SetPropertyStr(ctx, lim, "maxTextureArrayLayers", JS_NewUint32(ctx, max_layers));
    JS_SetPropertyStr(ctx, lim, "maxBindGroups", JS_NewUint32(ctx, 4u));
    JS_SetPropertyStr(ctx, lim, "maxBindGroupsPlusVertexBuffers", JS_NewUint32(ctx, 24u));
    JS_SetPropertyStr(ctx, lim, "maxBindingsPerBindGroup", JS_NewUint32(ctx, 1000u));
    JS_SetPropertyStr(ctx, lim, "maxDynamicUniformBuffersPerPipelineLayout", JS_NewUint32(ctx, 8u));
    JS_SetPropertyStr(ctx, lim, "maxDynamicStorageBuffersPerPipelineLayout", JS_NewUint32(ctx, 4u));
    JS_SetPropertyStr(ctx, lim, "maxSampledTexturesPerShaderStage", JS_NewUint32(ctx, 16u));
    JS_SetPropertyStr(ctx, lim, "maxSamplersPerShaderStage", JS_NewUint32(ctx, 16u));
    JS_SetPropertyStr(ctx, lim, "maxStorageBuffersPerShaderStage",
                      JS_NewUint32(ctx, (caps.supports_compute || caps.max_storage_buffer_bytes > 0u) ? 8u : 0u));
    JS_SetPropertyStr(ctx, lim, "maxStorageTexturesPerShaderStage",
                      JS_NewUint32(ctx, caps.supports_compute ? 4u : 0u));
    JS_SetPropertyStr(ctx, lim, "maxUniformBuffersPerShaderStage", JS_NewUint32(ctx, 12u));
    JS_SetPropertyStr(ctx, lim, "maxUniformBufferBindingSize", JS_NewUint32(ctx, max_ubo));
    JS_SetPropertyStr(ctx, lim, "maxStorageBufferBindingSize", JS_NewFloat64(ctx, max_ssbo));
    JS_SetPropertyStr(ctx, lim, "minUniformBufferOffsetAlignment", JS_NewUint32(ctx, 256u));
    JS_SetPropertyStr(ctx, lim, "minStorageBufferOffsetAlignment", JS_NewUint32(ctx, 256u));
    JS_SetPropertyStr(ctx, lim, "maxVertexBuffers", JS_NewUint32(ctx, max_vb));
    JS_SetPropertyStr(ctx, lim, "maxBufferSize", JS_NewFloat64(ctx, max_buf));
    JS_SetPropertyStr(ctx, lim, "maxVertexAttributes", JS_NewUint32(ctx, max_va));
    JS_SetPropertyStr(ctx, lim, "maxVertexBufferArrayStride", JS_NewUint32(ctx, 2048u));
    JS_SetPropertyStr(ctx, lim, "maxInterStageShaderComponents", JS_NewUint32(ctx, 64u));
    JS_SetPropertyStr(ctx, lim, "maxInterStageShaderVariables", JS_NewUint32(ctx, 16u));
    JS_SetPropertyStr(ctx, lim, "maxColorAttachments", JS_NewUint32(ctx, max_ca));
    JS_SetPropertyStr(ctx, lim, "maxColorAttachmentBytesPerSample", JS_NewUint32(ctx, 32u));
    JS_SetPropertyStr(ctx, lim, "maxComputeWorkgroupStorageSize",
                      JS_NewUint32(ctx, caps.max_compute_shared_bytes ? caps.max_compute_shared_bytes : 16384u));
    JS_SetPropertyStr(ctx, lim, "maxComputeInvocationsPerWorkgroup",
                      JS_NewUint32(ctx, caps.max_compute_invocations ? caps.max_compute_invocations : 256u));
    JS_SetPropertyStr(ctx, lim, "maxComputeWorkgroupSizeX",
                      JS_NewUint32(ctx, caps.max_compute_workgroup_size[0] ? caps.max_compute_workgroup_size[0] : 256u));
    JS_SetPropertyStr(ctx, lim, "maxComputeWorkgroupSizeY",
                      JS_NewUint32(ctx, caps.max_compute_workgroup_size[1] ? caps.max_compute_workgroup_size[1] : 256u));
    JS_SetPropertyStr(ctx, lim, "maxComputeWorkgroupSizeZ",
                      JS_NewUint32(ctx, caps.max_compute_workgroup_size[2] ? caps.max_compute_workgroup_size[2] : 64u));
    JS_SetPropertyStr(ctx, lim, "maxComputeWorkgroupsPerDimension", JS_NewUint32(ctx, 65535u));
    JS_SetPropertyStr(ctx, out, "limits", lim);

    char vendor_lc[64];
    size_t vi = 0u;
    for (; vi + 1u < sizeof(vendor_lc) && caps.vendor_name[vi]; ++vi) {
        unsigned char c = (unsigned char)caps.vendor_name[vi];
        vendor_lc[vi] = (char)tolower(c);
    }
    vendor_lc[vi] = '\0';
    const char *arch = (dev->kind == X3D_BACKEND_METAL) ? "metal" :
                       ((dev->kind == X3D_BACKEND_VULKAN) ? "vulkan" : "opengl");
    char desc_buf[208];
    snprintf(desc_buf, sizeof(desc_buf), "%s (%s)",
             caps.renderer_name[0] ? caps.renderer_name : "GPU",
             caps.api_version[0] ? caps.api_version : arch);

    JSValue info = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, info, "vendor", JS_NewString(ctx, vendor_lc[0] ? vendor_lc : "unknown"));
    JS_SetPropertyStr(ctx, info, "architecture", JS_NewString(ctx, arch));
    JS_SetPropertyStr(ctx, info, "device", JS_NewString(ctx, caps.renderer_name));
    JS_SetPropertyStr(ctx, info, "description", JS_NewString(ctx, desc_buf));
    JS_SetPropertyStr(ctx, out, "info", info);

    return out;
}

static JSValue wgpu_op_create_device(JSContext *ctx, WebGpuState *st, uint32_t feat_bits)
{
    X3dDevice *rhi = wgpu_ensure_rhi(st);
    WgpuDevice *dev = (WgpuDevice *)wgpu_obj_alloc(st, WGPU_OBJ_DEVICE, sizeof(WgpuDevice));
    if (!dev) return JS_ThrowOutOfMemory(ctx);
    dev->rhi_dev = rhi;
    dev->enabled_features = feat_bits;
    dev->destroyed = (rhi == NULL);
    return wgpu_wrap_obj(ctx, dev);
}

/* Buffer Operations */
static JSValue wgpu_op_create_buffer(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 5) return JS_ThrowTypeError(ctx, "Invalid createBuffer args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    double size_d = 0.0;
    uint32_t usage = 0u;
    if (JS_ToFloat64(ctx, &size_d, argv[2]) < 0 || JS_ToUint32(ctx, &usage, argv[3]) < 0)
        return JS_EXCEPTION;
    bool mapped = JS_ToBool(ctx, argv[4]) != 0;
    uint64_t size = (size_d > 0.0) ? (uint64_t)size_d : 0ULL;

    WgpuBuffer *b = (WgpuBuffer *)wgpu_obj_alloc(st, WGPU_OBJ_BUFFER, sizeof(WgpuBuffer));
    if (!b) {
        if (mapped) return JS_ThrowRangeError(ctx, "Out of memory allocating GPUBuffer");
        wgpu_push_err(st, WGPU_ERR_OOM, "Out of memory allocating GPUBuffer");
        return JS_ThrowOutOfMemory(ctx);
    }
    wgpu_obj_retain(dev);
    b->dev = dev;
    b->size = size;
    b->usage = usage;

    bool valid = !dev->destroyed && dev->rhi_dev != NULL;
    if (usage == 0u || (usage & ~WGPU_BUF_USAGE_ALL_VALID) != 0u) valid = false;
    if ((usage & WGPU_BUF_USAGE_MAP_READ) && (usage & ~(WGPU_BUF_USAGE_MAP_READ | WGPU_BUF_USAGE_COPY_DST)))
        valid = false;
    if ((usage & WGPU_BUF_USAGE_MAP_WRITE) && (usage & ~(WGPU_BUF_USAGE_MAP_WRITE | WGPU_BUF_USAGE_COPY_SRC)))
        valid = false;
    if (!mapped && (size % 4ULL) != 0ULL) valid = false;

    if (!valid) {
        b->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUBufferDescriptor (size=%llu, usage=0x%x)",
                      (unsigned long long)size, usage);
        if (mapped) {
            if (size > 0ULL) {
                b->shadow = (uint8_t *)aster_allocate(st->owner, (size_t)size);
                if (!b->shadow) {
                    wgpu_obj_release(b);
                    return JS_ThrowRangeError(ctx, "Out of memory mapping GPUBuffer at creation");
                }
                memset(b->shadow, 0, (size_t)size);
            }
            b->map_state = 2u;
            b->map_mode = WGPU_MAP_MODE_WRITE;
            b->mapped_at_creation = true;
            b->map_offset = 0ULL;
            b->map_size = size;
        }
        return wgpu_wrap_obj(ctx, b);
    }

    uint64_t rhi_bytes = (size > 0ULL) ? size : 16ULL;
    X3dStatus xst = dev->rhi_dev->ops->create_buffer(
        dev->rhi_dev, rhi_bytes, wgpu_map_buf_usage(usage), NULL, &b->rhi_buf);
    if (xst != X3D_OK || !b->rhi_buf) {
        if (mapped) {
            wgpu_obj_release(b);
            return JS_ThrowRangeError(ctx, "Out of GPU memory creating mapped buffer");
        }
        b->invalid = true;
        wgpu_push_err(st, (xst == X3D_ERR_NOMEM) ? WGPU_ERR_OOM : WGPU_ERR_VALIDATION,
                      "Failed to create GPU buffer (%s)", x3d_status_str(xst));
        return wgpu_wrap_obj(ctx, b);
    }

    if (mapped) {
        if (size > 0ULL) {
            b->shadow = (uint8_t *)aster_allocate(st->owner, (size_t)size);
            if (!b->shadow) {
                wgpu_obj_release(b);
                return JS_ThrowRangeError(ctx, "Out of host memory mapping GPUBuffer at creation");
            }
            memset(b->shadow, 0, (size_t)size);
        }
        b->map_state = 2u;
        b->map_mode = WGPU_MAP_MODE_WRITE;
        b->mapped_at_creation = true;
        b->map_offset = 0ULL;
        b->map_size = size;
    }

    return wgpu_wrap_obj(ctx, b);
}

static JSValue wgpu_op_buf_map_prepare(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 5) return JS_NewUint32(ctx, 0u);
    WgpuBuffer *b = (WgpuBuffer *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_BUFFER);
    if (!b) return JS_NewUint32(ctx, 0u);

    uint32_t mode = 0u;
    double off_d = 0.0, sz_d = 0.0;
    if (JS_ToUint32(ctx, &mode, argv[2]) < 0 ||
        JS_ToFloat64(ctx, &off_d, argv[3]) < 0 ||
        JS_ToFloat64(ctx, &sz_d, argv[4]) < 0) return JS_EXCEPTION;

    uint64_t off = (uint64_t)off_d;
    uint64_t sz = (uint64_t)sz_d;

    if (b->map_state != 0u) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUBuffer is already mapped or pending");
        return JS_NewUint32(ctx, 0u);
    }
    if (b->invalid || b->destroyed || !b->rhi_buf || !b->dev || b->dev->destroyed) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Cannot map invalid or destroyed GPUBuffer");
        return JS_NewUint32(ctx, 0u);
    }
    if (mode != WGPU_MAP_MODE_READ && mode != WGPU_MAP_MODE_WRITE) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUMapMode 0x%x", mode);
        return JS_NewUint32(ctx, 0u);
    }
    if ((mode == WGPU_MAP_MODE_READ && !(b->usage & WGPU_BUF_USAGE_MAP_READ)) ||
        (mode == WGPU_MAP_MODE_WRITE && !(b->usage & WGPU_BUF_USAGE_MAP_WRITE))) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUBuffer usage does not allow requested map mode");
        return JS_NewUint32(ctx, 0u);
    }
    if ((off % 8ULL) != 0ULL || (sz % 4ULL) != 0ULL || off > b->size || sz > b->size - off) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUBuffer.mapAsync unaligned or out-of-bounds range");
        return JS_NewUint32(ctx, 0u);
    }

    uint8_t *shadow = NULL;
    if (sz > 0ULL) {
        shadow = (uint8_t *)aster_allocate(st->owner, (size_t)sz);
        if (!shadow) {
            wgpu_push_err(st, WGPU_ERR_OOM, "Out of memory allocating mapAsync shadow buffer");
            return JS_NewUint32(ctx, 0u);
        }
        if (mode == WGPU_MAP_MODE_READ) {
            X3dStatus xst = b->dev->rhi_dev->ops->read_buffer(
                b->dev->rhi_dev, b->rhi_buf, off, shadow, sz);
            if (xst != X3D_OK) {
                aster_free(st->owner, shadow);
                wgpu_push_err(st, WGPU_ERR_VALIDATION, "Failed to read GPUBuffer (%s)", x3d_status_str(xst));
                return JS_NewUint32(ctx, 0u);
            }
        } else {
            memset(shadow, 0, (size_t)sz);
        }
    }

    if (b->shadow) aster_free(st->owner, b->shadow);
    b->shadow = shadow;
    b->map_state = 1u;
    b->map_mode = (uint8_t)mode;
    b->mapped_at_creation = false;
    b->map_offset = off;
    b->map_size = sz;
    b->map_serial++;
    if (b->map_serial == 0u) b->map_serial = 1u;
    return JS_NewUint32(ctx, b->map_serial);
}

static JSValue wgpu_op_buf_map_commit(JSContext *ctx, int argc, JSValueConst *argv)
{
    if (argc < 3) return JS_FALSE;
    WgpuBuffer *b = (WgpuBuffer *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_BUFFER);
    uint32_t serial = 0u;
    if (!b || JS_ToUint32(ctx, &serial, argv[2]) < 0) return JS_FALSE;
    if (b->map_state != 1u || b->map_serial != serial || b->destroyed) {
        return JS_FALSE;
    }
    b->map_state = 2u;
    return JS_TRUE;
}

static JSValue wgpu_op_buf_get_mapped_range(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 4) return JS_NULL;
    WgpuBuffer *b = (WgpuBuffer *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_BUFFER);
    if (!b || b->map_state != 2u) return JS_NULL;

    double off_d = 0.0, sz_d = 0.0;
    if (JS_ToFloat64(ctx, &off_d, argv[2]) < 0 || JS_ToFloat64(ctx, &sz_d, argv[3]) < 0)
        return JS_EXCEPTION;
    uint64_t off = (uint64_t)off_d;
    uint64_t sz = (uint64_t)sz_d;

    if ((off % 8ULL) != 0ULL || (sz % 4ULL) != 0ULL) return JS_NULL;
    if (off < b->map_offset || sz > (b->map_offset + b->map_size) - off) return JS_NULL;

    for (uint32_t i = 0u; i < b->range_count; ++i) {
        uint64_t r0 = b->ranges[i].offset;
        uint64_t r1 = r0 + b->ranges[i].size;
        uint64_t n0 = off;
        uint64_t n1 = off + sz;
        if (n0 < r1 && r0 < n1) return JS_NULL; /* Overlapping mapped range forbidden */
    }

    if (b->range_count >= b->range_cap) {
        uint32_t ncap = b->range_cap ? b->range_cap * 2u : 4u;
        WgpuMappedRange *nr = (WgpuMappedRange *)aster_allocate(
            st->owner, (size_t)ncap * sizeof(WgpuMappedRange));
        if (!nr) return JS_ThrowOutOfMemory(ctx);
        if (b->range_count > 0u && b->ranges) {
            memcpy(nr, b->ranges, (size_t)b->range_count * sizeof(WgpuMappedRange));
            aster_free(st->owner, b->ranges);
        }
        b->ranges = nr;
        b->range_cap = ncap;
    }

    static const uint8_t zero_byte = 0u;
    const uint8_t *init_src = (sz > 0ULL && b->shadow)
                                  ? (b->shadow + (size_t)(off - b->map_offset))
                                  : &zero_byte;
    JSValue ab = JS_NewArrayBufferCopy(ctx, init_src, (size_t)sz);
    if (JS_IsException(ab)) return ab;

    b->ranges[b->range_count++] = (WgpuMappedRange){
        .ab = JS_DupValue(ctx, ab),
        .offset = off,
        .size = sz
    };
    return ab;
}

static void wgpu_buf_unmap_internal(JSContext *ctx, WgpuBuffer *b, bool flush_writes)
{
    if (!b || b->map_state == 0u) return;
    if (b->map_state == 2u && flush_writes && !b->invalid && !b->destroyed &&
        b->rhi_buf && b->dev && b->dev->rhi_dev &&
        (b->mapped_at_creation || (b->map_mode & WGPU_MAP_MODE_WRITE))) {
        if (b->map_size > 0ULL && b->shadow) {
            for (uint32_t i = 0u; i < b->range_count; ++i) {
                size_t ab_sz = 0u;
                uint8_t *ptr = JS_GetArrayBuffer(ctx, &ab_sz, b->ranges[i].ab);
                if (!ptr) {
                    if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));
                    continue;
                }
                size_t copy_n = (size_t)b->ranges[i].size;
                if (copy_n > ab_sz) copy_n = ab_sz;
                if (copy_n > 0u) {
                    memcpy(b->shadow + (size_t)(b->ranges[i].offset - b->map_offset), ptr, copy_n);
                }
            }
            (void)b->dev->rhi_dev->ops->write_buffer(
                b->dev->rhi_dev, b->rhi_buf, b->map_offset, b->shadow, b->map_size);
        }
    }
    wgpu_buf_release_ranges(ctx, JS_GetRuntime(ctx), b, true);
    if (b->shadow) {
        aster_free(b->hdr.owner, b->shadow);
        b->shadow = NULL;
    }
    b->map_state = 0u;
    b->map_mode = 0u;
    b->mapped_at_creation = false;
    b->map_serial++;
}

/* Texture, View, Sampler & QuerySet Operations */
static JSValue wgpu_op_create_texture(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 10) return JS_ThrowTypeError(ctx, "Invalid createTexture args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    uint32_t w = 0u, h = 0u, layers = 0u, mips = 1u, samples = 1u, dim_code = 2u, fmt_u = 0u, usage = 0u;
    if (JS_ToUint32(ctx, &w, argv[2]) < 0 || JS_ToUint32(ctx, &h, argv[3]) < 0 ||
        JS_ToUint32(ctx, &layers, argv[4]) < 0 || JS_ToUint32(ctx, &mips, argv[5]) < 0 ||
        JS_ToUint32(ctx, &samples, argv[6]) < 0 || JS_ToUint32(ctx, &dim_code, argv[7]) < 0 ||
        JS_ToUint32(ctx, &fmt_u, argv[8]) < 0 || JS_ToUint32(ctx, &usage, argv[9]) < 0) {
        return JS_EXCEPTION;
    }

    WgpuTexture *t = (WgpuTexture *)wgpu_obj_alloc(st, WGPU_OBJ_TEXTURE, sizeof(WgpuTexture));
    if (!t) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(dev);
    t->dev = dev;
    t->wgpu_usage = usage;
    t->wgpu_dim = (uint8_t)dim_code;

    X3dTextureFormat fmt = (fmt_u < (uint32_t)X3D_FMT_COUNT) ? (X3dTextureFormat)fmt_u : X3D_FMT_UNDEFINED;
    X3dTextureDim rhi_dim = X3D_TEX_DIM_RHI_2D;
    if (dim_code == 3u) {
        rhi_dim = X3D_TEX_DIM_RHI_3D;
    } else if (dim_code == 2u && layers > 1u) {
        if (layers == 6u && w == h && samples == 1u) rhi_dim = X3D_TEX_DIM_RHI_CUBE;
        else rhi_dim = X3D_TEX_DIM_RHI_2D_ARRAY;
    }

    t->desc = (X3dTextureDesc){
        .dim = rhi_dim,
        .format = fmt,
        .width = w,
        .height = h,
        .depth_or_array_layers = layers,
        .mip_level_count = mips,
        .sample_count = samples,
        .usage = wgpu_map_tex_usage(usage)
    };

    bool valid = !dev->destroyed && dev->rhi_dev != NULL;
    if (w == 0u || h == 0u || layers == 0u || mips == 0u || fmt == X3D_FMT_UNDEFINED) valid = false;
    if (usage == 0u || (usage & ~WGPU_TEX_USAGE_ALL_VALID) != 0u) valid = false;
    if (samples != 1u && samples != 4u) valid = false;
    if (samples > 1u && (mips > 1u || layers > 1u || dim_code != 2u)) valid = false;
    if (dim_code == 1u && (h != 1u || layers != 1u || samples != 1u)) valid = false;
    {
        uint32_t max_dim = w > h ? w : h;
        if (dim_code == 3u && layers > max_dim) max_dim = layers;
        uint32_t max_mips = 1u;
        while ((max_dim >> max_mips) > 0u) max_mips++;
        if (mips > max_mips) valid = false;
    }
    if (fmt == X3D_FMT_DEPTH32_FLOAT_STENCIL8 && !(dev->enabled_features & WGPU_FEAT_DEPTH32F_STENCIL8))
        valid = false;
    if ((fmt >= X3D_FMT_BC1_RGBA_UNORM && fmt <= X3D_FMT_BC7_RGBA_UNORM) &&
        !(dev->enabled_features & WGPU_FEAT_BC)) valid = false;
    if ((fmt >= X3D_FMT_ETC2_RGB8_UNORM && fmt <= X3D_FMT_ETC2_RGBA8_UNORM_SRGB) &&
        !(dev->enabled_features & WGPU_FEAT_ETC2)) valid = false;
    if ((fmt >= X3D_FMT_ASTC_4X4_UNORM && fmt <= X3D_FMT_ASTC_4X4_UNORM_SRGB) &&
        !(dev->enabled_features & WGPU_FEAT_ASTC)) valid = false;

    if (!valid) {
        t->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUTextureDescriptor (%ux%ux%u, fmt=%u, usage=0x%x)",
                      w, h, layers, fmt_u, usage);
        return wgpu_wrap_obj(ctx, t);
    }

    X3dStatus xst = dev->rhi_dev->ops->create_texture(dev->rhi_dev, &t->desc, &t->rhi_tex);
    if (xst != X3D_OK || !t->rhi_tex) {
        t->invalid = true;
        wgpu_push_err(st, (xst == X3D_ERR_NOMEM) ? WGPU_ERR_OOM : WGPU_ERR_VALIDATION,
                      "Failed to create GPUTexture (%s)", x3d_status_str(xst));
    }
    return wgpu_wrap_obj(ctx, t);
}

static JSValue wgpu_op_create_texture_view(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 9) return JS_ThrowTypeError(ctx, "Invalid createView args");
    WgpuTexture *t = (WgpuTexture *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_TEXTURE);
    if (!t) return JS_ThrowTypeError(ctx, "Invalid GPUTexture");

    uint32_t fmt_u = 0u, vdim = 0u, aspect = 0u, bmip = 0u, mcnt = 0u, blay = 0u, lcnt = 0u;
    if (JS_ToUint32(ctx, &fmt_u, argv[2]) < 0 || JS_ToUint32(ctx, &vdim, argv[3]) < 0 ||
        JS_ToUint32(ctx, &aspect, argv[4]) < 0 || JS_ToUint32(ctx, &bmip, argv[5]) < 0 ||
        JS_ToUint32(ctx, &mcnt, argv[6]) < 0 || JS_ToUint32(ctx, &blay, argv[7]) < 0 ||
        JS_ToUint32(ctx, &lcnt, argv[8]) < 0) return JS_EXCEPTION;

    WgpuTextureView *v = (WgpuTextureView *)wgpu_obj_alloc(st, WGPU_OBJ_TEXTURE_VIEW, sizeof(WgpuTextureView));
    if (!v) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(t->dev);
    wgpu_obj_retain(t);
    v->dev = t->dev;
    v->tex = t;
    v->format = (fmt_u != 0u && fmt_u < (uint32_t)X3D_FMT_COUNT) ? (X3dTextureFormat)fmt_u : t->desc.format;
    v->aspect = (uint8_t)aspect;

    uint32_t tot_mips = t->desc.mip_level_count ? t->desc.mip_level_count : 1u;
    uint32_t tot_layers = (t->wgpu_dim == 3u) ? 1u : (t->desc.depth_or_array_layers ? t->desc.depth_or_array_layers : 1u);

    if (t->invalid || t->destroyed || bmip >= tot_mips || blay >= tot_layers) {
        v->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUTextureView subresource range");
        return wgpu_wrap_obj(ctx, v);
    }

    uint32_t eff_mips = (mcnt == 0u) ? (tot_mips - bmip) : mcnt;
    uint32_t eff_layers = (lcnt == 0u) ? (tot_layers - blay) : lcnt;
    if (bmip + eff_mips > tot_mips || blay + eff_layers > tot_layers) {
        v->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUTextureView mip/layer count exceeds texture bounds");
        return wgpu_wrap_obj(ctx, v);
    }
    if (vdim == 4u && eff_layers != 6u) {
        v->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Cube GPUTextureView requires 6 array layers");
        return wgpu_wrap_obj(ctx, v);
    }

    if (vdim == 0u) {
        if (t->wgpu_dim == 1u) vdim = 1u;
        else if (t->wgpu_dim == 3u) vdim = 6u;
        else vdim = (eff_layers > 1u) ? 3u : 2u;
    }

    v->view_dim = (uint8_t)vdim;
    v->base_mip = bmip;
    v->mip_count = eff_mips;
    v->base_layer = blay;
    v->layer_count = eff_layers;
    return wgpu_wrap_obj(ctx, v);
}

static JSValue wgpu_op_create_sampler(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 12) return JS_ThrowTypeError(ctx, "Invalid createSampler args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    uint32_t au = 0u, av = 0u, aw = 0u, mag_f = 0u, min_f = 0u, mip_f = 0u, aniso = 1u;
    int32_t cmp = -1;
    double lod_min = 0.0, lod_max = 32.0;
    if (JS_ToUint32(ctx, &au, argv[2]) < 0 || JS_ToUint32(ctx, &av, argv[3]) < 0 ||
        JS_ToUint32(ctx, &aw, argv[4]) < 0 || JS_ToUint32(ctx, &mag_f, argv[5]) < 0 ||
        JS_ToUint32(ctx, &min_f, argv[6]) < 0 || JS_ToUint32(ctx, &mip_f, argv[7]) < 0 ||
        JS_ToFloat64(ctx, &lod_min, argv[8]) < 0 || JS_ToFloat64(ctx, &lod_max, argv[9]) < 0 ||
        JS_ToInt32(ctx, &cmp, argv[10]) < 0 || JS_ToUint32(ctx, &aniso, argv[11]) < 0) {
        return JS_EXCEPTION;
    }

    WgpuSampler *s = (WgpuSampler *)wgpu_obj_alloc(st, WGPU_OBJ_SAMPLER, sizeof(WgpuSampler));
    if (!s) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(dev);
    s->dev = dev;
    s->is_comparison = (cmp >= 0);

    if (dev->destroyed || !dev->rhi_dev || lod_min < 0.0 || lod_max < lod_min || aniso < 1u) {
        s->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUSamplerDescriptor");
        return wgpu_wrap_obj(ctx, s);
    }
    if (aniso > 1u && (mag_f != 1u || min_f != 1u || mip_f != 1u)) {
        s->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "maxAnisotropy > 1 requires linear min/mag/mipmap filters");
        return wgpu_wrap_obj(ctx, s);
    }

    X3dSamplerDesc sd;
    memset(&sd, 0, sizeof(sd));
    sd.address_u = (X3dAddressMode)au;
    sd.address_v = (X3dAddressMode)av;
    sd.address_w = (X3dAddressMode)aw;
    sd.mag_filter = (X3dFilterMode)mag_f;
    sd.min_filter = (X3dFilterMode)min_f;
    sd.mipmap_filter = (X3dFilterMode)mip_f;
    sd.use_mipmaps = (lod_max > 0.0);
    sd.lod_min_clamp = (float)lod_min;
    sd.lod_max_clamp = (float)lod_max;
    sd.compare_enable = (cmp >= 0);
    sd.compare = (cmp >= 0) ? (X3dCompareFunc)cmp : X3D_CMP_ALWAYS;
    sd.max_anisotropy = (uint16_t)(aniso > 16u ? 16u : aniso);

    if (dev->rhi_dev->ops->create_sampler(dev->rhi_dev, &sd, &s->rhi_smp) != X3D_OK || !s->rhi_smp) {
        s->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Failed to create GPUSampler");
    }
    return wgpu_wrap_obj(ctx, s);
}

static JSValue wgpu_op_create_query_set(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 4) return JS_ThrowTypeError(ctx, "Invalid createQuerySet args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    uint32_t qtype = 0u, count = 0u;
    if (JS_ToUint32(ctx, &qtype, argv[2]) < 0 || JS_ToUint32(ctx, &count, argv[3]) < 0)
        return JS_EXCEPTION;

    WgpuQuerySet *qs = (WgpuQuerySet *)wgpu_obj_alloc(st, WGPU_OBJ_QUERY_SET, sizeof(WgpuQuerySet));
    if (!qs) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(dev);
    qs->dev = dev;
    qs->type = (qtype == 1u) ? X3D_QUERY_TIMESTAMP : X3D_QUERY_OCCLUSION;
    qs->count = count;

    bool valid = !dev->destroyed && dev->rhi_dev != NULL && count <= 4096u;
    if (qs->type == X3D_QUERY_TIMESTAMP && !(dev->enabled_features & WGPU_FEAT_TIMESTAMP_QUERY))
        valid = false;

    if (!valid) {
        qs->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUQuerySetDescriptor");
        return wgpu_wrap_obj(ctx, qs);
    }

    if (count > 0u) {
        X3dStatus xst = dev->rhi_dev->ops->create_query_set(dev->rhi_dev, qs->type, count, &qs->rhi_qs);
        if (xst != X3D_OK || !qs->rhi_qs) {
            qs->invalid = true;
            wgpu_push_err(st, WGPU_ERR_VALIDATION, "Failed to create GPUQuerySet (%s)", x3d_status_str(xst));
        }
    }
    return wgpu_wrap_obj(ctx, qs);
}

/* ShaderModule, Layouts, BindGroups & Pipelines */
static JSValue wgpu_op_create_shader_module(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 3) return JS_ThrowTypeError(ctx, "Invalid createShaderModule args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    size_t code_len = 0u;
    const char *code = JS_ToCStringLen(ctx, &code_len, argv[2]);
    if (!code) return JS_EXCEPTION;

    WgpuShaderModule *sm = (WgpuShaderModule *)wgpu_obj_alloc(st, WGPU_OBJ_SHADER_MODULE, sizeof(WgpuShaderModule));
    if (!sm) {
        JS_FreeCString(ctx, code);
        return JS_ThrowOutOfMemory(ctx);
    }
    wgpu_obj_retain(dev);
    sm->dev = dev;

    sm->wgsl_code = (char *)aster_allocate(st->owner, code_len + 1u);
    if (!sm->wgsl_code) {
        JS_FreeCString(ctx, code);
        wgpu_obj_release(sm);
        return JS_ThrowOutOfMemory(ctx);
    }
    if (code_len > 0u) memcpy(sm->wgsl_code, code, code_len);
    sm->wgsl_code[code_len] = '\0';
    sm->wgsl_len = code_len;
    JS_FreeCString(ctx, code);

    X3dAllocator al = (dev->rhi_dev && dev->rhi_dev->alloc.alloc)
                          ? dev->rhi_dev->alloc : aster_x3d_allocator(st->owner);
    X3dShaderStage check_stage = X3D_STAGE_COMPUTE;
    char ep_name[128] = {0};
    bool has_ep = wgpu_find_first_wgsl_entry(sm->wgsl_code, sm->wgsl_len, &check_stage, ep_name);

    const char *compile_src = sm->wgsl_code;
    size_t compile_len = sm->wgsl_len;
    char *padded_src = NULL;

    if (!has_ep) {
        static const char dummy_ep[] = "\n@compute @workgroup_size(1) fn _x3d_wgpu_mod_check_() {}\n";
        size_t dlen = sizeof(dummy_ep) - 1u;
        padded_src = (char *)aster_allocate(st->owner, sm->wgsl_len + dlen + 1u);
        if (padded_src) {
            if (sm->wgsl_len > 0u) memcpy(padded_src, sm->wgsl_code, sm->wgsl_len);
            memcpy(padded_src + sm->wgsl_len, dummy_ep, dlen + 1u);
            compile_src = padded_src;
            compile_len = sm->wgsl_len + dlen;
            check_stage = X3D_STAGE_COMPUTE;
            memcpy(ep_name, "_x3d_wgpu_mod_check_", 21u);
        }
    }

    X3dCompileOptions opts;
    x3d_compile_options_init(&opts, X3D_SHADER_LANG_WGSL, check_stage, wgpu_rhi_target_lang(dev->rhi_dev));
    opts.entry_point = ep_name[0] ? ep_name : NULL;

    X3dCompileResult res;
    memset(&res, 0, sizeof(res));
    X3dStatus cst = x3d_compile_shader(&al, compile_src, compile_len, &opts, &res);
    if (padded_src) aster_free(st->owner, padded_src);

    if (cst != X3D_OK || dev->destroyed) {
        sm->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "WGSL compilation error: %s",
                      (res.info_log && res.info_log[0]) ? res.info_log : x3d_status_str(cst));
    }

    JSValue msgs = wgpu_build_diagnostics_js(ctx, sm->wgsl_code, sm->wgsl_len,
                                             res.info_log, cst != X3D_OK);
    x3d_compile_result_free(&res);
    if (JS_IsException(msgs)) {
        wgpu_obj_release(sm);
        return msgs;
    }

    JSValue mod_h = wgpu_wrap_obj(ctx, sm);
    if (JS_IsException(mod_h)) {
        JS_FreeValue(ctx, msgs);
        return mod_h;
    }

    JSValue pair = JS_NewArray(ctx);
    if (JS_IsException(pair)) {
        JS_FreeValue(ctx, mod_h);
        JS_FreeValue(ctx, msgs);
        return pair;
    }
    JS_DefinePropertyValueUint32(ctx, pair, 0u, mod_h, JS_PROP_C_W_E);
    JS_DefinePropertyValueUint32(ctx, pair, 1u, msgs, JS_PROP_C_W_E);
    return pair;
}

static JSValue wgpu_op_create_bgl(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 3) return JS_ThrowTypeError(ctx, "Invalid createBindGroupLayout args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    JSValue len_v = JS_GetPropertyStr(ctx, argv[2], "length");
    uint32_t count = 0u;
    if (JS_IsException(len_v) || JS_ToUint32(ctx, &count, len_v) < 0) {
        JS_FreeValue(ctx, len_v);
        return JS_EXCEPTION;
    }
    JS_FreeValue(ctx, len_v);

    WgpuBindGroupLayout *bgl = (WgpuBindGroupLayout *)wgpu_obj_alloc(st, WGPU_OBJ_BGL, sizeof(WgpuBindGroupLayout));
    if (!bgl) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(dev);
    bgl->dev = dev;
    if (dev->destroyed) bgl->invalid = true;

    if (count > 0u) {
        bgl->entries = (WgpuBglEntry *)aster_allocate(st->owner, (size_t)count * sizeof(WgpuBglEntry));
        if (!bgl->entries) {
            wgpu_obj_release(bgl);
            return JS_ThrowOutOfMemory(ctx);
        }
        memset(bgl->entries, 0, (size_t)count * sizeof(WgpuBglEntry));
        bgl->entry_count = count;

        for (uint32_t i = 0u; i < count; ++i) {
            JSValue row = JS_GetPropertyUint32(ctx, argv[2], i);
            uint32_t binding = 0u, vis = 0u, kind = 0u, sub = 0u, dyn = 0u, fmt_u = 0u;
            double min_sz = 0.0;
            JSValue v0 = JS_GetPropertyUint32(ctx, row, 0u);
            JSValue v1 = JS_GetPropertyUint32(ctx, row, 1u);
            JSValue v2 = JS_GetPropertyUint32(ctx, row, 2u);
            JSValue v3 = JS_GetPropertyUint32(ctx, row, 3u);
            JSValue v4 = JS_GetPropertyUint32(ctx, row, 4u);
            JSValue v5 = JS_GetPropertyUint32(ctx, row, 5u);
            JSValue v6 = JS_GetPropertyUint32(ctx, row, 6u);
            (void)JS_ToUint32(ctx, &binding, v0);
            (void)JS_ToUint32(ctx, &vis, v1);
            (void)JS_ToUint32(ctx, &kind, v2);
            (void)JS_ToUint32(ctx, &sub, v3);
            (void)JS_ToUint32(ctx, &dyn, v4);
            (void)JS_ToFloat64(ctx, &min_sz, v5);
            (void)JS_ToUint32(ctx, &fmt_u, v6);
            JS_FreeValue(ctx, v0); JS_FreeValue(ctx, v1); JS_FreeValue(ctx, v2);
            JS_FreeValue(ctx, v3); JS_FreeValue(ctx, v4); JS_FreeValue(ctx, v5);
            JS_FreeValue(ctx, v6); JS_FreeValue(ctx, row);

            if (kind == 0u || vis > 0x7u) {
                bgl->invalid = true;
                wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUBindGroupLayoutEntry at index %u", i);
            }
            for (uint32_t j = 0u; j < i; ++j) {
                if (bgl->entries[j].binding == binding) {
                    bgl->invalid = true;
                    wgpu_push_err(st, WGPU_ERR_VALIDATION, "Duplicate binding %u in GPUBindGroupLayout", binding);
                }
            }
            bgl->entries[i] = (WgpuBglEntry){
                .binding = binding,
                .visibility = vis,
                .kind = (uint8_t)kind,
                .sub_type = (uint8_t)sub,
                .has_dynamic_offset = (dyn != 0u),
                .min_binding_size = (uint64_t)min_sz,
                .storage_fmt = (X3dTextureFormat)fmt_u
            };
            if (dyn != 0u) bgl->dyn_offset_count++;
        }
    }
    return wgpu_wrap_obj(ctx, bgl);
}

static JSValue wgpu_op_create_pipeline_layout(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 3) return JS_ThrowTypeError(ctx, "Invalid createPipelineLayout args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    JSValue len_v = JS_GetPropertyStr(ctx, argv[2], "length");
    uint32_t count = 0u;
    if (JS_IsException(len_v) || JS_ToUint32(ctx, &count, len_v) < 0) {
        JS_FreeValue(ctx, len_v);
        return JS_EXCEPTION;
    }
    JS_FreeValue(ctx, len_v);

    WgpuPipelineLayout *pl = (WgpuPipelineLayout *)wgpu_obj_alloc(st, WGPU_OBJ_PIPELINE_LAYOUT, sizeof(WgpuPipelineLayout));
    if (!pl) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(dev);
    pl->dev = dev;

    if (dev->destroyed || count > 4u) {
        pl->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUPipelineLayout (bindGroupLayouts count=%u)", count);
        return wgpu_wrap_obj(ctx, pl);
    }

    pl->bgl_count = count;
    for (uint32_t i = 0u; i < count; ++i) {
        JSValue item = JS_GetPropertyUint32(ctx, argv[2], i);
        if (!JS_IsNull(item) && !JS_IsUndefined(item)) {
            WgpuBindGroupLayout *bgl = (WgpuBindGroupLayout *)wgpu_unwrap_obj(item, WGPU_OBJ_BGL);
            if (!bgl || bgl->invalid || bgl->dev != dev) {
                pl->invalid = true;
                wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUBindGroupLayout in GPUPipelineLayout");
            } else {
                wgpu_obj_retain(bgl);
                pl->bgls[i] = bgl;
            }
        }
        JS_FreeValue(ctx, item);
    }
    return wgpu_wrap_obj(ctx, pl);
}

static JSValue wgpu_op_create_bind_group(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 4) return JS_ThrowTypeError(ctx, "Invalid createBindGroup args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    WgpuBindGroupLayout *bgl = (WgpuBindGroupLayout *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_BGL);
    if (!dev || !bgl) return JS_ThrowTypeError(ctx, "Invalid GPUDevice or GPUBindGroupLayout");

    JSValue len_v = JS_GetPropertyStr(ctx, argv[3], "length");
    uint32_t count = 0u;
    if (JS_IsException(len_v) || JS_ToUint32(ctx, &count, len_v) < 0) {
        JS_FreeValue(ctx, len_v);
        return JS_EXCEPTION;
    }
    JS_FreeValue(ctx, len_v);

    WgpuBindGroup *bg = (WgpuBindGroup *)wgpu_obj_alloc(st, WGPU_OBJ_BIND_GROUP, sizeof(WgpuBindGroup));
    if (!bg) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(dev);
    wgpu_obj_retain(bgl);
    bg->dev = dev;
    bg->layout = bgl;
    bg->dyn_offset_count = bgl->dyn_offset_count;

    if (dev->destroyed || bgl->invalid || bgl->dev != dev || count != bgl->entry_count) {
        bg->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUBindGroup entry count (%u) does not match layout (%u)",
                      count, bgl->entry_count);
    }

    if (count > 0u) {
        bg->entries = (WgpuBgEntry *)aster_allocate(st->owner, (size_t)count * sizeof(WgpuBgEntry));
        if (!bg->entries) {
            wgpu_obj_release(bg);
            return JS_ThrowOutOfMemory(ctx);
        }
        memset(bg->entries, 0, (size_t)count * sizeof(WgpuBgEntry));
        bg->entry_count = count;

        for (uint32_t i = 0u; i < count; ++i) {
            JSValue row = JS_GetPropertyUint32(ctx, argv[3], i);
            JSValue v0 = JS_GetPropertyUint32(ctx, row, 0u);
            JSValue v1 = JS_GetPropertyUint32(ctx, row, 1u);
            JSValue v2 = JS_GetPropertyUint32(ctx, row, 2u);
            JSValue v3 = JS_GetPropertyUint32(ctx, row, 3u);
            JSValue v4 = JS_GetPropertyUint32(ctx, row, 4u);

            uint32_t binding = 0u, kind = 0u;
            double off_d = 0.0, sz_d = -1.0;
            (void)JS_ToUint32(ctx, &binding, v0);
            (void)JS_ToUint32(ctx, &kind, v1);
            (void)JS_ToFloat64(ctx, &off_d, v3);
            (void)JS_ToFloat64(ctx, &sz_d, v4);

            const WgpuBglEntry *le = NULL;
            for (uint32_t k = 0u; k < bgl->entry_count; ++k) {
                if (bgl->entries[k].binding == binding) { le = &bgl->entries[k]; break; }
            }
            for (uint32_t j = 0u; j < i; ++j) {
                if (bg->entries[j].binding == binding) le = NULL;
            }

            WgpuBgEntry *dst = &bg->entries[i];
            dst->binding = binding;
            dst->kind = (uint8_t)kind;

            if (!le) {
                bg->invalid = true;
                wgpu_push_err(st, WGPU_ERR_VALIDATION, "Unknown or duplicate binding %u in GPUBindGroup", binding);
            } else if (kind == 1u) {
                WgpuBuffer *buf = (WgpuBuffer *)wgpu_unwrap_obj(v2, WGPU_OBJ_BUFFER);
                if (!buf || buf->invalid || buf->destroyed || buf->dev != dev || le->kind != 1u) {
                    bg->invalid = true;
                    wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUBuffer at binding %u", binding);
                } else {
                    uint64_t boff = (uint64_t)off_d;
                    uint64_t rem = (boff <= buf->size) ? (buf->size - boff) : 0ULL;
                    uint64_t bsz = (sz_d < 0.0) ? rem : (uint64_t)sz_d;
                    uint32_t req_u = (le->sub_type == 0u) ? WGPU_BUF_USAGE_UNIFORM : WGPU_BUF_USAGE_STORAGE;
                    if (!(buf->usage & req_u) || (boff % 256ULL) != 0ULL ||
                        boff > buf->size || bsz > rem || bsz == 0ULL ||
                        (le->min_binding_size > 0ULL && bsz < le->min_binding_size)) {
                        bg->invalid = true;
                        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUBuffer binding %u fails usage/alignment/size check", binding);
                    }
                    wgpu_obj_retain(buf);
                    dst->buf = buf;
                    dst->buf_offset = boff;
                    dst->buf_size = bsz;
                    dst->buf_sub_type = le->sub_type;
                    dst->has_dynamic_offset = le->has_dynamic_offset;
                }
            } else if (kind == 2u) {
                WgpuSampler *smp = (WgpuSampler *)wgpu_unwrap_obj(v2, WGPU_OBJ_SAMPLER);
                bool cmp_mismatch = !le->from_auto_layout && ((le->sub_type == 2u) != smp->is_comparison);
                if (!smp || smp->invalid || smp->dev != dev || le->kind != 2u || cmp_mismatch) {
                    bg->invalid = true;
                    wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUSampler at binding %u", binding);
                } else {
                    wgpu_obj_retain(smp);
                    dst->sampler = smp;
                }
            } else if (kind == 3u) {
                WgpuTextureView *tv = (WgpuTextureView *)wgpu_unwrap_obj(v2, WGPU_OBJ_TEXTURE_VIEW);
                if (!tv || tv->invalid || !tv->tex || tv->tex->destroyed || tv->dev != dev ||
                    (le->kind != 3u && le->kind != 4u)) {
                    bg->invalid = true;
                    wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUTextureView at binding %u", binding);
                } else {
                    bool usage_ok;
                    if (le->from_auto_layout) {
                        usage_ok = (tv->tex->wgpu_usage &
                                    (WGPU_TEX_USAGE_TEXTURE_BINDING | WGPU_TEX_USAGE_STORAGE_BINDING)) != 0u;
                    } else {
                        uint32_t req_tu = (le->kind == 4u) ? WGPU_TEX_USAGE_STORAGE_BINDING
                                                           : WGPU_TEX_USAGE_TEXTURE_BINDING;
                        usage_ok = (tv->tex->wgpu_usage & req_tu) != 0u;
                    }
                    if (!usage_ok) {
                        bg->invalid = true;
                        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Texture view at binding %u lacks required usage", binding);
                    }
                    wgpu_obj_retain(tv);
                    dst->view = tv;
                }
            }

            JS_FreeValue(ctx, v0); JS_FreeValue(ctx, v1); JS_FreeValue(ctx, v2);
            JS_FreeValue(ctx, v3); JS_FreeValue(ctx, v4); JS_FreeValue(ctx, row);
        }

        /* Sort entries by ascending binding so dynamic offsets align 1:1 */
        for (uint32_t i = 1u; i < count; ++i) {
            WgpuBgEntry key = bg->entries[i];
            uint32_t j = i;
            while (j > 0u && bg->entries[j - 1u].binding > key.binding) {
                bg->entries[j] = bg->entries[j - 1u];
                j--;
            }
            bg->entries[j] = key;
        }
    }

    return wgpu_wrap_obj(ctx, bg);
}

static JSValue wgpu_op_create_render_pipeline(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 4) return JS_ThrowTypeError(ctx, "Invalid createRenderPipeline args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    WgpuPipelineLayout *pl = NULL;
    if (!JS_IsNull(argv[2]) && !JS_IsUndefined(argv[2])) {
        pl = (WgpuPipelineLayout *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_PIPELINE_LAYOUT);
    }
    JSValueConst desc = argv[3];

    WgpuRenderPipeline *rp = (WgpuRenderPipeline *)wgpu_obj_alloc(
        st, WGPU_OBJ_RENDER_PIPELINE, sizeof(WgpuRenderPipeline));
    if (!rp) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(dev);
    rp->dev = dev;
    if (pl) {
        wgpu_obj_retain(pl);
        rp->explicit_layout = pl;
    }

    if (dev->destroyed || !dev->rhi_dev || (pl && (pl->invalid || pl->dev != dev))) {
        rp->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid device or layout for GPURenderPipeline");
        return wgpu_wrap_obj(ctx, rp);
    }

    JSValue vs_mod_v = JS_GetPropertyStr(ctx, desc, "vsModH");
    JSValue vs_ep_v = JS_GetPropertyStr(ctx, desc, "vsEntry");
    JSValue fs_mod_v = JS_GetPropertyStr(ctx, desc, "fsModH");
    JSValue fs_ep_v = JS_GetPropertyStr(ctx, desc, "fsEntry");

    WgpuShaderModule *vs_mod = (WgpuShaderModule *)wgpu_unwrap_obj(vs_mod_v, WGPU_OBJ_SHADER_MODULE);
    WgpuShaderModule *fs_mod = (!JS_IsNull(fs_mod_v) && !JS_IsUndefined(fs_mod_v))
                                   ? (WgpuShaderModule *)wgpu_unwrap_obj(fs_mod_v, WGPU_OBJ_SHADER_MODULE) : NULL;
    const char *vs_ep = (!JS_IsNull(vs_ep_v) && !JS_IsUndefined(vs_ep_v)) ? JS_ToCString(ctx, vs_ep_v) : NULL;
    const char *fs_ep = (!JS_IsNull(fs_ep_v) && !JS_IsUndefined(fs_ep_v)) ? JS_ToCString(ctx, fs_ep_v) : NULL;

    JS_FreeValue(ctx, vs_mod_v); JS_FreeValue(ctx, vs_ep_v);
    JS_FreeValue(ctx, fs_mod_v); JS_FreeValue(ctx, fs_ep_v);

    if (!vs_mod || vs_mod->invalid || vs_mod->dev != dev ||
        (fs_mod && (fs_mod->invalid || fs_mod->dev != dev))) {
        if (vs_ep) JS_FreeCString(ctx, vs_ep);
        if (fs_ep) JS_FreeCString(ctx, fs_ep);
        rp->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUShaderModule in GPURenderPipeline");
        return wgpu_wrap_obj(ctx, rp);
    }

    X3dTargetLang tgt = wgpu_rhi_target_lang(dev->rhi_dev);
    X3dCompileOptions vs_opts;
    x3d_compile_options_init(&vs_opts, X3D_SHADER_LANG_WGSL, X3D_STAGE_VERTEX, tgt);
    vs_opts.entry_point = vs_ep;
    X3dCompileResult vs_res;
    memset(&vs_res, 0, sizeof(vs_res));
    X3dStatus vst = dev->rhi_dev->ops->create_shader_from_source(
        dev->rhi_dev, vs_mod->wgsl_code, vs_mod->wgsl_len, &vs_opts, &vs_res, &rp->vs);
    if (vs_ep) JS_FreeCString(ctx, vs_ep);
    if (vst != X3D_OK || !rp->vs) {
        if (fs_ep) JS_FreeCString(ctx, fs_ep);
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Vertex shader compile failed: %s",
                      (vs_res.info_log && vs_res.info_log[0]) ? vs_res.info_log : x3d_status_str(vst));
        x3d_compile_result_free(&vs_res);
        rp->invalid = true;
        return wgpu_wrap_obj(ctx, rp);
    }
    (void)wgpu_merge_reflection(st->owner, &rp->refl, &rp->refl_count, &vs_res.reflection, 0x1u);
    x3d_compile_result_free(&vs_res);

    if (fs_mod) {
        X3dCompileOptions fs_opts;
        x3d_compile_options_init(&fs_opts, X3D_SHADER_LANG_WGSL, X3D_STAGE_FRAGMENT, tgt);
        fs_opts.entry_point = fs_ep;
        X3dCompileResult fs_res;
        memset(&fs_res, 0, sizeof(fs_res));
        X3dStatus fst = dev->rhi_dev->ops->create_shader_from_source(
            dev->rhi_dev, fs_mod->wgsl_code, fs_mod->wgsl_len, &fs_opts, &fs_res, &rp->fs);
        if (fs_ep) JS_FreeCString(ctx, fs_ep);
        if (fst != X3D_OK || !rp->fs) {
            wgpu_push_err(st, WGPU_ERR_VALIDATION, "Fragment shader compile failed: %s",
                          (fs_res.info_log && fs_res.info_log[0]) ? fs_res.info_log : x3d_status_str(fst));
            x3d_compile_result_free(&fs_res);
            rp->invalid = true;
            return wgpu_wrap_obj(ctx, rp);
        }
        (void)wgpu_merge_reflection(st->owner, &rp->refl, &rp->refl_count, &fs_res.reflection, 0x2u);
        x3d_compile_result_free(&fs_res);
    } else if (fs_ep) {
        JS_FreeCString(ctx, fs_ep);
    }

    X3dRenderPipelineDesc rdesc;
    memset(&rdesc, 0, sizeof(rdesc));
    rdesc.vertex_shader = rp->vs;
    rdesc.fragment_shader = rp->fs;

    X3dVertexBufferLayout vbs[X3D_MAX_VERTEX_BUFFERS];
    X3dVertexAttr attrs[X3D_MAX_VERTEX_ATTRIBS];
    X3dColorTargetState cts[X3D_MAX_COLOR_ATTACHMENTS];
    memset(vbs, 0, sizeof(vbs));
    memset(attrs, 0, sizeof(attrs));
    memset(cts, 0, sizeof(cts));

    JSValue vbs_v = JS_GetPropertyStr(ctx, desc, "vbs");
    JSValue vbs_len_v = JS_GetPropertyStr(ctx, vbs_v, "length");
    uint32_t vb_count = 0u;
    (void)JS_ToUint32(ctx, &vb_count, vbs_len_v);
    JS_FreeValue(ctx, vbs_len_v);
    if (vb_count > X3D_MAX_VERTEX_BUFFERS) {
        JS_FreeValue(ctx, vbs_v);
        rp->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Exceeds maxVertexBuffers (%u)", vb_count);
        return wgpu_wrap_obj(ctx, rp);
    }
    for (uint32_t i = 0u; i < vb_count; ++i) {
        JSValue row = JS_GetPropertyUint32(ctx, vbs_v, i);
        JSValue s_v = JS_GetPropertyUint32(ctx, row, 0u);
        JSValue inst_v = JS_GetPropertyUint32(ctx, row, 1u);
        uint32_t stride = 0u, inst = 0u;
        (void)JS_ToUint32(ctx, &stride, s_v);
        (void)JS_ToUint32(ctx, &inst, inst_v);
        vbs[i].array_stride = stride;
        vbs[i].step_per_instance = (inst != 0u);
        vbs[i].instance_step_rate = 1u;
        JS_FreeValue(ctx, s_v); JS_FreeValue(ctx, inst_v); JS_FreeValue(ctx, row);
    }
    JS_FreeValue(ctx, vbs_v);
    rdesc.vertex_buffer_count = vb_count;
    rdesc.vertex_buffers = vbs;

    JSValue attrs_v = JS_GetPropertyStr(ctx, desc, "attrs");
    JSValue attrs_len_v = JS_GetPropertyStr(ctx, attrs_v, "length");
    uint32_t attr_count = 0u;
    (void)JS_ToUint32(ctx, &attr_count, attrs_len_v);
    JS_FreeValue(ctx, attrs_len_v);
    if (attr_count > X3D_MAX_VERTEX_ATTRIBS) {
        JS_FreeValue(ctx, attrs_v);
        rp->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Exceeds maxVertexAttributes (%u)", attr_count);
        return wgpu_wrap_obj(ctx, rp);
    }
    for (uint32_t i = 0u; i < attr_count; ++i) {
        JSValue row = JS_GetPropertyUint32(ctx, attrs_v, i);
        JSValue v0 = JS_GetPropertyUint32(ctx, row, 0u);
        JSValue v1 = JS_GetPropertyUint32(ctx, row, 1u);
        JSValue v2 = JS_GetPropertyUint32(ctx, row, 2u);
        JSValue v3 = JS_GetPropertyUint32(ctx, row, 3u);
        uint32_t loc = 0u, slot = 0u, off = 0u, fmt = 0u;
        (void)JS_ToUint32(ctx, &loc, v0);
        (void)JS_ToUint32(ctx, &slot, v1);
        (void)JS_ToUint32(ctx, &off, v2);
        (void)JS_ToUint32(ctx, &fmt, v3);
        attrs[i] = (X3dVertexAttr){
            .shader_location = loc, .buffer_slot = slot, .offset = off,
            .format = (X3dVertexFormat)fmt
        };
        JS_FreeValue(ctx, v0); JS_FreeValue(ctx, v1);
        JS_FreeValue(ctx, v2); JS_FreeValue(ctx, v3); JS_FreeValue(ctx, row);
    }
    JS_FreeValue(ctx, attrs_v);
    rdesc.vertex_attr_count = attr_count;
    rdesc.vertex_attrs = attrs;

    uint32_t topo = 3u, ff = 0u, cm = 0u, sc = 1u;
    JSValue tv = JS_GetPropertyStr(ctx, desc, "topo");
    JSValue fv = JS_GetPropertyStr(ctx, desc, "frontFace");
    JSValue cv = JS_GetPropertyStr(ctx, desc, "cullMode");
    JSValue sv = JS_GetPropertyStr(ctx, desc, "sampleCount");
    JSValue av = JS_GetPropertyStr(ctx, desc, "alphaToCoverage");
    (void)JS_ToUint32(ctx, &topo, tv);
    (void)JS_ToUint32(ctx, &ff, fv);
    (void)JS_ToUint32(ctx, &cm, cv);
    (void)JS_ToUint32(ctx, &sc, sv);
    rdesc.topology = (X3dTopology)topo;
    rdesc.front_face = (X3dFrontFace)ff;
    rdesc.cull_mode = (X3dCullMode)cm;
    rdesc.sample_count = sc;
    rdesc.alpha_to_coverage = JS_ToBool(ctx, av) != 0;
    rp->sample_count = sc;
    JS_FreeValue(ctx, tv); JS_FreeValue(ctx, fv); JS_FreeValue(ctx, cv);
    JS_FreeValue(ctx, sv); JS_FreeValue(ctx, av);

    JSValue ds_v = JS_GetPropertyStr(ctx, desc, "ds");
    if (!JS_IsNull(ds_v) && !JS_IsUndefined(ds_v)) {
        JSValue df_v = JS_GetPropertyStr(ctx, ds_v, "format");
        JSValue dw_v = JS_GetPropertyStr(ctx, ds_v, "depthWrite");
        JSValue dc_v = JS_GetPropertyStr(ctx, ds_v, "depthCompare");
        JSValue srm_v = JS_GetPropertyStr(ctx, ds_v, "stencilReadMask");
        JSValue swm_v = JS_GetPropertyStr(ctx, ds_v, "stencilWriteMask");
        JSValue db_v = JS_GetPropertyStr(ctx, ds_v, "depthBias");
        JSValue dbs_v = JS_GetPropertyStr(ctx, ds_v, "depthBiasSlope");
        JSValue sf_v = JS_GetPropertyStr(ctx, ds_v, "stencilFront");
        JSValue sb_v = JS_GetPropertyStr(ctx, ds_v, "stencilBack");

        uint32_t dfmt = 0u, dcmp = 7u, srm = 0xFFFFFFFFu, swm = 0xFFFFFFFFu;
        double db = 0.0, dbs = 0.0;
        (void)JS_ToUint32(ctx, &dfmt, df_v);
        (void)JS_ToUint32(ctx, &dcmp, dc_v);
        (void)JS_ToUint32(ctx, &srm, srm_v);
        (void)JS_ToUint32(ctx, &swm, swm_v);
        (void)JS_ToFloat64(ctx, &db, db_v);
        (void)JS_ToFloat64(ctx, &dbs, dbs_v);

        rdesc.depth_stencil_format = (X3dTextureFormat)dfmt;
        rp->ds_fmt = rdesc.depth_stencil_format;
        rdesc.depth_write_enable = JS_ToBool(ctx, dw_v) != 0;
        rdesc.depth_test_enable = (rdesc.depth_stencil_format != X3D_FMT_STENCIL8);
        rdesc.depth_compare = (X3dCompareFunc)dcmp;
        rdesc.depth_bias_enable = (db != 0.0 || dbs != 0.0);
        rdesc.depth_bias_constant = (float)db;
        rdesc.depth_bias_slope = (float)dbs;
        rdesc.stencil_read_mask = srm;
        rdesc.stencil_write_mask = swm;
        rdesc.stencil_test_enable = (rdesc.depth_stencil_format == X3D_FMT_STENCIL8 ||
                                     rdesc.depth_stencil_format == X3D_FMT_DEPTH24_PLUS_STENCIL8 ||
                                     rdesc.depth_stencil_format == X3D_FMT_DEPTH32_FLOAT_STENCIL8);

        uint32_t sfa[4] = {7u, 0u, 0u, 0u}, sba[4] = {7u, 0u, 0u, 0u};
        for (uint32_t k = 0u; k < 4u; ++k) {
            JSValue x0 = JS_GetPropertyUint32(ctx, sf_v, k);
            JSValue x1 = JS_GetPropertyUint32(ctx, sb_v, k);
            (void)JS_ToUint32(ctx, &sfa[k], x0);
            (void)JS_ToUint32(ctx, &sba[k], x1);
            JS_FreeValue(ctx, x0); JS_FreeValue(ctx, x1);
        }
        rdesc.stencil_front = (X3dStencilFaceState){
            (X3dCompareFunc)sfa[0], (X3dStencilOp)sfa[1], (X3dStencilOp)sfa[2], (X3dStencilOp)sfa[3]
        };
        rdesc.stencil_back = (X3dStencilFaceState){
            (X3dCompareFunc)sba[0], (X3dStencilOp)sba[1], (X3dStencilOp)sba[2], (X3dStencilOp)sba[3]
        };

        JS_FreeValue(ctx, df_v); JS_FreeValue(ctx, dw_v); JS_FreeValue(ctx, dc_v);
        JS_FreeValue(ctx, srm_v); JS_FreeValue(ctx, swm_v); JS_FreeValue(ctx, db_v);
        JS_FreeValue(ctx, dbs_v); JS_FreeValue(ctx, sf_v); JS_FreeValue(ctx, sb_v);
    }
    JS_FreeValue(ctx, ds_v);

    JSValue tgts_v = JS_GetPropertyStr(ctx, desc, "targets");
    JSValue tgts_len_v = JS_GetPropertyStr(ctx, tgts_v, "length");
    uint32_t tgt_count = 0u;
    (void)JS_ToUint32(ctx, &tgt_count, tgts_len_v);
    JS_FreeValue(ctx, tgts_len_v);
    if (tgt_count > X3D_MAX_COLOR_ATTACHMENTS) {
        JS_FreeValue(ctx, tgts_v);
        rp->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Exceeds maxColorAttachments (%u)", tgt_count);
        return wgpu_wrap_obj(ctx, rp);
    }
    for (uint32_t i = 0u; i < tgt_count; ++i) {
        JSValue row = JS_GetPropertyUint32(ctx, tgts_v, i);
        if (!JS_IsNull(row) && !JS_IsUndefined(row)) {
            uint32_t vals[9] = {0};
            for (uint32_t k = 0u; k < 9u; ++k) {
                JSValue kv = JS_GetPropertyUint32(ctx, row, k);
                (void)JS_ToUint32(ctx, &vals[k], kv);
                JS_FreeValue(ctx, kv);
            }
            cts[i] = (X3dColorTargetState){
                .format = (X3dTextureFormat)vals[0],
                .blend_enable = (vals[1] != 0u),
                .color_src = (X3dBlendFactor)vals[2],
                .color_dst = (X3dBlendFactor)vals[3],
                .color_op = (X3dBlendOp)vals[4],
                .alpha_src = (X3dBlendFactor)vals[5],
                .alpha_dst = (X3dBlendFactor)vals[6],
                .alpha_op = (X3dBlendOp)vals[7],
                .write_mask = (uint8_t)vals[8]
            };
            rp->color_fmts[i] = cts[i].format;
        }
        JS_FreeValue(ctx, row);
    }
    JS_FreeValue(ctx, tgts_v);
    rdesc.color_target_count = tgt_count;
    rdesc.color_targets = cts;
    rp->color_count = tgt_count;

    X3dStatus pst = dev->rhi_dev->ops->create_render_pipeline(dev->rhi_dev, &rdesc, &rp->rhi_pipe);
    if (pst != X3D_OK || !rp->rhi_pipe) {
        rp->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Failed to create GPURenderPipeline (%s)", x3d_status_str(pst));
    }
    return wgpu_wrap_obj(ctx, rp);
}

static JSValue wgpu_op_create_compute_pipeline(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 5) return JS_ThrowTypeError(ctx, "Invalid createComputePipeline args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    WgpuPipelineLayout *pl = NULL;
    if (!JS_IsNull(argv[2]) && !JS_IsUndefined(argv[2])) {
        pl = (WgpuPipelineLayout *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_PIPELINE_LAYOUT);
    }
    WgpuShaderModule *cs_mod = (WgpuShaderModule *)wgpu_unwrap_obj(argv[3], WGPU_OBJ_SHADER_MODULE);
    const char *cs_ep = (!JS_IsNull(argv[4]) && !JS_IsUndefined(argv[4])) ? JS_ToCString(ctx, argv[4]) : NULL;

    WgpuComputePipeline *cp = (WgpuComputePipeline *)wgpu_obj_alloc(
        st, WGPU_OBJ_COMPUTE_PIPELINE, sizeof(WgpuComputePipeline));
    if (!cp) {
        if (cs_ep) JS_FreeCString(ctx, cs_ep);
        return JS_ThrowOutOfMemory(ctx);
    }
    wgpu_obj_retain(dev);
    cp->dev = dev;
    if (pl) {
        wgpu_obj_retain(pl);
        cp->explicit_layout = pl;
    }

    if (dev->destroyed || !dev->rhi_dev || !cs_mod || cs_mod->invalid || cs_mod->dev != dev ||
        (pl && (pl->invalid || pl->dev != dev))) {
        if (cs_ep) JS_FreeCString(ctx, cs_ep);
        cp->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid device, layout, or module for GPUComputePipeline");
        return wgpu_wrap_obj(ctx, cp);
    }

    X3dCompileOptions cs_opts;
    x3d_compile_options_init(&cs_opts, X3D_SHADER_LANG_WGSL, X3D_STAGE_COMPUTE, wgpu_rhi_target_lang(dev->rhi_dev));
    cs_opts.entry_point = cs_ep;
    X3dCompileResult cs_res;
    memset(&cs_res, 0, sizeof(cs_res));
    X3dStatus cst = dev->rhi_dev->ops->create_shader_from_source(
        dev->rhi_dev, cs_mod->wgsl_code, cs_mod->wgsl_len, &cs_opts, &cs_res, &cp->cs);
    if (cs_ep) JS_FreeCString(ctx, cs_ep);
    if (cst != X3D_OK || !cp->cs) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Compute shader compile failed: %s",
                      (cs_res.info_log && cs_res.info_log[0]) ? cs_res.info_log : x3d_status_str(cst));
        x3d_compile_result_free(&cs_res);
        cp->invalid = true;
        return wgpu_wrap_obj(ctx, cp);
    }
    (void)wgpu_merge_reflection(st->owner, &cp->refl, &cp->refl_count, &cs_res.reflection, 0x4u);
    x3d_compile_result_free(&cs_res);

    X3dComputePipelineDesc cdesc = { .compute_shader = cp->cs };
    X3dStatus pst = dev->rhi_dev->ops->create_compute_pipeline(dev->rhi_dev, &cdesc, &cp->rhi_pipe);
    if (pst != X3D_OK || !cp->rhi_pipe) {
        cp->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Failed to create GPUComputePipeline (%s)", x3d_status_str(pst));
    }
    return wgpu_wrap_obj(ctx, cp);
}

static JSValue wgpu_op_pipeline_get_bgl(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 3 || !JS_IsObject(argv[1])) return JS_ThrowTypeError(ctx, "Invalid getBindGroupLayout args");
    WgpuObjHeader *hdr = (WgpuObjHeader *)JS_GetOpaque(argv[1], wgpu_handle_class);
    if (!hdr || (hdr->kind != WGPU_OBJ_RENDER_PIPELINE && hdr->kind != WGPU_OBJ_COMPUTE_PIPELINE))
        return JS_ThrowTypeError(ctx, "Invalid pipeline handle");

    uint32_t gidx = 0u;
    if (JS_ToUint32(ctx, &gidx, argv[2]) < 0) return JS_EXCEPTION;

    WgpuDevice *dev = NULL;
    WgpuPipelineLayout *pl = NULL;
    const WgpuReflEntry *refl = NULL;
    uint32_t refl_count = 0u;
    bool pipe_invalid = false;

    if (hdr->kind == WGPU_OBJ_RENDER_PIPELINE) {
        WgpuRenderPipeline *rp = (WgpuRenderPipeline *)hdr;
        dev = rp->dev; pl = rp->explicit_layout; refl = rp->refl; refl_count = rp->refl_count;
        pipe_invalid = rp->invalid;
    } else {
        WgpuComputePipeline *cp = (WgpuComputePipeline *)hdr;
        dev = cp->dev; pl = cp->explicit_layout; refl = cp->refl; refl_count = cp->refl_count;
        pipe_invalid = cp->invalid;
    }

    if (pl) {
        if (!pipe_invalid && gidx < pl->bgl_count && pl->bgls[gidx]) {
            wgpu_obj_retain(pl->bgls[gidx]);
            return wgpu_wrap_obj(ctx, pl->bgls[gidx]);
        }
    }

    WgpuBindGroupLayout *bgl = (WgpuBindGroupLayout *)wgpu_obj_alloc(st, WGPU_OBJ_BGL, sizeof(WgpuBindGroupLayout));
    if (!bgl) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(dev);
    bgl->dev = dev;

    if (pipe_invalid || gidx >= 4u || (pl && gidx >= pl->bgl_count)) {
        bgl->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "getBindGroupLayout(%u) out of bounds or invalid pipeline", gidx);
        return wgpu_wrap_obj(ctx, bgl);
    }

    if (!pl && refl_count > 0u) {
        uint32_t n = 0u;
        for (uint32_t i = 0u; i < refl_count; ++i) {
            if (refl[i].group == gidx) n++;
        }
        if (n > 0u) {
            bgl->entries = (WgpuBglEntry *)aster_allocate(st->owner, (size_t)n * sizeof(WgpuBglEntry));
            if (!bgl->entries) {
                wgpu_obj_release(bgl);
                return JS_ThrowOutOfMemory(ctx);
            }
            memset(bgl->entries, 0, (size_t)n * sizeof(WgpuBglEntry));
            bgl->entry_count = n;
            uint32_t at = 0u;
            for (uint32_t i = 0u; i < refl_count; ++i) {
                if (refl[i].group != gidx) continue;
                bgl->entries[at++] = (WgpuBglEntry){
                    .binding = refl[i].binding,
                    .visibility = refl[i].visibility,
                    .kind = refl[i].kind,
                    .sub_type = refl[i].sub_type,
                    .has_dynamic_offset = false,
                    .from_auto_layout = true,
                    .min_binding_size = refl[i].min_size,
                    .storage_fmt = X3D_FMT_UNDEFINED
                };
            }
        }
    }
    return wgpu_wrap_obj(ctx, bgl);
}

/* Command Encoder & Pass Recording */
static WgpuCmd *wgpu_enc_push_cmd(WgpuCommandEncoder *enc)
{
    if (!enc) return NULL;
    if (enc->cmd_count >= enc->cmd_cap) {
        uint32_t ncap = enc->cmd_cap ? enc->cmd_cap * 2u : 32u;
        WgpuCmd *nc = (WgpuCmd *)aster_allocate(enc->hdr.owner, (size_t)ncap * sizeof(WgpuCmd));
        if (!nc) {
            enc->has_error = true;
            return NULL;
        }
        if (enc->cmd_count > 0u && enc->cmds) {
            memcpy(nc, enc->cmds, (size_t)enc->cmd_count * sizeof(WgpuCmd));
            aster_free(enc->hdr.owner, enc->cmds);
        }
        enc->cmds = nc;
        enc->cmd_cap = ncap;
    }
    WgpuCmd *c = &enc->cmds[enc->cmd_count++];
    memset(c, 0, sizeof(*c));
    return c;
}

static bool wgpu_enc_check_open(WebGpuState *st, WgpuCommandEncoder *enc, const char *op_name)
{
    if (!enc) return false;
    if (enc->state_mode == 1u) {
        enc->has_error = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Cannot call %s while a render/compute pass is active", op_name);
        return false;
    }
    if (enc->state_mode >= 2u) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Cannot call %s after command encoder is finished", op_name);
        return false;
    }
    return true;
}

static JSValue wgpu_op_create_command_encoder(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 2) return JS_ThrowTypeError(ctx, "Invalid createCommandEncoder args");
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_obj_alloc(
        st, WGPU_OBJ_COMMAND_ENCODER, sizeof(WgpuCommandEncoder));
    if (!enc) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(dev);
    enc->dev = dev;
    if (dev->destroyed) enc->has_error = true;
    return wgpu_wrap_obj(ctx, enc);
}

static JSValue wgpu_op_enc_begin_render_pass(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 3) return JS_ThrowTypeError(ctx, "Invalid beginRenderPass args");
    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMMAND_ENCODER);
    if (!enc) return JS_ThrowTypeError(ctx, "Invalid GPUCommandEncoder");

    WgpuRenderPass *pass = (WgpuRenderPass *)wgpu_obj_alloc(st, WGPU_OBJ_RENDER_PASS, sizeof(WgpuRenderPass));
    if (!pass) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(enc->dev);
    wgpu_obj_retain(enc);
    pass->dev = enc->dev;
    pass->enc = enc;

    if (!wgpu_enc_check_open(st, enc, "beginRenderPass")) {
        pass->invalid = true;
        return wgpu_wrap_obj(ctx, pass);
    }
    enc->state_mode = 1u;

    JSValueConst d = argv[2];
    JSValue cols_v = JS_GetPropertyStr(ctx, d, "colors");
    JSValue cols_len_v = JS_GetPropertyStr(ctx, cols_v, "length");
    uint32_t col_count = 0u;
    (void)JS_ToUint32(ctx, &col_count, cols_len_v);
    JS_FreeValue(ctx, cols_len_v);

    JSValue ds_v = JS_GetPropertyStr(ctx, d, "ds");
    bool has_ds = !JS_IsNull(ds_v) && !JS_IsUndefined(ds_v);

    if (col_count > X3D_MAX_COLOR_ATTACHMENTS || (col_count == 0u && !has_ds)) {
        JS_FreeValue(ctx, cols_v);
        JS_FreeValue(ctx, ds_v);
        enc->has_error = true;
        pass->invalid = true;
        return wgpu_wrap_obj(ctx, pass);
    }

    WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
    if (!cmd) {
        JS_FreeValue(ctx, cols_v);
        JS_FreeValue(ctx, ds_v);
        pass->invalid = true;
        return wgpu_wrap_obj(ctx, pass);
    }
    cmd->kind = WGPU_CMD_BEGIN_RENDER_PASS;
    cmd->u.begin_rp.color_count = col_count;

    uint32_t fb_w = 0u, fb_h = 0u;
    for (uint32_t i = 0u; i < col_count; ++i) {
        JSValue row = JS_GetPropertyUint32(ctx, cols_v, i);
        if (!JS_IsNull(row) && !JS_IsUndefined(row)) {
            JSValue v_view = JS_GetPropertyUint32(ctx, row, 0u);
            JSValue v_res  = JS_GetPropertyUint32(ctx, row, 1u);
            JSValue v_load = JS_GetPropertyUint32(ctx, row, 2u);
            JSValue v_stor = JS_GetPropertyUint32(ctx, row, 3u);
            JSValue v_cr   = JS_GetPropertyUint32(ctx, row, 4u);
            JSValue v_cg   = JS_GetPropertyUint32(ctx, row, 5u);
            JSValue v_cb   = JS_GetPropertyUint32(ctx, row, 6u);
            JSValue v_ca   = JS_GetPropertyUint32(ctx, row, 7u);
            JSValue v_ds   = JS_GetPropertyUint32(ctx, row, 8u);

            WgpuTextureView *tv = (WgpuTextureView *)wgpu_unwrap_obj(v_view, WGPU_OBJ_TEXTURE_VIEW);
            WgpuTextureView *rv = (!JS_IsNull(v_res) && !JS_IsUndefined(v_res))
                                      ? (WgpuTextureView *)wgpu_unwrap_obj(v_res, WGPU_OBJ_TEXTURE_VIEW) : NULL;
            uint32_t lop = 0u, sop = 0u;
            int32_t dslice = -1;
            double cr = 0.0, cg = 0.0, cb = 0.0, ca = 0.0;
            (void)JS_ToUint32(ctx, &lop, v_load);
            (void)JS_ToUint32(ctx, &sop, v_stor);
            (void)JS_ToFloat64(ctx, &cr, v_cr);
            (void)JS_ToFloat64(ctx, &cg, v_cg);
            (void)JS_ToFloat64(ctx, &cb, v_cb);
            (void)JS_ToFloat64(ctx, &ca, v_ca);
            (void)JS_ToInt32(ctx, &dslice, v_ds);

            if (!tv || tv->invalid || !tv->tex || !(tv->tex->wgpu_usage & WGPU_TEX_USAGE_RENDER_ATTACHMENT) ||
                tv->mip_count != 1u || (tv->tex->wgpu_dim != 3u && tv->layer_count != 1u)) {
                enc->has_error = true;
            } else {
                uint32_t mw = wgpu_mip_dim(tv->tex->desc.width, tv->base_mip);
                uint32_t mh = wgpu_mip_dim(tv->tex->desc.height, tv->base_mip);
                if (fb_w == 0u) { fb_w = mw; fb_h = mh; }
                else if (fb_w != mw || fb_h != mh) enc->has_error = true;

                wgpu_obj_retain(tv);
                cmd->u.begin_rp.colors[i].view = tv;
                if (rv) {
                    if (rv->invalid || !rv->tex || !(rv->tex->wgpu_usage & WGPU_TEX_USAGE_RENDER_ATTACHMENT) ||
                        tv->tex->desc.sample_count <= 1u || rv->tex->desc.sample_count != 1u) {
                        enc->has_error = true;
                    } else {
                        wgpu_obj_retain(rv);
                        cmd->u.begin_rp.colors[i].resolve_view = rv;
                    }
                }
                cmd->u.begin_rp.colors[i].load_op = (X3dLoadOp)lop;
                cmd->u.begin_rp.colors[i].store_op = (X3dStoreOp)sop;
                cmd->u.begin_rp.colors[i].clear_color[0] = (float)cr;
                cmd->u.begin_rp.colors[i].clear_color[1] = (float)cg;
                cmd->u.begin_rp.colors[i].clear_color[2] = (float)cb;
                cmd->u.begin_rp.colors[i].clear_color[3] = (float)ca;
                cmd->u.begin_rp.colors[i].has_depth_slice = (dslice >= 0);
                cmd->u.begin_rp.colors[i].depth_slice = (dslice >= 0) ? (uint32_t)dslice : 0u;
            }

            JS_FreeValue(ctx, v_view); JS_FreeValue(ctx, v_res);
            JS_FreeValue(ctx, v_load); JS_FreeValue(ctx, v_stor);
            JS_FreeValue(ctx, v_cr); JS_FreeValue(ctx, v_cg);
            JS_FreeValue(ctx, v_cb); JS_FreeValue(ctx, v_ca);
            JS_FreeValue(ctx, v_ds);
        }
        JS_FreeValue(ctx, row);
    }
    JS_FreeValue(ctx, cols_v);

    if (has_ds) {
        JSValue v0 = JS_GetPropertyUint32(ctx, ds_v, 0u);
        JSValue v1 = JS_GetPropertyUint32(ctx, ds_v, 1u);
        JSValue v2 = JS_GetPropertyUint32(ctx, ds_v, 2u);
        JSValue v3 = JS_GetPropertyUint32(ctx, ds_v, 3u);
        JSValue v4 = JS_GetPropertyUint32(ctx, ds_v, 4u);
        JSValue v5 = JS_GetPropertyUint32(ctx, ds_v, 5u);
        JSValue v6 = JS_GetPropertyUint32(ctx, ds_v, 6u);

        WgpuTextureView *dsv = (WgpuTextureView *)wgpu_unwrap_obj(v0, WGPU_OBJ_TEXTURE_VIEW);
        int32_t dload = -1, dstore = -1, sload = -1, sstore = -1;
        double dclear = 1.0;
        uint32_t sclear = 0u;
        (void)JS_ToInt32(ctx, &dload, v1);
        (void)JS_ToInt32(ctx, &dstore, v2);
        (void)JS_ToFloat64(ctx, &dclear, v3);
        (void)JS_ToInt32(ctx, &sload, v4);
        (void)JS_ToInt32(ctx, &sstore, v5);
        (void)JS_ToUint32(ctx, &sclear, v6);

        if (!dsv || dsv->invalid || !dsv->tex ||
            !(dsv->tex->wgpu_usage & WGPU_TEX_USAGE_RENDER_ATTACHMENT) ||
            !x3d_format_is_depth_stencil(dsv->format)) {
            enc->has_error = true;
        } else {
            uint32_t mw = wgpu_mip_dim(dsv->tex->desc.width, dsv->base_mip);
            uint32_t mh = wgpu_mip_dim(dsv->tex->desc.height, dsv->base_mip);
            if (fb_w == 0u) { fb_w = mw; fb_h = mh; }
            else if (fb_w != mw || fb_h != mh) enc->has_error = true;

            wgpu_obj_retain(dsv);
            cmd->u.begin_rp.has_ds = true;
            cmd->u.begin_rp.ds_view = dsv;
            cmd->u.begin_rp.depth_load = (dload >= 0) ? (X3dLoadOp)dload : X3D_LOAD_LOAD;
            cmd->u.begin_rp.depth_store = (dstore >= 0) ? (X3dStoreOp)dstore : X3D_STORE_STORE;
            cmd->u.begin_rp.depth_clear = (float)dclear;
            cmd->u.begin_rp.stencil_load = (sload >= 0) ? (X3dLoadOp)sload : X3D_LOAD_LOAD;
            cmd->u.begin_rp.stencil_store = (sstore >= 0) ? (X3dStoreOp)sstore : X3D_STORE_STORE;
            cmd->u.begin_rp.stencil_clear = sclear;
        }

        JS_FreeValue(ctx, v0); JS_FreeValue(ctx, v1); JS_FreeValue(ctx, v2);
        JS_FreeValue(ctx, v3); JS_FreeValue(ctx, v4); JS_FreeValue(ctx, v5);
        JS_FreeValue(ctx, v6);
    }
    JS_FreeValue(ctx, ds_v);

    JSValue occ_v = JS_GetPropertyStr(ctx, d, "occQsH");
    if (!JS_IsNull(occ_v) && !JS_IsUndefined(occ_v)) {
        WgpuQuerySet *oqs = (WgpuQuerySet *)wgpu_unwrap_obj(occ_v, WGPU_OBJ_QUERY_SET);
        if (!oqs || oqs->invalid || oqs->type != X3D_QUERY_OCCLUSION) {
            enc->has_error = true;
        } else {
            wgpu_obj_retain(oqs);
            wgpu_obj_retain(oqs);
            cmd->u.begin_rp.occlusion_qs = oqs;
            pass->occlusion_qs = oqs;
        }
    }
    JS_FreeValue(ctx, occ_v);

    JSValue tsqs_v = JS_GetPropertyStr(ctx, d, "tsQsH");
    cmd->u.begin_rp.ts_begin_idx = -1;
    cmd->u.begin_rp.ts_end_idx = -1;
    pass->ts_end_idx = -1;
    if (!JS_IsNull(tsqs_v) && !JS_IsUndefined(tsqs_v)) {
        WgpuQuerySet *tqs = (WgpuQuerySet *)wgpu_unwrap_obj(tsqs_v, WGPU_OBJ_QUERY_SET);
        JSValue b_v = JS_GetPropertyStr(ctx, d, "tsBegin");
        JSValue e_v = JS_GetPropertyStr(ctx, d, "tsEnd");
        int32_t b_idx = -1, e_idx = -1;
        (void)JS_ToInt32(ctx, &b_idx, b_v);
        (void)JS_ToInt32(ctx, &e_idx, e_v);
        JS_FreeValue(ctx, b_v); JS_FreeValue(ctx, e_v);

        if (!tqs || tqs->invalid || tqs->type != X3D_QUERY_TIMESTAMP ||
            (b_idx >= 0 && (uint32_t)b_idx >= tqs->count) ||
            (e_idx >= 0 && (uint32_t)e_idx >= tqs->count) ||
            (b_idx >= 0 && b_idx == e_idx)) {
            enc->has_error = true;
        } else {
            wgpu_obj_retain(tqs);
            wgpu_obj_retain(tqs);
            cmd->u.begin_rp.ts_qs = tqs;
            cmd->u.begin_rp.ts_begin_idx = b_idx;
            cmd->u.begin_rp.ts_end_idx = e_idx;
            pass->ts_qs = tqs;
            pass->ts_end_idx = e_idx;
        }
    }
    JS_FreeValue(ctx, tsqs_v);

    pass->pass_w = fb_w ? fb_w : 1u;
    pass->pass_h = fb_h ? fb_h : 1u;
    return wgpu_wrap_obj(ctx, pass);
}

static JSValue wgpu_op_enc_begin_compute_pass(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 5) return JS_ThrowTypeError(ctx, "Invalid beginComputePass args");
    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMMAND_ENCODER);
    if (!enc) return JS_ThrowTypeError(ctx, "Invalid GPUCommandEncoder");

    WgpuComputePass *pass = (WgpuComputePass *)wgpu_obj_alloc(st, WGPU_OBJ_COMPUTE_PASS, sizeof(WgpuComputePass));
    if (!pass) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(enc->dev);
    wgpu_obj_retain(enc);
    pass->dev = enc->dev;
    pass->enc = enc;
    pass->ts_end_idx = -1;

    if (!wgpu_enc_check_open(st, enc, "beginComputePass")) {
        pass->invalid = true;
        return wgpu_wrap_obj(ctx, pass);
    }
    enc->state_mode = 1u;

    WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
    if (!cmd) {
        pass->invalid = true;
        return wgpu_wrap_obj(ctx, pass);
    }
    cmd->kind = WGPU_CMD_BEGIN_COMPUTE_PASS;
    cmd->u.begin_cp.ts_begin_idx = -1;
    cmd->u.begin_cp.ts_end_idx = -1;

    if (!JS_IsNull(argv[2]) && !JS_IsUndefined(argv[2])) {
        WgpuQuerySet *tqs = (WgpuQuerySet *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_QUERY_SET);
        int32_t b_idx = -1, e_idx = -1;
        (void)JS_ToInt32(ctx, &b_idx, argv[3]);
        (void)JS_ToInt32(ctx, &e_idx, argv[4]);
        if (!tqs || tqs->invalid || tqs->type != X3D_QUERY_TIMESTAMP ||
            (b_idx >= 0 && (uint32_t)b_idx >= tqs->count) ||
            (e_idx >= 0 && (uint32_t)e_idx >= tqs->count) ||
            (b_idx >= 0 && b_idx == e_idx)) {
            enc->has_error = true;
        } else {
            wgpu_obj_retain(tqs);
            wgpu_obj_retain(tqs);
            cmd->u.begin_cp.ts_qs = tqs;
            cmd->u.begin_cp.ts_begin_idx = b_idx;
            cmd->u.begin_cp.ts_end_idx = e_idx;
            pass->ts_qs = tqs;
            pass->ts_end_idx = e_idx;
        }
    }
    return wgpu_wrap_obj(ctx, pass);
}

static JSValue wgpu_op_enc_copy_b2b(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 7) return JS_UNDEFINED;
    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMMAND_ENCODER);
    if (!wgpu_enc_check_open(st, enc, "copyBufferToBuffer")) return JS_UNDEFINED;

    WgpuBuffer *src = (WgpuBuffer *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_BUFFER);
    WgpuBuffer *dst = (WgpuBuffer *)wgpu_unwrap_obj(argv[4], WGPU_OBJ_BUFFER);
    double so_d = 0.0, do_d = 0.0, sz_d = 0.0;
    (void)JS_ToFloat64(ctx, &so_d, argv[3]);
    (void)JS_ToFloat64(ctx, &do_d, argv[5]);
    (void)JS_ToFloat64(ctx, &sz_d, argv[6]);
    uint64_t so = (uint64_t)so_d, doff = (uint64_t)do_d, sz = (uint64_t)sz_d;

    if (!src || !dst || src->invalid || dst->invalid || src->dev != enc->dev || dst->dev != enc->dev ||
        !(src->usage & WGPU_BUF_USAGE_COPY_SRC) || !(dst->usage & WGPU_BUF_USAGE_COPY_DST) ||
        (so % 4ULL) != 0ULL || (doff % 4ULL) != 0ULL || (sz % 4ULL) != 0ULL ||
        so > src->size || sz > src->size - so || doff > dst->size || sz > dst->size - doff ||
        (src == dst && ((so < doff + sz && doff < so + sz)))) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }

    WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
    if (!cmd) return JS_UNDEFINED;
    cmd->kind = WGPU_CMD_COPY_B2B;
    wgpu_obj_retain(src);
    wgpu_obj_retain(dst);
    cmd->u.copy_b2b.src = src;
    cmd->u.copy_b2b.src_off = so;
    cmd->u.copy_b2b.dst = dst;
    cmd->u.copy_b2b.dst_off = doff;
    cmd->u.copy_b2b.size = sz;
    return JS_UNDEFINED;
}

static JSValue wgpu_op_enc_copy_bt(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv, bool is_b2t)
{
    if (argc < 15) return JS_UNDEFINED;
    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMMAND_ENCODER);
    if (!wgpu_enc_check_open(st, enc, is_b2t ? "copyBufferToTexture" : "copyTextureToBuffer"))
        return JS_UNDEFINED;

    WgpuBuffer *buf = NULL;
    WgpuTexture *tex = NULL;
    double boff_d = 0.0;
    uint32_t bpr = 0u, rpi = 0u, mip = 0u, ox = 0u, oy = 0u, oz = 0u, aspect = 0u, w = 0u, h = 0u, d = 0u;

    if (is_b2t) {
        buf = (WgpuBuffer *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_BUFFER);
        (void)JS_ToFloat64(ctx, &boff_d, argv[3]);
        (void)JS_ToUint32(ctx, &bpr, argv[4]);
        (void)JS_ToUint32(ctx, &rpi, argv[5]);
        tex = (WgpuTexture *)wgpu_unwrap_obj(argv[6], WGPU_OBJ_TEXTURE);
        (void)JS_ToUint32(ctx, &mip, argv[7]);
        (void)JS_ToUint32(ctx, &ox, argv[8]);
        (void)JS_ToUint32(ctx, &oy, argv[9]);
        (void)JS_ToUint32(ctx, &oz, argv[10]);
        (void)JS_ToUint32(ctx, &aspect, argv[11]);
    } else {
        tex = (WgpuTexture *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_TEXTURE);
        (void)JS_ToUint32(ctx, &mip, argv[3]);
        (void)JS_ToUint32(ctx, &ox, argv[4]);
        (void)JS_ToUint32(ctx, &oy, argv[5]);
        (void)JS_ToUint32(ctx, &oz, argv[6]);
        (void)JS_ToUint32(ctx, &aspect, argv[7]);
        buf = (WgpuBuffer *)wgpu_unwrap_obj(argv[8], WGPU_OBJ_BUFFER);
        (void)JS_ToFloat64(ctx, &boff_d, argv[9]);
        (void)JS_ToUint32(ctx, &bpr, argv[10]);
        (void)JS_ToUint32(ctx, &rpi, argv[11]);
    }
    (void)aspect;
    (void)JS_ToUint32(ctx, &w, argv[12]);
    (void)JS_ToUint32(ctx, &h, argv[13]);
    (void)JS_ToUint32(ctx, &d, argv[14]);
    uint64_t boff = (uint64_t)boff_d;

    if (!buf || !tex || buf->invalid || tex->invalid || buf->dev != enc->dev || tex->dev != enc->dev) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }
    if (is_b2t) {
        if (!(buf->usage & WGPU_BUF_USAGE_COPY_SRC) || !(tex->wgpu_usage & WGPU_TEX_USAGE_COPY_DST)) {
            enc->has_error = true;
            return JS_UNDEFINED;
        }
    } else {
        if (!(tex->wgpu_usage & WGPU_TEX_USAGE_COPY_SRC) || !(buf->usage & WGPU_BUF_USAGE_COPY_DST)) {
            enc->has_error = true;
            return JS_UNDEFINED;
        }
    }

    uint32_t bw = 1u, bh = 1u, bbytes = 4u;
    if (!wgpu_fmt_block_info(tex->desc.format, &bw, &bh, &bbytes) || mip >= tex->desc.mip_level_count) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }
    if ((w % bw) != 0u || (h % bh) != 0u || (ox % bw) != 0u || (oy % bh) != 0u) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }
    uint32_t mw = wgpu_mip_dim(tex->desc.width, mip);
    uint32_t mh = wgpu_mip_dim(tex->desc.height, mip);
    uint32_t md = (tex->wgpu_dim == 3u) ? wgpu_mip_dim(tex->desc.depth_or_array_layers, mip)
                                        : tex->desc.depth_or_array_layers;
    if (ox > mw || w > mw - ox || oy > mh || h > mh - oy || oz > md || d > md - oz) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }

    if (w == 0u || h == 0u || d == 0u) return JS_UNDEFINED;

    uint32_t block_cols = w / bw;
    uint32_t block_rows = h / bh;
    uint32_t tight_bpr = block_cols * bbytes;
    if ((block_rows > 1u || d > 1u) && (bpr == 0u || (bpr % 256u) != 0u || bpr < tight_bpr)) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }
    if (bpr != 0u && ((bpr % 256u) != 0u || bpr < tight_bpr)) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }
    uint32_t eff_bpr = bpr ? bpr : tight_bpr;
    if (d > 1u && (rpi == 0u || rpi < block_rows)) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }
    if (rpi != 0u && rpi < block_rows) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }
    uint32_t eff_rpi = rpi ? rpi : block_rows;
    uint64_t req_bytes = ((uint64_t)(d - 1u) * eff_rpi + (uint64_t)(block_rows - 1u)) * eff_bpr + tight_bpr;
    if (boff > buf->size || req_bytes > buf->size - boff) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }

    WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
    if (!cmd) return JS_UNDEFINED;
    cmd->kind = is_b2t ? WGPU_CMD_COPY_B2T : WGPU_CMD_COPY_T2B;
    wgpu_obj_retain(buf);
    wgpu_obj_retain(tex);
    cmd->u.copy_bt.buf = buf;
    cmd->u.copy_bt.buf_off = boff;
    cmd->u.copy_bt.bpr = eff_bpr;
    cmd->u.copy_bt.rpi = eff_rpi;
    cmd->u.copy_bt.tex = tex;
    cmd->u.copy_bt.mip = mip;
    cmd->u.copy_bt.ox = ox;
    cmd->u.copy_bt.oy = oy;
    cmd->u.copy_bt.oz = oz;
    cmd->u.copy_bt.w = w;
    cmd->u.copy_bt.h = h;
    cmd->u.copy_bt.d = d;
    return JS_UNDEFINED;
}

static JSValue wgpu_op_enc_copy_t2t(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 15) return JS_UNDEFINED;
    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMMAND_ENCODER);
    if (!wgpu_enc_check_open(st, enc, "copyTextureToTexture")) return JS_UNDEFINED;

    WgpuTexture *src = (WgpuTexture *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_TEXTURE);
    WgpuTexture *dst = (WgpuTexture *)wgpu_unwrap_obj(argv[7], WGPU_OBJ_TEXTURE);
    uint32_t smip = 0u, sx = 0u, sy = 0u, sz = 0u, dmip = 0u, dx = 0u, dy = 0u, dz = 0u, w = 0u, h = 0u, d = 0u;
    (void)JS_ToUint32(ctx, &smip, argv[3]);
    (void)JS_ToUint32(ctx, &sx, argv[4]);
    (void)JS_ToUint32(ctx, &sy, argv[5]);
    (void)JS_ToUint32(ctx, &sz, argv[6]);
    (void)JS_ToUint32(ctx, &dmip, argv[8]);
    (void)JS_ToUint32(ctx, &dx, argv[9]);
    (void)JS_ToUint32(ctx, &dy, argv[10]);
    (void)JS_ToUint32(ctx, &dz, argv[11]);
    (void)JS_ToUint32(ctx, &w, argv[12]);
    (void)JS_ToUint32(ctx, &h, argv[13]);
    (void)JS_ToUint32(ctx, &d, argv[14]);

    if (!src || !dst || src->invalid || dst->invalid || src->dev != enc->dev || dst->dev != enc->dev ||
        !(src->wgpu_usage & WGPU_TEX_USAGE_COPY_SRC) || !(dst->wgpu_usage & WGPU_TEX_USAGE_COPY_DST) ||
        smip >= src->desc.mip_level_count || dmip >= dst->desc.mip_level_count ||
        src->desc.sample_count != dst->desc.sample_count) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }
    if (w == 0u || h == 0u || d == 0u) return JS_UNDEFINED;

    WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
    if (!cmd) return JS_UNDEFINED;
    cmd->kind = WGPU_CMD_COPY_T2T;
    wgpu_obj_retain(src);
    wgpu_obj_retain(dst);
    cmd->u.copy_t2t.src = src; cmd->u.copy_t2t.src_mip = smip;
    cmd->u.copy_t2t.sx = sx; cmd->u.copy_t2t.sy = sy; cmd->u.copy_t2t.sz = sz;
    cmd->u.copy_t2t.dst = dst; cmd->u.copy_t2t.dst_mip = dmip;
    cmd->u.copy_t2t.dx = dx; cmd->u.copy_t2t.dy = dy; cmd->u.copy_t2t.dz = dz;
    cmd->u.copy_t2t.w = w; cmd->u.copy_t2t.h = h; cmd->u.copy_t2t.d = d;
    return JS_UNDEFINED;
}

static JSValue wgpu_op_enc_clear_buffer(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 5) return JS_UNDEFINED;
    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMMAND_ENCODER);
    if (!wgpu_enc_check_open(st, enc, "clearBuffer")) return JS_UNDEFINED;

    WgpuBuffer *buf = (WgpuBuffer *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_BUFFER);
    double off_d = 0.0, sz_d = 0.0;
    (void)JS_ToFloat64(ctx, &off_d, argv[3]);
    (void)JS_ToFloat64(ctx, &sz_d, argv[4]);
    uint64_t off = (uint64_t)off_d, sz = (uint64_t)sz_d;

    if (!buf || buf->invalid || buf->dev != enc->dev || !(buf->usage & WGPU_BUF_USAGE_COPY_DST) ||
        (off % 4ULL) != 0ULL || (sz % 4ULL) != 0ULL || off > buf->size || sz > buf->size - off) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }
    if (sz == 0ULL) return JS_UNDEFINED;

    WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
    if (!cmd) return JS_UNDEFINED;
    cmd->kind = WGPU_CMD_CLEAR_BUFFER;
    wgpu_obj_retain(buf);
    cmd->u.clear_buf.buf = buf;
    cmd->u.clear_buf.offset = off;
    cmd->u.clear_buf.size = sz;
    return JS_UNDEFINED;
}

static JSValue wgpu_op_enc_resolve_query_set(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 7) return JS_UNDEFINED;
    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMMAND_ENCODER);
    if (!wgpu_enc_check_open(st, enc, "resolveQuerySet")) return JS_UNDEFINED;

    WgpuQuerySet *qs = (WgpuQuerySet *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_QUERY_SET);
    uint32_t first = 0u, count = 0u;
    (void)JS_ToUint32(ctx, &first, argv[3]);
    (void)JS_ToUint32(ctx, &count, argv[4]);
    WgpuBuffer *dst = (WgpuBuffer *)wgpu_unwrap_obj(argv[5], WGPU_OBJ_BUFFER);
    double off_d = 0.0;
    (void)JS_ToFloat64(ctx, &off_d, argv[6]);
    uint64_t off = (uint64_t)off_d;

    uint64_t req_bytes = (uint64_t)count * 8ULL;
    if (!qs || qs->invalid || !dst || dst->invalid || qs->dev != enc->dev || dst->dev != enc->dev ||
        !(dst->usage & WGPU_BUF_USAGE_QUERY_RESOLVE) ||
        first > qs->count || count > qs->count - first ||
        (off % 256ULL) != 0ULL || off > dst->size || req_bytes > dst->size - off) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }

    WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
    if (!cmd) return JS_UNDEFINED;
    cmd->kind = WGPU_CMD_RESOLVE_QUERY_SET;
    wgpu_obj_retain(qs);
    wgpu_obj_retain(dst);
    cmd->u.resolve_qs.qs = qs;
    cmd->u.resolve_qs.first = first;
    cmd->u.resolve_qs.count = count;
    cmd->u.resolve_qs.dst = dst;
    cmd->u.resolve_qs.dst_off = off;
    return JS_UNDEFINED;
}

static JSValue wgpu_op_enc_write_timestamp(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 4) return JS_UNDEFINED;
    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMMAND_ENCODER);
    if (!wgpu_enc_check_open(st, enc, "writeTimestamp")) return JS_UNDEFINED;

    WgpuQuerySet *qs = (WgpuQuerySet *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_QUERY_SET);
    uint32_t idx = 0u;
    (void)JS_ToUint32(ctx, &idx, argv[3]);

    if (!qs || qs->invalid || qs->dev != enc->dev || qs->type != X3D_QUERY_TIMESTAMP ||
        idx >= qs->count || !(enc->dev->enabled_features & WGPU_FEAT_TIMESTAMP_QUERY)) {
        enc->has_error = true;
        return JS_UNDEFINED;
    }

    WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
    if (!cmd) return JS_UNDEFINED;
    cmd->kind = WGPU_CMD_WRITE_TIMESTAMP;
    wgpu_obj_retain(qs);
    cmd->u.write_ts.qs = qs;
    cmd->u.write_ts.idx = idx;
    return JS_UNDEFINED;
}

static JSValue wgpu_op_enc_debug_group(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 3 || !JS_IsObject(argv[1])) return JS_UNDEFINED;
    WgpuObjHeader *hdr = (WgpuObjHeader *)JS_GetOpaque(argv[1], wgpu_handle_class);
    uint32_t action = 0u;
    (void)JS_ToUint32(ctx, &action, argv[2]);
    if (!hdr) return JS_UNDEFINED;

    if (hdr->kind == WGPU_OBJ_COMMAND_ENCODER) {
        WgpuCommandEncoder *enc = (WgpuCommandEncoder *)hdr;
        if (!wgpu_enc_check_open(st, enc, "debugGroup")) return JS_UNDEFINED;
        if (action == 0u) enc->debug_depth++;
        else if (action == 1u) {
            if (enc->debug_depth == 0u) enc->has_error = true;
            else enc->debug_depth--;
        }
    } else if (hdr->kind == WGPU_OBJ_RENDER_PASS) {
        WgpuRenderPass *rp = (WgpuRenderPass *)hdr;
        if (rp->ended) { wgpu_push_err(st, WGPU_ERR_VALIDATION, "Render pass already ended"); return JS_UNDEFINED; }
        if (action == 0u) rp->debug_depth++;
        else if (action == 1u) {
            if (rp->debug_depth == 0u) rp->enc->has_error = true;
            else rp->debug_depth--;
        }
    } else if (hdr->kind == WGPU_OBJ_COMPUTE_PASS) {
        WgpuComputePass *cp = (WgpuComputePass *)hdr;
        if (cp->ended) { wgpu_push_err(st, WGPU_ERR_VALIDATION, "Compute pass already ended"); return JS_UNDEFINED; }
        if (action == 0u) cp->debug_depth++;
        else if (action == 1u) {
            if (cp->debug_depth == 0u) cp->enc->has_error = true;
            else cp->debug_depth--;
        }
    }
    return JS_UNDEFINED;
}

static JSValue wgpu_op_enc_finish(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 2) return JS_ThrowTypeError(ctx, "Invalid finish args");
    WgpuCommandEncoder *enc = (WgpuCommandEncoder *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMMAND_ENCODER);
    if (!enc) return JS_ThrowTypeError(ctx, "Invalid GPUCommandEncoder");

    WgpuCommandBuffer *cb = (WgpuCommandBuffer *)wgpu_obj_alloc(
        st, WGPU_OBJ_COMMAND_BUFFER, sizeof(WgpuCommandBuffer));
    if (!cb) return JS_ThrowOutOfMemory(ctx);
    wgpu_obj_retain(enc->dev);
    cb->dev = enc->dev;

    if (enc->state_mode != 0u || enc->debug_depth != 0u || enc->has_error || enc->dev->destroyed) {
        enc->state_mode = 3u;
        cb->invalid = true;
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUCommandEncoder.finish() failed validation");
        return wgpu_wrap_obj(ctx, cb);
    }

    enc->state_mode = 2u;
    cb->cmds = enc->cmds;
    cb->cmd_count = enc->cmd_count;
    enc->cmds = NULL;
    enc->cmd_count = 0u;
    enc->cmd_cap = 0u;
    return wgpu_wrap_obj(ctx, cb);
}

/* Render Pass & Compute Pass Recording */
static void wgpu_record_set_bind_group(JSContext *ctx, WgpuCommandEncoder *enc,
                                       uint32_t gidx, JSValueConst bg_val, JSValueConst dyn_arr)
{
    WgpuBindGroup *bg = NULL;
    if (!JS_IsNull(bg_val) && !JS_IsUndefined(bg_val)) {
        bg = (WgpuBindGroup *)wgpu_unwrap_obj(bg_val, WGPU_OBJ_BIND_GROUP);
        if (!bg || bg->invalid || bg->dev != enc->dev) {
            enc->has_error = true;
            return;
        }
    }
    if (gidx >= 4u) {
        enc->has_error = true;
        return;
    }

    JSValue len_v = JS_GetPropertyStr(ctx, dyn_arr, "length");
    uint32_t dyn_count = 0u;
    (void)JS_ToUint32(ctx, &dyn_count, len_v);
    JS_FreeValue(ctx, len_v);

    uint32_t expected_dyn = bg ? bg->dyn_offset_count : 0u;
    if (dyn_count != expected_dyn || dyn_count > 12u) {
        enc->has_error = true;
        return;
    }

    WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
    if (!cmd) return;
    cmd->kind = WGPU_CMD_SET_BIND_GROUP;
    cmd->u.set_bg.group_idx = gidx;
    if (bg) wgpu_obj_retain(bg);
    cmd->u.set_bg.bg = bg;
    cmd->u.set_bg.dyn_count = dyn_count;

    uint32_t di = 0u;
    for (uint32_t i = 0u; i < dyn_count; ++i) {
        JSValue dv = JS_GetPropertyUint32(ctx, dyn_arr, i);
        uint32_t doff = 0u;
        (void)JS_ToUint32(ctx, &doff, dv);
        JS_FreeValue(ctx, dv);
        if ((doff % 256u) != 0u) enc->has_error = true;
        cmd->u.set_bg.dyn_offsets[i] = doff;
    }
    if (bg) {
        for (uint32_t e = 0u; e < bg->entry_count && di < dyn_count; ++e) {
            if (!bg->entries[e].has_dynamic_offset) continue;
            uint64_t total_off = bg->entries[e].buf_offset + (uint64_t)cmd->u.set_bg.dyn_offsets[di++];
            if (!bg->entries[e].buf || total_off + bg->entries[e].buf_size > bg->entries[e].buf->size) {
                enc->has_error = true;
            }
        }
    }
}

static JSValue wgpu_op_rpass(JSContext *ctx, WebGpuState *st, int op, int argc, JSValueConst *argv)
{
    if (argc < 2) return JS_UNDEFINED;
    WgpuRenderPass *rp = (WgpuRenderPass *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_RENDER_PASS);
    if (!rp) return JS_ThrowTypeError(ctx, "Invalid GPURenderPassEncoder");

    if (rp->ended) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPURenderPassEncoder has already ended");
        return JS_UNDEFINED;
    }
    if (rp->invalid || !rp->enc) {
        if (op == WGPU_OP_RPASS_END) rp->ended = true;
        return JS_UNDEFINED;
    }
    WgpuCommandEncoder *enc = rp->enc;

    switch (op) {
        case WGPU_OP_RPASS_SET_PIPELINE: {
            WgpuRenderPipeline *pipe = (WgpuRenderPipeline *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_RENDER_PIPELINE);
            if (!pipe || pipe->invalid || pipe->dev != enc->dev) {
                enc->has_error = true;
                return JS_UNDEFINED;
            }
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_SET_RENDER_PIPELINE;
                wgpu_obj_retain(pipe);
                cmd->u.set_rp.pipe = pipe;
            }
            break;
        }
        case WGPU_OP_RPASS_SET_BIND_GROUP: {
            uint32_t gidx = 0u;
            (void)JS_ToUint32(ctx, &gidx, argv[2]);
            wgpu_record_set_bind_group(ctx, enc, gidx, argv[3], argv[4]);
            break;
        }
        case WGPU_OP_RPASS_SET_VERTEX_BUFFER: {
            uint32_t slot = 0u;
            double off_d = 0.0, sz_d = -1.0;
            (void)JS_ToUint32(ctx, &slot, argv[2]);
            (void)JS_ToFloat64(ctx, &off_d, argv[4]);
            (void)JS_ToFloat64(ctx, &sz_d, argv[5]);
            if (slot >= X3D_MAX_VERTEX_BUFFERS) { enc->has_error = true; return JS_UNDEFINED; }
            WgpuBuffer *buf = NULL;
            uint64_t off = (uint64_t)off_d;
            if (!JS_IsNull(argv[3]) && !JS_IsUndefined(argv[3])) {
                buf = (WgpuBuffer *)wgpu_unwrap_obj(argv[3], WGPU_OBJ_BUFFER);
                if (!buf || buf->invalid || buf->dev != enc->dev || !(buf->usage & WGPU_BUF_USAGE_VERTEX) ||
                    (off % 4ULL) != 0ULL || off > buf->size ||
                    (sz_d >= 0.0 && (uint64_t)sz_d > buf->size - off)) {
                    enc->has_error = true;
                    return JS_UNDEFINED;
                }
            }
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_SET_VERTEX_BUFFER;
                cmd->u.set_vb.slot = slot;
                if (buf) wgpu_obj_retain(buf);
                cmd->u.set_vb.buf = buf;
                cmd->u.set_vb.offset = off;
            }
            break;
        }
        case WGPU_OP_RPASS_SET_INDEX_BUFFER: {
            WgpuBuffer *buf = (WgpuBuffer *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_BUFFER);
            uint32_t fmt = 0u;
            double off_d = 0.0, sz_d = -1.0;
            (void)JS_ToUint32(ctx, &fmt, argv[3]);
            (void)JS_ToFloat64(ctx, &off_d, argv[4]);
            (void)JS_ToFloat64(ctx, &sz_d, argv[5]);
            uint64_t off = (uint64_t)off_d;
            uint64_t align = (fmt == 1u) ? 4ULL : 2ULL;
            if (!buf || buf->invalid || buf->dev != enc->dev || !(buf->usage & WGPU_BUF_USAGE_INDEX) ||
                (off % align) != 0ULL || off > buf->size ||
                (sz_d >= 0.0 && (uint64_t)sz_d > buf->size - off)) {
                enc->has_error = true;
                return JS_UNDEFINED;
            }
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_SET_INDEX_BUFFER;
                wgpu_obj_retain(buf);
                cmd->u.set_ib.buf = buf;
                cmd->u.set_ib.fmt = (fmt == 1u) ? X3D_INDEX_UINT32 : X3D_INDEX_UINT16;
                cmd->u.set_ib.offset = off;
            }
            break;
        }
        case WGPU_OP_RPASS_SET_VIEWPORT: {
            double v[6] = {0};
            for (int i = 0; i < 6; ++i) (void)JS_ToFloat64(ctx, &v[i], argv[2 + i]);
            if (v[2] < 0.0 || v[3] < 0.0 || v[4] < 0.0 || v[4] > 1.0 || v[5] < 0.0 || v[5] > 1.0) {
                enc->has_error = true;
                return JS_UNDEFINED;
            }
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_SET_VIEWPORT;
                cmd->u.viewport.x = (float)v[0];
                cmd->u.viewport.y = (float)v[1];
                cmd->u.viewport.w = (float)v[2];
                cmd->u.viewport.h = (float)v[3];
                cmd->u.viewport.min_d = (float)v[4];
                cmd->u.viewport.max_d = (float)v[5];
            }
            break;
        }
        case WGPU_OP_RPASS_SET_SCISSOR: {
            uint32_t x = 0u, y = 0u, w = 0u, h = 0u;
            (void)JS_ToUint32(ctx, &x, argv[2]);
            (void)JS_ToUint32(ctx, &y, argv[3]);
            (void)JS_ToUint32(ctx, &w, argv[4]);
            (void)JS_ToUint32(ctx, &h, argv[5]);
            if (x + w > rp->pass_w || y + h > rp->pass_h) {
                enc->has_error = true;
                return JS_UNDEFINED;
            }
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_SET_SCISSOR;
                cmd->u.scissor.x = (int32_t)x;
                cmd->u.scissor.y = (int32_t)y;
                cmd->u.scissor.w = w;
                cmd->u.scissor.h = h;
            }
            break;
        }
        case WGPU_OP_RPASS_SET_BLEND_CONST: {
            double c[4] = {0};
            for (int i = 0; i < 4; ++i) (void)JS_ToFloat64(ctx, &c[i], argv[2 + i]);
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_SET_BLEND_CONST;
                for (int i = 0; i < 4; ++i) cmd->u.blend_const.rgba[i] = (float)c[i];
            }
            break;
        }
        case WGPU_OP_RPASS_SET_STENCIL_REF: {
            uint32_t ref_v = 0u;
            (void)JS_ToUint32(ctx, &ref_v, argv[2]);
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_SET_STENCIL_REF;
                cmd->u.stencil_ref.ref_val = ref_v;
            }
            break;
        }
        case WGPU_OP_RPASS_OCCLUSION_QUERY: {
            bool is_begin = JS_ToBool(ctx, argv[2]) != 0;
            uint32_t qidx = 0u;
            (void)JS_ToUint32(ctx, &qidx, argv[3]);
            if (!rp->occlusion_qs ||
                (is_begin && (rp->occlusion_active || qidx >= rp->occlusion_qs->count)) ||
                (!is_begin && !rp->occlusion_active)) {
                enc->has_error = true;
                return JS_UNDEFINED;
            }
            rp->occlusion_active = is_begin;
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = is_begin ? WGPU_CMD_BEGIN_OCCLUSION_QUERY : WGPU_CMD_END_OCCLUSION_QUERY;
                cmd->u.query.query_idx = qidx;
            }
            break;
        }
        case WGPU_OP_RPASS_DRAW: {
            uint32_t vc = 0u, ic = 1u, fv = 0u, fi = 0u;
            (void)JS_ToUint32(ctx, &vc, argv[2]);
            (void)JS_ToUint32(ctx, &ic, argv[3]);
            (void)JS_ToUint32(ctx, &fv, argv[4]);
            (void)JS_ToUint32(ctx, &fi, argv[5]);
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_DRAW;
                cmd->u.draw.vert_count = vc;
                cmd->u.draw.inst_count = ic;
                cmd->u.draw.first_vert = fv;
                cmd->u.draw.first_inst = fi;
            }
            break;
        }
        case WGPU_OP_RPASS_DRAW_INDEXED: {
            uint32_t icnt = 0u, inst = 1u, fidx = 0u, finst = 0u;
            int32_t bvert = 0;
            (void)JS_ToUint32(ctx, &icnt, argv[2]);
            (void)JS_ToUint32(ctx, &inst, argv[3]);
            (void)JS_ToUint32(ctx, &fidx, argv[4]);
            (void)JS_ToInt32(ctx, &bvert, argv[5]);
            (void)JS_ToUint32(ctx, &finst, argv[6]);
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_DRAW_INDEXED;
                cmd->u.draw_indexed.idx_count = icnt;
                cmd->u.draw_indexed.inst_count = inst;
                cmd->u.draw_indexed.first_idx = fidx;
                cmd->u.draw_indexed.base_vert = bvert;
                cmd->u.draw_indexed.first_inst = finst;
            }
            break;
        }
        case WGPU_OP_RPASS_DRAW_INDIRECT: {
            bool indexed = JS_ToBool(ctx, argv[2]) != 0;
            WgpuBuffer *ibuf = (WgpuBuffer *)wgpu_unwrap_obj(argv[3], WGPU_OBJ_BUFFER);
            double off_d = 0.0;
            (void)JS_ToFloat64(ctx, &off_d, argv[4]);
            uint64_t off = (uint64_t)off_d;
            uint64_t need_sz = indexed ? 20ULL : 16ULL;
            if (!ibuf || ibuf->invalid || ibuf->dev != enc->dev ||
                !(ibuf->usage & WGPU_BUF_USAGE_INDIRECT) ||
                (off % 4ULL) != 0ULL || off > ibuf->size || need_sz > ibuf->size - off) {
                enc->has_error = true;
                return JS_UNDEFINED;
            }
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = indexed ? WGPU_CMD_DRAW_INDEXED_INDIRECT : WGPU_CMD_DRAW_INDIRECT;
                wgpu_obj_retain(ibuf);
                cmd->u.indirect.buf = ibuf;
                cmd->u.indirect.offset = off;
            }
            break;
        }
        case WGPU_OP_RPASS_END: {
            rp->ended = true;
            if (rp->debug_depth != 0u || rp->occlusion_active) enc->has_error = true;
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) cmd->kind = WGPU_CMD_END_RENDER_PASS;
            if (rp->ts_qs && rp->ts_end_idx >= 0) {
                WgpuCmd *tsc = wgpu_enc_push_cmd(enc);
                if (tsc) {
                    tsc->kind = WGPU_CMD_WRITE_TIMESTAMP;
                    wgpu_obj_retain(rp->ts_qs);
                    tsc->u.write_ts.qs = rp->ts_qs;
                    tsc->u.write_ts.idx = (uint32_t)rp->ts_end_idx;
                }
            }
            if (enc->state_mode == 1u) enc->state_mode = 0u;
            break;
        }
        default:
            break;
    }
    return JS_UNDEFINED;
}

static JSValue wgpu_op_cpass(JSContext *ctx, WebGpuState *st, int op, int argc, JSValueConst *argv)
{
    if (argc < 2) return JS_UNDEFINED;
    WgpuComputePass *cp = (WgpuComputePass *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_COMPUTE_PASS);
    if (!cp) return JS_ThrowTypeError(ctx, "Invalid GPUComputePassEncoder");

    if (cp->ended) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUComputePassEncoder has already ended");
        return JS_UNDEFINED;
    }
    if (cp->invalid || !cp->enc) {
        if (op == WGPU_OP_CPASS_END) cp->ended = true;
        return JS_UNDEFINED;
    }
    WgpuCommandEncoder *enc = cp->enc;

    switch (op) {
        case WGPU_OP_CPASS_SET_PIPELINE: {
            WgpuComputePipeline *pipe = (WgpuComputePipeline *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_COMPUTE_PIPELINE);
            if (!pipe || pipe->invalid || pipe->dev != enc->dev) {
                enc->has_error = true;
                return JS_UNDEFINED;
            }
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_SET_COMPUTE_PIPELINE;
                wgpu_obj_retain(pipe);
                cmd->u.set_cp.pipe = pipe;
            }
            break;
        }
        case WGPU_OP_CPASS_SET_BIND_GROUP: {
            uint32_t gidx = 0u;
            (void)JS_ToUint32(ctx, &gidx, argv[2]);
            wgpu_record_set_bind_group(ctx, enc, gidx, argv[3], argv[4]);
            break;
        }
        case WGPU_OP_CPASS_DISPATCH: {
            uint32_t x = 0u, y = 1u, z = 1u;
            (void)JS_ToUint32(ctx, &x, argv[2]);
            (void)JS_ToUint32(ctx, &y, argv[3]);
            (void)JS_ToUint32(ctx, &z, argv[4]);
            if (x > 65535u || y > 65535u || z > 65535u) {
                enc->has_error = true;
                return JS_UNDEFINED;
            }
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_DISPATCH;
                cmd->u.dispatch.x = x;
                cmd->u.dispatch.y = y;
                cmd->u.dispatch.z = z;
            }
            break;
        }
        case WGPU_OP_CPASS_DISPATCH_INDIRECT: {
            WgpuBuffer *ibuf = (WgpuBuffer *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_BUFFER);
            double off_d = 0.0;
            (void)JS_ToFloat64(ctx, &off_d, argv[3]);
            uint64_t off = (uint64_t)off_d;
            if (!ibuf || ibuf->invalid || ibuf->dev != enc->dev ||
                !(ibuf->usage & WGPU_BUF_USAGE_INDIRECT) ||
                (off % 4ULL) != 0ULL || off > ibuf->size || 12ULL > ibuf->size - off) {
                enc->has_error = true;
                return JS_UNDEFINED;
            }
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) {
                cmd->kind = WGPU_CMD_DISPATCH_INDIRECT;
                wgpu_obj_retain(ibuf);
                cmd->u.indirect.buf = ibuf;
                cmd->u.indirect.offset = off;
            }
            break;
        }
        case WGPU_OP_CPASS_END: {
            cp->ended = true;
            if (cp->debug_depth != 0u) enc->has_error = true;
            WgpuCmd *cmd = wgpu_enc_push_cmd(enc);
            if (cmd) cmd->kind = WGPU_CMD_END_COMPUTE_PASS;
            if (cp->ts_qs && cp->ts_end_idx >= 0) {
                WgpuCmd *tsc = wgpu_enc_push_cmd(enc);
                if (tsc) {
                    tsc->kind = WGPU_CMD_WRITE_TIMESTAMP;
                    wgpu_obj_retain(cp->ts_qs);
                    tsc->u.write_ts.qs = cp->ts_qs;
                    tsc->u.write_ts.idx = (uint32_t)cp->ts_end_idx;
                }
            }
            if (enc->state_mode == 1u) enc->state_mode = 0u;
            break;
        }
        default:
            break;
    }
    return JS_UNDEFINED;
}

/* Atomic Queue Execution & Resource Binding Translation */
static void wgpu_bind_pass_resources(X3dDevice *rhi, bool is_compute,
                                     const WgpuReflEntry *refl, uint32_t refl_count,
                                     WgpuBindGroup *const bgs[4],
                                     const uint32_t dyn_offs[4][12])
{
    X3dBufferBinding bufs[32];
    X3dTextureBinding texs[32];
    uint32_t buf_n = 0u;
    uint32_t tex_n = 0u;

    X3dSampler *any_smp = NULL;
    for (uint32_t g = 0u; g < 4u && !any_smp; ++g) {
        const WgpuBindGroup *bg = bgs[g];
        if (!bg) continue;
        for (uint32_t i = 0u; i < bg->entry_count; ++i) {
            if (bg->entries[i].kind == 2u && bg->entries[i].sampler && bg->entries[i].sampler->rhi_smp) {
                any_smp = bg->entries[i].sampler->rhi_smp;
                break;
            }
        }
    }

    for (uint32_t g = 0u; g < 4u; ++g) {
        const WgpuBindGroup *bg = bgs[g];
        if (!bg) continue;

        X3dSampler *grp_smp = any_smp;
        for (uint32_t i = 0u; i < bg->entry_count; ++i) {
            if (bg->entries[i].kind == 2u && bg->entries[i].sampler && bg->entries[i].sampler->rhi_smp) {
                grp_smp = bg->entries[i].sampler->rhi_smp;
                break;
            }
        }

        uint32_t di = 0u;
        for (uint32_t i = 0u; i < bg->entry_count; ++i) {
            const WgpuBgEntry *e = &bg->entries[i];
            if (e->kind == 1u && e->buf && e->buf->rhi_buf && buf_n < 32u) {
                uint64_t off = e->buf_offset;
                if (e->has_dynamic_offset && di < 12u) {
                    off += (uint64_t)dyn_offs[g][di++];
                }
                bufs[buf_n++] = (X3dBufferBinding){
                    .group = g,
                    .binding = e->binding,
                    .buffer = e->buf->rhi_buf,
                    .offset = off,
                    .size = e->buf_size,
                    .is_storage = (e->buf_sub_type != 0u),
                    .read_only = (e->buf_sub_type != 1u)
                };
            } else if (e->kind == 3u && e->view && e->view->tex && tex_n < 32u) {
                X3dTexture *rt = wgpu_tex_rhi(e->view->tex);
                if (!rt) continue;
                uint32_t tslot = 32u;
                for (uint32_t r = 0u; r < refl_count; ++r) {
                    if (refl[r].group == g && refl[r].binding == e->binding && refl[r].kind == 3u) {
                        tslot = refl[r].slot;
                        break;
                    }
                }
                if (tslot < 16u) {
                    texs[tex_n++] = (X3dTextureBinding){
                        .texture_slot = tslot,
                        .sampler_slot = 32u,
                        .group = g,
                        .texture_binding = e->binding,
                        .sampler_binding = 0u,
                        .texture = rt,
                        .base_mip = e->view->base_mip,
                        .mip_count = e->view->mip_count,
                        .base_layer = e->view->base_layer,
                        .layer_count = e->view->layer_count,
                        .sampler = grp_smp
                    };
                }
            } else if (e->kind == 2u && e->sampler && e->sampler->rhi_smp && tex_n < 32u) {
                uint32_t sslot = 32u;
                for (uint32_t r = 0u; r < refl_count; ++r) {
                    if (refl[r].group == g && refl[r].binding == e->binding && refl[r].kind == 2u) {
                        sslot = refl[r].slot;
                        break;
                    }
                }
                if (sslot < 16u) {
                    texs[tex_n++] = (X3dTextureBinding){
                        .texture_slot = 32u,
                        .sampler_slot = sslot,
                        .group = g,
                        .texture_binding = 0u,
                        .sampler_binding = e->binding,
                        .texture = NULL,
                        .sampler = e->sampler->rhi_smp
                    };
                }
            }
        }
    }

    X3dResourceBindings rb;
    memset(&rb, 0, sizeof(rb));
    rb.buffer_count = buf_n;
    rb.buffers = bufs;
    rb.texture_count = tex_n;
    rb.textures = texs;
    if (is_compute) (void)rhi->ops->set_compute_resources(rhi, &rb);
    else (void)rhi->ops->set_render_resources(rhi, &rb);
}

static bool wgpu_check_buf_usable(const WgpuBuffer *b)
{
    return b && !b->invalid && !b->destroyed && b->map_state == 0u && b->rhi_buf != NULL;
}

static bool wgpu_check_tex_usable(const WgpuTexture *t)
{
    return t && !t->invalid && !t->destroyed && wgpu_tex_rhi(t) != NULL;
}

static bool wgpu_validate_cmd_buf_live(const WgpuCommandBuffer *cb)
{
    if (!cb || cb->invalid) return false;
    for (uint32_t i = 0u; i < cb->cmd_count; ++i) {
        const WgpuCmd *c = &cb->cmds[i];
        switch (c->kind) {
            case WGPU_CMD_BEGIN_RENDER_PASS:
                for (uint32_t k = 0u; k < c->u.begin_rp.color_count; ++k) {
                    const WgpuPassColorRec *ca = &c->u.begin_rp.colors[k];
                    if (ca->view && !wgpu_check_tex_usable(ca->view->tex)) return false;
                    if (ca->resolve_view && !wgpu_check_tex_usable(ca->resolve_view->tex)) return false;
                }
                if (c->u.begin_rp.has_ds && c->u.begin_rp.ds_view &&
                    !wgpu_check_tex_usable(c->u.begin_rp.ds_view->tex)) return false;
                if (c->u.begin_rp.occlusion_qs && c->u.begin_rp.occlusion_qs->destroyed) return false;
                if (c->u.begin_rp.ts_qs && c->u.begin_rp.ts_qs->destroyed) return false;
                break;
            case WGPU_CMD_BEGIN_COMPUTE_PASS:
                if (c->u.begin_cp.ts_qs && c->u.begin_cp.ts_qs->destroyed) return false;
                break;
            case WGPU_CMD_SET_BIND_GROUP:
                if (c->u.set_bg.bg) {
                    const WgpuBindGroup *bg = c->u.set_bg.bg;
                    for (uint32_t e = 0u; e < bg->entry_count; ++e) {
                        if (bg->entries[e].kind == 1u && !wgpu_check_buf_usable(bg->entries[e].buf))
                            return false;
                        if (bg->entries[e].kind == 3u && bg->entries[e].view &&
                            !wgpu_check_tex_usable(bg->entries[e].view->tex))
                            return false;
                    }
                }
                break;
            case WGPU_CMD_SET_VERTEX_BUFFER:
                if (c->u.set_vb.buf && !wgpu_check_buf_usable(c->u.set_vb.buf)) return false;
                break;
            case WGPU_CMD_SET_INDEX_BUFFER:
                if (!wgpu_check_buf_usable(c->u.set_ib.buf)) return false;
                break;
            case WGPU_CMD_DRAW_INDIRECT:
            case WGPU_CMD_DRAW_INDEXED_INDIRECT:
            case WGPU_CMD_DISPATCH_INDIRECT:
                if (!wgpu_check_buf_usable(c->u.indirect.buf)) return false;
                break;
            case WGPU_CMD_COPY_B2B:
                if (!wgpu_check_buf_usable(c->u.copy_b2b.src) || !wgpu_check_buf_usable(c->u.copy_b2b.dst))
                    return false;
                break;
            case WGPU_CMD_COPY_B2T:
            case WGPU_CMD_COPY_T2B:
                if (!wgpu_check_buf_usable(c->u.copy_bt.buf) || !wgpu_check_tex_usable(c->u.copy_bt.tex))
                    return false;
                break;
            case WGPU_CMD_COPY_T2T:
                if (!wgpu_check_tex_usable(c->u.copy_t2t.src) || !wgpu_check_tex_usable(c->u.copy_t2t.dst))
                    return false;
                break;
            case WGPU_CMD_CLEAR_BUFFER:
                if (!wgpu_check_buf_usable(c->u.clear_buf.buf)) return false;
                break;
            case WGPU_CMD_RESOLVE_QUERY_SET:
                if (!c->u.resolve_qs.qs || c->u.resolve_qs.qs->destroyed ||
                    !wgpu_check_buf_usable(c->u.resolve_qs.dst)) return false;
                break;
            case WGPU_CMD_WRITE_TIMESTAMP:
                if (!c->u.write_ts.qs || c->u.write_ts.qs->destroyed) return false;
                break;
            default:
                break;
        }
    }
    return true;
}

static void wgpu_ensure_cmd_open(X3dDevice *rhi, bool *io_open)
{
    if (!*io_open) {
        if (rhi->active_cmd_owner && rhi->flush_cmd_owner) {
            rhi->flush_cmd_owner(rhi->active_cmd_owner);
        }
        if (rhi->ops->begin_commands(rhi) == X3D_OK) {
            *io_open = true;
        }
    }
}

static void wgpu_flush_cmd_open(X3dDevice *rhi, bool *io_open)
{
    if (*io_open) {
        (void)rhi->ops->submit_commands(rhi, true);
        *io_open = false;
    }
}

static void wgpu_execute_cmd_buf(Aster *owner, X3dDevice *rhi, const WgpuCommandBuffer *cb, bool *io_open)
{
    WgpuRenderPipeline *cur_rp = NULL;
    WgpuComputePipeline *cur_cp = NULL;
    WgpuQuerySet *cur_occ_qs = NULL;
    uint32_t cur_occ_idx = 0u;
    WgpuBindGroup *bgs[4] = {NULL, NULL, NULL, NULL};
    uint32_t dyn_offs[4][12];
    memset(dyn_offs, 0, sizeof(dyn_offs));
    bool res_dirty = false;

    /* Pre-fetched indirect draw args for the active render pass (max 32 indirect draws/pass) */
    uint32_t ind_cache[32][5];
    uint32_t ind_count = 0u;
    uint32_t ind_cursor = 0u;

    for (uint32_t i = 0u; i < cb->cmd_count; ++i) {
        const WgpuCmd *c = &cb->cmds[i];
        switch (c->kind) {
            case WGPU_CMD_BEGIN_RENDER_PASS: {
                /* Pre-fetch any indirect draw buffers used inside this render pass before opening encoder */
                ind_count = 0u;
                ind_cursor = 0u;
                for (uint32_t j = i + 1u; j < cb->cmd_count && cb->cmds[j].kind != WGPU_CMD_END_RENDER_PASS; ++j) {
                    const WgpuCmd *ic = &cb->cmds[j];
                    if ((ic->kind == WGPU_CMD_DRAW_INDIRECT || ic->kind == WGPU_CMD_DRAW_INDEXED_INDIRECT) &&
                        ind_count < 32u) {
                        wgpu_flush_cmd_open(rhi, io_open);
                        memset(ind_cache[ind_count], 0, sizeof(ind_cache[ind_count]));
                        uint64_t rbytes = (ic->kind == WGPU_CMD_DRAW_INDEXED_INDIRECT) ? 20ULL : 16ULL;
                        (void)rhi->ops->read_buffer(rhi, ic->u.indirect.buf->rhi_buf,
                                                    ic->u.indirect.offset, ind_cache[ind_count], rbytes);
                        ind_count++;
                    }
                }

                wgpu_ensure_cmd_open(rhi, io_open);
                if (c->u.begin_rp.ts_qs && c->u.begin_rp.ts_qs->rhi_qs && c->u.begin_rp.ts_begin_idx >= 0) {
                    (void)rhi->ops->write_timestamp(rhi, c->u.begin_rp.ts_qs->rhi_qs,
                                                    (uint32_t)c->u.begin_rp.ts_begin_idx);
                }

                X3dColorAttachment cas[X3D_MAX_COLOR_ATTACHMENTS];
                memset(cas, 0, sizeof(cas));
                for (uint32_t k = 0u; k < c->u.begin_rp.color_count; ++k) {
                    const WgpuPassColorRec *src = &c->u.begin_rp.colors[k];
                    if (!src->view) continue;
                    cas[k].texture = wgpu_tex_rhi(src->view->tex);
                    cas[k].mip_level = src->view->base_mip;
                    cas[k].slice = src->has_depth_slice ? src->depth_slice : src->view->base_layer;
                    cas[k].load_op = src->load_op;
                    cas[k].store_op = src->store_op;
                    memcpy(cas[k].clear_color, src->clear_color, sizeof(cas[k].clear_color));
                    wgpu_tex_mark_canvas_dirty(src->view->tex);
                    if (src->resolve_view) {
                        cas[k].resolve_target = wgpu_tex_rhi(src->resolve_view->tex);
                        cas[k].resolve_mip = src->resolve_view->base_mip;
                        cas[k].resolve_slice = src->resolve_view->base_layer;
                        wgpu_tex_mark_canvas_dirty(src->resolve_view->tex);
                    }
                }

                X3dDepthStencilAttachment dsa;
                memset(&dsa, 0, sizeof(dsa));
                if (c->u.begin_rp.has_ds && c->u.begin_rp.ds_view) {
                    dsa.texture = wgpu_tex_rhi(c->u.begin_rp.ds_view->tex);
                    dsa.mip_level = c->u.begin_rp.ds_view->base_mip;
                    dsa.slice = c->u.begin_rp.ds_view->base_layer;
                    dsa.depth_load_op = c->u.begin_rp.depth_load;
                    dsa.depth_store_op = c->u.begin_rp.depth_store;
                    dsa.clear_depth = c->u.begin_rp.depth_clear;
                    dsa.stencil_load_op = c->u.begin_rp.stencil_load;
                    dsa.stencil_store_op = c->u.begin_rp.stencil_store;
                    dsa.clear_stencil = c->u.begin_rp.stencil_clear;
                }

                cur_occ_qs = c->u.begin_rp.occlusion_qs;
                X3dRenderPassDesc rp_desc = {
                    .color_attachment_count = c->u.begin_rp.color_count,
                    .color_attachments = cas,
                    .depth_stencil_attachment = c->u.begin_rp.has_ds ? &dsa : NULL,
                    .occlusion_query_set = cur_occ_qs ? cur_occ_qs->rhi_qs : NULL
                };
                (void)rhi->ops->begin_render_pass(rhi, &rp_desc);
                cur_rp = NULL;
                memset(bgs, 0, sizeof(bgs));
                res_dirty = false;
                break;
            }
            case WGPU_CMD_END_RENDER_PASS:
                (void)rhi->ops->end_render_pass(rhi);
                cur_rp = NULL;
                cur_occ_qs = NULL;
                break;
            case WGPU_CMD_SET_RENDER_PIPELINE:
                cur_rp = c->u.set_rp.pipe;
                if (cur_rp && cur_rp->rhi_pipe) {
                    (void)rhi->ops->set_render_pipeline(rhi, cur_rp->rhi_pipe);
                    res_dirty = true;
                }
                break;
            case WGPU_CMD_SET_BIND_GROUP: {
                uint32_t g = c->u.set_bg.group_idx;
                if (g < 4u) {
                    bgs[g] = c->u.set_bg.bg;
                    memcpy(dyn_offs[g], c->u.set_bg.dyn_offsets, sizeof(dyn_offs[g]));
                    res_dirty = true;
                }
                break;
            }
            case WGPU_CMD_SET_VERTEX_BUFFER:
                if (c->u.set_vb.buf && c->u.set_vb.buf->rhi_buf) {
                    (void)rhi->ops->set_vertex_buffer(rhi, c->u.set_vb.slot,
                                                      c->u.set_vb.buf->rhi_buf, c->u.set_vb.offset);
                }
                break;
            case WGPU_CMD_SET_INDEX_BUFFER:
                if (c->u.set_ib.buf && c->u.set_ib.buf->rhi_buf) {
                    (void)rhi->ops->set_index_buffer(rhi, c->u.set_ib.buf->rhi_buf,
                                                     c->u.set_ib.offset, c->u.set_ib.fmt);
                }
                break;
            case WGPU_CMD_SET_VIEWPORT:
                (void)rhi->ops->set_viewport(rhi, c->u.viewport.x, c->u.viewport.y,
                                             c->u.viewport.w, c->u.viewport.h,
                                             c->u.viewport.min_d, c->u.viewport.max_d);
                break;
            case WGPU_CMD_SET_SCISSOR:
                (void)rhi->ops->set_scissor(rhi, c->u.scissor.x, c->u.scissor.y,
                                            c->u.scissor.w, c->u.scissor.h);
                break;
            case WGPU_CMD_SET_BLEND_CONST:
                (void)rhi->ops->set_blend_constant(rhi, c->u.blend_const.rgba);
                break;
            case WGPU_CMD_SET_STENCIL_REF:
                (void)rhi->ops->set_stencil_reference(rhi, c->u.stencil_ref.ref_val,
                                                      c->u.stencil_ref.ref_val);
                break;
            case WGPU_CMD_BEGIN_OCCLUSION_QUERY:
                if (cur_occ_qs && cur_occ_qs->rhi_qs) {
                    cur_occ_idx = c->u.query.query_idx;
                    (void)rhi->ops->begin_query(rhi, cur_occ_qs->rhi_qs, cur_occ_idx);
                }
                break;
            case WGPU_CMD_END_OCCLUSION_QUERY:
                if (cur_occ_qs && cur_occ_qs->rhi_qs) {
                    (void)rhi->ops->end_query(rhi, cur_occ_qs->rhi_qs, cur_occ_idx);
                }
                break;
            case WGPU_CMD_DRAW:
                if (cur_rp) {
                    if (res_dirty) {
                        wgpu_bind_pass_resources(rhi, false, cur_rp->refl, cur_rp->refl_count, bgs, dyn_offs);
                        res_dirty = false;
                    }
                    (void)rhi->ops->draw(rhi, c->u.draw.vert_count, c->u.draw.inst_count,
                                         c->u.draw.first_vert, c->u.draw.first_inst);
                }
                break;
            case WGPU_CMD_DRAW_INDEXED:
                if (cur_rp) {
                    if (res_dirty) {
                        wgpu_bind_pass_resources(rhi, false, cur_rp->refl, cur_rp->refl_count, bgs, dyn_offs);
                        res_dirty = false;
                    }
                    (void)rhi->ops->draw_indexed(rhi, c->u.draw_indexed.idx_count,
                                                 c->u.draw_indexed.inst_count,
                                                 c->u.draw_indexed.first_idx,
                                                 c->u.draw_indexed.base_vert,
                                                 c->u.draw_indexed.first_inst);
                }
                break;
            case WGPU_CMD_DRAW_INDIRECT:
                if (cur_rp && ind_cursor < ind_count) {
                    const uint32_t *a = ind_cache[ind_cursor++];
                    if (res_dirty) {
                        wgpu_bind_pass_resources(rhi, false, cur_rp->refl, cur_rp->refl_count, bgs, dyn_offs);
                        res_dirty = false;
                    }
                    (void)rhi->ops->draw(rhi, a[0], a[1], a[2], a[3]);
                }
                break;
            case WGPU_CMD_DRAW_INDEXED_INDIRECT:
                if (cur_rp && ind_cursor < ind_count) {
                    const uint32_t *a = ind_cache[ind_cursor++];
                    if (res_dirty) {
                        wgpu_bind_pass_resources(rhi, false, cur_rp->refl, cur_rp->refl_count, bgs, dyn_offs);
                        res_dirty = false;
                    }
                    (void)rhi->ops->draw_indexed(rhi, a[0], a[1], a[2], (int32_t)a[3], a[4]);
                }
                break;

            case WGPU_CMD_BEGIN_COMPUTE_PASS:
                wgpu_ensure_cmd_open(rhi, io_open);
                if (c->u.begin_cp.ts_qs && c->u.begin_cp.ts_qs->rhi_qs && c->u.begin_cp.ts_begin_idx >= 0) {
                    (void)rhi->ops->write_timestamp(rhi, c->u.begin_cp.ts_qs->rhi_qs,
                                                    (uint32_t)c->u.begin_cp.ts_begin_idx);
                }
                (void)rhi->ops->begin_compute_pass(rhi);
                cur_cp = NULL;
                memset(bgs, 0, sizeof(bgs));
                res_dirty = false;
                break;
            case WGPU_CMD_END_COMPUTE_PASS:
                (void)rhi->ops->end_compute_pass(rhi);
                cur_cp = NULL;
                break;
            case WGPU_CMD_SET_COMPUTE_PIPELINE:
                cur_cp = c->u.set_cp.pipe;
                if (cur_cp && cur_cp->rhi_pipe) {
                    (void)rhi->ops->set_compute_pipeline(rhi, cur_cp->rhi_pipe);
                    res_dirty = true;
                }
                break;
            case WGPU_CMD_DISPATCH:
                if (cur_cp) {
                    if (res_dirty) {
                        wgpu_bind_pass_resources(rhi, true, cur_cp->refl, cur_cp->refl_count, bgs, dyn_offs);
                        res_dirty = false;
                    }
                    (void)rhi->ops->dispatch_workgroups(rhi, c->u.dispatch.x, c->u.dispatch.y, c->u.dispatch.z);
                }
                break;
            case WGPU_CMD_DISPATCH_INDIRECT:
                if (cur_cp) {
                    uint32_t wg[3] = {0u, 0u, 0u};
                    (void)rhi->ops->end_compute_pass(rhi);
                    wgpu_flush_cmd_open(rhi, io_open);
                    (void)rhi->ops->read_buffer(rhi, c->u.indirect.buf->rhi_buf, c->u.indirect.offset, wg, 12ULL);
                    wgpu_ensure_cmd_open(rhi, io_open);
                    (void)rhi->ops->begin_compute_pass(rhi);
                    (void)rhi->ops->set_compute_pipeline(rhi, cur_cp->rhi_pipe);
                    wgpu_bind_pass_resources(rhi, true, cur_cp->refl, cur_cp->refl_count, bgs, dyn_offs);
                    res_dirty = false;
                    (void)rhi->ops->dispatch_workgroups(rhi, wg[0], wg[1], wg[2]);
                }
                break;

            case WGPU_CMD_COPY_B2B:
                wgpu_ensure_cmd_open(rhi, io_open);
                (void)rhi->ops->copy_buffer_to_buffer(
                    rhi, c->u.copy_b2b.src->rhi_buf, c->u.copy_b2b.src_off,
                    c->u.copy_b2b.dst->rhi_buf, c->u.copy_b2b.dst_off, c->u.copy_b2b.size);
                break;
            case WGPU_CMD_COPY_T2T:
                wgpu_ensure_cmd_open(rhi, io_open);
                (void)rhi->ops->copy_texture_to_texture(
                    rhi, wgpu_tex_rhi(c->u.copy_t2t.src), c->u.copy_t2t.src_mip, 0u,
                    c->u.copy_t2t.sx, c->u.copy_t2t.sy, c->u.copy_t2t.sz,
                    wgpu_tex_rhi(c->u.copy_t2t.dst), c->u.copy_t2t.dst_mip, 0u,
                    c->u.copy_t2t.dx, c->u.copy_t2t.dy, c->u.copy_t2t.dz,
                    c->u.copy_t2t.w, c->u.copy_t2t.h, c->u.copy_t2t.d);
                wgpu_tex_mark_canvas_dirty(c->u.copy_t2t.dst);
                break;
            case WGPU_CMD_COPY_B2T: {
                wgpu_flush_cmd_open(rhi, io_open);
                uint32_t bw = 1u, bh = 1u, bb = 4u;
                if (wgpu_fmt_block_info(c->u.copy_bt.tex->desc.format, &bw, &bh, &bb)) {
                    uint32_t bcols = c->u.copy_bt.w / bw;
                    uint32_t brows = c->u.copy_bt.h / bh;
                    uint32_t tbpr = bcols * bb;
                    uint64_t req = ((uint64_t)(c->u.copy_bt.d - 1u) * c->u.copy_bt.rpi +
                                    (uint64_t)(brows - 1u)) * c->u.copy_bt.bpr + tbpr;
                    size_t tight_tot = (size_t)tbpr * brows * c->u.copy_bt.d;
                    uint8_t *raw = (uint8_t *)aster_allocate(owner, (size_t)req);
                    uint8_t *tight = (uint8_t *)aster_allocate(owner, tight_tot);
                    if (raw && tight &&
                        rhi->ops->read_buffer(rhi, c->u.copy_bt.buf->rhi_buf,
                                              c->u.copy_bt.buf_off, raw, req) == X3D_OK) {
                        for (uint32_t z = 0u; z < c->u.copy_bt.d; ++z) {
                            for (uint32_t r = 0u; r < brows; ++r) {
                                memcpy(tight + ((size_t)z * brows + r) * tbpr,
                                       raw + ((size_t)z * c->u.copy_bt.rpi + r) * c->u.copy_bt.bpr,
                                       tbpr);
                            }
                        }
                        (void)rhi->ops->write_texture(
                            rhi, wgpu_tex_rhi(c->u.copy_bt.tex), c->u.copy_bt.mip,
                            c->u.copy_bt.ox, c->u.copy_bt.oy, c->u.copy_bt.oz,
                            c->u.copy_bt.w, c->u.copy_bt.h, c->u.copy_bt.d,
                            tight, tbpr, brows);
                        wgpu_tex_mark_canvas_dirty(c->u.copy_bt.tex);
                    }
                    if (tight) aster_free(owner, tight);
                    if (raw) aster_free(owner, raw);
                }
                break;
            }
            case WGPU_CMD_COPY_T2B: {
                wgpu_flush_cmd_open(rhi, io_open);
                uint32_t bpp = x3d_format_bytes_per_pixel(c->u.copy_bt.tex->desc.format);
                if (bpp > 0u) {
                    uint32_t tbpr = c->u.copy_bt.w * bpp;
                    uint64_t req = ((uint64_t)(c->u.copy_bt.d - 1u) * c->u.copy_bt.rpi +
                                    (uint64_t)(c->u.copy_bt.h - 1u)) * c->u.copy_bt.bpr + tbpr;
                    size_t slice_tight = (size_t)tbpr * c->u.copy_bt.h;
                    uint8_t *dst_mem = (uint8_t *)aster_allocate(owner, (size_t)req);
                    uint8_t *slice_mem = (uint8_t *)aster_allocate(owner, slice_tight);
                    if (dst_mem && slice_mem) {
                        (void)rhi->ops->read_buffer(rhi, c->u.copy_bt.buf->rhi_buf,
                                                    c->u.copy_bt.buf_off, dst_mem, req);
                        X3dTexture *rt = wgpu_tex_rhi(c->u.copy_bt.tex);
                        for (uint32_t z = 0u; z < c->u.copy_bt.d; ++z) {
                            if (rhi->ops->read_texture(
                                    rhi, rt, c->u.copy_bt.mip,
                                    c->u.copy_bt.ox, c->u.copy_bt.oy, c->u.copy_bt.oz + z,
                                    c->u.copy_bt.w, c->u.copy_bt.h, slice_mem, tbpr) == X3D_OK) {
                                for (uint32_t r = 0u; r < c->u.copy_bt.h; ++r) {
                                    memcpy(dst_mem + ((size_t)z * c->u.copy_bt.rpi + r) * c->u.copy_bt.bpr,
                                           slice_mem + (size_t)r * tbpr, tbpr);
                                }
                            }
                        }
                        (void)rhi->ops->write_buffer(rhi, c->u.copy_bt.buf->rhi_buf,
                                                     c->u.copy_bt.buf_off, dst_mem, req);
                    }
                    if (slice_mem) aster_free(owner, slice_mem);
                    if (dst_mem) aster_free(owner, dst_mem);
                }
                break;
            }
            case WGPU_CMD_CLEAR_BUFFER: {
                wgpu_flush_cmd_open(rhi, io_open);
                uint8_t *zeros = (uint8_t *)aster_allocate(owner, (size_t)c->u.clear_buf.size);
                if (zeros) {
                    memset(zeros, 0, (size_t)c->u.clear_buf.size);
                    (void)rhi->ops->write_buffer(rhi, c->u.clear_buf.buf->rhi_buf,
                                                 c->u.clear_buf.offset, zeros, c->u.clear_buf.size);
                    aster_free(owner, zeros);
                }
                break;
            }
            case WGPU_CMD_RESOLVE_QUERY_SET: {
                wgpu_flush_cmd_open(rhi, io_open);
                if (c->u.resolve_qs.count > 0u && c->u.resolve_qs.qs->rhi_qs) {
                    size_t qbytes = (size_t)c->u.resolve_qs.count * sizeof(uint64_t);
                    uint64_t *vals = (uint64_t *)aster_allocate(owner, qbytes);
                    if (vals) {
                        memset(vals, 0, qbytes);
                        (void)rhi->ops->read_query_results(rhi, c->u.resolve_qs.qs->rhi_qs,
                                                           c->u.resolve_qs.first, c->u.resolve_qs.count, vals);
                        (void)rhi->ops->write_buffer(rhi, c->u.resolve_qs.dst->rhi_buf,
                                                     c->u.resolve_qs.dst_off, vals, (uint64_t)qbytes);
                        aster_free(owner, vals);
                    }
                }
                break;
            }
            case WGPU_CMD_WRITE_TIMESTAMP:
                wgpu_ensure_cmd_open(rhi, io_open);
                if (c->u.write_ts.qs && c->u.write_ts.qs->rhi_qs) {
                    (void)rhi->ops->write_timestamp(rhi, c->u.write_ts.qs->rhi_qs, c->u.write_ts.idx);
                }
                break;
        }
    }
}

/* GPUQueue Operations */
static JSValue wgpu_op_queue_submit(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 3) return JS_UNDEFINED;
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    if (!dev) return JS_ThrowTypeError(ctx, "Invalid GPUDevice");

    JSValue len_v = JS_GetPropertyStr(ctx, argv[2], "length");
    uint32_t count = 0u;
    if (JS_IsException(len_v) || JS_ToUint32(ctx, &count, len_v) < 0) {
        JS_FreeValue(ctx, len_v);
        return JS_EXCEPTION;
    }
    JS_FreeValue(ctx, len_v);
    if (count == 0u) return JS_UNDEFINED;

    WgpuCommandBuffer **cbs = (WgpuCommandBuffer **)aster_allocate(
        st->owner, (size_t)count * sizeof(WgpuCommandBuffer *));
    if (!cbs) return JS_ThrowOutOfMemory(ctx);

    bool all_valid = !dev->destroyed && dev->rhi_dev != NULL;
    for (uint32_t i = 0u; i < count; ++i) {
        JSValue item = JS_GetPropertyUint32(ctx, argv[2], i);
        WgpuCommandBuffer *cb = (WgpuCommandBuffer *)wgpu_unwrap_obj(item, WGPU_OBJ_COMMAND_BUFFER);
        JS_FreeValue(ctx, item);
        cbs[i] = cb;
        if (!cb || cb->consumed || cb->dev != dev || !wgpu_validate_cmd_buf_live(cb)) {
            all_valid = false;
        }
        /* Per WebGPU spec, all submitted command buffers become consumed */
        if (cb) cb->consumed = true;
    }

    if (!all_valid) {
        aster_free(st->owner, cbs);
        wgpu_push_err(st, WGPU_ERR_VALIDATION,
                      "GPUQueue.submit failed validation (consumed, invalid, mapped, or destroyed resource)");
        return JS_UNDEFINED;
    }

    bool cmd_open = false;
    for (uint32_t i = 0u; i < count; ++i) {
        wgpu_execute_cmd_buf(st->owner, dev->rhi_dev, cbs[i], &cmd_open);
    }
    wgpu_flush_cmd_open(dev->rhi_dev, &cmd_open);

    aster_free(st->owner, cbs);
    return JS_UNDEFINED;
}

static JSValue wgpu_op_queue_write_buffer(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 6) return JS_UNDEFINED;
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    WgpuBuffer *buf = (WgpuBuffer *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_BUFFER);
    if (!dev || !buf) return JS_ThrowTypeError(ctx, "Invalid queue.writeBuffer args");

    double boff_d = 0.0, doff_d = 0.0, bsz_d = 0.0;
    (void)JS_ToFloat64(ctx, &boff_d, argv[3]);
    (void)JS_ToFloat64(ctx, &doff_d, argv[5]);
    (void)JS_ToFloat64(ctx, &bsz_d, argc > 6 ? argv[6] : JS_NewInt32(ctx, 0));
    uint64_t boff = (uint64_t)boff_d;
    size_t doff = (size_t)doff_d;
    uint64_t bsz = (uint64_t)bsz_d;

    size_t ab_total = 0u;
    uint8_t *ab_ptr = JS_GetArrayBuffer(ctx, &ab_total, argv[4]);
    if (!ab_ptr) return JS_EXCEPTION;

    if (doff > ab_total || bsz > (uint64_t)(ab_total - doff)) {
        return script_dom_error(ctx, "OperationError", "writeBuffer source range out of bounds");
    }

    if (dev->destroyed || !dev->rhi_dev || !wgpu_check_buf_usable(buf) || buf->dev != dev ||
        !(buf->usage & WGPU_BUF_USAGE_COPY_DST) ||
        (boff % 4ULL) != 0ULL || (bsz % 4ULL) != 0ULL ||
        boff > buf->size || bsz > buf->size - boff) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUQueue.writeBuffer failed validation");
        return JS_UNDEFINED;
    }

    if (bsz > 0ULL) {
        (void)dev->rhi_dev->ops->write_buffer(dev->rhi_dev, buf->rhi_buf, boff, ab_ptr + doff, bsz);
    }
    return JS_UNDEFINED;
}

static JSValue wgpu_op_queue_write_texture(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 16) return JS_UNDEFINED;
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    WgpuTexture *tex = (WgpuTexture *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_TEXTURE);
    if (!dev || !tex) return JS_ThrowTypeError(ctx, "Invalid queue.writeTexture args");

    uint32_t mip = 0u, ox = 0u, oy = 0u, oz = 0u, aspect = 0u, bpr = 0u, rpi = 0u, w = 0u, h = 0u, d = 0u;
    double doff_d = 0.0, dlen_d = 0.0;
    (void)JS_ToUint32(ctx, &mip, argv[3]);
    (void)JS_ToUint32(ctx, &ox, argv[4]);
    (void)JS_ToUint32(ctx, &oy, argv[5]);
    (void)JS_ToUint32(ctx, &oz, argv[6]);
    (void)JS_ToUint32(ctx, &aspect, argv[7]);
    (void)aspect;
    (void)JS_ToFloat64(ctx, &doff_d, argv[9]);
    (void)JS_ToFloat64(ctx, &dlen_d, argv[10]);
    (void)JS_ToUint32(ctx, &bpr, argv[11]);
    (void)JS_ToUint32(ctx, &rpi, argv[12]);
    (void)JS_ToUint32(ctx, &w, argv[13]);
    (void)JS_ToUint32(ctx, &h, argv[14]);
    (void)JS_ToUint32(ctx, &d, argv[15]);

    size_t ab_total = 0u;
    uint8_t *ab_ptr = JS_GetArrayBuffer(ctx, &ab_total, argv[8]);
    if (!ab_ptr) return JS_EXCEPTION;

    size_t doff = (size_t)doff_d;
    uint64_t avail = (doff <= ab_total) ? (uint64_t)(ab_total - doff) : 0ULL;
    if ((uint64_t)dlen_d < avail) avail = (uint64_t)dlen_d;

    if (dev->destroyed || !dev->rhi_dev || !wgpu_check_tex_usable(tex) || tex->dev != dev ||
        !(tex->wgpu_usage & WGPU_TEX_USAGE_COPY_DST) || mip >= tex->desc.mip_level_count) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUQueue.writeTexture invalid texture or usage");
        return JS_UNDEFINED;
    }

    uint32_t bw = 1u, bh = 1u, bb = 4u;
    if (!wgpu_fmt_block_info(tex->desc.format, &bw, &bh, &bb) ||
        (w % bw) != 0u || (h % bh) != 0u || (ox % bw) != 0u || (oy % bh) != 0u) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUQueue.writeTexture unaligned block dimensions");
        return JS_UNDEFINED;
    }
    uint32_t mw = wgpu_mip_dim(tex->desc.width, mip);
    uint32_t mh = wgpu_mip_dim(tex->desc.height, mip);
    uint32_t md = (tex->wgpu_dim == 3u) ? wgpu_mip_dim(tex->desc.depth_or_array_layers, mip)
                                        : tex->desc.depth_or_array_layers;
    if (ox > mw || w > mw - ox || oy > mh || h > mh - oy || oz > md || d > md - oz) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUQueue.writeTexture region out of bounds");
        return JS_UNDEFINED;
    }
    if (w == 0u || h == 0u || d == 0u) return JS_UNDEFINED;

    uint32_t bcols = w / bw;
    uint32_t brows = h / bh;
    uint32_t tbpr = bcols * bb;
    if ((brows > 1u || d > 1u) && (bpr == 0u || bpr < tbpr)) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUQueue.writeTexture requires bytesPerRow >= %u", tbpr);
        return JS_UNDEFINED;
    }
    if (bpr != 0u && bpr < tbpr) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUQueue.writeTexture bytesPerRow too small");
        return JS_UNDEFINED;
    }
    uint32_t eff_bpr = bpr ? bpr : tbpr;
    if (d > 1u && (rpi == 0u || rpi < brows)) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUQueue.writeTexture requires rowsPerImage >= %u", brows);
        return JS_UNDEFINED;
    }
    if (rpi != 0u && rpi < brows) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUQueue.writeTexture rowsPerImage too small");
        return JS_UNDEFINED;
    }
    uint32_t eff_rpi = rpi ? rpi : brows;
    uint64_t req = ((uint64_t)(d - 1u) * eff_rpi + (uint64_t)(brows - 1u)) * eff_bpr + tbpr;
    if (req > avail) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "GPUQueue.writeTexture source buffer too small");
        return JS_UNDEFINED;
    }

    const uint8_t *src_bytes = ab_ptr + doff;
    if (eff_bpr == tbpr && eff_rpi == brows) {
        (void)dev->rhi_dev->ops->write_texture(
            dev->rhi_dev, wgpu_tex_rhi(tex), mip, ox, oy, oz, w, h, d, src_bytes, tbpr, brows);
    } else {
        size_t tight_tot = (size_t)tbpr * brows * d;
        uint8_t *tight = (uint8_t *)aster_allocate(st->owner, tight_tot);
        if (!tight) return JS_ThrowOutOfMemory(ctx);
        for (uint32_t z = 0u; z < d; ++z) {
            for (uint32_t r = 0u; r < brows; ++r) {
                memcpy(tight + ((size_t)z * brows + r) * tbpr,
                       src_bytes + ((size_t)z * eff_rpi + r) * eff_bpr, tbpr);
            }
        }
        (void)dev->rhi_dev->ops->write_texture(
            dev->rhi_dev, wgpu_tex_rhi(tex), mip, ox, oy, oz, w, h, d, tight, tbpr, brows);
        aster_free(st->owner, tight);
    }
    wgpu_tex_mark_canvas_dirty(tex);
    return JS_UNDEFINED;
}

static JSValue wgpu_op_queue_copy_ext_image(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 15) return JS_UNDEFINED;
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE);
    WgpuTexture *tex = (WgpuTexture *)wgpu_unwrap_obj(argv[6], WGPU_OBJ_TEXTURE);
    if (!dev || !tex) return JS_ThrowTypeError(ctx, "Invalid copyExternalImageToTexture args");

    uint8_t *src_rgba = NULL;
    uint32_t src_w = 0u, src_h = 0u;
    AsterStatus ist = script_extract_image_source_rgba8(ctx, argv[2], &src_rgba, &src_w, &src_h);
    if (ist != ASTER_OK) {
        if (JS_HasException(ctx)) return JS_EXCEPTION;
        return script_status(ctx, ist);
    }

    uint32_t sx = 0u, sy = 0u, mip = 0u, dx = 0u, dy = 0u, dz = 0u, w = 0u, h = 0u, d = 0u;
    bool flip_y = JS_ToBool(ctx, argv[5]) != 0;
    bool premul = JS_ToBool(ctx, argv[11]) != 0;
    (void)JS_ToUint32(ctx, &sx, argv[3]);
    (void)JS_ToUint32(ctx, &sy, argv[4]);
    (void)JS_ToUint32(ctx, &mip, argv[7]);
    (void)JS_ToUint32(ctx, &dx, argv[8]);
    (void)JS_ToUint32(ctx, &dy, argv[9]);
    (void)JS_ToUint32(ctx, &dz, argv[10]);
    (void)JS_ToUint32(ctx, &w, argv[12]);
    (void)JS_ToUint32(ctx, &h, argv[13]);
    (void)JS_ToUint32(ctx, &d, argv[14]);

    if (sx > src_w || w > src_w - sx || sy > src_h || h > src_h - sy) {
        if (src_rgba) aster_free(st->owner, src_rgba);
        return script_dom_error(ctx, "OperationError", "Source subrect exceeds external image bounds");
    }

    uint32_t req_u = WGPU_TEX_USAGE_COPY_DST | WGPU_TEX_USAGE_RENDER_ATTACHMENT;
    uint32_t mw = wgpu_mip_dim(tex->desc.width, mip);
    uint32_t mh = wgpu_mip_dim(tex->desc.height, mip);
    uint32_t md = (tex->wgpu_dim == 3u) ? wgpu_mip_dim(tex->desc.depth_or_array_layers, mip)
                                        : tex->desc.depth_or_array_layers;
    if (dev->destroyed || !dev->rhi_dev || !wgpu_check_tex_usable(tex) || tex->dev != dev ||
        (tex->wgpu_usage & req_u) != req_u || mip >= tex->desc.mip_level_count ||
        tex->desc.sample_count != 1u || d > 1u ||
        dx > mw || w > mw - dx || dy > mh || h > mh - dy || dz > md || d > md - dz) {
        if (src_rgba) aster_free(st->owner, src_rgba);
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "copyExternalImageToTexture destination validation failed");
        return JS_UNDEFINED;
    }

    if (w == 0u || h == 0u || d == 0u) {
        if (src_rgba) aster_free(st->owner, src_rgba);
        return JS_UNDEFINED;
    }

    X3dTextureFormat dfmt = tex->desc.format;
    uint32_t dst_bpp = x3d_format_bytes_per_pixel(dfmt);
    if (dst_bpp == 0u) {
        if (src_rgba) aster_free(st->owner, src_rgba);
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Unsupported destination format for copyExternalImageToTexture");
        return JS_UNDEFINED;
    }

    size_t conv_bytes = (size_t)w * h * dst_bpp;
    uint8_t *conv = (uint8_t *)aster_allocate(st->owner, conv_bytes);
    if (!conv) {
        if (src_rgba) aster_free(st->owner, src_rgba);
        return JS_ThrowOutOfMemory(ctx);
    }

    for (uint32_t y = 0u; y < h; ++y) {
        uint32_t src_row = flip_y ? (sy + h - 1u - y) : (sy + y);
        const uint8_t *sp = src_rgba + ((size_t)src_row * src_w + sx) * 4u;
        uint8_t *dp = conv + (size_t)y * w * dst_bpp;
        for (uint32_t x = 0u; x < w; ++x) {
            uint8_t r = sp[x * 4u + 0u];
            uint8_t g = sp[x * 4u + 1u];
            uint8_t b = sp[x * 4u + 2u];
            uint8_t a = sp[x * 4u + 3u];
            if (premul) {
                r = (uint8_t)(((uint32_t)r * a + 127u) / 255u);
                g = (uint8_t)(((uint32_t)g * a + 127u) / 255u);
                b = (uint8_t)(((uint32_t)b * a + 127u) / 255u);
            }
            if (dfmt == X3D_FMT_BGRA8_UNORM || dfmt == X3D_FMT_BGRA8_UNORM_SRGB) {
                dp[x * 4u + 0u] = b;
                dp[x * 4u + 1u] = g;
                dp[x * 4u + 2u] = r;
                dp[x * 4u + 3u] = a;
            } else if (dfmt == X3D_FMT_RGBA8_UNORM || dfmt == X3D_FMT_RGBA8_UNORM_SRGB) {
                dp[x * 4u + 0u] = r;
                dp[x * 4u + 1u] = g;
                dp[x * 4u + 2u] = b;
                dp[x * 4u + 3u] = a;
            } else if (dfmt == X3D_FMT_R8_UNORM) {
                dp[x] = r;
            } else if (dfmt == X3D_FMT_RG8_UNORM) {
                dp[x * 2u + 0u] = r;
                dp[x * 2u + 1u] = g;
            } else if (dfmt == X3D_FMT_RGBA16_FLOAT) {
                uint16_t h16[4] = {
                    x3d_f32_to_f16((float)r / 255.0f),
                    x3d_f32_to_f16((float)g / 255.0f),
                    x3d_f32_to_f16((float)b / 255.0f),
                    x3d_f32_to_f16((float)a / 255.0f)
                };
                memcpy(dp + x * 8u, h16, 8u);
            } else if (dfmt == X3D_FMT_RGBA32_FLOAT) {
                float f32[4] = {
                    (float)r / 255.0f, (float)g / 255.0f,
                    (float)b / 255.0f, (float)a / 255.0f
                };
                memcpy(dp + x * 16u, f32, 16u);
            } else {
                memset(dp + x * dst_bpp, 0, dst_bpp);
            }
        }
    }

    (void)dev->rhi_dev->ops->write_texture(
        dev->rhi_dev, wgpu_tex_rhi(tex), mip, dx, dy, dz, w, h, 1u, conv, w * dst_bpp, h);
    wgpu_tex_mark_canvas_dirty(tex);

    aster_free(st->owner, conv);
    if (src_rgba) aster_free(st->owner, src_rgba);
    return JS_UNDEFINED;
}

/* GPUCanvasContext & Page Compositor / Zero-Copy Surface Export */
static void wgpu_canvas_drop_surf(struct AsterWebGpuCanvas *wgpu, bool kill_rhi)
{
    if (!wgpu || !wgpu->surf) return;
    wgpu->surf->canvas_owner = NULL;
    if (kill_rhi) wgpu_surface_tex_kill_rhi(wgpu->surf);
    wgpu_surface_tex_release(wgpu->surf);
    wgpu->surf = NULL;
    wgpu->presented_current_tex = false;
    wgpu->js_tex_handed_out = false;
}

static bool wgpu_canvas_ensure_surf(struct AsterWebGpuCanvas *wgpu, uint32_t w, uint32_t h)
{
    if (!wgpu || !wgpu->configured || !wgpu->rhi_dev) return false;
    uint32_t tex_w = w ? w : 1u;
    uint32_t tex_h = h ? h : 1u;

    if (wgpu->surf && wgpu->surf->rhi_tex &&
        wgpu->surf->desc.width == tex_w && wgpu->surf->desc.height == tex_h &&
        wgpu->surf->desc.format == wgpu->format && !wgpu->presented_current_tex) {
        return true;
    }

    wgpu_canvas_drop_surf(wgpu, true);

    WgpuSurfaceTex *surf = (WgpuSurfaceTex *)aster_allocate(wgpu->owner, sizeof(WgpuSurfaceTex));
    if (!surf) return false;
    memset(surf, 0, sizeof(*surf));
    surf->ref_count = 1u;
    surf->owner = wgpu->owner;
    surf->rhi_dev = wgpu->rhi_dev;
    surf->canvas_owner = wgpu;

    X3dTextureDesc td = {
        .dim = X3D_TEX_DIM_RHI_2D,
        .format = wgpu->format,
        .width = tex_w,
        .height = tex_h,
        .depth_or_array_layers = 1u,
        .mip_level_count = 1u,
        .sample_count = 1u,
        .usage = wgpu_map_tex_usage(wgpu->wgpu_usage) |
                 X3D_TEX_RENDER_ATTACHMENT | X3D_TEX_SAMPLED |
                 X3D_TEX_COPY_SRC | X3D_TEX_COPY_DST | X3D_TEX_SHAREABLE_SURFACE
    };

    X3dTexture *rhi_tex = NULL;
    if (wgpu->rhi_dev->ops->create_texture(wgpu->rhi_dev, &td, &rhi_tex) != X3D_OK || !rhi_tex) {
        td.usage &= ~(uint32_t)X3D_TEX_SHAREABLE_SURFACE;
        if (wgpu->rhi_dev->ops->create_texture(wgpu->rhi_dev, &td, &rhi_tex) != X3D_OK || !rhi_tex) {
            aster_free(wgpu->owner, surf);
            return false;
        }
    }

    /* Clear fresh canvas surface to transparent black (0, 0, 0, 0) per WebGPU spec */
    uint32_t bpp = x3d_format_bytes_per_pixel(wgpu->format);
    if (bpp > 0u) {
        size_t clear_bytes = (size_t)tex_w * tex_h * bpp;
        uint8_t *zeros = (uint8_t *)aster_allocate(wgpu->owner, clear_bytes);
        if (zeros) {
            memset(zeros, 0, clear_bytes);
            (void)wgpu->rhi_dev->ops->write_texture(
                wgpu->rhi_dev, rhi_tex, 0u, 0u, 0u, 0u, tex_w, tex_h, 1u, zeros, tex_w * bpp, tex_h);
            aster_free(wgpu->owner, zeros);
        }
    }

    surf->rhi_tex = rhi_tex;
    surf->desc = td;
    wgpu->surf = surf;
    wgpu->width = w;
    wgpu->height = h;
    wgpu->presented_current_tex = false;
    wgpu->js_tex_handed_out = false;
    return true;
}

static JSValue wgpu_op_canvas_configure(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    if (argc < 6) return JS_UNDEFINED;
    WgpuCanvasCtx *cctx = (WgpuCanvasCtx *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_CANVAS_CTX);
    WgpuDevice *dev = (WgpuDevice *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_DEVICE);
    if (!cctx || !dev) return JS_ThrowTypeError(ctx, "Invalid GPUCanvasContext.configure args");

    uint32_t fmt_u = 0u, usage = 0u;
    (void)JS_ToUint32(ctx, &fmt_u, argv[3]);
    (void)JS_ToUint32(ctx, &usage, argv[4]);
    bool alpha_opaque = JS_ToBool(ctx, argv[5]) != 0;

    X3dTextureFormat fmt = (fmt_u < (uint32_t)X3D_FMT_COUNT) ? (X3dTextureFormat)fmt_u : X3D_FMT_UNDEFINED;
    bool fmt_ok = (fmt == X3D_FMT_BGRA8_UNORM || fmt == X3D_FMT_RGBA8_UNORM ||
                   fmt == X3D_FMT_RGBA16_FLOAT || fmt == X3D_FMT_BGRA8_UNORM_SRGB ||
                   fmt == X3D_FMT_RGBA8_UNORM_SRGB);

    if (!fmt_ok || usage == 0u || (usage & ~WGPU_TEX_USAGE_ALL_VALID) != 0u || dev->destroyed) {
        wgpu_push_err(st, WGPU_ERR_VALIDATION, "Invalid GPUCanvasConfiguration format or usage");
        return JS_UNDEFINED;
    }

    struct AsterWebGpuCanvas *wgpu = cctx->wgpu;
    if (!wgpu) return JS_UNDEFINED;

    wgpu_canvas_drop_surf(wgpu, true);
    wgpu->rhi_dev = dev->rhi_dev ? dev->rhi_dev : wgpu_ensure_rhi(st);
    wgpu->format = fmt;
    wgpu->wgpu_usage = usage;
    wgpu->alpha_opaque = alpha_opaque;
    wgpu->configured = (wgpu->rhi_dev != NULL);
    if (wgpu->canvas_node) {
        wgpu->width = dom_canvas_dimension(wgpu->canvas_node, false);
        wgpu->height = dom_canvas_dimension(wgpu->canvas_node, true);
        dom_canvas_3d_mark_dirty(wgpu->canvas_node);
    }
    return JS_UNDEFINED;
}

static JSValue wgpu_op_canvas_unconfigure(JSValueConst cctx_val)
{
    WgpuCanvasCtx *cctx = (WgpuCanvasCtx *)wgpu_unwrap_obj(cctx_val, WGPU_OBJ_CANVAS_CTX);
    if (cctx && cctx->wgpu) {
        struct AsterWebGpuCanvas *wgpu = cctx->wgpu;
        wgpu_canvas_drop_surf(wgpu, true);
        wgpu->configured = false;
        if (wgpu->canvas_node) dom_canvas_3d_mark_dirty(wgpu->canvas_node);
    }
    return JS_UNDEFINED;
}

static JSValue wgpu_op_canvas_get_current_tex(JSContext *ctx, WebGpuState *st, int argc, JSValueConst *argv)
{
    WgpuCanvasCtx *cctx = (WgpuCanvasCtx *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_CANVAS_CTX);
    WgpuDevice *dev = (argc > 2) ? (WgpuDevice *)wgpu_unwrap_obj(argv[2], WGPU_OBJ_DEVICE) : NULL;
    if (!cctx || !cctx->wgpu || !cctx->wgpu->configured) return JS_NULL;

    struct AsterWebGpuCanvas *wgpu = cctx->wgpu;
    uint32_t w = wgpu->canvas_node ? dom_canvas_dimension(wgpu->canvas_node, false) : wgpu->width;
    uint32_t h = wgpu->canvas_node ? dom_canvas_dimension(wgpu->canvas_node, true) : wgpu->height;

    bool had_same = (wgpu->surf && wgpu->surf->rhi_tex &&
                     wgpu->surf->desc.width == (w ? w : 1u) &&
                     wgpu->surf->desc.height == (h ? h : 1u) &&
                     !wgpu->presented_current_tex && wgpu->js_tex_handed_out);

    if (!wgpu_canvas_ensure_surf(wgpu, w, h) || !wgpu->surf) {
        wgpu_push_err(st, WGPU_ERR_OOM, "Failed to allocate GPUCanvasContext surface texture");
        return JS_NULL;
    }

    JSValue out = JS_NewArray(ctx);
    if (JS_IsException(out)) return out;

    JSValue tex_h = JS_NULL;
    if (!had_same) {
        WgpuTexture *t = (WgpuTexture *)wgpu_obj_alloc(st, WGPU_OBJ_TEXTURE, sizeof(WgpuTexture));
        if (!t) {
            JS_FreeValue(ctx, out);
            return JS_ThrowOutOfMemory(ctx);
        }
        if (dev) {
            wgpu_obj_retain(dev);
            t->dev = dev;
        }
        wgpu_surface_tex_retain(wgpu->surf);
        t->surf = wgpu->surf;
        t->desc = wgpu->surf->desc;
        t->wgpu_usage = wgpu->wgpu_usage;
        t->wgpu_dim = 2u;
        tex_h = wgpu_wrap_obj(ctx, t);
        if (JS_IsException(tex_h)) {
            JS_FreeValue(ctx, out);
            return tex_h;
        }
        wgpu->js_tex_handed_out = true;
    }

    JS_DefinePropertyValueUint32(ctx, out, 0u, tex_h, JS_PROP_C_W_E);
    JS_DefinePropertyValueUint32(ctx, out, 1u, JS_NewUint32(ctx, wgpu->surf->desc.width), JS_PROP_C_W_E);
    JS_DefinePropertyValueUint32(ctx, out, 2u, JS_NewUint32(ctx, wgpu->surf->desc.height), JS_PROP_C_W_E);
    JS_DefinePropertyValueUint32(ctx, out, 3u, JS_NewUint32(ctx, (uint32_t)wgpu->format), JS_PROP_C_W_E);
    JS_DefinePropertyValueUint32(ctx, out, 4u, JS_NewUint32(ctx, wgpu->wgpu_usage), JS_PROP_C_W_E);
    JS_DefinePropertyValueUint32(ctx, out, 5u, JS_NewBool(ctx, !had_same), JS_PROP_C_W_E);
    return out;
}

JSValue script_webgpu_get_canvas_context(JSContext *ctx, AsterNode *canvas_node)
{
    if (!ctx || !canvas_node || !dom_is(canvas_node, "canvas")) return JS_NULL;
    AsterScript *s = script_context(ctx);
    if (!s || !s->owner || !s->webgpu_binding) return JS_NULL;
    WebGpuState *st = (WebGpuState *)s->webgpu_binding;

    /* HTML Canvas context locking: fail if 2D or WebGL1/2 is already attached */
    if (canvas_node->canvas != NULL) return JS_NULL;
    if (canvas_node->canvas_3d != NULL && canvas_node->canvas_3d->mode != DOM_CANVAS_3D_WEBGPU) {
        return JS_NULL;
    }

    if (canvas_node->canvas_3d == NULL) {
        struct AsterWebGpuCanvas *wgpu = (struct AsterWebGpuCanvas *)aster_allocate(
            s->owner, sizeof(struct AsterWebGpuCanvas));
        if (!wgpu) return JS_ThrowOutOfMemory(ctx);
        memset(wgpu, 0, sizeof(*wgpu));
        wgpu->owner = s->owner;
        wgpu->canvas_node = canvas_node;
        wgpu->width = dom_canvas_dimension(canvas_node, false);
        wgpu->height = dom_canvas_dimension(canvas_node, true);
        wgpu->alpha_opaque = true;

        static const AsterWebGpuCanvasOps kWebGpuCanvasOps = {
            .snapshot   = aster_webgpu_canvas_snapshot,
            .export_gpu = aster_webgpu_canvas_export_gpu,
            .resize     = aster_webgpu_canvas_resize,
            .destroy    = aster_webgpu_canvas_destroy
        };
        DomCanvas3D *c3d = NULL;
        AsterStatus ast = dom_canvas_3d_attach_webgpu(canvas_node, wgpu, &kWebGpuCanvasOps, &c3d);
        if (ast != ASTER_OK) {
            aster_free(s->owner, wgpu);
            return (ast == ASTER_NOMEM) ? JS_ThrowOutOfMemory(ctx) : JS_NULL;
        }
    }

    struct AsterWebGpuCanvas *wgpu = canvas_node->canvas_3d->wgpu;
    if (!wgpu) return JS_NULL;

    JSValue js_canvas = script_wrap(s, canvas_node);
    if (JS_IsException(js_canvas)) return js_canvas;

    JSValue cctx_h;
    if (!wgpu->js_cctx) {
        WgpuCanvasCtx *cctx = (WgpuCanvasCtx *)wgpu_obj_alloc(st, WGPU_OBJ_CANVAS_CTX, sizeof(WgpuCanvasCtx));
        if (!cctx) {
            JS_FreeValue(ctx, js_canvas);
            return JS_ThrowOutOfMemory(ctx);
        }
        cctx->wgpu = wgpu;
        wgpu->js_cctx = cctx;
        cctx_h = wgpu_wrap_obj(ctx, cctx);
    } else {
        wgpu_obj_retain(wgpu->js_cctx);
        cctx_h = wgpu_wrap_obj(ctx, wgpu->js_cctx);
    }
    if (JS_IsException(cctx_h)) {
        JS_FreeValue(ctx, js_canvas);
        return cctx_h;
    }

    JSValue args[2] = { js_canvas, cctx_h };
    JSValue res = JS_Call(ctx, st->canvas_ctx_factory, JS_UNDEFINED, 2, args);
    JS_FreeValue(ctx, js_canvas);
    JS_FreeValue(ctx, cctx_h);
    return res;
}

AsterStatus aster_webgpu_canvas_snapshot(struct AsterWebGpuCanvas *wgpu, Aster *owner,
                                         bool mark_composited, AsterBitmap **out_bitmap)
{
    if (out_bitmap) *out_bitmap = NULL;
    if (!wgpu || !owner || !out_bitmap) return ASTER_INVALID;

    uint32_t w = wgpu->canvas_node ? dom_canvas_dimension(wgpu->canvas_node, false) : wgpu->width;
    uint32_t h = wgpu->canvas_node ? dom_canvas_dimension(wgpu->canvas_node, true) : wgpu->height;
    if (w == 0u || h == 0u) return ASTER_INVALID;

    AsterBitmap *bmp = (AsterBitmap *)aster_allocate(owner, sizeof(AsterBitmap));
    if (!bmp) return ASTER_NOMEM;
    *bmp = (AsterBitmap){
        .owner = owner, .width = w, .height = h,
        .natural_width = w, .natural_height = h,
        .downsampled = false, .references = 1u
    };
    if (!aster_bitmap_alloc_pixels(bmp, w, h, 1u << 2, false)) {
        aster_free(owner, bmp);
        return ASTER_NOMEM;
    }

    if (!wgpu->configured || !wgpu->rhi_dev || !wgpu->surf || !wgpu->surf->rhi_tex) {
        uint32_t fill = (wgpu->configured && wgpu->alpha_opaque) ? 0xFF000000u : 0x00000000u;
        size_t total_px = (size_t)w * h;
        for (size_t i = 0u; i < total_px; ++i) bmp->pixels[i] = fill;
        aster_bitmap_mark_cpu_dirty(bmp);
        *out_bitmap = bmp;
        return ASTER_OK;
    }

    X3dTexture *tex = wgpu->surf->rhi_tex;
    X3dTextureFormat fmt = wgpu->surf->desc.format;
    uint32_t tw = wgpu->surf->desc.width;
    uint32_t th = wgpu->surf->desc.height;
    uint32_t rw = (w < tw) ? w : tw;
    uint32_t rh = (h < th) ? h : th;
    uint32_t bpp = x3d_format_bytes_per_pixel(fmt);

    if (bpp == 0u || rw == 0u || rh == 0u) {
        memset(bmp->pixels, 0, (size_t)w * h * 4u);
        aster_bitmap_mark_cpu_dirty(bmp);
        *out_bitmap = bmp;
        return ASTER_OK;
    }

    size_t row_bytes = (size_t)rw * bpp;
    uint8_t *raw = (uint8_t *)aster_allocate(owner, row_bytes * rh);
    if (!raw) {
        aster_bitmap_release(bmp);
        return ASTER_NOMEM;
    }

    if (wgpu->rhi_dev->ops->read_texture(wgpu->rhi_dev, tex, 0u, 0u, 0u, 0u,
                                         rw, rh, raw, (uint32_t)row_bytes) != X3D_OK) {
        aster_free(owner, raw);
        aster_bitmap_release(bmp);
        return ASTER_IO;
    }

    uint32_t bg_fill = wgpu->alpha_opaque ? 0xFF000000u : 0x00000000u;
    if (rw < w || rh < h) {
        size_t total_px = (size_t)w * h;
        for (size_t i = 0u; i < total_px; ++i) bmp->pixels[i] = bg_fill;
    }

    bool is_bgra = (fmt == X3D_FMT_BGRA8_UNORM || fmt == X3D_FMT_BGRA8_UNORM_SRGB);
    bool is_f16 = (fmt == X3D_FMT_RGBA16_FLOAT);
    bool force_opaque = wgpu->alpha_opaque;

    for (uint32_t y = 0u; y < rh; ++y) {
        const uint8_t *sp = raw + (size_t)y * row_bytes;
        uint32_t *dp = bmp->pixels + (size_t)y * w;
        for (uint32_t x = 0u; x < rw; ++x) {
            uint8_t r = 0u, g = 0u, b = 0u, a = 255u;
            if (is_f16) {
                uint16_t h16[4];
                memcpy(h16, sp + x * 8u, 8u);
                float rf = x3d_f16_to_f32(h16[0]);
                float gf = x3d_f16_to_f32(h16[1]);
                float bf = x3d_f16_to_f32(h16[2]);
                float af = x3d_f16_to_f32(h16[3]);
                rf = rf < 0.0f ? 0.0f : (rf > 1.0f ? 1.0f : rf);
                gf = gf < 0.0f ? 0.0f : (gf > 1.0f ? 1.0f : gf);
                bf = bf < 0.0f ? 0.0f : (bf > 1.0f ? 1.0f : bf);
                af = af < 0.0f ? 0.0f : (af > 1.0f ? 1.0f : af);
                r = (uint8_t)(rf * 255.0f + 0.5f);
                g = (uint8_t)(gf * 255.0f + 0.5f);
                b = (uint8_t)(bf * 255.0f + 0.5f);
                a = (uint8_t)(af * 255.0f + 0.5f);
            } else if (is_bgra) {
                b = sp[x * 4u + 0u];
                g = sp[x * 4u + 1u];
                r = sp[x * 4u + 2u];
                a = sp[x * 4u + 3u];
            } else {
                r = sp[x * 4u + 0u];
                g = sp[x * 4u + 1u];
                b = sp[x * 4u + 2u];
                a = sp[x * 4u + 3u];
            }

            if (force_opaque) {
                a = 255u;
            } else {
                if (r > a) r = a;
                if (g > a) g = a;
                if (b > a) b = a;
            }
            dp[x] = ((uint32_t)a << 24u) | ((uint32_t)r << 16u) | ((uint32_t)g << 8u) | (uint32_t)b;
        }
    }

    aster_free(owner, raw);
    if (mark_composited && wgpu->js_tex_handed_out) {
        wgpu->presented_current_tex = true;
    }
    aster_bitmap_mark_cpu_dirty(bmp);
    *out_bitmap = bmp;
    return ASTER_OK;
}

bool aster_webgpu_canvas_export_gpu(struct AsterWebGpuCanvas *wgpu, bool mark_composited,
                                    AsterGpuExternalTextureDesc *out_ext)
{
    if (out_ext) memset(out_ext, 0, sizeof(*out_ext));
    if (!wgpu || !out_ext || !wgpu->configured || !wgpu->rhi_dev ||
        !wgpu->surf || !wgpu->surf->rhi_tex) {
        return false;
    }

    X3dTextureFormat fmt = wgpu->surf->desc.format;
    AsterGpuPixelFormat afmt;
    if (fmt == X3D_FMT_BGRA8_UNORM || fmt == X3D_FMT_BGRA8_UNORM_SRGB) {
        afmt = ASTER_GPU_FMT_BGRA8_PREMUL;
    } else if (fmt == X3D_FMT_RGBA8_UNORM || fmt == X3D_FMT_RGBA8_UNORM_SRGB) {
        afmt = ASTER_GPU_FMT_RGBA8_PREMUL;
    } else {
        return false;
    }

    if (wgpu->rhi_dev->ops->wait_idle) {
        (void)wgpu->rhi_dev->ops->wait_idle(wgpu->rhi_dev);
    }

    X3dExternalSurfaceDesc sdesc;
    memset(&sdesc, 0, sizeof(sdesc));
    if (!wgpu->rhi_dev->ops->export_surface ||
        wgpu->rhi_dev->ops->export_surface(wgpu->rhi_dev, wgpu->surf->rhi_tex, &sdesc) != X3D_OK ||
        sdesc.kind == X3D_EXT_SURFACE_NONE || !sdesc.handle) {
        return false;
    }

    AsterGpuExternalKind akind = ASTER_GPU_EXT_NONE;
    switch (sdesc.kind) {
        case X3D_EXT_SURFACE_IOSURFACE:   akind = ASTER_GPU_EXT_IOSURFACE; break;
        case X3D_EXT_SURFACE_DMABUF_FD:   akind = ASTER_GPU_EXT_DMABUF_FD; break;
        case X3D_EXT_SURFACE_MTL_TEXTURE: akind = ASTER_GPU_EXT_MTL_TEXTURE; break;
        case X3D_EXT_SURFACE_GL_TEXTURE:  akind = ASTER_GPU_EXT_GL_TEXTURE; break;
        case X3D_EXT_SURFACE_VK_IMAGE:    akind = ASTER_GPU_EXT_VK_IMAGE; break;
        default: return false;
    }

    out_ext->kind = akind;
    out_ext->handle = sdesc.handle;
    out_ext->width = sdesc.width;
    out_ext->height = sdesc.height;
    out_ext->stride_bytes = sdesc.stride_bytes;
    out_ext->drm_fourcc = sdesc.drm_fourcc;
    out_ext->format = afmt;

    if (mark_composited && wgpu->js_tex_handed_out) {
        wgpu->presented_current_tex = true;
    }
    return true;
}

void aster_webgpu_canvas_resize(struct AsterWebGpuCanvas *wgpu, uint32_t w, uint32_t h)
{
    if (!wgpu) return;
    wgpu->width = w;
    wgpu->height = h;
    wgpu_canvas_drop_surf(wgpu, true);
}

void aster_webgpu_canvas_destroy(struct AsterWebGpuCanvas *wgpu)
{
    if (!wgpu) return;
    if (wgpu->js_cctx) {
        wgpu->js_cctx->wgpu = NULL;
        wgpu->js_cctx = NULL;
    }
    wgpu_canvas_drop_surf(wgpu, true);
    aster_free(wgpu->owner, wgpu);
}

/* Main JS <-> C Bridge Entry & Lifecycle */
static JSValue wgpu_bridge_call(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv)
{
    (void)self;
    AsterScript *s = script_context(ctx);
    if (!s || !s->webgpu_binding || argc < 1) return JS_UNDEFINED;
    WebGpuState *st = (WebGpuState *)s->webgpu_binding;

    int32_t op = 0;
    if (JS_ToInt32(ctx, &op, argv[0]) < 0) return JS_EXCEPTION;

    if (op >= WGPU_OP_RPASS_SET_PIPELINE && op <= WGPU_OP_RPASS_END) {
        return wgpu_op_rpass(ctx, st, op, argc, argv);
    }
    if (op >= WGPU_OP_CPASS_SET_PIPELINE && op <= WGPU_OP_CPASS_END) {
        return wgpu_op_cpass(ctx, st, op, argc, argv);
    }

    switch (op) {
        case WGPU_OP_PREFERRED_FORMAT: {
            X3dDevice *rhi = wgpu_ensure_rhi(st);
            bool is_metal = (rhi && rhi->kind == X3D_BACKEND_METAL);
            return JS_NewString(ctx, is_metal ? "bgra8unorm" : "rgba8unorm");
        }
        case WGPU_OP_QUERY_ADAPTER:
            return wgpu_op_query_adapter(ctx, st);
        case WGPU_OP_CREATE_DEVICE: {
            uint32_t fb = 0u;
            if (argc > 1) (void)JS_ToUint32(ctx, &fb, argv[1]);
            return wgpu_op_create_device(ctx, st, fb);
        }
        case WGPU_OP_DESTROY_DEVICE: {
            WgpuDevice *dev = (argc > 1) ? (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE) : NULL;
            if (dev) dev->destroyed = true;
            return JS_UNDEFINED;
        }
        case WGPU_OP_TAKE_ERROR:
            return wgpu_take_err_js(ctx, st);

        case WGPU_OP_CREATE_BUFFER:
            return wgpu_op_create_buffer(ctx, st, argc, argv);
        case WGPU_OP_BUF_MAP_PREPARE:
            return wgpu_op_buf_map_prepare(ctx, st, argc, argv);
        case WGPU_OP_BUF_MAP_COMMIT:
            return wgpu_op_buf_map_commit(ctx, argc, argv);
        case WGPU_OP_BUF_GET_MAPPED_RANGE:
            return wgpu_op_buf_get_mapped_range(ctx, st, argc, argv);
        case WGPU_OP_BUF_UNMAP: {
            WgpuBuffer *b = (argc > 1) ? (WgpuBuffer *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_BUFFER) : NULL;
            if (b) wgpu_buf_unmap_internal(ctx, b, true);
            return JS_UNDEFINED;
        }
        case WGPU_OP_BUF_DESTROY: {
            WgpuBuffer *b = (argc > 1) ? (WgpuBuffer *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_BUFFER) : NULL;
            if (b) {
                wgpu_buf_unmap_internal(ctx, b, false);
                wgpu_obj_teardown_rhi_and_js(&b->hdr, ctx, JS_GetRuntime(ctx));
            }
            return JS_UNDEFINED;
        }
        case WGPU_OP_BUF_STATE: {
            WgpuBuffer *b = (argc > 1) ? (WgpuBuffer *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_BUFFER) : NULL;
            return JS_NewInt32(ctx, b ? (int32_t)b->map_state : 0);
        }

        case WGPU_OP_CREATE_TEXTURE:
            return wgpu_op_create_texture(ctx, st, argc, argv);
        case WGPU_OP_TEX_DESTROY: {
            WgpuTexture *t = (argc > 1) ? (WgpuTexture *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_TEXTURE) : NULL;
            if (t) {
                if (t->surf) wgpu_surface_tex_kill_rhi(t->surf);
                wgpu_obj_teardown_rhi_and_js(&t->hdr, ctx, JS_GetRuntime(ctx));
            }
            return JS_UNDEFINED;
        }
        case WGPU_OP_CREATE_TEXTURE_VIEW:
            return wgpu_op_create_texture_view(ctx, st, argc, argv);
        case WGPU_OP_CREATE_SAMPLER:
            return wgpu_op_create_sampler(ctx, st, argc, argv);

        case WGPU_OP_CREATE_SHADER_MODULE:
            return wgpu_op_create_shader_module(ctx, st, argc, argv);
        case WGPU_OP_CREATE_BGL:
            return wgpu_op_create_bgl(ctx, st, argc, argv);
        case WGPU_OP_CREATE_PIPELINE_LAYOUT:
            return wgpu_op_create_pipeline_layout(ctx, st, argc, argv);
        case WGPU_OP_CREATE_BIND_GROUP:
            return wgpu_op_create_bind_group(ctx, st, argc, argv);
        case WGPU_OP_CREATE_RENDER_PIPELINE:
            return wgpu_op_create_render_pipeline(ctx, st, argc, argv);
        case WGPU_OP_CREATE_COMPUTE_PIPELINE:
            return wgpu_op_create_compute_pipeline(ctx, st, argc, argv);
        case WGPU_OP_PIPELINE_GET_BGL:
            return wgpu_op_pipeline_get_bgl(ctx, st, argc, argv);

        case WGPU_OP_CREATE_QUERY_SET:
            return wgpu_op_create_query_set(ctx, st, argc, argv);
        case WGPU_OP_QUERY_SET_DESTROY: {
            WgpuQuerySet *qs = (argc > 1) ? (WgpuQuerySet *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_QUERY_SET) : NULL;
            if (qs) wgpu_obj_teardown_rhi_and_js(&qs->hdr, ctx, JS_GetRuntime(ctx));
            return JS_UNDEFINED;
        }

        case WGPU_OP_CREATE_COMMAND_ENCODER:
            return wgpu_op_create_command_encoder(ctx, st, argc, argv);
        case WGPU_OP_ENC_BEGIN_RENDER_PASS:
            return wgpu_op_enc_begin_render_pass(ctx, st, argc, argv);
        case WGPU_OP_ENC_BEGIN_COMPUTE_PASS:
            return wgpu_op_enc_begin_compute_pass(ctx, st, argc, argv);
        case WGPU_OP_ENC_COPY_B2B:
            return wgpu_op_enc_copy_b2b(ctx, st, argc, argv);
        case WGPU_OP_ENC_COPY_B2T:
            return wgpu_op_enc_copy_bt(ctx, st, argc, argv, true);
        case WGPU_OP_ENC_COPY_T2B:
            return wgpu_op_enc_copy_bt(ctx, st, argc, argv, false);
        case WGPU_OP_ENC_COPY_T2T:
            return wgpu_op_enc_copy_t2t(ctx, st, argc, argv);
        case WGPU_OP_ENC_CLEAR_BUFFER:
            return wgpu_op_enc_clear_buffer(ctx, st, argc, argv);
        case WGPU_OP_ENC_RESOLVE_QUERY_SET:
            return wgpu_op_enc_resolve_query_set(ctx, st, argc, argv);
        case WGPU_OP_ENC_WRITE_TIMESTAMP:
            return wgpu_op_enc_write_timestamp(ctx, st, argc, argv);
        case WGPU_OP_ENC_DEBUG_GROUP:
            return wgpu_op_enc_debug_group(ctx, st, argc, argv);
        case WGPU_OP_ENC_FINISH:
            return wgpu_op_enc_finish(ctx, st, argc, argv);

        case WGPU_OP_QUEUE_SUBMIT:
            return wgpu_op_queue_submit(ctx, st, argc, argv);
        case WGPU_OP_QUEUE_WRITE_BUFFER:
            return wgpu_op_queue_write_buffer(ctx, st, argc, argv);
        case WGPU_OP_QUEUE_WRITE_TEXTURE:
            return wgpu_op_queue_write_texture(ctx, st, argc, argv);
        case WGPU_OP_QUEUE_COPY_EXT_IMAGE:
            return wgpu_op_queue_copy_ext_image(ctx, st, argc, argv);
        case WGPU_OP_QUEUE_WAIT_IDLE: {
            WgpuDevice *dev = (argc > 1) ? (WgpuDevice *)wgpu_unwrap_obj(argv[1], WGPU_OBJ_DEVICE) : NULL;
            if (dev && !dev->destroyed && dev->rhi_dev && dev->rhi_dev->ops->wait_idle) {
                (void)dev->rhi_dev->ops->wait_idle(dev->rhi_dev);
            }
            return JS_UNDEFINED;
        }

        case WGPU_OP_CANVAS_CONFIGURE:
            return wgpu_op_canvas_configure(ctx, st, argc, argv);
        case WGPU_OP_CANVAS_UNCONFIGURE:
            return (argc > 1) ? wgpu_op_canvas_unconfigure(argv[1]) : JS_UNDEFINED;
        case WGPU_OP_CANVAS_GET_CURRENT_TEX:
            return (argc > 1) ? wgpu_op_canvas_get_current_tex(ctx, st, argc, argv) : JS_NULL;
        default:
            return JS_UNDEFINED;
    }
}

int script_webgpu_init(AsterScript *s)
{
    if (!s || !s->context || !s->owner) return -1;
    if (s->webgpu_binding) return 0;

    JS_NewClassID(&wgpu_handle_class);
    JSClassDef cls = {
        .class_name = "AsterWebGpuHandle",
        .finalizer = wgpu_handle_finalizer,
        .gc_mark = wgpu_handle_mark
    };
    if (script_ensure_class(s->runtime, wgpu_handle_class, &cls) < 0) return -1;

    WebGpuState *st = (WebGpuState *)aster_allocate(s->owner, sizeof(WebGpuState));
    if (!st) return -1;
    memset(st, 0, sizeof(*st));
    st->script = s;
    st->owner = s->owner;
    st->canvas_ctx_factory = JS_UNDEFINED;
    s->webgpu_binding = st;

    JSContext *ctx = s->context;
    JSValue init_fn = script_eval_builtin(ctx, webgpu_bytecode, sizeof(webgpu_bytecode));
    if (JS_IsException(init_fn)) {
        script_webgpu_destroy(s);
        return -1;
    }

    JSValue bridge_fn = JS_NewCFunction(ctx, wgpu_bridge_call, "webgpuBridge", 2);
    if (JS_IsException(bridge_fn)) {
        JS_FreeValue(ctx, init_fn);
        script_webgpu_destroy(s);
        return -1;
    }

    JSValue args[2] = { bridge_fn, s->navigator };
    JSValue factory = JS_Call(ctx, init_fn, JS_UNDEFINED, 2, args);
    JS_FreeValue(ctx, bridge_fn);
    JS_FreeValue(ctx, init_fn);

    if (JS_IsException(factory) || !JS_IsFunction(ctx, factory)) {
        JS_FreeValue(ctx, factory);
        script_webgpu_destroy(s);
        return -1;
    }

#if defined(ASTER_JS_ENGINE_XJS)
    st->canvas_ctx_factory = JS_DupValue(ctx, factory);
#else
    st->canvas_ctx_factory = factory;
#endif
    return 0;
}

void script_webgpu_destroy(AsterScript *s)
{
    if (!s || !s->webgpu_binding) return;
    WebGpuState *st = (WebGpuState *)s->webgpu_binding;
    s->webgpu_binding = NULL;

    /* Deterministically release all GPU RHI handles and pinned JSValues before context teardown */
    WgpuObjHeader *cur = st->objs_head;
    st->objs_head = NULL;
    while (cur) {
        WgpuObjHeader *next = cur->next;
        cur->state = NULL;
        cur->prev = NULL;
        cur->next = NULL;
        wgpu_obj_teardown_rhi_and_js(cur, s->context, s->runtime);
        cur = next;
    }

    if (s->context && !JS_IsUndefined(st->canvas_ctx_factory)) {
        JS_FreeValue(s->context, st->canvas_ctx_factory);
        st->canvas_ctx_factory = JS_UNDEFINED;
    }
    aster_free(st->owner, st);
}

#else
typedef int aster_webgpu_disabled_tu_;
#endif /* ASTER_WEBGPU_ENABLE */
