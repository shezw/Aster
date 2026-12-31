/* Aster | WebGL 1.0 & 2.0 Extension Registry, Capability Gating & Context Loss | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "web3d_internal.h"

#if ASTER_WEBGL_ENABLE

#include <string.h>

#define EXT_CACHE_PROP   "__aster_webgl_exts"
#define EXT_TQ1_PROP     "__aster_webgl_tq1"

/* Symbolic constants exposed by WebGL 1.0 / 2.0 extensions */
#define WGL_TEXTURE_2D                                   0x0DE1u
#define WGL_UNSIGNED_INT                                 0x1405u
#define WGL_MIN_EXT                                      0x8007u
#define WGL_MAX_EXT                                      0x8008u
#define WGL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING_EXT    0x8210u
#define WGL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT    0x8211u
#define WGL_UNSIGNED_INT_24_8_WEBGL                      0x84FAu
#define WGL_TEXTURE_MAX_ANISOTROPY_EXT                   0x84FEu
#define WGL_MAX_TEXTURE_MAX_ANISOTROPY_EXT               0x84FFu
#define WGL_VERTEX_ARRAY_BINDING_OES                     0x85B5u
#define WGL_RGBA32F_EXT                                  0x8814u
#define WGL_RGBA16F_EXT                                  0x881Au
#define WGL_RGB16F_EXT                                   0x881Bu
#define WGL_MAX_DRAW_BUFFERS_WEBGL                       0x8824u
#define WGL_DRAW_BUFFER0_WEBGL                           0x8825u
#define WGL_QUERY_COUNTER_BITS_EXT                       0x8864u
#define WGL_CURRENT_QUERY_EXT                            0x8865u
#define WGL_QUERY_RESULT_EXT                             0x8866u
#define WGL_QUERY_RESULT_AVAILABLE_EXT                   0x8867u
#define WGL_TIME_ELAPSED_EXT                             0x88BFu
#define WGL_VERTEX_ATTRIB_ARRAY_DIVISOR_ANGLE            0x88FEu
#define WGL_FRAGMENT_SHADER_DERIVATIVE_HINT_OES          0x8B8Bu
#define WGL_SHADER_TYPE                                  0x8B4Fu
#define WGL_COMPILE_STATUS                               0x8B81u
#define WGL_VERTEX_SHADER                                0x8B31u
#define WGL_UNSIGNED_NORMALIZED_EXT                      0x8C17u
#define WGL_SRGB_EXT                                     0x8C40u
#define WGL_SRGB_ALPHA_EXT                               0x8C42u
#define WGL_SRGB8_ALPHA8_EXT                             0x8C43u
#define WGL_MAX_COLOR_ATTACHMENTS_WEBGL                  0x8CDFu
#define WGL_COLOR_ATTACHMENT0_WEBGL                      0x8CE0u
#define WGL_HALF_FLOAT_OES                               0x8D61u
#define WGL_TIMESTAMP_EXT                                0x8E28u
#define WGL_GPU_DISJOINT_EXT                             0x8FBBu
#define WGL_UNMASKED_VENDOR_WEBGL                        0x9245u
#define WGL_UNMASKED_RENDERER_WEBGL                      0x9246u

static void ext_record_invalid_enum(X3dGlContext *gl)
{
    x3d_gl_active_texture(gl, 0u);
}

static void ext_record_invalid_value(X3dGlContext *gl)
{
    x3d_gl_line_width(gl, -1.0f);
}

static void ext_record_invalid_operation(X3dGlContext *gl)
{
    x3d_gl_bind_texture(gl, WGL_TEXTURE_2D, 0x7FFFFFFFu);
}

typedef enum {
    EXT_CAP_ALWAYS = 0,
    EXT_CAP_BC     = 1,
    EXT_CAP_ETC2   = 2,
    EXT_CAP_ASTC   = 3
} ExtCapReq;

typedef enum {
    EXT_NONE = -1,
    EXT_ANGLE_INSTANCED_ARRAYS = 0,
    EXT_OES_VERTEX_ARRAY_OBJECT,
    EXT_OES_ELEMENT_INDEX_UINT,
    EXT_OES_TEXTURE_FLOAT,
    EXT_OES_TEXTURE_FLOAT_LINEAR,
    EXT_OES_TEXTURE_HALF_FLOAT,
    EXT_OES_TEXTURE_HALF_FLOAT_LINEAR,
    EXT_OES_STANDARD_DERIVATIVES,
    EXT_OES_FBO_RENDER_MIPMAP,
    EXT_EXT_FRAG_DEPTH,
    EXT_EXT_SHADER_TEXTURE_LOD,
    EXT_EXT_COLOR_BUFFER_FLOAT,
    EXT_WEBGL_COLOR_BUFFER_FLOAT,
    EXT_EXT_COLOR_BUFFER_HALF_FLOAT,
    EXT_EXT_FLOAT_BLEND,
    EXT_EXT_BLEND_MINMAX,
    EXT_EXT_SRGB,
    EXT_EXT_TEXTURE_FILTER_ANISOTROPIC,
    EXT_EXT_DISJOINT_TIMER_QUERY,
    EXT_EXT_DISJOINT_TIMER_QUERY_WEBGL2,
    EXT_WEBGL_DEPTH_TEXTURE,
    EXT_WEBGL_DRAW_BUFFERS,
    EXT_WEBGL_LOSE_CONTEXT,
    EXT_WEBGL_DEBUG_RENDERER_INFO,
    EXT_WEBGL_DEBUG_SHADERS,
    EXT_WEBGL_COMPRESSED_TEXTURE_S3TC,
    EXT_WEBGL_COMPRESSED_TEXTURE_S3TC_SRGB,
    EXT_EXT_TEXTURE_COMPRESSION_BPTC,
    EXT_WEBGL_COMPRESSED_TEXTURE_ETC,
    EXT_WEBGL_COMPRESSED_TEXTURE_ASTC,
    EXT_COUNT
} ExtId;

typedef struct {
    const char *canonical;
    bool        on_webgl1;
    bool        on_webgl2;
    bool        core_in_webgl2;
    ExtCapReq   cap_req;
} ExtSpec;

static const ExtSpec k_ext_specs[EXT_COUNT] = {
    { "ANGLE_instanced_arrays",             true,  false, true,  EXT_CAP_ALWAYS },
    { "OES_vertex_array_object",            true,  false, true,  EXT_CAP_ALWAYS },
    { "OES_element_index_uint",             true,  false, true,  EXT_CAP_ALWAYS },
    { "OES_texture_float",                  true,  false, true,  EXT_CAP_ALWAYS },
    { "OES_texture_float_linear",           true,  true,  false, EXT_CAP_ALWAYS },
    { "OES_texture_half_float",             true,  false, true,  EXT_CAP_ALWAYS },
    { "OES_texture_half_float_linear",      true,  false, true,  EXT_CAP_ALWAYS },
    { "OES_standard_derivatives",           true,  false, true,  EXT_CAP_ALWAYS },
    { "OES_fbo_render_mipmap",              true,  false, true,  EXT_CAP_ALWAYS },
    { "EXT_frag_depth",                     true,  false, true,  EXT_CAP_ALWAYS },
    { "EXT_shader_texture_lod",             true,  false, true,  EXT_CAP_ALWAYS },
    { "EXT_color_buffer_float",             true,  true,  false, EXT_CAP_ALWAYS },
    { "WEBGL_color_buffer_float",           true,  false, false, EXT_CAP_ALWAYS },
    { "EXT_color_buffer_half_float",        true,  true,  false, EXT_CAP_ALWAYS },
    { "EXT_float_blend",                    true,  true,  false, EXT_CAP_ALWAYS },
    { "EXT_blend_minmax",                   true,  false, true,  EXT_CAP_ALWAYS },
    { "EXT_sRGB",                           true,  false, true,  EXT_CAP_ALWAYS },
    { "EXT_texture_filter_anisotropic",     true,  true,  false, EXT_CAP_ALWAYS },
    { "EXT_disjoint_timer_query",           true,  false, false, EXT_CAP_ALWAYS },
    { "EXT_disjoint_timer_query_webgl2",    false, true,  false, EXT_CAP_ALWAYS },
    { "WEBGL_depth_texture",                true,  false, true,  EXT_CAP_ALWAYS },
    { "WEBGL_draw_buffers",                 true,  false, true,  EXT_CAP_ALWAYS },
    { "WEBGL_lose_context",                 true,  true,  false, EXT_CAP_ALWAYS },
    { "WEBGL_debug_renderer_info",          true,  true,  false, EXT_CAP_ALWAYS },
    { "WEBGL_debug_shaders",                true,  true,  false, EXT_CAP_ALWAYS },
    { "WEBGL_compressed_texture_s3tc",      true,  true,  false, EXT_CAP_BC     },
    { "WEBGL_compressed_texture_s3tc_srgb", true,  true,  false, EXT_CAP_BC     },
    { "EXT_texture_compression_bptc",       true,  true,  false, EXT_CAP_BC     },
    { "WEBGL_compressed_texture_etc",       true,  true,  false, EXT_CAP_ETC2   },
    { "WEBGL_compressed_texture_astc",      true,  true,  false, EXT_CAP_ASTC   }
};

