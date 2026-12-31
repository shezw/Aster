/* Aster | Internal 3D Runtime & Script Bridge Contract (xuper3d / WebGL / WebGPU) | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_WEB3D_INTERNAL_H
#define ASTER_WEB3D_INTERNAL_H

#include "aster/web3d.h"
#include "aster/gpu.h"
#include "dom_internal.h"
#include "../script/script_internal.h"

#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
#include "xuper3d/xuper3d.h"
#endif

typedef enum {
    DOM_CANVAS_3D_NONE   = 0,
    DOM_CANVAS_3D_WEBGL1 = 1,
    DOM_CANVAS_3D_WEBGL2 = 2,
    DOM_CANVAS_3D_WEBGPU = 3
} DomCanvas3DMode;

struct AsterWebGpuCanvas;

#if ASTER_WEBGPU_ENABLE
typedef struct AsterWebGpuCanvasOps {
    AsterStatus (*snapshot)(struct AsterWebGpuCanvas *wgpu, Aster *owner,
                            bool mark_composited, AsterBitmap **out_bitmap);
    bool        (*export_gpu)(struct AsterWebGpuCanvas *wgpu, bool mark_composited,
                              AsterGpuExternalTextureDesc *out_ext);
    void        (*resize)(struct AsterWebGpuCanvas *wgpu, uint32_t w, uint32_t h);
    void        (*destroy)(struct AsterWebGpuCanvas *wgpu);
} AsterWebGpuCanvasOps;
#endif

typedef struct DomCanvas3D {
    AsterNode                  *node;
    DomCanvas3DMode             mode;
    uint64_t                    revision;
#if ASTER_WEBGL_ENABLE
    X3dGlContext               *gl;
#endif
#if ASTER_WEBGPU_ENABLE
    struct AsterWebGpuCanvas   *wgpu;
    const AsterWebGpuCanvasOps *wgpu_ops;
#endif
    AsterBitmap                *cached_snapshot;
    bool                        snapshot_dirty;
    bool                        composited_since_draw;
} DomCanvas3D;

#if ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE
/* Budgeted AsterPlatform <-> X3dAllocator adapter & shared per-Aster X3dDevice */
X3dAllocator aster_x3d_allocator(Aster *owner);
X3dDevice   *aster_web3d_shared_device(Aster *owner);
#endif

/* Canvas 3D lifecycle, page compositor bridge & export (implemented in src/3d/canvas_3d.c & src/script/canvas_export.c) */
#if ASTER_WEBGL_ENABLE
AsterStatus  dom_canvas_3d_attach_webgl(AsterNode *canvas_node, bool is_webgl2,
                                        const X3dGlConfig *cfg, DomCanvas3D **out);
#endif
#if ASTER_WEBGPU_ENABLE
AsterStatus  dom_canvas_3d_attach_webgpu(AsterNode *canvas_node,
                                         struct AsterWebGpuCanvas *wgpu,
                                         const AsterWebGpuCanvasOps *ops,
                                         DomCanvas3D **out);
#endif

void         dom_canvas_3d_mark_dirty(AsterNode *canvas_node);
void         dom_canvas_3d_on_resize(AsterNode *canvas_node, uint32_t w, uint32_t h);
void         dom_canvas_3d_destroy(DomCanvas3D *c3d);

uint64_t     dom_canvas_any_revision(const AsterNode *canvas_node);
bool         dom_canvas_any_lost(const AsterNode *canvas_node);
bool         dom_canvas_has_any_context(const AsterNode *canvas_node);
AsterStatus  dom_canvas_any_snapshot(AsterNode *canvas_node, bool mark_composited, AsterBitmap **out_bitmap);
bool         dom_canvas_3d_export_gpu_texture(AsterNode *canvas_node, bool mark_composited,
                                              AsterGpuExternalTextureDesc *out_ext);

/* Extract straight top-left RGBA8 bytes from ImageData, <img>, <svg>, <canvas> (2D/3D), <video>, or ImageBitmap.
 * Caller frees *out_rgba via aster_free(owner, *out_rgba). On JS type error, throws in ctx and returns ASTER_INVALID. */