static int ascii_fold(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') ? (int)(c + ('a' - 'A')) : (int)c;
}

static bool ascii_ieq(const char *a, const char *b)
{
    if (!a || !b) return false;
    while (*a && *b) {
        if (ascii_fold((unsigned char)*a) != ascii_fold((unsigned char)*b)) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static ExtId resolve_ext_id(const char *name)
{
    if (!name || !name[0]) return EXT_NONE;
    /* Strip legacy vendor prefixes WEBKIT_ / MOZ_ when matching aliases */
    const char *stripped = name;
    if ((ascii_fold((unsigned char)name[0]) == 'w' &&
         ascii_fold((unsigned char)name[1]) == 'e' &&
         ascii_fold((unsigned char)name[2]) == 'b' &&
         ascii_fold((unsigned char)name[3]) == 'k' &&
         ascii_fold((unsigned char)name[4]) == 'i' &&
         ascii_fold((unsigned char)name[5]) == 't' &&
         name[6] == '_')) {
        stripped = name + 7;
    } else if (ascii_fold((unsigned char)name[0]) == 'm' &&
               ascii_fold((unsigned char)name[1]) == 'o' &&
               ascii_fold((unsigned char)name[2]) == 'z' &&
               name[3] == '_') {
        stripped = name + 4;
    }

    for (int i = 0; i < (int)EXT_COUNT; ++i) {
        if (ascii_ieq(name, k_ext_specs[i].canonical) ||
            (stripped != name &&
             (i == (int)EXT_EXT_TEXTURE_FILTER_ANISOTROPIC ||
              i == (int)EXT_WEBGL_LOSE_CONTEXT ||
              i == (int)EXT_WEBGL_DEPTH_TEXTURE ||
              i == (int)EXT_WEBGL_COMPRESSED_TEXTURE_S3TC) &&
             ascii_ieq(stripped, k_ext_specs[i].canonical))) {
            return (ExtId)i;
        }
    }
    return EXT_NONE;
}

static void query_gl_device_caps(const X3dGlContext *gl, X3dDeviceCaps *out_caps)
{
    memset(out_caps, 0, sizeof(*out_caps));
    X3dDevice *dev = x3d_gl_get_device(gl);
    if (dev && dev->ops && dev->ops->get_caps) {
        (void)dev->ops->get_caps(dev, out_caps);
    }
}

static bool ext_supported_for_context(ExtId id, const X3dDeviceCaps *caps, bool is_webgl2)
{
    if (id <= EXT_NONE || id >= EXT_COUNT) return false;
    const ExtSpec *sp = &k_ext_specs[id];
    if (is_webgl2 ? !sp->on_webgl2 : !sp->on_webgl1) return false;
    switch (sp->cap_req) {
        case EXT_CAP_ALWAYS: return true;
        case EXT_CAP_BC:     return caps->supports_bc_compression;
        case EXT_CAP_ETC2:   return caps->supports_etc2_compression;
        case EXT_CAP_ASTC:   return caps->supports_astc_compression;
    }
    return false;
}

static JSValue get_or_create_ext_cache(JSContext *ctx, JSValueConst gl_val, bool create)
{
    if (!JS_IsObject(gl_val)) return JS_UNDEFINED;
    JSValue cache = JS_GetPropertyStr(ctx, gl_val, EXT_CACHE_PROP);
    if (JS_IsException(cache)) return JS_EXCEPTION;
    if (JS_IsObject(cache)) return cache;
    JS_FreeValue(ctx, cache);
    if (!create) return JS_UNDEFINED;

    cache = JS_NewObjectProto(ctx, JS_NULL);
    if (JS_IsException(cache)) return JS_EXCEPTION;
    if (JS_DefinePropertyValueStr(ctx, gl_val, EXT_CACHE_PROP, JS_DupValue(ctx, cache),
                                  JS_PROP_CONFIGURABLE) < 0) {
        JS_FreeValue(ctx, cache);
        return JS_EXCEPTION;
    }
    return cache;
}

bool script_webgl_ext_enabled(JSContext *ctx, JSValueConst this_val, const char *ext_name)
{
    if (!ctx || !ext_name || !JS_IsObject(this_val)) return false;
    ExtId id = resolve_ext_id(ext_name);
    if (id == EXT_NONE) return false;

    bool is_webgl2 = false;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, &is_webgl2);
    if (!gl) {
        if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    if (is_webgl2 && k_ext_specs[id].core_in_webgl2) return true;

    JSValue cache = get_or_create_ext_cache(ctx, this_val, false);
    if (!JS_IsObject(cache)) {
        if (JS_IsException(cache)) JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    JSValue cached = JS_GetPropertyStr(ctx, cache, k_ext_specs[id].canonical);
    JS_FreeValue(ctx, cache);
    if (JS_IsException(cached)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    bool enabled = JS_IsObject(cached);
    JS_FreeValue(ctx, cached);
    return enabled;
}

/* ==========================================================================
 * WebGL 1.0 EXT_disjoint_timer_query Per-Context State
 * ========================================================================== */

typedef struct {
    bool      alive;
    X3dGLenum target;
    bool      active;
    bool      ready;
    uint64_t  start_ns;
    uint64_t  result_ns;
} Wgl1TimerSlot;

typedef struct {
    Wgl1TimerSlot *slots;
    uint32_t       cap;
    X3dGLuint      active_id;
    JSValue        active_js;
} Wgl1TimerState;

static JSClassID wgl1_timer_class_id;

static void wgl1_timer_finalizer(JSRuntime *rt, JSValue val)
{
    Wgl1TimerState *st = (Wgl1TimerState *)JS_GetOpaque(val, wgl1_timer_class_id);
    if (!st) return;
    JS_FreeValueRT(rt, st->active_js);
    if (st->slots) js_free_rt(rt, st->slots);
    js_free_rt(rt, st);
}

static void wgl1_timer_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func)
{
    Wgl1TimerState *st = (Wgl1TimerState *)JS_GetOpaque(val, wgl1_timer_class_id);
    if (st) JS_MarkValue(rt, st->active_js, mark_func);
}

static Wgl1TimerState *get_or_create_wgl1_timer_state(JSContext *ctx, JSValueConst gl_val)
{
    JSValue holder = JS_GetPropertyStr(ctx, gl_val, EXT_TQ1_PROP);
    if (JS_IsException(holder)) return NULL;
    if (JS_IsObject(holder)) {
        Wgl1TimerState *st = (Wgl1TimerState *)JS_GetOpaque(holder, wgl1_timer_class_id);
        JS_FreeValue(ctx, holder);
        if (st) return st;
    } else {
        JS_FreeValue(ctx, holder);
    }

    holder = JS_NewObjectClass(ctx, (int)wgl1_timer_class_id);
    if (JS_IsException(holder)) return NULL;
    Wgl1TimerState *st = (Wgl1TimerState *)js_mallocz(ctx, sizeof(*st));
    if (!st) {
        JS_FreeValue(ctx, holder);
        return NULL;
    }
    st->active_js = JS_NULL;
    JS_SetOpaque(holder, st);
    if (JS_DefinePropertyValueStr(ctx, gl_val, EXT_TQ1_PROP, holder, JS_PROP_CONFIGURABLE) < 0) {
        return NULL;
    }
    return st;
}

static void reset_wgl1_timer_state(JSContext *ctx, JSValueConst gl_val)
{
    JSValue holder = JS_GetPropertyStr(ctx, gl_val, EXT_TQ1_PROP);
    if (JS_IsException(holder)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (JS_IsObject(holder)) {
        Wgl1TimerState *st = (Wgl1TimerState *)JS_GetOpaque(holder, wgl1_timer_class_id);
        if (st) {
            JS_FreeValue(ctx, st->active_js);
            st->active_js = JS_NULL;
            st->active_id = 0u;
            if (st->slots && st->cap > 0u) {
                memset(st->slots, 0, (size_t)st->cap * sizeof(Wgl1TimerSlot));
            }
        }
    }
    JS_FreeValue(ctx, holder);
}
/* ==========================================================================
 * Bound Extension Method Implementations (data[0] = WeakRef to WebGL context)
 * ========================================================================== */

static JSValue make_gl_weakref(JSContext *ctx, JSValueConst gl_val)
{
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue wr_ctor = JS_GetPropertyStr(ctx, global, "WeakRef");
    JS_FreeValue(ctx, global);
    if (JS_IsFunction(ctx, wr_ctor)) {
        JSValue ref = JS_CallConstructor(ctx, wr_ctor, 1, &gl_val);
        JS_FreeValue(ctx, wr_ctor);
        if (!JS_IsException(ref)) return ref;
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (JS_IsException(wr_ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        else JS_FreeValue(ctx, wr_ctor);
    }
    return JS_DupValue(ctx, gl_val);
}

static X3dGlContext *ext_unwrap_bound_gl(JSContext *ctx, JSValueConst ref_or_gl,
                                         JSValue *out_gl_js, AsterNode **out_canvas,
                                         bool *out_is_webgl2)
{
    *out_gl_js = JS_UNDEFINED;
    if (!JS_IsObject(ref_or_gl)) {
        JS_ThrowTypeError(ctx, "Detached WebGL extension receiver");
        return NULL;
    }
    JSValue deref_fn = JS_GetPropertyStr(ctx, ref_or_gl, "deref");
    JSValue gl_js;
    if (JS_IsFunction(ctx, deref_fn)) {
        gl_js = JS_Call(ctx, deref_fn, ref_or_gl, 0, NULL);
        JS_FreeValue(ctx, deref_fn);
        if (JS_IsException(gl_js)) return NULL;
        if (JS_IsUndefined(gl_js) || JS_IsNull(gl_js)) {
            JS_FreeValue(ctx, gl_js);
            JS_ThrowTypeError(ctx, "Owning WebGL context has been collected");
            return NULL;
        }
    } else {
        if (JS_IsException(deref_fn)) JS_FreeValue(ctx, JS_GetException(ctx));
        else JS_FreeValue(ctx, deref_fn);
        gl_js = JS_DupValue(ctx, ref_or_gl);
    }
    X3dGlContext *gl = script_webgl_unwrap(ctx, gl_js, out_canvas, out_is_webgl2);
    if (!gl) {
        JS_FreeValue(ctx, gl_js);
        return NULL;
    }
    *out_gl_js = gl_js;
    return gl;
}

static JSValue ext_draw_arrays_instanced(JSContext *ctx, JSValueConst this_val,
                                         int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    AsterNode *canvas = NULL;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, &canvas, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 4) { JS_FreeValue(ctx, gl_js); return JS_ThrowTypeError(ctx, "drawArraysInstancedANGLE requires 4 arguments"); }
    uint32_t mode = 0u;
    int32_t first = 0, count = 0, primcount = 0;
    if (JS_ToUint32(ctx, &mode, argv[0]) < 0 ||
        JS_ToInt32(ctx, &first, argv[1]) < 0 ||
        JS_ToInt32(ctx, &count, argv[2]) < 0 ||
        JS_ToInt32(ctx, &primcount, argv[3]) < 0) {
        JS_FreeValue(ctx, gl_js);
        return JS_EXCEPTION;
    }
    x3d_gl_draw_arrays_instanced(gl, mode, first, count, primcount);
    if (canvas) dom_canvas_3d_mark_dirty(canvas);
    JS_FreeValue(ctx, gl_js);
    return JS_UNDEFINED;
}

static JSValue ext_draw_elements_instanced(JSContext *ctx, JSValueConst this_val,
                                           int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    AsterNode *canvas = NULL;
    bool is_webgl2 = false;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, &canvas, &is_webgl2);
    if (!gl) return JS_EXCEPTION;
    if (argc < 5) { JS_FreeValue(ctx, gl_js); return JS_ThrowTypeError(ctx, "drawElementsInstancedANGLE requires 5 arguments"); }
    uint32_t mode = 0u, type = 0u;
    int32_t count = 0, primcount = 0;
    int64_t offset = 0;
    if (JS_ToUint32(ctx, &mode, argv[0]) < 0 ||
        JS_ToInt32(ctx, &count, argv[1]) < 0 ||
        JS_ToUint32(ctx, &type, argv[2]) < 0 ||
        JS_ToInt64(ctx, &offset, argv[3]) < 0 ||
        JS_ToInt32(ctx, &primcount, argv[4]) < 0) {
        JS_FreeValue(ctx, gl_js);
        return JS_EXCEPTION;
    }
    if (offset < 0) {
        ext_record_invalid_value(gl);
        JS_FreeValue(ctx, gl_js);
        return JS_UNDEFINED;
    }
    if (!is_webgl2 && type == WGL_UNSIGNED_INT &&
        !script_webgl_ext_enabled(ctx, gl_js, "OES_element_index_uint")) {
        ext_record_invalid_enum(gl);
        JS_FreeValue(ctx, gl_js);
        return JS_UNDEFINED;
    }
    x3d_gl_draw_elements_instanced(gl, mode, count, type, (X3dGLintptr)offset, primcount);
    if (canvas) dom_canvas_3d_mark_dirty(canvas);
    JS_FreeValue(ctx, gl_js);
    return JS_UNDEFINED;
}

static JSValue ext_vertex_attrib_divisor(JSContext *ctx, JSValueConst this_val,
                                         int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 2) { JS_FreeValue(ctx, gl_js); return JS_ThrowTypeError(ctx, "vertexAttribDivisorANGLE requires 2 arguments"); }
    uint32_t index = 0u, divisor = 0u;
    if (JS_ToUint32(ctx, &index, argv[0]) < 0 || JS_ToUint32(ctx, &divisor, argv[1]) < 0) {
        JS_FreeValue(ctx, gl_js);
        return JS_EXCEPTION;
    }
    x3d_gl_vertex_attrib_divisor(gl, index, divisor);
    JS_FreeValue(ctx, gl_js);
    return JS_UNDEFINED;
}

static JSValue ext_create_vao(JSContext *ctx, JSValueConst this_val,
                              int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)argc; (void)argv; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) { JS_FreeValue(ctx, gl_js); return JS_NULL; }
    X3dGLuint id = x3d_gl_create_vertex_array(gl);
    JSValue res = id ? script_webgl_wrap_vao(ctx, gl_js, id) : JS_NULL;
    JS_FreeValue(ctx, gl_js);
    return res;
}

static JSValue ext_delete_vao(JSContext *ctx, JSValueConst this_val,
                              int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1 || JS_IsNull(argv[0]) || JS_IsUndefined(argv[0])) {
        JS_FreeValue(ctx, gl_js);
        return JS_UNDEFINED;
    }
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_vao(ctx, gl_js, argv[0], &valid);
    JS_FreeValue(ctx, gl_js);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (valid && id != 0u) x3d_gl_delete_vertex_array(gl, id);
    return JS_UNDEFINED;
}

static JSValue ext_is_vao(JSContext *ctx, JSValueConst this_val,
                          int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1 || JS_IsNull(argv[0]) || JS_IsUndefined(argv[0]) || x3d_gl_is_context_lost(gl)) {
        JS_FreeValue(ctx, gl_js);
        return JS_FALSE;
    }
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_vao(ctx, gl_js, argv[0], &valid);
    JS_FreeValue(ctx, gl_js);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!valid || id == 0u) return JS_FALSE;
    return JS_NewBool(ctx, x3d_gl_is_vertex_array(gl, id));
}

static JSValue ext_bind_vao(JSContext *ctx, JSValueConst this_val,
                            int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1 || JS_IsNull(argv[0]) || JS_IsUndefined(argv[0])) {
        x3d_gl_bind_vertex_array(gl, 0u);
        JS_FreeValue(ctx, gl_js);
        return JS_UNDEFINED;
    }
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_vao(ctx, gl_js, argv[0], &valid);
    JS_FreeValue(ctx, gl_js);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!valid) x3d_gl_bind_vertex_array(gl, 0x7FFFFFFFu);
    else x3d_gl_bind_vertex_array(gl, id);
    return JS_UNDEFINED;
}

static JSValue ext_draw_buffers_webgl(JSContext *ctx, JSValueConst this_val,
                                      int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    JS_FreeValue(ctx, gl_js);
    if (argc < 1 || !JS_IsObject(argv[0])) {
        return JS_ThrowTypeError(ctx, "drawBuffersWEBGL expects a sequence of GLenum");
    }
    JSValue len_val = JS_GetPropertyStr(ctx, argv[0], "length");
    if (JS_IsException(len_val)) return JS_EXCEPTION;
    uint32_t n = 0u;
    int rc = JS_ToUint32(ctx, &n, len_val);
    JS_FreeValue(ctx, len_val);
    if (rc < 0) return JS_EXCEPTION;

    X3dGLenum stack_bufs[16];
    X3dGLenum *bufs = stack_bufs;
    AsterScript *s = script_context(ctx);
    if (n > 16u) {
        if (!s || n > 1024u) {
            ext_record_invalid_value(gl);
            return JS_UNDEFINED;
        }
        bufs = (X3dGLenum *)aster_allocate(s->owner, (size_t)n * sizeof(X3dGLenum));
        if (!bufs) return JS_ThrowOutOfMemory(ctx);
    }
    for (uint32_t i = 0u; i < n; ++i) {
        JSValue elem = JS_GetPropertyUint32(ctx, argv[0], i);
        if (JS_IsException(elem)) {
            if (bufs != stack_bufs) aster_free(s->owner, bufs);
            return JS_EXCEPTION;
        }
        uint32_t ev = 0u;
        int ok = JS_ToUint32(ctx, &ev, elem);
        JS_FreeValue(ctx, elem);
        if (ok < 0) {
            if (bufs != stack_bufs) aster_free(s->owner, bufs);
            return JS_EXCEPTION;
        }
        bufs[i] = ev;
    }
    x3d_gl_draw_buffers(gl, (X3dGLsizei)n, bufs);
    if (bufs != stack_bufs) aster_free(s->owner, bufs);
    return JS_UNDEFINED;
}