AsterStatus  script_extract_image_source_rgba8(JSContext *ctx, JSValueConst js_source,
                                               uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h);
bool         script_is_image_bitmap(JSContext *ctx, JSValueConst val, AsterBitmap **out_borrowed);

int          script_web3d_init(AsterScript *s);
void         script_web3d_destroy(AsterScript *s);
int          script_canvas_export_init(AsterScript *s);
void         script_canvas_export_destroy(AsterScript *s);

/* WebGL 1.0 & 2.0 XJS Bindings (src/script/webgl_core.c, webgl_tex.c, webgl_ext.c) */
#if ASTER_WEBGL_ENABLE
int          script_webgl_init(AsterScript *s);
void         script_webgl_destroy(AsterScript *s);
JSValue      script_webgl_get_context(JSContext *ctx, AsterNode *canvas_node, bool is_webgl2, JSValueConst options);

X3dGlContext *script_webgl_unwrap(JSContext *ctx, JSValueConst this_val,
                                  AsterNode **out_canvas, bool *out_is_webgl2);
JSValue      script_webgl_wrap_tex(JSContext *ctx, JSValueConst this_val, X3dGLuint tex_id);
X3dGLuint    script_webgl_unwrap_tex(JSContext *ctx, JSValueConst this_val, JSValueConst tex_obj, bool *out_valid);
X3dGLuint    script_webgl_unwrap_vao(JSContext *ctx, JSValueConst this_val, JSValueConst vao_obj, bool *out_valid);
JSValue      script_webgl_wrap_vao(JSContext *ctx, JSValueConst this_val, X3dGLuint vao_id);
JSValue      script_webgl_wrap_query(JSContext *ctx, JSValueConst this_val, X3dGLuint q_id);
X3dGLuint    script_webgl_unwrap_query(JSContext *ctx, JSValueConst this_val, JSValueConst q_obj, bool *out_valid);

/* Extract byte slice from ArrayBuffer, any TypedArray (including Float16Array), or DataView. */
bool         script_webgl_buffer_slice(JSContext *ctx, JSValueConst val,
                                       uint32_t src_elem_offset, uint32_t src_elem_length,
                                       bool has_offset, bool has_length,
                                       const uint8_t **out_ptr, size_t *out_byte_len);
bool         script_webgl_buffer_mut_slice(JSContext *ctx, JSValueConst val,
                                           uint32_t dst_elem_offset, uint32_t dst_elem_length,
                                           bool has_offset, bool has_length,
                                           uint8_t **out_ptr, size_t *out_byte_len);

int          script_webgl_install_tex_methods(JSContext *ctx, JSValueConst gl1_proto, JSValueConst gl2_proto);
int          script_webgl_install_extensions(AsterScript *s, JSValueConst gl1_proto, JSValueConst gl2_proto);
bool         script_webgl_ext_enabled(JSContext *ctx, JSValueConst this_val, const char *ext_name);
void         script_webgl_simulate_lose(JSContext *ctx, JSValueConst this_val);
void         script_webgl_simulate_restore(JSContext *ctx, JSValueConst this_val);
#endif

/* WebGPU 1.0 XJS Bindings (src/script/webgpu.c) */
#if ASTER_WEBGPU_ENABLE
int          script_webgpu_init(AsterScript *s);
void         script_webgpu_destroy(AsterScript *s);
JSValue      script_webgpu_get_canvas_context(JSContext *ctx, AsterNode *canvas_node);
AsterStatus  aster_webgpu_canvas_snapshot(struct AsterWebGpuCanvas *wgpu, Aster *owner,
                                          bool mark_composited, AsterBitmap **out_bitmap);
bool         aster_webgpu_canvas_export_gpu(struct AsterWebGpuCanvas *wgpu, bool mark_composited,
                                            AsterGpuExternalTextureDesc *out_ext);
void         aster_webgpu_canvas_resize(struct AsterWebGpuCanvas *wgpu, uint32_t w, uint32_t h);
void         aster_webgpu_canvas_destroy(struct AsterWebGpuCanvas *wgpu);
#endif

#endif /* ASTER_WEB3D_INTERNAL_H */