/* WebGL 1.0 EXT_disjoint_timer_query methods */
static uint64_t tq_now_ns(JSContext *ctx)
{
    AsterScript *s = script_context(ctx);
    return (s && s->owner) ? aster_now_ns(s->owner) : 0ULL;
}

static JSValue ext_tq1_create(JSContext *ctx, JSValueConst this_val,
                              int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)argc; (void)argv; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) { JS_FreeValue(ctx, gl_js); return JS_NULL; }
    Wgl1TimerState *st = get_or_create_wgl1_timer_state(ctx, gl_js);
    if (!st) { JS_FreeValue(ctx, gl_js); return JS_ThrowOutOfMemory(ctx); }

    for (uint32_t i = 1u; i < st->cap; ++i) {
        if (!st->slots[i].alive) {
            memset(&st->slots[i], 0, sizeof(Wgl1TimerSlot));
            st->slots[i].alive = true;
            JSValue res = script_webgl_wrap_query(ctx, gl_js, i);
            JS_FreeValue(ctx, gl_js);
            return res;
        }
    }
    uint32_t ncap = st->cap ? st->cap * 2u : 16u;
    Wgl1TimerSlot *ns = (Wgl1TimerSlot *)js_realloc(ctx, st->slots, (size_t)ncap * sizeof(Wgl1TimerSlot));
    if (!ns) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    memset(ns + st->cap, 0, (size_t)(ncap - st->cap) * sizeof(Wgl1TimerSlot));
    uint32_t id = st->cap ? st->cap : 1u;
    st->slots = ns;
    st->cap = ncap;
    st->slots[id].alive = true;
    JSValue res = script_webgl_wrap_query(ctx, gl_js, id);
    JS_FreeValue(ctx, gl_js);
    return res;
}

static JSValue ext_tq1_delete(JSContext *ctx, JSValueConst this_val,
                              int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1 || JS_IsNull(argv[0]) || JS_IsUndefined(argv[0])) {
        JS_FreeValue(ctx, gl_js);
        return JS_UNDEFINED;
    }
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_query(ctx, gl_js, argv[0], &valid);
    if (JS_HasException(ctx)) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    Wgl1TimerState *st = get_or_create_wgl1_timer_state(ctx, gl_js);
    JS_FreeValue(ctx, gl_js);
    if (!st || !valid || id == 0u || id >= st->cap || !st->slots[id].alive) return JS_UNDEFINED;
    if (st->active_id == id) {
        st->active_id = 0u;
        JS_FreeValue(ctx, st->active_js);
        st->active_js = JS_NULL;
    }
    memset(&st->slots[id], 0, sizeof(Wgl1TimerSlot));
    return JS_UNDEFINED;
}

static JSValue ext_tq1_is(JSContext *ctx, JSValueConst this_val,
                          int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1 || JS_IsNull(argv[0]) || JS_IsUndefined(argv[0]) || x3d_gl_is_context_lost(gl)) {
        JS_FreeValue(ctx, gl_js);
        return JS_FALSE;
    }
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_query(ctx, gl_js, argv[0], &valid);
    if (JS_HasException(ctx)) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    Wgl1TimerState *st = get_or_create_wgl1_timer_state(ctx, gl_js);
    JS_FreeValue(ctx, gl_js);
    if (!st || !valid || id == 0u || id >= st->cap) return JS_FALSE;
    return JS_NewBool(ctx, st->slots[id].alive && st->slots[id].target != 0u);
}

static JSValue ext_tq1_begin(JSContext *ctx, JSValueConst this_val,
                             int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 2) { JS_FreeValue(ctx, gl_js); return JS_ThrowTypeError(ctx, "beginQueryEXT requires 2 arguments"); }
    uint32_t target = 0u;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_query(ctx, gl_js, argv[1], &valid);
    if (JS_HasException(ctx)) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    if (x3d_gl_is_context_lost(gl)) { JS_FreeValue(ctx, gl_js); return JS_UNDEFINED; }
    if (target != WGL_TIME_ELAPSED_EXT) {
        ext_record_invalid_enum(gl);
        JS_FreeValue(ctx, gl_js);
        return JS_UNDEFINED;
    }
    Wgl1TimerState *st = get_or_create_wgl1_timer_state(ctx, gl_js);
    JS_FreeValue(ctx, gl_js);
    if (!st || !valid || id == 0u || id >= st->cap || !st->slots[id].alive ||
        st->active_id != 0u || (st->slots[id].target != 0u && st->slots[id].target != target)) {
        ext_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    Wgl1TimerSlot *q = &st->slots[id];
    q->target = target;
    q->active = true;
    q->ready = false;
    q->start_ns = tq_now_ns(ctx);
    q->result_ns = 0ULL;
    st->active_id = id;
    JS_FreeValue(ctx, st->active_js);
    st->active_js = JS_DupValue(ctx, argv[1]);
    return JS_UNDEFINED;
}

static JSValue ext_tq1_end(JSContext *ctx, JSValueConst this_val,
                           int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1) { JS_FreeValue(ctx, gl_js); return JS_ThrowTypeError(ctx, "endQueryEXT requires 1 argument"); }
    uint32_t target = 0u;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    if (x3d_gl_is_context_lost(gl)) { JS_FreeValue(ctx, gl_js); return JS_UNDEFINED; }
    if (target != WGL_TIME_ELAPSED_EXT) {
        ext_record_invalid_enum(gl);
        JS_FreeValue(ctx, gl_js);
        return JS_UNDEFINED;
    }
    Wgl1TimerState *st = get_or_create_wgl1_timer_state(ctx, gl_js);
    JS_FreeValue(ctx, gl_js);
    if (!st || st->active_id == 0u || st->active_id >= st->cap) {
        ext_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    x3d_gl_flush(gl);
    uint64_t end_ns = tq_now_ns(ctx);
    Wgl1TimerSlot *q = &st->slots[st->active_id];
    q->active = false;
    q->ready = true;
    q->result_ns = (end_ns >= q->start_ns) ? (end_ns - q->start_ns) : 0ULL;
    st->active_id = 0u;
    JS_FreeValue(ctx, st->active_js);
    st->active_js = JS_NULL;
    return JS_UNDEFINED;
}

static JSValue ext_tq1_counter(JSContext *ctx, JSValueConst this_val,
                               int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 2) { JS_FreeValue(ctx, gl_js); return JS_ThrowTypeError(ctx, "queryCounterEXT requires 2 arguments"); }
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_query(ctx, gl_js, argv[0], &valid);
    if (JS_HasException(ctx)) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    uint32_t target = 0u;
    if (JS_ToUint32(ctx, &target, argv[1]) < 0) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    if (x3d_gl_is_context_lost(gl)) { JS_FreeValue(ctx, gl_js); return JS_UNDEFINED; }
    if (target != WGL_TIMESTAMP_EXT) {
        ext_record_invalid_enum(gl);
        JS_FreeValue(ctx, gl_js);
        return JS_UNDEFINED;
    }
    Wgl1TimerState *st = get_or_create_wgl1_timer_state(ctx, gl_js);
    JS_FreeValue(ctx, gl_js);
    if (!st || !valid || id == 0u || id >= st->cap || !st->slots[id].alive || st->slots[id].active ||
        (st->slots[id].target != 0u && st->slots[id].target != WGL_TIMESTAMP_EXT)) {
        ext_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    x3d_gl_flush(gl);
    st->slots[id].target = WGL_TIMESTAMP_EXT;
    st->slots[id].ready = true;
    st->slots[id].result_ns = tq_now_ns(ctx);
    return JS_UNDEFINED;
}

static JSValue ext_tq1_get_query(JSContext *ctx, JSValueConst this_val,
                                 int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 2) { JS_FreeValue(ctx, gl_js); return JS_ThrowTypeError(ctx, "getQueryEXT requires 2 arguments"); }
    uint32_t target = 0u, pname = 0u;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToUint32(ctx, &pname, argv[1]) < 0) {
        JS_FreeValue(ctx, gl_js);
        return JS_EXCEPTION;
    }
    if (x3d_gl_is_context_lost(gl)) { JS_FreeValue(ctx, gl_js); return JS_NULL; }
    if (target != WGL_TIME_ELAPSED_EXT && target != WGL_TIMESTAMP_EXT) {
        ext_record_invalid_enum(gl);
        JS_FreeValue(ctx, gl_js);
        return JS_NULL;
    }
    if (pname == WGL_QUERY_COUNTER_BITS_EXT) { JS_FreeValue(ctx, gl_js); return JS_NewInt32(ctx, 64); }
    if (pname == WGL_CURRENT_QUERY_EXT) {
        if (target == WGL_TIMESTAMP_EXT) { JS_FreeValue(ctx, gl_js); return JS_NULL; }
        Wgl1TimerState *st = get_or_create_wgl1_timer_state(ctx, gl_js);
        JS_FreeValue(ctx, gl_js);
        if (!st || st->active_id == 0u) return JS_NULL;
        return JS_DupValue(ctx, st->active_js);
    }
    ext_record_invalid_enum(gl);
    JS_FreeValue(ctx, gl_js);
    return JS_NULL;
}

static JSValue ext_tq1_get_obj(JSContext *ctx, JSValueConst this_val,
                               int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 2) { JS_FreeValue(ctx, gl_js); return JS_ThrowTypeError(ctx, "getQueryObjectEXT requires 2 arguments"); }
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_query(ctx, gl_js, argv[0], &valid);
    if (JS_HasException(ctx)) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    uint32_t pname = 0u;
    if (JS_ToUint32(ctx, &pname, argv[1]) < 0) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    if (x3d_gl_is_context_lost(gl)) { JS_FreeValue(ctx, gl_js); return JS_NULL; }
    Wgl1TimerState *st = get_or_create_wgl1_timer_state(ctx, gl_js);
    JS_FreeValue(ctx, gl_js);
    if (!st || !valid || id == 0u || id >= st->cap || !st->slots[id].alive ||
        st->slots[id].target == 0u || st->slots[id].active) {
        ext_record_invalid_operation(gl);
        return JS_NULL;
    }
    if (pname == WGL_QUERY_RESULT_AVAILABLE_EXT) return JS_NewBool(ctx, st->slots[id].ready);
    if (pname == WGL_QUERY_RESULT_EXT) return JS_NewFloat64(ctx, (double)st->slots[id].result_ns);
    ext_record_invalid_enum(gl);
    return JS_NULL;
}

/* WebGL 2.0 EXT_disjoint_timer_query_webgl2: queryCounterEXT(query, TIMESTAMP_EXT) */
static JSValue ext_tq2_counter(JSContext *ctx, JSValueConst this_val,
                               int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 2) { JS_FreeValue(ctx, gl_js); return JS_ThrowTypeError(ctx, "queryCounterEXT requires 2 arguments"); }
    bool valid = false;
    X3dGLuint q_id = script_webgl_unwrap_query(ctx, gl_js, argv[0], &valid);
    JS_FreeValue(ctx, gl_js);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t target = 0u;
    if (JS_ToUint32(ctx, &target, argv[1]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_UNDEFINED;
    if (target != WGL_TIMESTAMP_EXT) {
        ext_record_invalid_enum(gl);
        return JS_UNDEFINED;
    }
    if (!valid || q_id == 0u) {
        ext_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    /* Transition newly created WebGL2 query to ready state when no TIME_ELAPSED query is active */
    if (!x3d_gl_is_query(gl, q_id) &&
        x3d_gl_get_query(gl, WGL_TIME_ELAPSED_EXT, WGL_CURRENT_QUERY_EXT) == 0u) {
        x3d_gl_begin_query(gl, WGL_TIME_ELAPSED_EXT, q_id);
        x3d_gl_end_query(gl, WGL_TIME_ELAPSED_EXT);
    }
    x3d_gl_flush(gl);
    return JS_UNDEFINED;
}

static JSValue ext_astc_get_profiles(JSContext *ctx, JSValueConst this_val,
                                     int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)argc; (void)argv; (void)magic; (void)data;
    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) return arr;
    if (JS_DefinePropertyValueUint32(ctx, arr, 0u, JS_NewString(ctx, "ldr"), JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, arr);
        return JS_EXCEPTION;
    }
    return arr;
}

static bool detect_es300_src(const char *src, size_t len)
{
    size_t i = 0u;
    while (i < len && (src[i] == ' ' || src[i] == '\t' || src[i] == '\r' || src[i] == '\n')) ++i;
    if (i < len && src[i] == '#') {
        ++i;
        while (i < len && (src[i] == ' ' || src[i] == '\t')) ++i;
        if (i + 7u <= len && memcmp(src + i, "version", 7u) == 0) {
            i += 7u;
            while (i < len && (src[i] == ' ' || src[i] == '\t')) ++i;
            if (i + 3u <= len && memcmp(src + i, "300", 3u) == 0) return true;
        }
    }
    return false;
}

static JSValue ext_get_translated_shader_source(JSContext *ctx, JSValueConst this_val,
                                                int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)magic;
    if (argc < 1 || !JS_IsObject(argv[0])) {
        return JS_ThrowTypeError(ctx, "getTranslatedShaderSource expected a WebGLShader");
    }
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue sh_ctor = JS_GetPropertyStr(ctx, global, "WebGLShader");
    JS_FreeValue(ctx, global);
    if (JS_IsFunction(ctx, sh_ctor)) {
        int inst = JS_IsInstanceOf(ctx, argv[0], sh_ctor);
        JS_FreeValue(ctx, sh_ctor);
        if (inst < 0) return JS_EXCEPTION;
        if (inst == 0) return JS_ThrowTypeError(ctx, "Expected a WebGLShader instance");
    } else {
        if (JS_IsException(sh_ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        else JS_FreeValue(ctx, sh_ctor);
    }

    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) { JS_FreeValue(ctx, gl_js); return JS_NewString(ctx, ""); }

    /* Delegate WebGLShader ownership & deletion validation to gl.getShaderParameter */
    JSValue get_param_fn = JS_GetPropertyStr(ctx, gl_js, "getShaderParameter");
    if (!JS_IsFunction(ctx, get_param_fn)) {
        JS_FreeValue(ctx, get_param_fn);
        JS_FreeValue(ctx, gl_js);
        return JS_NewString(ctx, "");
    }
    JSValue type_args[2] = { argv[0], JS_NewInt32(ctx, (int32_t)WGL_SHADER_TYPE) };
    JSValue type_res = JS_Call(ctx, get_param_fn, gl_js, 2, type_args);
    if (JS_IsException(type_res)) {
        JS_FreeValue(ctx, get_param_fn);
        JS_FreeValue(ctx, gl_js);
        return JS_EXCEPTION;
    }
    if (JS_IsNull(type_res) || JS_IsUndefined(type_res)) {
        JS_FreeValue(ctx, type_res);
        JS_FreeValue(ctx, get_param_fn);
        JS_FreeValue(ctx, gl_js);
        return JS_NewString(ctx, "");
    }
    int32_t sh_type = 0;
    (void)JS_ToInt32(ctx, &sh_type, type_res);
    JS_FreeValue(ctx, type_res);

    JSValue comp_args[2] = { argv[0], JS_NewInt32(ctx, (int32_t)WGL_COMPILE_STATUS) };
    JSValue comp_res = JS_Call(ctx, get_param_fn, gl_js, 2, comp_args);
    JS_FreeValue(ctx, get_param_fn);
    if (JS_IsException(comp_res)) { JS_FreeValue(ctx, gl_js); return JS_EXCEPTION; }
    bool compiled_ok = JS_ToBool(ctx, comp_res) > 0;
    JS_FreeValue(ctx, comp_res);
    if (!compiled_ok) { JS_FreeValue(ctx, gl_js); return JS_NewString(ctx, ""); }

    JSValue get_src_fn = JS_GetPropertyStr(ctx, gl_js, "getShaderSource");
    JSValue src_val = JS_IsFunction(ctx, get_src_fn) ? JS_Call(ctx, get_src_fn, gl_js, 1, &argv[0]) : JS_NULL;
    JS_FreeValue(ctx, get_src_fn);
    JS_FreeValue(ctx, gl_js);
    if (JS_IsException(src_val)) return JS_EXCEPTION;
    if (!JS_IsString(src_val)) {
        JS_FreeValue(ctx, src_val);
        return JS_NewString(ctx, "");
    }
    size_t src_len = 0u;
    const char *src_cstr = JS_ToCStringLen(ctx, &src_len, src_val);
    JS_FreeValue(ctx, src_val);
    if (!src_cstr) return JS_EXCEPTION;

    const char *found_trans = NULL;
    for (X3dGLuint id = 1u; id <= 4096u; ++id) {
        if (!x3d_gl_is_shader(gl, id)) continue;
        X3dGLint st = 0, cs = 0;
        x3d_gl_get_shaderiv(gl, id, WGL_SHADER_TYPE, &st);
        x3d_gl_get_shaderiv(gl, id, WGL_COMPILE_STATUS, &cs);
        if (st == sh_type && cs != 0) {
            const char *cand = x3d_gl_get_shader_source(gl, id);
            if (cand && strcmp(cand, src_cstr) == 0) {
                found_trans = x3d_gl_get_translated_shader_source(gl, id);
                break;
            }
        }
    }
    if (found_trans && found_trans[0] != '\0') {
        JS_FreeCString(ctx, src_cstr);
        return JS_NewString(ctx, found_trans);
    }

    /* Binary SPIR-V backend fallback: emit readable GLSL ES 3.00 translation */
    AsterScript *s = script_context(ctx);
    X3dAllocator alloc = (s && s->owner) ? aster_x3d_allocator(s->owner) : x3d_default_allocator();
    X3dCompileOptions opts;
    x3d_compile_options_init(&opts,
                             detect_es300_src(src_cstr, src_len) ? X3D_SHADER_LANG_GLSL_ES_300 : X3D_SHADER_LANG_GLSL_ES_100,
                             ((uint32_t)sh_type == WGL_VERTEX_SHADER) ? X3D_STAGE_VERTEX : X3D_STAGE_FRAGMENT,
                             X3D_TARGET_GLSL_ES3);
    X3dCompileResult res;
    memset(&res, 0, sizeof(res));
    JSValue out_str;
    if (x3d_compile_shader(&alloc, src_cstr, src_len, &opts, &res) == X3D_OK && res.text_code) {
        out_str = JS_NewString(ctx, res.text_code);
    } else {
        out_str = JS_NewString(ctx, "");
    }
    x3d_compile_result_free(&res);
    JS_FreeCString(ctx, src_cstr);
    return out_str;
}
/* ==========================================================================
 * WEBGL_lose_context & WebGLContextEvent Dispatch
 * ========================================================================== */

static void dispatch_webgl_context_event(JSContext *ctx, AsterNode *canvas_node,
                                         const char *type, bool cancelable)
{
    AsterScript *s = script_context(ctx);
    if (!s || !canvas_node || s->closing || !s->owner || s->owner->closed) return;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ctor = JS_GetPropertyStr(ctx, global, "WebGLContextEvent");
    if (!JS_IsFunction(ctx, ctor)) {
        if (JS_IsException(ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        else JS_FreeValue(ctx, ctor);
        ctor = JS_GetPropertyStr(ctx, global, "Event");
    }
    JS_FreeValue(ctx, global);
    if (!JS_IsFunction(ctx, ctor)) {
        if (JS_IsException(ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        else JS_FreeValue(ctx, ctor);
        return;
    }

    JSValue type_val = JS_NewString(ctx, type);
    JSValue init_val = JS_NewObject(ctx);
    if (!JS_IsException(init_val)) {
        (void)JS_SetPropertyStr(ctx, init_val, "cancelable", JS_NewBool(ctx, cancelable));
        (void)JS_SetPropertyStr(ctx, init_val, "bubbles", JS_FALSE);
        (void)JS_SetPropertyStr(ctx, init_val, "statusMessage", JS_NewString(ctx, ""));
    }
    JSValue cargs[2] = { type_val, init_val };
    JSValue ev = (!JS_IsException(type_val) && !JS_IsException(init_val))
                     ? JS_CallConstructor(ctx, ctor, 2, cargs)
                     : JS_EXCEPTION;
    JS_FreeValue(ctx, type_val);
    JS_FreeValue(ctx, init_val);
    JS_FreeValue(ctx, ctor);
    if (JS_IsException(ev)) {
        script_report_exception(s);
        return;
    }

    JSValue target = script_wrap(s, canvas_node);
    if (!JS_IsException(target)) {
        JSValue res = script_dispatch(s, target, ev, true, false);
        if (JS_IsException(res)) script_report_exception(s);
        else JS_FreeValue(ctx, res);
    } else {
        script_report_exception(s);
    }
    JS_FreeValue(ctx, target);
    JS_FreeValue(ctx, ev);
}

void script_webgl_simulate_lose(JSContext *ctx, JSValueConst this_val)
{
    AsterNode *canvas = NULL;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, &canvas, NULL);
    if (!gl) {
        if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (x3d_gl_is_context_lost(gl)) return;
    reset_wgl1_timer_state(ctx, this_val);
    x3d_gl_lose_context(gl);
    if (canvas) dom_canvas_3d_mark_dirty(canvas);
    dispatch_webgl_context_event(ctx, canvas, "webglcontextlost", true);
}

void script_webgl_simulate_restore(JSContext *ctx, JSValueConst this_val)
{
    AsterNode *canvas = NULL;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, &canvas, NULL);
    if (!gl) {
        if (JS_HasException(ctx)) JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (!x3d_gl_is_context_lost(gl)) {
        ext_record_invalid_operation(gl);
        return;
    }
    reset_wgl1_timer_state(ctx, this_val);
    if (x3d_gl_restore_context(gl) != X3D_OK) return;
    if (canvas) dom_canvas_3d_mark_dirty(canvas);
    dispatch_webgl_context_event(ctx, canvas, "webglcontextrestored", false);
}

static JSValue ext_lose_context(JSContext *ctx, JSValueConst this_val,
                                int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)argc; (void)argv; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (!x3d_gl_is_context_lost(gl)) script_webgl_simulate_lose(ctx, gl_js);
    JS_FreeValue(ctx, gl_js);
    return JS_UNDEFINED;
}

static JSValue ext_restore_context(JSContext *ctx, JSValueConst this_val,
                                   int argc, JSValueConst *argv, int magic, JSValue *data)
{
    (void)this_val; (void)argc; (void)argv; (void)magic;
    JSValue gl_js = JS_UNDEFINED;
    X3dGlContext *gl = ext_unwrap_bound_gl(ctx, data[0], &gl_js, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    script_webgl_simulate_restore(ctx, gl_js);
    JS_FreeValue(ctx, gl_js);
    return JS_UNDEFINED;
}

/* ==========================================================================
 * Extension Object Construction & getSupportedExtensions / getExtension
 * ========================================================================== */

typedef struct {
    const char *name;
    uint32_t    val;
} ExtConstPair;

static int ext_add_consts(JSContext *ctx, JSValueConst obj, const ExtConstPair *pairs, size_t count)
{
    for (size_t i = 0u; i < count; ++i) {
        if (JS_DefinePropertyValueStr(ctx, obj, pairs[i].name,
                                      JS_NewInt32(ctx, (int32_t)pairs[i].val),
                                      JS_PROP_ENUMERABLE) < 0) {
            return -1;
        }
    }
    return 0;
}

static int ext_add_method(JSContext *ctx, JSValueConst obj, const char *name,
                          int length, JSCFunctionData *fn, JSValueConst gl_val)
{
    JSValue gl_ref = make_gl_weakref(ctx, gl_val);
    JSValue m = JS_NewCFunctionData(ctx, fn, length, 0, 1, &gl_ref);
    JS_FreeValue(ctx, gl_ref);
    if (JS_IsException(m)) return -1;
    return (JS_DefinePropertyValueStr(ctx, obj, name, m, JS_PROP_C_W_E) < 0) ? -1 : 0;
}

static JSValue build_extension_object(JSContext *ctx, JSValueConst gl_val, ExtId id)
{
    JSValue obj = JS_NewObject(ctx);
    if (JS_IsException(obj)) return obj;

    int rc = 0;
    switch (id) {
        case EXT_ANGLE_INSTANCED_ARRAYS: {
            static const ExtConstPair c[] = {
                { "VERTEX_ATTRIB_ARRAY_DIVISOR_ANGLE", WGL_VERTEX_ATTRIB_ARRAY_DIVISOR_ANGLE }
            };
            rc = ext_add_consts(ctx, obj, c, 1u);
            if (!rc) rc = ext_add_method(ctx, obj, "drawArraysInstancedANGLE", 4, ext_draw_arrays_instanced, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "drawElementsInstancedANGLE", 5, ext_draw_elements_instanced, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "vertexAttribDivisorANGLE", 2, ext_vertex_attrib_divisor, gl_val);
            break;
        }
        case EXT_OES_VERTEX_ARRAY_OBJECT: {
            static const ExtConstPair c[] = {
                { "VERTEX_ARRAY_BINDING_OES", WGL_VERTEX_ARRAY_BINDING_OES }
            };
            rc = ext_add_consts(ctx, obj, c, 1u);
            if (!rc) rc = ext_add_method(ctx, obj, "createVertexArrayOES", 0, ext_create_vao, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "deleteVertexArrayOES", 1, ext_delete_vao, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "isVertexArrayOES", 1, ext_is_vao, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "bindVertexArrayOES", 1, ext_bind_vao, gl_val);
            break;
        }
        case EXT_OES_TEXTURE_HALF_FLOAT: {
            static const ExtConstPair c[] = { { "HALF_FLOAT_OES", WGL_HALF_FLOAT_OES } };
            rc = ext_add_consts(ctx, obj, c, 1u);
            break;
        }
        case EXT_OES_STANDARD_DERIVATIVES: {
            static const ExtConstPair c[] = {
                { "FRAGMENT_SHADER_DERIVATIVE_HINT_OES", WGL_FRAGMENT_SHADER_DERIVATIVE_HINT_OES }
            };
            rc = ext_add_consts(ctx, obj, c, 1u);
            break;
        }
        case EXT_WEBGL_COLOR_BUFFER_FLOAT: {
            static const ExtConstPair c[] = {
                { "RGBA32F_EXT", WGL_RGBA32F_EXT },
                { "FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT", WGL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT },
                { "UNSIGNED_NORMALIZED_EXT", WGL_UNSIGNED_NORMALIZED_EXT }
            };
            rc = ext_add_consts(ctx, obj, c, 3u);
            break;
        }
        case EXT_EXT_COLOR_BUFFER_HALF_FLOAT: {
            static const ExtConstPair c[] = {
                { "RGBA16F_EXT", WGL_RGBA16F_EXT },
                { "RGB16F_EXT", WGL_RGB16F_EXT },
                { "FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT", WGL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT },
                { "UNSIGNED_NORMALIZED_EXT", WGL_UNSIGNED_NORMALIZED_EXT }
            };
            rc = ext_add_consts(ctx, obj, c, 4u);
            break;
        }
        case EXT_EXT_BLEND_MINMAX: {
            static const ExtConstPair c[] = { { "MIN_EXT", WGL_MIN_EXT }, { "MAX_EXT", WGL_MAX_EXT } };
            rc = ext_add_consts(ctx, obj, c, 2u);
            break;
        }
        case EXT_EXT_SRGB: {
            static const ExtConstPair c[] = {
                { "SRGB_EXT", WGL_SRGB_EXT },
                { "SRGB_ALPHA_EXT", WGL_SRGB_ALPHA_EXT },
                { "SRGB8_ALPHA8_EXT", WGL_SRGB8_ALPHA8_EXT },
                { "FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING_EXT", WGL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING_EXT }
            };
            rc = ext_add_consts(ctx, obj, c, 4u);
            break;
        }
        case EXT_EXT_TEXTURE_FILTER_ANISOTROPIC: {
            static const ExtConstPair c[] = {
                { "TEXTURE_MAX_ANISOTROPY_EXT", WGL_TEXTURE_MAX_ANISOTROPY_EXT },
                { "MAX_TEXTURE_MAX_ANISOTROPY_EXT", WGL_MAX_TEXTURE_MAX_ANISOTROPY_EXT }
            };
            rc = ext_add_consts(ctx, obj, c, 2u);
            break;
        }
        case EXT_EXT_DISJOINT_TIMER_QUERY: {
            static const ExtConstPair c[] = {
                { "QUERY_COUNTER_BITS_EXT", WGL_QUERY_COUNTER_BITS_EXT },
                { "CURRENT_QUERY_EXT", WGL_CURRENT_QUERY_EXT },
                { "QUERY_RESULT_EXT", WGL_QUERY_RESULT_EXT },
                { "QUERY_RESULT_AVAILABLE_EXT", WGL_QUERY_RESULT_AVAILABLE_EXT },
                { "TIME_ELAPSED_EXT", WGL_TIME_ELAPSED_EXT },
                { "TIMESTAMP_EXT", WGL_TIMESTAMP_EXT },
                { "GPU_DISJOINT_EXT", WGL_GPU_DISJOINT_EXT }
            };
            rc = ext_add_consts(ctx, obj, c, 7u);
            if (!rc) rc = ext_add_method(ctx, obj, "createQueryEXT", 0, ext_tq1_create, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "deleteQueryEXT", 1, ext_tq1_delete, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "isQueryEXT", 1, ext_tq1_is, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "beginQueryEXT", 2, ext_tq1_begin, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "endQueryEXT", 1, ext_tq1_end, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "queryCounterEXT", 2, ext_tq1_counter, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "getQueryEXT", 2, ext_tq1_get_query, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "getQueryObjectEXT", 2, ext_tq1_get_obj, gl_val);
            break;
        }
        case EXT_EXT_DISJOINT_TIMER_QUERY_WEBGL2: {
            static const ExtConstPair c[] = {
                { "QUERY_COUNTER_BITS_EXT", WGL_QUERY_COUNTER_BITS_EXT },
                { "TIME_ELAPSED_EXT", WGL_TIME_ELAPSED_EXT },
                { "TIMESTAMP_EXT", WGL_TIMESTAMP_EXT },
                { "GPU_DISJOINT_EXT", WGL_GPU_DISJOINT_EXT }
            };
            rc = ext_add_consts(ctx, obj, c, 4u);
            if (!rc) rc = ext_add_method(ctx, obj, "queryCounterEXT", 2, ext_tq2_counter, gl_val);
            break;
        }
        case EXT_WEBGL_DEPTH_TEXTURE: {
            static const ExtConstPair c[] = {
                { "UNSIGNED_INT_24_8_WEBGL", WGL_UNSIGNED_INT_24_8_WEBGL }
            };
            rc = ext_add_consts(ctx, obj, c, 1u);
            break;
        }
        case EXT_WEBGL_DRAW_BUFFERS: {
            char name_buf[32];
            for (uint32_t i = 0u; i < 16u && !rc; ++i) {
                snprintf(name_buf, sizeof(name_buf), "COLOR_ATTACHMENT%u_WEBGL", i);
                if (JS_DefinePropertyValueStr(ctx, obj, name_buf,
                                              JS_NewInt32(ctx, (int32_t)(WGL_COLOR_ATTACHMENT0_WEBGL + i)),
                                              JS_PROP_ENUMERABLE) < 0) rc = -1;
                snprintf(name_buf, sizeof(name_buf), "DRAW_BUFFER%u_WEBGL", i);
                if (!rc && JS_DefinePropertyValueStr(ctx, obj, name_buf,
                                                     JS_NewInt32(ctx, (int32_t)(WGL_DRAW_BUFFER0_WEBGL + i)),
                                                     JS_PROP_ENUMERABLE) < 0) rc = -1;
            }
            static const ExtConstPair c[] = {
                { "MAX_COLOR_ATTACHMENTS_WEBGL", WGL_MAX_COLOR_ATTACHMENTS_WEBGL },
                { "MAX_DRAW_BUFFERS_WEBGL", WGL_MAX_DRAW_BUFFERS_WEBGL }
            };
            if (!rc) rc = ext_add_consts(ctx, obj, c, 2u);
            if (!rc) rc = ext_add_method(ctx, obj, "drawBuffersWEBGL", 1, ext_draw_buffers_webgl, gl_val);
            break;
        }
        case EXT_WEBGL_LOSE_CONTEXT:
            rc = ext_add_method(ctx, obj, "loseContext", 0, ext_lose_context, gl_val);
            if (!rc) rc = ext_add_method(ctx, obj, "restoreContext", 0, ext_restore_context, gl_val);
            break;
        case EXT_WEBGL_DEBUG_RENDERER_INFO: {
            static const ExtConstPair c[] = {
                { "UNMASKED_VENDOR_WEBGL", WGL_UNMASKED_VENDOR_WEBGL },
                { "UNMASKED_RENDERER_WEBGL", WGL_UNMASKED_RENDERER_WEBGL }
            };
            rc = ext_add_consts(ctx, obj, c, 2u);
            break;
        }
        case EXT_WEBGL_DEBUG_SHADERS:
            rc = ext_add_method(ctx, obj, "getTranslatedShaderSource", 1, ext_get_translated_shader_source, gl_val);
            break;
        case EXT_WEBGL_COMPRESSED_TEXTURE_S3TC: {
            static const ExtConstPair c[] = {
                { "COMPRESSED_RGB_S3TC_DXT1_EXT",  0x83F0u },
                { "COMPRESSED_RGBA_S3TC_DXT1_EXT", 0x83F1u },
                { "COMPRESSED_RGBA_S3TC_DXT3_EXT", 0x83F2u },
                { "COMPRESSED_RGBA_S3TC_DXT5_EXT", 0x83F3u }
            };
            rc = ext_add_consts(ctx, obj, c, 4u);
            break;
        }
        case EXT_WEBGL_COMPRESSED_TEXTURE_S3TC_SRGB: {
            static const ExtConstPair c[] = {
                { "COMPRESSED_SRGB_S3TC_DXT1_EXT",       0x8C4Cu },
                { "COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT", 0x8C4Du },
                { "COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT", 0x8C4Eu },
                { "COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT", 0x8C4Fu }
            };
            rc = ext_add_consts(ctx, obj, c, 4u);
            break;
        }
        case EXT_EXT_TEXTURE_COMPRESSION_BPTC: {
            static const ExtConstPair c[] = {
                { "COMPRESSED_RGBA_BPTC_UNORM_EXT",         0x8E8Cu },
                { "COMPRESSED_SRGB_ALPHA_BPTC_UNORM_EXT",   0x8E8Du },
                { "COMPRESSED_RGB_BPTC_SIGNED_FLOAT_EXT",   0x8E8Eu },
                { "COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT_EXT", 0x8E8Fu }
            };
            rc = ext_add_consts(ctx, obj, c, 4u);
            break;
        }
        case EXT_WEBGL_COMPRESSED_TEXTURE_ETC: {
            static const ExtConstPair c[] = {
                { "COMPRESSED_R11_EAC",                        0x9270u },
                { "COMPRESSED_SIGNED_R11_EAC",                 0x9271u },
                { "COMPRESSED_RG11_EAC",                       0x9272u },
                { "COMPRESSED_SIGNED_RG11_EAC",                0x9273u },
                { "COMPRESSED_RGB8_ETC2",                      0x9274u },
                { "COMPRESSED_SRGB8_ETC2",                     0x9275u },
                { "COMPRESSED_RGB8_PUNCHTHROUGH_ALPHA1_ETC2",  0x9276u },
                { "COMPRESSED_SRGB8_PUNCHTHROUGH_ALPHA1_ETC2", 0x9277u },
                { "COMPRESSED_RGBA8_ETC2_EAC",                 0x9278u },
                { "COMPRESSED_SRGB8_ALPHA8_ETC2_EAC",          0x9279u }
            };
            rc = ext_add_consts(ctx, obj, c, 10u);
            break;
        }
        case EXT_WEBGL_COMPRESSED_TEXTURE_ASTC: {
            static const char *const blks[14] = {
                "4x4","5x4","5x5","6x5","6x6","8x5","8x6",
                "8x8","10x5","10x6","10x8","10x10","12x10","12x12"
            };
            char nbuf[48];
            for (uint32_t i = 0u; i < 14u && !rc; ++i) {
                snprintf(nbuf, sizeof(nbuf), "COMPRESSED_RGBA_ASTC_%s_KHR", blks[i]);
                if (JS_DefinePropertyValueStr(ctx, obj, nbuf,
                                              JS_NewInt32(ctx, (int32_t)(0x93B0u + i)),
                                              JS_PROP_ENUMERABLE) < 0) rc = -1;
                snprintf(nbuf, sizeof(nbuf), "COMPRESSED_SRGB8_ALPHA8_ASTC_%s_KHR", blks[i]);
                if (!rc && JS_DefinePropertyValueStr(ctx, obj, nbuf,
                                                     JS_NewInt32(ctx, (int32_t)(0x93D0u + i)),
                                                     JS_PROP_ENUMERABLE) < 0) rc = -1;
            }
            if (!rc) rc = ext_add_method(ctx, obj, "getSupportedProfiles", 0, ext_astc_get_profiles, gl_val);
            break;
        }
        default:
            break;
    }

    if (rc < 0) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    return obj;
}

static JSValue js_gl_get_supported_extensions(JSContext *ctx, JSValueConst this_val,
                                              int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    bool is_webgl2 = false;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, &is_webgl2);
    if (!gl) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;

    X3dDeviceCaps caps;
    query_gl_device_caps(gl, &caps);

    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) return arr;
    uint32_t idx = 0u;
    for (int i = 0; i < (int)EXT_COUNT; ++i) {
        if (!ext_supported_for_context((ExtId)i, &caps, is_webgl2)) continue;
        JSValue s = JS_NewString(ctx, k_ext_specs[i].canonical);
        if (JS_IsException(s) || JS_DefinePropertyValueUint32(ctx, arr, idx++, s, JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, arr);
            return JS_EXCEPTION;
        }
    }
    return arr;
}

static JSValue js_gl_get_extension(JSContext *ctx, JSValueConst this_val,
                                   int argc, JSValueConst *argv)
{
    bool is_webgl2 = false;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, &is_webgl2);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "getExtension requires 1 argument");

    const char *name = JS_ToCString(ctx, argv[0]);
    if (!name) return JS_EXCEPTION;
    ExtId id = resolve_ext_id(name);
    JS_FreeCString(ctx, name);

    if (id == EXT_NONE) return JS_NULL;
    if (x3d_gl_is_context_lost(gl) && id != EXT_WEBGL_LOSE_CONTEXT) return JS_NULL;

    X3dDeviceCaps caps;
    query_gl_device_caps(gl, &caps);
    if (!ext_supported_for_context(id, &caps, is_webgl2)) return JS_NULL;

    JSValue cache = get_or_create_ext_cache(ctx, this_val, true);
    if (JS_IsException(cache)) return JS_EXCEPTION;

    const char *key = k_ext_specs[id].canonical;
    JSValue existing = JS_GetPropertyStr(ctx, cache, key);
    if (JS_IsException(existing)) {
        JS_FreeValue(ctx, cache);
        return JS_EXCEPTION;
    }
    if (JS_IsObject(existing)) {
        JS_FreeValue(ctx, cache);
        return existing;
    }
    JS_FreeValue(ctx, existing);

    JSValue ext_obj = build_extension_object(ctx, this_val, id);
    if (JS_IsException(ext_obj)) {
        JS_FreeValue(ctx, cache);
        return JS_EXCEPTION;
    }
    if (JS_DefinePropertyValueStr(ctx, cache, key, JS_DupValue(ctx, ext_obj), JS_PROP_C_W_E) < 0) {
        JS_FreeValue(ctx, ext_obj);
        JS_FreeValue(ctx, cache);
        return JS_EXCEPTION;
    }
    JS_FreeValue(ctx, cache);
    return ext_obj;
}

static const char *const k_webgl_context_event_js =
    "(function(){\n"
    "  if (typeof globalThis.WebGLContextEvent === 'function') return;\n"
    "  class WebGLContextEvent extends Event {\n"
    "    #statusMessage;\n"
    "    constructor(type, eventInit = {}) {\n"
    "      if (!arguments.length) throw new TypeError('WebGLContextEvent requires a type');\n"
    "      if (eventInit !== undefined && eventInit !== null && typeof eventInit !== 'object') {\n"
    "        throw new TypeError('Expected WebGLContextEventInit dictionary');\n"
    "      }\n"
    "      super(type, eventInit == null ? undefined : eventInit);\n"
    "      this.#statusMessage = (eventInit && eventInit.statusMessage !== undefined)\n"
    "        ? String(eventInit.statusMessage) : '';\n"
    "    }\n"
    "    get statusMessage() { return this.#statusMessage; }\n"
    "  }\n"
    "  Object.defineProperties(WebGLContextEvent.prototype, {\n"
    "    statusMessage: { enumerable: true },\n"
    "    [Symbol.toStringTag]: { value: 'WebGLContextEvent', configurable: true }\n"
    "  });\n"
    "  Object.defineProperty(globalThis, 'WebGLContextEvent', {\n"
    "    value: WebGLContextEvent, writable: true, configurable: true\n"
    "  });\n"
    "})();\n";

static const JSCFunctionListEntry webgl_ext_proto_funcs[] = {
    JS_CFUNC_DEF("getSupportedExtensions", 0, js_gl_get_supported_extensions),
    JS_CFUNC_DEF("getExtension", 1, js_gl_get_extension)
};

int script_webgl_install_extensions(AsterScript *s, JSValueConst gl1_proto, JSValueConst gl2_proto)
{
    if (!s || !s->context || !s->runtime) return -1;
    JSContext *ctx = s->context;

    static const JSClassDef tq_cls = {
        .class_name = "WebGL1TimerState",
        .finalizer  = wgl1_timer_finalizer,
        .gc_mark    = wgl1_timer_mark
    };
    if (!wgl1_timer_class_id) JS_NewClassID(&wgl1_timer_class_id);
    if (script_ensure_class(s->runtime, wgl1_timer_class_id, &tq_cls) < 0) return -1;

    JSValue ev_init = JS_Eval(ctx, k_webgl_context_event_js, strlen(k_webgl_context_event_js),
                              "<webgl_ext>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(ev_init)) return -1;
    JS_FreeValue(ctx, ev_init);

    int n_funcs = (int)(sizeof(webgl_ext_proto_funcs) / sizeof(webgl_ext_proto_funcs[0]));
    if (JS_IsObject(gl1_proto) && JS_SetPropertyFunctionList(ctx, gl1_proto, webgl_ext_proto_funcs, n_funcs) < 0) {
        return -1;
    }
    if (JS_IsObject(gl2_proto) && JS_SetPropertyFunctionList(ctx, gl2_proto, webgl_ext_proto_funcs, n_funcs) < 0) {
        return -1;
    }
    return 0;
}

#else
typedef int aster_webgl_ext_unused_t;
#endif /* ASTER_WEBGL_ENABLE */
