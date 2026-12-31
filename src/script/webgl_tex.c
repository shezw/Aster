/* Aster | WebGL 1.0 & 2.0 Texture, DOM Media Source & Pixel Transfer Bindings | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "web3d_internal.h"

#if ASTER_WEBGL_ENABLE

#include <limits.h>
#include <math.h>
#include <string.h>

/* Local OpenGL ES 2.0 / 3.0 & WebGL 1.0 / 2.0 symbolic constants */
#define WGL_TEXTURE_2D                       0x0DE1u
#define WGL_TEXTURE_3D                       0x806Fu
#define WGL_TEXTURE_CUBE_MAP                 0x8513u
#define WGL_TEXTURE_2D_ARRAY                 0x8C1Au
#define WGL_TEXTURE_BINDING_3D               0x806Au
#define WGL_TEXTURE_BINDING_2D_ARRAY         0x8C1Du

#define WGL_UNPACK_ROW_LENGTH                0x0CF2u
#define WGL_UNPACK_SKIP_ROWS                 0x0CF3u
#define WGL_UNPACK_SKIP_PIXELS               0x0CF4u
#define WGL_UNPACK_ALIGNMENT                 0x0CF5u
#define WGL_UNPACK_SKIP_IMAGES               0x806Du
#define WGL_UNPACK_IMAGE_HEIGHT              0x806Eu

#define WGL_TEXTURE_MIN_LOD                  0x813Au
#define WGL_TEXTURE_MAX_LOD                  0x813Bu
#define WGL_TEXTURE_IMMUTABLE_LEVELS         0x82DFu
#define WGL_TEXTURE_MAX_ANISOTROPY_EXT       0x84FEu
#define WGL_TEXTURE_IMMUTABLE_FORMAT         0x912Fu

#define WGL_PIXEL_PACK_BUFFER_BINDING        0x88EDu
#define WGL_PIXEL_UNPACK_BUFFER_BINDING      0x88EFu

#define WGL_BYTE                             0x1400u
#define WGL_UNSIGNED_BYTE                    0x1401u
#define WGL_SHORT                            0x1402u
#define WGL_UNSIGNED_SHORT                   0x1403u
#define WGL_INT                              0x1404u
#define WGL_UNSIGNED_INT                     0x1405u
#define WGL_FLOAT                            0x1406u
#define WGL_HALF_FLOAT                       0x140Bu
#define WGL_HALF_FLOAT_OES                   0x8D61u
#define WGL_UNSIGNED_SHORT_4_4_4_4           0x8033u
#define WGL_UNSIGNED_SHORT_5_5_5_1           0x8034u
#define WGL_UNSIGNED_SHORT_5_6_5             0x8363u
#define WGL_UNSIGNED_INT_2_10_10_10_REV      0x8368u
#define WGL_UNSIGNED_INT_24_8                0x84FAu
#define WGL_UNSIGNED_INT_10F_11F_11F_REV     0x8C3Bu
#define WGL_UNSIGNED_INT_5_9_9_9_REV         0x8C3Eu
#define WGL_FLOAT_32_UNSIGNED_INT_24_8_REV   0x8DADu

#define WGL_DEPTH_COMPONENT                  0x1902u
#define WGL_RED                              0x1903u
#define WGL_ALPHA                            0x1906u
#define WGL_RGB                              0x1907u
#define WGL_RGBA                             0x1908u
#define WGL_LUMINANCE                        0x1909u
#define WGL_LUMINANCE_ALPHA                  0x190Au
#define WGL_RG                               0x8227u
#define WGL_RG_INTEGER                       0x8228u
#define WGL_DEPTH_STENCIL                    0x84F9u
#define WGL_SRGB_EXT                         0x8C40u
#define WGL_SRGB8                            0x8C41u
#define WGL_SRGB_ALPHA_EXT                   0x8C42u
#define WGL_SRGB8_ALPHA8                     0x8C43u
#define WGL_RED_INTEGER                      0x8D94u
#define WGL_RGB_INTEGER                      0x8D98u
#define WGL_RGBA_INTEGER                     0x8D99u

/* Zero-mutation GL error recorders via public xuper3d GLES entry points */
static void gl_record_invalid_enum(X3dGlContext *gl)
{
    x3d_gl_active_texture(gl, 0u);
}

static void gl_record_invalid_value(X3dGlContext *gl)
{
    x3d_gl_line_width(gl, -1.0f);
}

static void gl_record_invalid_operation(X3dGlContext *gl)
{
    x3d_gl_bind_texture(gl, WGL_TEXTURE_2D, 0x7FFFFFFFu);
}

static bool gl_unpack_pbo_bound(X3dGlContext *gl, bool is_webgl2)
{
    if (!is_webgl2) return false;
    X3dGLint pbo = 0;
    x3d_gl_get_integerv(gl, WGL_PIXEL_UNPACK_BUFFER_BINDING, &pbo);
    return pbo != 0;
}

static bool gl_pack_pbo_bound(X3dGlContext *gl, bool is_webgl2)
{
    if (!is_webgl2) return false;
    X3dGLint pbo = 0;
    x3d_gl_get_integerv(gl, WGL_PIXEL_PACK_BUFFER_BINDING, &pbo);
    return pbo != 0;
}

static int wgl_get_typed_array_type(JSContext *ctx, JSValueConst val)
{
    if (!JS_IsObject(val)) return -1;
#if defined(ASTER_JS_ENGINE_XJS)
    (void)ctx;
    return JS_GetTypedArrayType(val);
#else
    size_t boff = 0u, blen = 0u, bpe = 0u;
    JSValue ab = JS_GetTypedArrayBuffer(ctx, val, &boff, &blen, &bpe);
    if (JS_IsException(ab)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return -1;
    }
    JS_FreeValue(ctx, ab);
    JSValue ctor = JS_GetPropertyStr(ctx, val, "constructor");
    JSValue cname = JS_IsObject(ctor) ? JS_GetPropertyStr(ctx, ctor, "name") : JS_UNDEFINED;
    JS_FreeValue(ctx, ctor);
    int res = -1;
    if (JS_IsString(cname)) {
        const char *s = JS_ToCString(ctx, cname);
        if (s) {
            if (strcmp(s, "Uint8Array") == 0) res = JS_TYPED_ARRAY_UINT8;
            else if (strcmp(s, "Uint8ClampedArray") == 0) res = JS_TYPED_ARRAY_UINT8C;
            else if (strcmp(s, "Int8Array") == 0) res = JS_TYPED_ARRAY_INT8;
            else if (strcmp(s, "Uint16Array") == 0) res = JS_TYPED_ARRAY_UINT16;
            else if (strcmp(s, "Int16Array") == 0) res = JS_TYPED_ARRAY_INT16;
            else if (strcmp(s, "Float16Array") == 0) res = JS_TYPED_ARRAY_FLOAT16;
            else if (strcmp(s, "Uint32Array") == 0) res = JS_TYPED_ARRAY_UINT32;
            else if (strcmp(s, "Int32Array") == 0) res = JS_TYPED_ARRAY_INT32;
            else if (strcmp(s, "Float32Array") == 0) res = JS_TYPED_ARRAY_FLOAT32;
            else if (strcmp(s, "Float64Array") == 0) res = JS_TYPED_ARRAY_FLOAT64;
            JS_FreeCString(ctx, s);
        }
    }
    if (JS_IsException(cname)) JS_FreeValue(ctx, JS_GetException(ctx));
    else JS_FreeValue(ctx, cname);
    return res;
#endif
}

static bool is_array_buffer_view(JSContext *ctx, JSValueConst val)
{
    if (!JS_IsObject(val)) return false;
    if (wgl_get_typed_array_type(ctx, val) >= 0) return true;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue ab = JS_GetPropertyStr(ctx, global, "ArrayBuffer");
    JS_FreeValue(ctx, global);
    if (JS_IsException(ab)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    JSValue is_view = JS_GetPropertyStr(ctx, ab, "isView");
    JSValue res = JS_IsFunction(ctx, is_view) ? JS_Call(ctx, is_view, ab, 1, &val) : JS_FALSE;
    bool ok = !JS_IsException(res) && JS_ToBool(ctx, res) > 0;
    if (JS_IsException(res)) JS_FreeValue(ctx, JS_GetException(ctx));
    else JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, is_view);
    JS_FreeValue(ctx, ab);
    return ok;
}

static bool ta_matches_gl_type(int ta_type, X3dGLenum gl_type)
{
    if (ta_type < 0) return true; /* DataView */
    switch (gl_type) {
        case WGL_UNSIGNED_BYTE:
            return ta_type == JS_TYPED_ARRAY_UINT8 || ta_type == JS_TYPED_ARRAY_UINT8C;
        case WGL_BYTE:
            return ta_type == JS_TYPED_ARRAY_INT8;
        case WGL_UNSIGNED_SHORT:
        case WGL_UNSIGNED_SHORT_5_6_5:
        case WGL_UNSIGNED_SHORT_4_4_4_4:
        case WGL_UNSIGNED_SHORT_5_5_5_1:
            return ta_type == JS_TYPED_ARRAY_UINT16;
        case WGL_SHORT:
            return ta_type == JS_TYPED_ARRAY_INT16;
        case WGL_HALF_FLOAT:
        case WGL_HALF_FLOAT_OES:
            return ta_type == JS_TYPED_ARRAY_UINT16 || ta_type == JS_TYPED_ARRAY_FLOAT16;
        case WGL_UNSIGNED_INT:
        case WGL_UNSIGNED_INT_2_10_10_10_REV:
        case WGL_UNSIGNED_INT_10F_11F_11F_REV:
        case WGL_UNSIGNED_INT_5_9_9_9_REV:
        case WGL_UNSIGNED_INT_24_8:
            return ta_type == JS_TYPED_ARRAY_UINT32;
        case WGL_INT:
            return ta_type == JS_TYPED_ARRAY_INT32;
        case WGL_FLOAT:
            return ta_type == JS_TYPED_ARRAY_FLOAT32;
        case WGL_FLOAT_32_UNSIGNED_INT_24_8_REV:
            return ta_type == JS_TYPED_ARRAY_UINT32 || ta_type == JS_TYPED_ARRAY_FLOAT32;
        default:
            return true; /* Let xuper3d emit GL_INVALID_ENUM for unknown GLenum type */
    }
}

static bool tex_check_ext_gating(JSContext *ctx, JSValueConst this_val, bool is_webgl2,
                                 X3dGLenum internalfmt, X3dGLenum format, X3dGLenum type,
                                 bool check_internal)
{
    if (is_webgl2) return true;
    if (type == WGL_FLOAT && !script_webgl_ext_enabled(ctx, this_val, "OES_texture_float")) {
        return false;
    }
    if (type == WGL_HALF_FLOAT_OES && !script_webgl_ext_enabled(ctx, this_val, "OES_texture_half_float")) {
        return false;
    }
    if ((format == WGL_SRGB_EXT || format == WGL_SRGB_ALPHA_EXT ||
         (check_internal && (internalfmt == WGL_SRGB_EXT || internalfmt == WGL_SRGB_ALPHA_EXT ||
                             internalfmt == WGL_SRGB8_ALPHA8))) &&
        !script_webgl_ext_enabled(ctx, this_val, "EXT_sRGB")) {
        return false;
    }
    if ((format == WGL_DEPTH_COMPONENT || format == WGL_DEPTH_STENCIL || type == WGL_UNSIGNED_INT_24_8 ||
         (check_internal && (internalfmt == WGL_DEPTH_COMPONENT || internalfmt == WGL_DEPTH_STENCIL))) &&
        !script_webgl_ext_enabled(ctx, this_val, "WEBGL_depth_texture")) {
        return false;
    }
    return true;
}

static bool compressed_fmt_ext_enabled(JSContext *ctx, JSValueConst this_val, X3dGLenum fmt)
{
    if (fmt >= 0x83F0u && fmt <= 0x83F3u) {
        return script_webgl_ext_enabled(ctx, this_val, "WEBGL_compressed_texture_s3tc");
    }
    if (fmt >= 0x8C4Cu && fmt <= 0x8C4Fu) {
        return script_webgl_ext_enabled(ctx, this_val, "WEBGL_compressed_texture_s3tc_srgb");
    }
    if (fmt >= 0x8E8Cu && fmt <= 0x8E8Fu) {
        return script_webgl_ext_enabled(ctx, this_val, "EXT_texture_compression_bptc");
    }
    if (fmt >= 0x9270u && fmt <= 0x9279u) {
        return script_webgl_ext_enabled(ctx, this_val, "WEBGL_compressed_texture_etc");
    }
    if ((fmt >= 0x93B0u && fmt <= 0x93BDu) || (fmt >= 0x93D0u && fmt <= 0x93DDu)) {
        return script_webgl_ext_enabled(ctx, this_val, "WEBGL_compressed_texture_astc");
    }
    return false;
}

static uint32_t gl_upload_format_comps(X3dGLenum format)
{
    switch (format) {
        case WGL_ALPHA: case WGL_LUMINANCE: case WGL_RED: case WGL_RED_INTEGER:
            return 1u;
        case WGL_LUMINANCE_ALPHA: case WGL_RG: case WGL_RG_INTEGER:
            return 2u;
        case WGL_RGB: case WGL_SRGB_EXT: case WGL_RGB_INTEGER:
            return 3u;
        case WGL_RGBA: case WGL_SRGB_ALPHA_EXT: case WGL_RGBA_INTEGER:
            return 4u;
        default:
            return 0u;
    }
}

static uint32_t gl_upload_pixel_bytes(X3dGLenum format, X3dGLenum type)
{
    uint32_t c = gl_upload_format_comps(format);
    if (c == 0u) return 0u;
    switch (type) {
        case WGL_UNSIGNED_BYTE: case WGL_BYTE: return c;
        case WGL_UNSIGNED_SHORT: case WGL_SHORT:
        case WGL_HALF_FLOAT: case WGL_HALF_FLOAT_OES: return c * 2u;
        case WGL_UNSIGNED_INT: case WGL_INT: case WGL_FLOAT: return c * 4u;
        case WGL_UNSIGNED_SHORT_5_6_5: return (format == WGL_RGB) ? 2u : 0u;
        case WGL_UNSIGNED_SHORT_4_4_4_4:
        case WGL_UNSIGNED_SHORT_5_5_5_1: return (format == WGL_RGBA) ? 2u : 0u;
        case WGL_UNSIGNED_INT_2_10_10_10_REV:
            return (format == WGL_RGBA || format == WGL_RGBA_INTEGER) ? 4u : 0u;
        case WGL_UNSIGNED_INT_10F_11F_11F_REV:
        case WGL_UNSIGNED_INT_5_9_9_9_REV: return (format == WGL_RGB) ? 4u : 0u;
        default: return 0u;
    }
}

static uint32_t f32_to_uf11_tex(float f)
{
    if (!(f > 0.0f)) return 0u;
    uint16_t h = x3d_f32_to_f16(f);
    if (h & 0x8000u) return 0u;
    return (((uint32_t)(h >> 10u) & 0x1Fu) << 6u) | (((uint32_t)h >> 4u) & 0x3Fu);
}

static uint32_t f32_to_uf10_tex(float f)
{
    if (!(f > 0.0f)) return 0u;
    uint16_t h = x3d_f32_to_f16(f);
    if (h & 0x8000u) return 0u;
    return (((uint32_t)(h >> 10u) & 0x1Fu) << 5u) | (((uint32_t)h >> 5u) & 0x1Fu);
}

static void encode_one_dom_rgba8_pixel(const uint8_t s[4], X3dGLenum format, X3dGLenum type, uint8_t *dst)
{
    if (type == WGL_UNSIGNED_SHORT_5_6_5) {
        uint16_t r5 = (uint16_t)((s[0] * 31u + 127u) / 255u);
        uint16_t g6 = (uint16_t)((s[1] * 63u + 127u) / 255u);
        uint16_t b5 = (uint16_t)((s[2] * 31u + 127u) / 255u);
        uint16_t v = (uint16_t)((r5 << 11u) | (g6 << 5u) | b5);
        memcpy(dst, &v, 2u);
        return;
    }
    if (type == WGL_UNSIGNED_SHORT_4_4_4_4) {
        uint16_t r4 = (uint16_t)((s[0] * 15u + 127u) / 255u);
        uint16_t g4 = (uint16_t)((s[1] * 15u + 127u) / 255u);
        uint16_t b4 = (uint16_t)((s[2] * 15u + 127u) / 255u);
        uint16_t a4 = (uint16_t)((s[3] * 15u + 127u) / 255u);
        uint16_t v = (uint16_t)((r4 << 12u) | (g4 << 8u) | (b4 << 4u) | a4);
        memcpy(dst, &v, 2u);
        return;
    }
    if (type == WGL_UNSIGNED_SHORT_5_5_5_1) {
        uint16_t r5 = (uint16_t)((s[0] * 31u + 127u) / 255u);
        uint16_t g5 = (uint16_t)((s[1] * 31u + 127u) / 255u);
        uint16_t b5 = (uint16_t)((s[2] * 31u + 127u) / 255u);
        uint16_t a1 = (s[3] >= 128u) ? 1u : 0u;
        uint16_t v = (uint16_t)((r5 << 11u) | (g5 << 6u) | (b5 << 1u) | a1);
        memcpy(dst, &v, 2u);
        return;
    }
    if (type == WGL_UNSIGNED_INT_2_10_10_10_REV) {
        uint32_t v;
        if (format == WGL_RGBA_INTEGER) {
            v = ((uint32_t)s[0] & 0x3FFu) | (((uint32_t)s[1] & 0x3FFu) << 10u) |
                (((uint32_t)s[2] & 0x3FFu) << 20u) | (((uint32_t)(s[3] & 0x3u)) << 30u);
        } else {
            uint32_t r = (s[0] * 1023u + 127u) / 255u;
            uint32_t g = (s[1] * 1023u + 127u) / 255u;
            uint32_t b = (s[2] * 1023u + 127u) / 255u;
            uint32_t a = (s[3] * 3u + 127u) / 255u;
            v = r | (g << 10u) | (b << 20u) | (a << 30u);
        }
        memcpy(dst, &v, 4u);
        return;
    }
    if (type == WGL_UNSIGNED_INT_10F_11F_11F_REV) {
        uint32_t v = f32_to_uf11_tex((float)s[0] / 255.0f) |
                     (f32_to_uf11_tex((float)s[1] / 255.0f) << 11u) |
                     (f32_to_uf10_tex((float)s[2] / 255.0f) << 22u);
        memcpy(dst, &v, 4u);
        return;
    }
    if (type == WGL_UNSIGNED_INT_5_9_9_9_REV) {
        /* 2^0 exponent (biased exp = 15 + 9? No: scale = 2^(exp - 15 - 9); choose exp=15 -> scale=1/512) */
        uint32_t r9 = ((uint32_t)s[0] * 511u + 127u) / 255u;
        uint32_t g9 = ((uint32_t)s[1] * 511u + 127u) / 255u;
        uint32_t b9 = ((uint32_t)s[2] * 511u + 127u) / 255u;
        uint32_t v = r9 | (g9 << 9u) | (b9 << 18u) | (15u << 27u);
        memcpy(dst, &v, 4u);
        return;
    }

    uint8_t ch[4] = { s[0], s[1], s[2], s[3] };
    if (format == WGL_ALPHA) ch[0] = s[3];
    else if (format == WGL_LUMINANCE_ALPHA) { ch[0] = s[0]; ch[1] = s[3]; }

    uint32_t comps = gl_upload_format_comps(format);
    bool is_int_fmt = (format == WGL_RED_INTEGER || format == WGL_RG_INTEGER ||
                       format == WGL_RGB_INTEGER || format == WGL_RGBA_INTEGER);
    for (uint32_t c = 0u; c < comps; ++c) {
        float fn = (float)ch[c] / 255.0f;
        switch (type) {
            case WGL_UNSIGNED_BYTE:
                dst[c] = ch[c];
                break;
            case WGL_BYTE:
                dst[c] = is_int_fmt ? (uint8_t)(int8_t)(ch[c] > 127u ? 127 : (int)ch[c])
                                    : (uint8_t)(int8_t)((ch[c] * 127u + 127u) / 255u);
                break;
            case WGL_UNSIGNED_SHORT: {
                uint16_t uv = is_int_fmt ? (uint16_t)ch[c] : (uint16_t)((uint32_t)ch[c] * 257u);
                memcpy(dst + c * 2u, &uv, 2u);
                break;
            }
            case WGL_SHORT: {
                int16_t sv = is_int_fmt ? (int16_t)ch[c]
                                        : (int16_t)(((uint32_t)ch[c] * 32767u + 127u) / 255u);
                memcpy(dst + c * 2u, &sv, 2u);
                break;
            }
            case WGL_UNSIGNED_INT: {
                uint32_t uv = is_int_fmt ? (uint32_t)ch[c] : ((uint32_t)ch[c] * 0x01010101u);
                memcpy(dst + c * 4u, &uv, 4u);
                break;
            }
            case WGL_INT: {
                int32_t iv = is_int_fmt ? (int32_t)ch[c]
                                        : (int32_t)(((uint64_t)ch[c] * 2147483647ULL + 127ULL) / 255ULL);
                memcpy(dst + c * 4u, &iv, 4u);
                break;
            }
            case WGL_HALF_FLOAT:
            case WGL_HALF_FLOAT_OES: {
                uint16_t hv = x3d_f32_to_f16(fn);
                memcpy(dst + c * 2u, &hv, 2u);
                break;
            }
            case WGL_FLOAT:
                memcpy(dst + c * 4u, &fn, 4u);
                break;
            default:
                break;
        }
    }
}

typedef struct {
    bool     is_webgl2;
    X3dGLint align;
    X3dGLint row_length;
    X3dGLint img_height;
    X3dGLint skip_pixels;
    X3dGLint skip_rows;
    X3dGLint skip_images;
} SavedDomUnpackState;

static void begin_dom_tight_unpack(X3dGlContext *gl, bool is_webgl2, SavedDomUnpackState *st)
{
    memset(st, 0, sizeof(*st));
    st->is_webgl2 = is_webgl2;
    x3d_gl_get_integerv(gl, WGL_UNPACK_ALIGNMENT, &st->align);
    if (st->align <= 0) st->align = 4;
    if (st->align != 1) x3d_gl_pixel_storei(gl, WGL_UNPACK_ALIGNMENT, 1);
    if (is_webgl2) {
        x3d_gl_get_integerv(gl, WGL_UNPACK_ROW_LENGTH, &st->row_length);
        x3d_gl_get_integerv(gl, WGL_UNPACK_IMAGE_HEIGHT, &st->img_height);
        x3d_gl_get_integerv(gl, WGL_UNPACK_SKIP_PIXELS, &st->skip_pixels);
        x3d_gl_get_integerv(gl, WGL_UNPACK_SKIP_ROWS, &st->skip_rows);
        x3d_gl_get_integerv(gl, WGL_UNPACK_SKIP_IMAGES, &st->skip_images);
        if (st->row_length != 0)  x3d_gl_pixel_storei(gl, WGL_UNPACK_ROW_LENGTH, 0);
        if (st->img_height != 0)  x3d_gl_pixel_storei(gl, WGL_UNPACK_IMAGE_HEIGHT, 0);
        if (st->skip_pixels != 0) x3d_gl_pixel_storei(gl, WGL_UNPACK_SKIP_PIXELS, 0);
        if (st->skip_rows != 0)   x3d_gl_pixel_storei(gl, WGL_UNPACK_SKIP_ROWS, 0);
        if (st->skip_images != 0) x3d_gl_pixel_storei(gl, WGL_UNPACK_SKIP_IMAGES, 0);
    }
}

static void end_dom_tight_unpack(X3dGlContext *gl, const SavedDomUnpackState *st)
{
    if (st->align != 1) x3d_gl_pixel_storei(gl, WGL_UNPACK_ALIGNMENT, st->align);
    if (st->is_webgl2) {
        if (st->row_length != 0)  x3d_gl_pixel_storei(gl, WGL_UNPACK_ROW_LENGTH, st->row_length);
        if (st->img_height != 0)  x3d_gl_pixel_storei(gl, WGL_UNPACK_IMAGE_HEIGHT, st->img_height);
        if (st->skip_pixels != 0) x3d_gl_pixel_storei(gl, WGL_UNPACK_SKIP_PIXELS, st->skip_pixels);
        if (st->skip_rows != 0)   x3d_gl_pixel_storei(gl, WGL_UNPACK_SKIP_ROWS, st->skip_rows);
        if (st->skip_images != 0) x3d_gl_pixel_storei(gl, WGL_UNPACK_SKIP_IMAGES, st->skip_images);
    }
}

/* Pack straight top-left RGBA8 DOM image into tightly-packed (dst_w x dst_h x dst_d) upload bytes.
 * Borrows src_rgba directly when zero-copy RGBA8 applies; otherwise allocates *out_owned via aster_allocate. */
static bool prepare_dom_upload_bytes(Aster *owner, const uint8_t *src_rgba, uint32_t src_w, uint32_t src_h,
                                     uint32_t dst_w, uint32_t dst_h, uint32_t dst_d,
                                     bool use_subrect, const SavedDomUnpackState *up,
                                     X3dGLenum format, X3dGLenum type,
                                     const uint8_t **out_ptr, size_t *out_bytes, uint8_t **out_owned)
{
    *out_ptr = NULL;
    *out_bytes = 0u;
    *out_owned = NULL;
    if (dst_w == 0u || dst_h == 0u || dst_d == 0u) return true;

    uint32_t bpp = gl_upload_pixel_bytes(format, type);
    if (bpp == 0u) return true; /* Let xuper3d emit the exact format/type GL error */

    uint32_t skip_x = (use_subrect && up->skip_pixels > 0) ? (uint32_t)up->skip_pixels : 0u;
    uint32_t skip_y = (use_subrect && up->skip_rows > 0) ? (uint32_t)up->skip_rows : 0u;
    uint32_t skip_z = (use_subrect && up->skip_images > 0) ? (uint32_t)up->skip_images : 0u;
    uint32_t tile_h = (use_subrect && up->img_height > 0) ? (uint32_t)up->img_height : dst_h;

    if ((format == WGL_RGBA || format == WGL_SRGB_ALPHA_EXT) && type == WGL_UNSIGNED_BYTE &&
        dst_d == 1u && dst_w == src_w && dst_h == src_h && skip_x == 0u && skip_y == 0u && skip_z == 0u) {
        *out_ptr = src_rgba;
        *out_bytes = (size_t)src_w * (size_t)src_h * 4u;
        return true;
    }

    if ((uint64_t)dst_w * (uint64_t)dst_h > SIZE_MAX / ((uint64_t)dst_d * (uint64_t)bpp)) return false;
    size_t total = (size_t)dst_w * (size_t)dst_h * (size_t)dst_d * (size_t)bpp;
    uint8_t *buf = (uint8_t *)aster_allocate(owner, total);
    if (!buf) return false;

    static const uint8_t zero_px[4] = { 0u, 0u, 0u, 0u };
    for (uint32_t z = 0u; z < dst_d; ++z) {
        uint32_t base_y = (skip_z + z) * tile_h + skip_y;
        for (uint32_t y = 0u; y < dst_h; ++y) {
            uint32_t sy = base_y + y;
            uint8_t *dst_row = buf + (((size_t)z * dst_h + y) * dst_w) * bpp;
            for (uint32_t x = 0u; x < dst_w; ++x) {
                uint32_t sx = skip_x + x;
                const uint8_t *sp = (sx < src_w && sy < src_h)
                                        ? (src_rgba + ((size_t)sy * src_w + sx) * 4u)
                                        : zero_px;
                encode_one_dom_rgba8_pixel(sp, format, type, dst_row + (size_t)x * bpp);
            }
        }
    }

    *out_ptr = buf;
    *out_bytes = total;
    *out_owned = buf;
    return true;
}
/* ==========================================================================
 * Core WebGL 1.0 & 2.0 Texture, PixelStore & ReadPixels Methods
 * ========================================================================== */

static JSValue js_gl_active_texture(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "activeTexture requires 1 argument");
    uint32_t tex = 0u;
    if (JS_ToUint32(ctx, &tex, argv[0]) < 0) return JS_EXCEPTION;
    x3d_gl_active_texture(gl, tex);
    return JS_UNDEFINED;
}

static JSValue js_gl_bind_texture(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "bindTexture requires 2 arguments");
    uint32_t target = 0u;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    if (JS_IsNull(argv[1]) || JS_IsUndefined(argv[1])) {
        x3d_gl_bind_texture(gl, target, 0u);
        return JS_UNDEFINED;
    }
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_tex(ctx, this_val, argv[1], &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!valid) {
        x3d_gl_bind_texture(gl, target, 0x7FFFFFFFu);
        return JS_UNDEFINED;
    }
    x3d_gl_bind_texture(gl, target, id);
    return JS_UNDEFINED;
}

static JSValue js_gl_create_texture(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_texture(gl);
    return id ? script_webgl_wrap_tex(ctx, this_val, id) : JS_NULL;
}

static JSValue js_gl_delete_texture(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "deleteTexture requires 1 argument");
    if (JS_IsNull(argv[0]) || JS_IsUndefined(argv[0])) return JS_UNDEFINED;
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_tex(ctx, this_val, argv[0], &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (valid && id != 0u) x3d_gl_delete_texture(gl, id);
    return JS_UNDEFINED;
}

static JSValue js_gl_is_texture(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "isTexture requires 1 argument");
    if (JS_IsNull(argv[0]) || JS_IsUndefined(argv[0]) || x3d_gl_is_context_lost(gl)) return JS_FALSE;
    bool valid = false;
    X3dGLuint id = script_webgl_unwrap_tex(ctx, this_val, argv[0], &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!valid || id == 0u) return JS_FALSE;
    return JS_NewBool(ctx, x3d_gl_is_texture(gl, id));
}

static JSValue js_gl_tex_parameteri(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "texParameteri requires 3 arguments");
    uint32_t target = 0u, pname = 0u;
    int32_t param = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToUint32(ctx, &pname, argv[1]) < 0 ||
        JS_ToInt32(ctx, &param, argv[2]) < 0) {
        return JS_EXCEPTION;
    }
    if (pname == WGL_TEXTURE_MAX_ANISOTROPY_EXT &&
        !script_webgl_ext_enabled(ctx, this_val, "EXT_texture_filter_anisotropic")) {
        pname = 0xFFFFFFFFu;
    }
    x3d_gl_tex_parameteri(gl, target, pname, param);
    return JS_UNDEFINED;
}

static JSValue js_gl_tex_parameterf(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "texParameterf requires 3 arguments");
    uint32_t target = 0u, pname = 0u;
    double param = 0.0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToUint32(ctx, &pname, argv[1]) < 0 ||
        JS_ToFloat64(ctx, &param, argv[2]) < 0) {
        return JS_EXCEPTION;
    }
    if (pname == WGL_TEXTURE_MAX_ANISOTROPY_EXT &&
        !script_webgl_ext_enabled(ctx, this_val, "EXT_texture_filter_anisotropic")) {
        pname = 0xFFFFFFFFu;
    }
    x3d_gl_tex_parameterf(gl, target, pname, (float)param);
    return JS_UNDEFINED;
}

static JSValue js_gl_get_tex_parameter(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "getTexParameter requires 2 arguments");
    uint32_t target = 0u, pname = 0u;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToUint32(ctx, &pname, argv[1]) < 0) {
        return JS_EXCEPTION;
    }
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (pname == WGL_TEXTURE_MAX_ANISOTROPY_EXT &&
        !script_webgl_ext_enabled(ctx, this_val, "EXT_texture_filter_anisotropic")) {
        pname = 0xFFFFFFFFu;
    }
    if (pname == WGL_TEXTURE_MAX_ANISOTROPY_EXT ||
        pname == WGL_TEXTURE_MIN_LOD ||
        pname == WGL_TEXTURE_MAX_LOD) {
        const uint32_t sentinel_bits = 0x7FC0DEADu;
        float fv = 0.0f;
        memcpy(&fv, &sentinel_bits, 4u);
        x3d_gl_get_tex_parameterfv(gl, target, pname, &fv);
        uint32_t after_bits = 0u;
        memcpy(&after_bits, &fv, 4u);
        if (after_bits == sentinel_bits) return JS_NULL;
        return JS_NewFloat64(ctx, (double)fv);
    }
    X3dGLint iv = INT32_MIN;
    x3d_gl_get_tex_parameteriv(gl, target, pname, &iv);
    if (iv == INT32_MIN) return JS_NULL;
    if (pname == WGL_TEXTURE_IMMUTABLE_FORMAT) return JS_NewBool(ctx, iv != 0);
    if (pname == WGL_TEXTURE_IMMUTABLE_LEVELS) return JS_NewUint32(ctx, (uint32_t)iv);
    return JS_NewInt32(ctx, iv);
}

static JSValue js_gl_generate_mipmap(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "generateMipmap requires 1 argument");
    uint32_t target = 0u;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    x3d_gl_generate_mipmap(gl, target);
    return JS_UNDEFINED;
}

static JSValue js_gl_copy_tex_image_2d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    bool is_webgl2 = false;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, &is_webgl2);
    if (!gl) return JS_EXCEPTION;
    if (argc < 8) return JS_ThrowTypeError(ctx, "copyTexImage2D requires 8 arguments");
    uint32_t target = 0u, internalfmt = 0u;
    int32_t level = 0, x = 0, y = 0, width = 0, height = 0, border = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToUint32(ctx, &internalfmt, argv[2]) < 0 ||
        JS_ToInt32(ctx, &x, argv[3]) < 0 ||
        JS_ToInt32(ctx, &y, argv[4]) < 0 ||
        JS_ToInt32(ctx, &width, argv[5]) < 0 ||
        JS_ToInt32(ctx, &height, argv[6]) < 0 ||
        JS_ToInt32(ctx, &border, argv[7]) < 0) {
        return JS_EXCEPTION;
    }
    if (!is_webgl2 && (internalfmt == WGL_SRGB_EXT || internalfmt == WGL_SRGB_ALPHA_EXT) &&
        !script_webgl_ext_enabled(ctx, this_val, "EXT_sRGB")) {
        internalfmt = 0xFFFFFFFFu;
    }
    x3d_gl_copy_tex_image_2d(gl, target, level, internalfmt, x, y, width, height, border);
    return JS_UNDEFINED;
}

static JSValue js_gl_copy_tex_sub_image_2d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 8) return JS_ThrowTypeError(ctx, "copyTexSubImage2D requires 8 arguments");
    uint32_t target = 0u;
    int32_t level = 0, xoff = 0, yoff = 0, x = 0, y = 0, width = 0, height = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToInt32(ctx, &xoff, argv[2]) < 0 ||
        JS_ToInt32(ctx, &yoff, argv[3]) < 0 ||
        JS_ToInt32(ctx, &x, argv[4]) < 0 ||
        JS_ToInt32(ctx, &y, argv[5]) < 0 ||
        JS_ToInt32(ctx, &width, argv[6]) < 0 ||
        JS_ToInt32(ctx, &height, argv[7]) < 0) {
        return JS_EXCEPTION;
    }
    x3d_gl_copy_tex_sub_image_2d(gl, target, level, xoff, yoff, x, y, width, height);
    return JS_UNDEFINED;
}

static JSValue js_gl_pixel_storei(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "pixelStorei requires 2 arguments");
    uint32_t pname = 0u;
    if (JS_ToUint32(ctx, &pname, argv[0]) < 0) return JS_EXCEPTION;
    int32_t param = 0;
    if (JS_IsBool(argv[1])) {
        param = JS_VALUE_GET_BOOL(argv[1]) ? 1 : 0;
    } else if (JS_ToInt32(ctx, &param, argv[1]) < 0) {
        return JS_EXCEPTION;
    }
    x3d_gl_pixel_storei(gl, pname, param);
    return JS_UNDEFINED;
}

static JSValue js_gl_read_pixels(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    bool is_webgl2 = false;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, &is_webgl2);
    if (!gl) return JS_EXCEPTION;
    if (argc < 7) return JS_ThrowTypeError(ctx, "readPixels requires at least 7 arguments");

    int32_t x = 0, y = 0, width = 0, height = 0;
    uint32_t format = 0u, type = 0u;
    if (JS_ToInt32(ctx, &x, argv[0]) < 0 ||
        JS_ToInt32(ctx, &y, argv[1]) < 0 ||
        JS_ToInt32(ctx, &width, argv[2]) < 0 ||
        JS_ToInt32(ctx, &height, argv[3]) < 0 ||
        JS_ToUint32(ctx, &format, argv[4]) < 0 ||
        JS_ToUint32(ctx, &type, argv[5]) < 0) {
        return JS_EXCEPTION;
    }

    /* WebGL 2.0 PIXEL_PACK_BUFFER offset overload: readPixels(x, y, w, h, format, type, offset) */
    if (JS_IsNumber(argv[6])) {
        if (!is_webgl2 || argc > 7) return JS_ThrowTypeError(ctx, "Invalid readPixels arguments");
        int64_t offset = 0;
        if (JS_ToInt64(ctx, &offset, argv[6]) < 0) return JS_EXCEPTION;
        if (offset < 0) {
            gl_record_invalid_value(gl);
            return JS_UNDEFINED;
        }
        if (!gl_pack_pbo_bound(gl, is_webgl2)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        x3d_gl_read_pixels(gl, x, y, width, height, format, type, (void *)(uintptr_t)offset, 0u);
        return JS_UNDEFINED;
    }

    bool has_offset = (is_webgl2 && argc >= 8 && !JS_IsUndefined(argv[7]));
    uint32_t dst_offset = 0u;
    if (has_offset && JS_ToUint32(ctx, &dst_offset, argv[7]) < 0) return JS_EXCEPTION;

    if (JS_IsNull(argv[6]) || JS_IsUndefined(argv[6])) {
        if (gl_pack_pbo_bound(gl, is_webgl2)) gl_record_invalid_operation(gl);
        else gl_record_invalid_value(gl);
        return JS_UNDEFINED;
    }
    if (!is_array_buffer_view(ctx, argv[6])) {
        return JS_ThrowTypeError(ctx, "readPixels expected an ArrayBufferView");
    }
    if (gl_pack_pbo_bound(gl, is_webgl2)) {
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    if (!ta_matches_gl_type(wgl_get_typed_array_type(ctx, argv[6]), type)) {
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }

    uint8_t *dst_ptr = NULL;
    size_t dst_cap = 0u;
    if (!script_webgl_buffer_mut_slice(ctx, argv[6], dst_offset, 0u, has_offset, false, &dst_ptr, &dst_cap)) {
        if (JS_HasException(ctx)) return JS_EXCEPTION;
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    x3d_gl_read_pixels(gl, x, y, width, height, format, type, dst_ptr, dst_cap);
    return JS_UNDEFINED;
}

static JSValue js_gl_compressed_tex_image_2d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    bool is_webgl2 = false;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, &is_webgl2);
    if (!gl) return JS_EXCEPTION;
    if (argc < 7) return JS_ThrowTypeError(ctx, "compressedTexImage2D requires at least 7 arguments");

    uint32_t target = 0u, internalfmt = 0u;
    int32_t level = 0, width = 0, height = 0, border = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToUint32(ctx, &internalfmt, argv[2]) < 0 ||
        JS_ToInt32(ctx, &width, argv[3]) < 0 ||
        JS_ToInt32(ctx, &height, argv[4]) < 0 ||
        JS_ToInt32(ctx, &border, argv[5]) < 0) {
        return JS_EXCEPTION;
    }
    X3dGLenum eff_fmt = compressed_fmt_ext_enabled(ctx, this_val, internalfmt) ? internalfmt : 0xFFFFFFFFu;

    /* WebGL 2.0 PBO overload: (target, level, internalformat, width, height, border, imageSize, offset) */
    if (argc >= 8 && JS_IsNumber(argv[6])) {
        if (!is_webgl2) return JS_ThrowTypeError(ctx, "PBO compressedTexImage2D requires WebGL2");
        int32_t image_size = 0;
        int64_t offset = 0;
        if (JS_ToInt32(ctx, &image_size, argv[6]) < 0 || JS_ToInt64(ctx, &offset, argv[7]) < 0) {
            return JS_EXCEPTION;
        }
        if (image_size < 0 || offset < 0) {
            gl_record_invalid_value(gl);
            return JS_UNDEFINED;
        }
        if (!gl_unpack_pbo_bound(gl, is_webgl2)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        x3d_gl_compressed_tex_image_2d(gl, target, level, eff_fmt, width, height, border,
                                       image_size, (const void *)(uintptr_t)offset);
        return JS_UNDEFINED;
    }

    if (!is_array_buffer_view(ctx, argv[6])) {
        return JS_ThrowTypeError(ctx, "compressedTexImage2D expected an ArrayBufferView");
    }
    bool has_off = (is_webgl2 && argc >= 8 && !JS_IsUndefined(argv[7]));
    bool has_len = (is_webgl2 && argc >= 9 && !JS_IsUndefined(argv[8]));
    uint32_t src_off = 0u, src_len = 0u;
    if (has_off && JS_ToUint32(ctx, &src_off, argv[7]) < 0) return JS_EXCEPTION;
    if (has_len && JS_ToUint32(ctx, &src_len, argv[8]) < 0) return JS_EXCEPTION;
    if (src_len == 0u) has_len = false;

    if (gl_unpack_pbo_bound(gl, is_webgl2)) {
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    const uint8_t *ptr = NULL;
    size_t byte_len = 0u;
    if (!script_webgl_buffer_slice(ctx, argv[6], src_off, src_len, has_off, has_len, &ptr, &byte_len)) {
        if (JS_HasException(ctx)) return JS_EXCEPTION;
        gl_record_invalid_value(gl);
        return JS_UNDEFINED;
    }
    x3d_gl_compressed_tex_image_2d(gl, target, level, eff_fmt, width, height, border,
                                   (X3dGLsizei)byte_len, ptr);
    return JS_UNDEFINED;
}

static JSValue js_gl_compressed_tex_sub_image_2d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    bool is_webgl2 = false;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, &is_webgl2);
    if (!gl) return JS_EXCEPTION;
    if (argc < 8) return JS_ThrowTypeError(ctx, "compressedTexSubImage2D requires at least 8 arguments");

    uint32_t target = 0u, format = 0u;
    int32_t level = 0, xoff = 0, yoff = 0, width = 0, height = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToInt32(ctx, &xoff, argv[2]) < 0 ||
        JS_ToInt32(ctx, &yoff, argv[3]) < 0 ||
        JS_ToInt32(ctx, &width, argv[4]) < 0 ||
        JS_ToInt32(ctx, &height, argv[5]) < 0 ||
        JS_ToUint32(ctx, &format, argv[6]) < 0) {
        return JS_EXCEPTION;
    }
    X3dGLenum eff_fmt = compressed_fmt_ext_enabled(ctx, this_val, format) ? format : 0xFFFFFFFFu;

    if (argc >= 9 && JS_IsNumber(argv[7])) {
        if (!is_webgl2) return JS_ThrowTypeError(ctx, "PBO compressedTexSubImage2D requires WebGL2");
        int32_t image_size = 0;
        int64_t offset = 0;
        if (JS_ToInt32(ctx, &image_size, argv[7]) < 0 || JS_ToInt64(ctx, &offset, argv[8]) < 0) {
            return JS_EXCEPTION;
        }
        if (image_size < 0 || offset < 0) {
            gl_record_invalid_value(gl);
            return JS_UNDEFINED;
        }
        if (!gl_unpack_pbo_bound(gl, is_webgl2)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        x3d_gl_compressed_tex_sub_image_2d(gl, target, level, xoff, yoff, width, height, eff_fmt,
                                           image_size, (const void *)(uintptr_t)offset);
        return JS_UNDEFINED;
    }

    if (!is_array_buffer_view(ctx, argv[7])) {
        return JS_ThrowTypeError(ctx, "compressedTexSubImage2D expected an ArrayBufferView");
    }
    bool has_off = (is_webgl2 && argc >= 9 && !JS_IsUndefined(argv[8]));
    bool has_len = (is_webgl2 && argc >= 10 && !JS_IsUndefined(argv[9]));
    uint32_t src_off = 0u, src_len = 0u;
    if (has_off && JS_ToUint32(ctx, &src_off, argv[8]) < 0) return JS_EXCEPTION;
    if (has_len && JS_ToUint32(ctx, &src_len, argv[9]) < 0) return JS_EXCEPTION;
    if (src_len == 0u) has_len = false;

    if (gl_unpack_pbo_bound(gl, is_webgl2)) {
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    const uint8_t *ptr = NULL;
    size_t byte_len = 0u;
    if (!script_webgl_buffer_slice(ctx, argv[7], src_off, src_len, has_off, has_len, &ptr, &byte_len)) {
        if (JS_HasException(ctx)) return JS_EXCEPTION;
        gl_record_invalid_value(gl);
        return JS_UNDEFINED;
    }
    x3d_gl_compressed_tex_sub_image_2d(gl, target, level, xoff, yoff, width, height, eff_fmt,
                                       (X3dGLsizei)byte_len, ptr);
    return JS_UNDEFINED;
}
/* ==========================================================================
 * WebGL 1.0 & 2.0 texImage2D / texSubImage2D & WebGL 2.0 3D Texture Methods
 * ========================================================================== */

static JSValue upload_dom_source_2d(JSContext *ctx, JSValueConst this_val, X3dGlContext *gl,
                                    bool is_webgl2, bool is_subimage,
                                    X3dGLenum target, X3dGLint level, X3dGLint internalfmt,
                                    X3dGLint xoff, X3dGLint yoff,
                                    X3dGLsizei explicit_w, X3dGLsizei explicit_h, X3dGLint border,
                                    X3dGLenum format, X3dGLenum type,
                                    JSValueConst js_source, bool use_explicit_dims)
{
    AsterScript *s = script_context(ctx);
    if (!s) return JS_ThrowTypeError(ctx, "Context detached");
    if (JS_IsNull(js_source) || JS_IsUndefined(js_source)) {
        return JS_ThrowTypeError(ctx, "TexImageSource cannot be null");
    }

    uint8_t *rgba = NULL;
    uint32_t src_w = 0u, src_h = 0u;
    AsterStatus st = script_extract_image_source_rgba8(ctx, js_source, &rgba, &src_w, &src_h);
    if (st != ASTER_OK) {
        return JS_HasException(ctx) ? JS_EXCEPTION : script_status(ctx, st);
    }

    if (gl_unpack_pbo_bound(gl, is_webgl2)) {
        aster_free(s->owner, rgba);
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    if (use_explicit_dims && (explicit_w < 0 || explicit_h < 0 || (!is_subimage && border != 0))) {
        aster_free(s->owner, rgba);
        gl_record_invalid_value(gl);
        return JS_UNDEFINED;
    }

    X3dGLenum eff_fmt = tex_check_ext_gating(ctx, this_val, is_webgl2,
                                             (X3dGLenum)internalfmt, format, type, !is_subimage)
                            ? format : 0xFFFFFFFFu;

    uint32_t dst_w = use_explicit_dims ? (uint32_t)explicit_w : src_w;
    uint32_t dst_h = use_explicit_dims ? (uint32_t)explicit_h : src_h;

    SavedDomUnpackState up;
    begin_dom_tight_unpack(gl, is_webgl2, &up);

    const uint8_t *upload_ptr = NULL;
    size_t upload_len = 0u;
    uint8_t *owned_buf = NULL;
    bool ok = prepare_dom_upload_bytes(s->owner, rgba, src_w, src_h, dst_w, dst_h, 1u,
                                       use_explicit_dims, &up, eff_fmt, type,
                                       &upload_ptr, &upload_len, &owned_buf);
    if (!ok) {
        end_dom_tight_unpack(gl, &up);
        aster_free(s->owner, rgba);
        return JS_ThrowOutOfMemory(ctx);
    }

    if (is_subimage) {
        static const uint8_t dummy_px[4] = { 0u, 0u, 0u, 0u };
        x3d_gl_tex_sub_image_2d(gl, target, level, xoff, yoff, (X3dGLsizei)dst_w, (X3dGLsizei)dst_h,
                                eff_fmt, type, upload_ptr ? upload_ptr : dummy_px, upload_len);
    } else {
        x3d_gl_tex_image_2d(gl, target, level, internalfmt, (X3dGLsizei)dst_w, (X3dGLsizei)dst_h,
                            border, eff_fmt, type, upload_ptr, upload_len);
    }

    end_dom_tight_unpack(gl, &up);
    if (owned_buf) aster_free(s->owner, owned_buf);
    aster_free(s->owner, rgba);
    return JS_UNDEFINED;
}

static JSValue js_gl_tex_image_2d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    bool is_webgl2 = false;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, &is_webgl2);
    if (!gl) return JS_EXCEPTION;
    if (argc < 6 || argc == 7 || argc == 8) {
        return JS_ThrowTypeError(ctx, "texImage2D expects 6, 9, or 10 arguments");
    }

    uint32_t target = 0u;
    int32_t level = 0, internalfmt = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToInt32(ctx, &internalfmt, argv[2]) < 0) {
        return JS_EXCEPTION;
    }

    /* 6-arg overload: texImage2D(target, level, internalformat, format, type, source) */
    if (argc == 6) {
        uint32_t format = 0u, type = 0u;
        if (JS_ToUint32(ctx, &format, argv[3]) < 0 || JS_ToUint32(ctx, &type, argv[4]) < 0) {
            return JS_EXCEPTION;
        }
        return upload_dom_source_2d(ctx, this_val, gl, is_webgl2, false,
                                    target, level, internalfmt, 0, 0, 0, 0, 0,
                                    format, type, argv[5], false);
    }

    /* 9+ arg overload: texImage2D(target, level, internalformat, width, height, border, format, type, src[, srcOffset]) */
    int32_t width = 0, height = 0, border = 0;
    uint32_t format = 0u, type = 0u;
    if (JS_ToInt32(ctx, &width, argv[3]) < 0 ||
        JS_ToInt32(ctx, &height, argv[4]) < 0 ||
        JS_ToInt32(ctx, &border, argv[5]) < 0 ||
        JS_ToUint32(ctx, &format, argv[6]) < 0 ||
        JS_ToUint32(ctx, &type, argv[7]) < 0) {
        return JS_EXCEPTION;
    }
    X3dGLenum eff_fmt = tex_check_ext_gating(ctx, this_val, is_webgl2,
                                             (X3dGLenum)internalfmt, format, type, true)
                            ? format : 0xFFFFFFFFu;

    JSValueConst src = argv[8];
    if (JS_IsNull(src) || JS_IsUndefined(src)) {
        if (gl_unpack_pbo_bound(gl, is_webgl2)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        x3d_gl_tex_image_2d(gl, target, level, internalfmt, width, height, border, eff_fmt, type, NULL, 0u);
        return JS_UNDEFINED;
    }

    if (JS_IsNumber(src)) {
        if (!is_webgl2 || argc > 9) return JS_ThrowTypeError(ctx, "PBO offset requires WebGL2 9-arg texImage2D");
        int64_t offset = 0;
        if (JS_ToInt64(ctx, &offset, src) < 0) return JS_EXCEPTION;
        if (offset < 0) {
            gl_record_invalid_value(gl);
            return JS_UNDEFINED;
        }
        if (!gl_unpack_pbo_bound(gl, is_webgl2)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        x3d_gl_tex_image_2d(gl, target, level, internalfmt, width, height, border,
                            eff_fmt, type, (const void *)(intptr_t)offset, 0u);
        return JS_UNDEFINED;
    }

    if (is_array_buffer_view(ctx, src)) {
        bool has_off = (is_webgl2 && argc >= 10 && !JS_IsUndefined(argv[9]));
        uint32_t src_off = 0u;
        if (has_off && JS_ToUint32(ctx, &src_off, argv[9]) < 0) return JS_EXCEPTION;
        if (gl_unpack_pbo_bound(gl, is_webgl2)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        if (!ta_matches_gl_type(wgl_get_typed_array_type(ctx, src), type)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        const uint8_t *ptr = NULL;
        size_t byte_len = 0u;
        if (!script_webgl_buffer_slice(ctx, src, src_off, 0u, has_off, false, &ptr, &byte_len)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        static const uint8_t empty_buf[4] = { 0u, 0u, 0u, 0u };
        x3d_gl_tex_image_2d(gl, target, level, internalfmt, width, height, border,
                            eff_fmt, type, ptr ? ptr : empty_buf, byte_len);
        return JS_UNDEFINED;
    }

    if (is_webgl2 && argc == 9 && JS_IsObject(src)) {
        return upload_dom_source_2d(ctx, this_val, gl, is_webgl2, false,
                                    target, level, internalfmt, 0, 0, width, height, border,
                                    format, type, src, true);
    }

    return JS_ThrowTypeError(ctx, "Invalid pixel source for texImage2D");
}

static JSValue js_gl_tex_sub_image_2d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    bool is_webgl2 = false;
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, &is_webgl2);
    if (!gl) return JS_EXCEPTION;
    if (argc < 7 || argc == 8) {
        return JS_ThrowTypeError(ctx, "texSubImage2D expects 7, 9, or 10 arguments");
    }

    uint32_t target = 0u;
    int32_t level = 0, xoff = 0, yoff = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToInt32(ctx, &xoff, argv[2]) < 0 ||
        JS_ToInt32(ctx, &yoff, argv[3]) < 0) {
        return JS_EXCEPTION;
    }

    /* 7-arg overload: texSubImage2D(target, level, xoffset, yoffset, format, type, source) */
    if (argc == 7) {
        uint32_t format = 0u, type = 0u;
        if (JS_ToUint32(ctx, &format, argv[4]) < 0 || JS_ToUint32(ctx, &type, argv[5]) < 0) {
            return JS_EXCEPTION;
        }
        return upload_dom_source_2d(ctx, this_val, gl, is_webgl2, true,
                                    target, level, 0, xoff, yoff, 0, 0, 0,
                                    format, type, argv[6], false);
    }

    /* 9+ arg overload: texSubImage2D(target, level, xoffset, yoffset, width, height, format, type, src[, srcOffset]) */
    int32_t width = 0, height = 0;
    uint32_t format = 0u, type = 0u;
    if (JS_ToInt32(ctx, &width, argv[4]) < 0 ||
        JS_ToInt32(ctx, &height, argv[5]) < 0 ||
        JS_ToUint32(ctx, &format, argv[6]) < 0 ||
        JS_ToUint32(ctx, &type, argv[7]) < 0) {
        return JS_EXCEPTION;
    }
    X3dGLenum eff_fmt = tex_check_ext_gating(ctx, this_val, is_webgl2, 0u, format, type, false)
                            ? format : 0xFFFFFFFFu;

    JSValueConst src = argv[8];
    if (JS_IsNull(src) || JS_IsUndefined(src)) {
        if (gl_unpack_pbo_bound(gl, is_webgl2)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        x3d_gl_tex_sub_image_2d(gl, target, level, xoff, yoff, width, height, eff_fmt, type, NULL, 0u);
        return JS_UNDEFINED;
    }

    if (JS_IsNumber(src)) {
        if (!is_webgl2 || argc > 9) return JS_ThrowTypeError(ctx, "PBO offset requires WebGL2 9-arg texSubImage2D");
        int64_t offset = 0;
        if (JS_ToInt64(ctx, &offset, src) < 0) return JS_EXCEPTION;
        if (offset < 0) {
            gl_record_invalid_value(gl);
            return JS_UNDEFINED;
        }
        if (!gl_unpack_pbo_bound(gl, is_webgl2)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        x3d_gl_tex_sub_image_2d(gl, target, level, xoff, yoff, width, height,
                                eff_fmt, type, (const void *)(intptr_t)offset, 0u);
        return JS_UNDEFINED;
    }

    if (is_array_buffer_view(ctx, src)) {
        bool has_off = (is_webgl2 && argc >= 10 && !JS_IsUndefined(argv[9]));
        uint32_t src_off = 0u;
        if (has_off && JS_ToUint32(ctx, &src_off, argv[9]) < 0) return JS_EXCEPTION;
        if (gl_unpack_pbo_bound(gl, is_webgl2)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        if (!ta_matches_gl_type(wgl_get_typed_array_type(ctx, src), type)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        const uint8_t *ptr = NULL;
        size_t byte_len = 0u;
        if (!script_webgl_buffer_slice(ctx, src, src_off, 0u, has_off, false, &ptr, &byte_len)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        static const uint8_t empty_buf[4] = { 0u, 0u, 0u, 0u };
        x3d_gl_tex_sub_image_2d(gl, target, level, xoff, yoff, width, height,
                                eff_fmt, type, ptr ? ptr : empty_buf, byte_len);
        return JS_UNDEFINED;
    }

    if (is_webgl2 && argc == 9 && JS_IsObject(src)) {
        return upload_dom_source_2d(ctx, this_val, gl, is_webgl2, true,
                                    target, level, 0, xoff, yoff, width, height, 0,
                                    format, type, src, true);
    }

    return JS_ThrowTypeError(ctx, "Invalid pixel source for texSubImage2D");
}

/* WebGL 2.0 Storage & 3D Texture Methods */

static JSValue js_gl2_tex_storage_2d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 5) return JS_ThrowTypeError(ctx, "texStorage2D requires 5 arguments");
    uint32_t target = 0u, internalfmt = 0u;
    int32_t levels = 0, width = 0, height = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &levels, argv[1]) < 0 ||
        JS_ToUint32(ctx, &internalfmt, argv[2]) < 0 ||
        JS_ToInt32(ctx, &width, argv[3]) < 0 ||
        JS_ToInt32(ctx, &height, argv[4]) < 0) {
        return JS_EXCEPTION;
    }
    x3d_gl_tex_storage_2d(gl, target, levels, internalfmt, width, height);
    return JS_UNDEFINED;
}

static JSValue js_gl2_tex_storage_3d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 6) return JS_ThrowTypeError(ctx, "texStorage3D requires 6 arguments");
    uint32_t target = 0u, internalfmt = 0u;
    int32_t levels = 0, width = 0, height = 0, depth = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &levels, argv[1]) < 0 ||
        JS_ToUint32(ctx, &internalfmt, argv[2]) < 0 ||
        JS_ToInt32(ctx, &width, argv[3]) < 0 ||
        JS_ToInt32(ctx, &height, argv[4]) < 0 ||
        JS_ToInt32(ctx, &depth, argv[5]) < 0) {
        return JS_EXCEPTION;
    }
    x3d_gl_tex_storage_3d(gl, target, levels, internalfmt, width, height, depth);
    return JS_UNDEFINED;
}

static JSValue upload_dom_source_3d(JSContext *ctx, X3dGlContext *gl, bool is_subimage,
                                    X3dGLenum target, X3dGLint level, X3dGLint internalfmt,
                                    X3dGLint xoff, X3dGLint yoff, X3dGLint zoff,
                                    X3dGLsizei width, X3dGLsizei height, X3dGLsizei depth,
                                    X3dGLint border, X3dGLenum format, X3dGLenum type,
                                    JSValueConst js_source)
{
    AsterScript *s = script_context(ctx);
    if (!s) return JS_ThrowTypeError(ctx, "Context detached");
    uint8_t *rgba = NULL;
    uint32_t src_w = 0u, src_h = 0u;
    AsterStatus st = script_extract_image_source_rgba8(ctx, js_source, &rgba, &src_w, &src_h);
    if (st != ASTER_OK) {
        return JS_HasException(ctx) ? JS_EXCEPTION : script_status(ctx, st);
    }
    if (gl_unpack_pbo_bound(gl, true)) {
        aster_free(s->owner, rgba);
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    if (width < 0 || height < 0 || depth < 0 || (!is_subimage && border != 0)) {
        aster_free(s->owner, rgba);
        gl_record_invalid_value(gl);
        return JS_UNDEFINED;
    }

    SavedDomUnpackState up;
    begin_dom_tight_unpack(gl, true, &up);

    const uint8_t *upload_ptr = NULL;
    size_t upload_len = 0u;
    uint8_t *owned_buf = NULL;
    bool ok = prepare_dom_upload_bytes(s->owner, rgba, src_w, src_h,
                                       (uint32_t)width, (uint32_t)height, (uint32_t)depth,
                                       true, &up, format, type,
                                       &upload_ptr, &upload_len, &owned_buf);
    if (!ok) {
        end_dom_tight_unpack(gl, &up);
        aster_free(s->owner, rgba);
        return JS_ThrowOutOfMemory(ctx);
    }

    static const uint8_t dummy_px[4] = { 0u, 0u, 0u, 0u };
    if (is_subimage) {
        x3d_gl_tex_sub_image_3d(gl, target, level, xoff, yoff, zoff, width, height, depth,
                                format, type, upload_ptr ? upload_ptr : dummy_px, upload_len);
    } else {
        x3d_gl_tex_image_3d(gl, target, level, internalfmt, width, height, depth, border,
                            format, type, upload_ptr, upload_len);
    }

    end_dom_tight_unpack(gl, &up);
    if (owned_buf) aster_free(s->owner, owned_buf);
    aster_free(s->owner, rgba);
    return JS_UNDEFINED;
}

static JSValue js_gl2_tex_image_3d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 10) return JS_ThrowTypeError(ctx, "texImage3D requires at least 10 arguments");

    uint32_t target = 0u, format = 0u, type = 0u;
    int32_t level = 0, internalfmt = 0, width = 0, height = 0, depth = 0, border = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToInt32(ctx, &internalfmt, argv[2]) < 0 ||
        JS_ToInt32(ctx, &width, argv[3]) < 0 ||
        JS_ToInt32(ctx, &height, argv[4]) < 0 ||
        JS_ToInt32(ctx, &depth, argv[5]) < 0 ||
        JS_ToInt32(ctx, &border, argv[6]) < 0 ||
        JS_ToUint32(ctx, &format, argv[7]) < 0 ||
        JS_ToUint32(ctx, &type, argv[8]) < 0) {
        return JS_EXCEPTION;
    }

    JSValueConst src = argv[9];
    if (JS_IsNull(src) || JS_IsUndefined(src)) {
        if (gl_unpack_pbo_bound(gl, true)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        x3d_gl_tex_image_3d(gl, target, level, internalfmt, width, height, depth, border, format, type, NULL, 0u);
        return JS_UNDEFINED;
    }
    if (JS_IsNumber(src)) {
        if (argc > 10) return JS_ThrowTypeError(ctx, "Invalid PBO texImage3D arguments");
        int64_t offset = 0;
        if (JS_ToInt64(ctx, &offset, src) < 0) return JS_EXCEPTION;
        if (offset < 0) { gl_record_invalid_value(gl); return JS_UNDEFINED; }
        if (!gl_unpack_pbo_bound(gl, true)) { gl_record_invalid_operation(gl); return JS_UNDEFINED; }
        x3d_gl_tex_image_3d(gl, target, level, internalfmt, width, height, depth, border,
                            format, type, (const void *)(intptr_t)offset, 0u);
        return JS_UNDEFINED;
    }
    if (is_array_buffer_view(ctx, src)) {
        bool has_off = (argc >= 11 && !JS_IsUndefined(argv[10]));
        uint32_t src_off = 0u;
        if (has_off && JS_ToUint32(ctx, &src_off, argv[10]) < 0) return JS_EXCEPTION;
        if (gl_unpack_pbo_bound(gl, true) || !ta_matches_gl_type(wgl_get_typed_array_type(ctx, src), type)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        const uint8_t *ptr = NULL;
        size_t byte_len = 0u;
        if (!script_webgl_buffer_slice(ctx, src, src_off, 0u, has_off, false, &ptr, &byte_len)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        static const uint8_t empty_buf[4] = { 0u, 0u, 0u, 0u };
        x3d_gl_tex_image_3d(gl, target, level, internalfmt, width, height, depth, border,
                            format, type, ptr ? ptr : empty_buf, byte_len);
        return JS_UNDEFINED;
    }
    if (argc == 10 && JS_IsObject(src)) {
        return upload_dom_source_3d(ctx, gl, false, target, level, internalfmt,
                                    0, 0, 0, width, height, depth, border, format, type, src);
    }
    return JS_ThrowTypeError(ctx, "Invalid pixel source for texImage3D");
}

static JSValue js_gl2_tex_sub_image_3d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 11) return JS_ThrowTypeError(ctx, "texSubImage3D requires at least 11 arguments");

    uint32_t target = 0u, format = 0u, type = 0u;
    int32_t level = 0, xoff = 0, yoff = 0, zoff = 0, width = 0, height = 0, depth = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToInt32(ctx, &xoff, argv[2]) < 0 ||
        JS_ToInt32(ctx, &yoff, argv[3]) < 0 ||
        JS_ToInt32(ctx, &zoff, argv[4]) < 0 ||
        JS_ToInt32(ctx, &width, argv[5]) < 0 ||
        JS_ToInt32(ctx, &height, argv[6]) < 0 ||
        JS_ToInt32(ctx, &depth, argv[7]) < 0 ||
        JS_ToUint32(ctx, &format, argv[8]) < 0 ||
        JS_ToUint32(ctx, &type, argv[9]) < 0) {
        return JS_EXCEPTION;
    }

    JSValueConst src = argv[10];
    if (JS_IsNull(src) || JS_IsUndefined(src)) {
        if (gl_unpack_pbo_bound(gl, true)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        x3d_gl_tex_sub_image_3d(gl, target, level, xoff, yoff, zoff, width, height, depth, format, type, NULL, 0u);
        return JS_UNDEFINED;
    }
    if (JS_IsNumber(src)) {
        if (argc > 11) return JS_ThrowTypeError(ctx, "Invalid PBO texSubImage3D arguments");
        int64_t offset = 0;
        if (JS_ToInt64(ctx, &offset, src) < 0) return JS_EXCEPTION;
        if (offset < 0) { gl_record_invalid_value(gl); return JS_UNDEFINED; }
        if (!gl_unpack_pbo_bound(gl, true)) { gl_record_invalid_operation(gl); return JS_UNDEFINED; }
        x3d_gl_tex_sub_image_3d(gl, target, level, xoff, yoff, zoff, width, height, depth,
                                format, type, (const void *)(intptr_t)offset, 0u);
        return JS_UNDEFINED;
    }
    if (is_array_buffer_view(ctx, src)) {
        bool has_off = (argc >= 12 && !JS_IsUndefined(argv[11]));
        uint32_t src_off = 0u;
        if (has_off && JS_ToUint32(ctx, &src_off, argv[11]) < 0) return JS_EXCEPTION;
        if (gl_unpack_pbo_bound(gl, true) || !ta_matches_gl_type(wgl_get_typed_array_type(ctx, src), type)) {
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        const uint8_t *ptr = NULL;
        size_t byte_len = 0u;
        if (!script_webgl_buffer_slice(ctx, src, src_off, 0u, has_off, false, &ptr, &byte_len)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            gl_record_invalid_operation(gl);
            return JS_UNDEFINED;
        }
        static const uint8_t empty_buf[4] = { 0u, 0u, 0u, 0u };
        x3d_gl_tex_sub_image_3d(gl, target, level, xoff, yoff, zoff, width, height, depth,
                                format, type, ptr ? ptr : empty_buf, byte_len);
        return JS_UNDEFINED;
    }
    if (argc == 11 && JS_IsObject(src)) {
        return upload_dom_source_3d(ctx, gl, true, target, level, 0,
                                    xoff, yoff, zoff, width, height, depth, 0, format, type, src);
    }
    return JS_ThrowTypeError(ctx, "Invalid pixel source for texSubImage3D");
}

static JSValue js_gl2_copy_tex_sub_image_3d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 9) return JS_ThrowTypeError(ctx, "copyTexSubImage3D requires 9 arguments");
    uint32_t target = 0u;
    int32_t level = 0, xoff = 0, yoff = 0, zoff = 0, x = 0, y = 0, width = 0, height = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToInt32(ctx, &xoff, argv[2]) < 0 ||
        JS_ToInt32(ctx, &yoff, argv[3]) < 0 ||
        JS_ToInt32(ctx, &zoff, argv[4]) < 0 ||
        JS_ToInt32(ctx, &x, argv[5]) < 0 ||
        JS_ToInt32(ctx, &y, argv[6]) < 0 ||
        JS_ToInt32(ctx, &width, argv[7]) < 0 ||
        JS_ToInt32(ctx, &height, argv[8]) < 0) {
        return JS_EXCEPTION;
    }
    x3d_gl_copy_tex_sub_image_3d(gl, target, level, xoff, yoff, zoff, x, y, width, height);
    return JS_UNDEFINED;
}

static JSValue js_gl2_compressed_tex_image_3d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 9) return JS_ThrowTypeError(ctx, "compressedTexImage3D requires at least 9 arguments");
    uint32_t target = 0u, internalfmt = 0u;
    int32_t level = 0, width = 0, height = 0, depth = 0, border = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToUint32(ctx, &internalfmt, argv[2]) < 0 ||
        JS_ToInt32(ctx, &width, argv[3]) < 0 ||
        JS_ToInt32(ctx, &height, argv[4]) < 0 ||
        JS_ToInt32(ctx, &depth, argv[5]) < 0 ||
        JS_ToInt32(ctx, &border, argv[6]) < 0) {
        return JS_EXCEPTION;
    }
    if (argc >= 10 && JS_IsNumber(argv[7])) {
        int32_t image_size = 0;
        int64_t offset = 0;
        if (JS_ToInt32(ctx, &image_size, argv[7]) < 0 || JS_ToInt64(ctx, &offset, argv[8]) < 0) return JS_EXCEPTION;
        if (image_size < 0 || offset < 0) { gl_record_invalid_value(gl); return JS_UNDEFINED; }
        if (!gl_unpack_pbo_bound(gl, true)) { gl_record_invalid_operation(gl); return JS_UNDEFINED; }
    } else if (!is_array_buffer_view(ctx, argv[7])) {
        return JS_ThrowTypeError(ctx, "compressedTexImage3D expected an ArrayBufferView");
    } else if (gl_unpack_pbo_bound(gl, true)) {
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    if (target != WGL_TEXTURE_3D && target != WGL_TEXTURE_2D_ARRAY) {
        gl_record_invalid_enum(gl);
        return JS_UNDEFINED;
    }
    if (border != 0 || level < 0 || width < 0 || height < 0 || depth < 0) {
        gl_record_invalid_value(gl);
        return JS_UNDEFINED;
    }
    X3dGLint bound = 0;
    x3d_gl_get_integerv(gl, target == WGL_TEXTURE_3D ? WGL_TEXTURE_BINDING_3D : WGL_TEXTURE_BINDING_2D_ARRAY, &bound);
    if (bound == 0) {
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    if (!compressed_fmt_ext_enabled(ctx, this_val, internalfmt)) gl_record_invalid_enum(gl);
    else gl_record_invalid_operation(gl);
    return JS_UNDEFINED;
}

static JSValue js_gl2_compressed_tex_sub_image_3d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = script_webgl_unwrap(ctx, this_val, NULL, NULL);
    if (!gl) return JS_EXCEPTION;
    if (argc < 10) return JS_ThrowTypeError(ctx, "compressedTexSubImage3D requires at least 10 arguments");
    uint32_t target = 0u, format = 0u;
    int32_t level = 0, xoff = 0, yoff = 0, zoff = 0, width = 0, height = 0, depth = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToInt32(ctx, &level, argv[1]) < 0 ||
        JS_ToInt32(ctx, &xoff, argv[2]) < 0 ||
        JS_ToInt32(ctx, &yoff, argv[3]) < 0 ||
        JS_ToInt32(ctx, &zoff, argv[4]) < 0 ||
        JS_ToInt32(ctx, &width, argv[5]) < 0 ||
        JS_ToInt32(ctx, &height, argv[6]) < 0 ||
        JS_ToInt32(ctx, &depth, argv[7]) < 0 ||
        JS_ToUint32(ctx, &format, argv[8]) < 0) {
        return JS_EXCEPTION;
    }
    if (argc >= 11 && JS_IsNumber(argv[9])) {
        int32_t image_size = 0;
        int64_t offset = 0;
        if (JS_ToInt32(ctx, &image_size, argv[9]) < 0 || JS_ToInt64(ctx, &offset, argv[10]) < 0) return JS_EXCEPTION;
        if (image_size < 0 || offset < 0) { gl_record_invalid_value(gl); return JS_UNDEFINED; }
        if (!gl_unpack_pbo_bound(gl, true)) { gl_record_invalid_operation(gl); return JS_UNDEFINED; }
    } else if (!is_array_buffer_view(ctx, argv[9])) {
        return JS_ThrowTypeError(ctx, "compressedTexSubImage3D expected an ArrayBufferView");
    } else if (gl_unpack_pbo_bound(gl, true)) {
        gl_record_invalid_operation(gl);
        return JS_UNDEFINED;
    }
    if (target != WGL_TEXTURE_3D && target != WGL_TEXTURE_2D_ARRAY) {
        gl_record_invalid_enum(gl);
        return JS_UNDEFINED;
    }
    if (level < 0 || xoff < 0 || yoff < 0 || zoff < 0 || width < 0 || height < 0 || depth < 0) {
        gl_record_invalid_value(gl);
        return JS_UNDEFINED;
    }
    if (!compressed_fmt_ext_enabled(ctx, this_val, format)) gl_record_invalid_enum(gl);
    else gl_record_invalid_operation(gl);
    return JS_UNDEFINED;
}

static const JSCFunctionListEntry webgl_tex_common_funcs[] = {
    JS_CFUNC_DEF("activeTexture", 1, js_gl_active_texture),
    JS_CFUNC_DEF("bindTexture", 2, js_gl_bind_texture),
    JS_CFUNC_DEF("createTexture", 0, js_gl_create_texture),
    JS_CFUNC_DEF("deleteTexture", 1, js_gl_delete_texture),
    JS_CFUNC_DEF("isTexture", 1, js_gl_is_texture),
    JS_CFUNC_DEF("texParameteri", 3, js_gl_tex_parameteri),
    JS_CFUNC_DEF("texParameterf", 3, js_gl_tex_parameterf),
    JS_CFUNC_DEF("getTexParameter", 2, js_gl_get_tex_parameter),
    JS_CFUNC_DEF("generateMipmap", 1, js_gl_generate_mipmap),
    JS_CFUNC_DEF("copyTexImage2D", 8, js_gl_copy_tex_image_2d),
    JS_CFUNC_DEF("copyTexSubImage2D", 8, js_gl_copy_tex_sub_image_2d),
    JS_CFUNC_DEF("pixelStorei", 2, js_gl_pixel_storei),
    JS_CFUNC_DEF("readPixels", 7, js_gl_read_pixels),
    JS_CFUNC_DEF("compressedTexImage2D", 7, js_gl_compressed_tex_image_2d),
    JS_CFUNC_DEF("compressedTexSubImage2D", 8, js_gl_compressed_tex_sub_image_2d),
    JS_CFUNC_DEF("texImage2D", 9, js_gl_tex_image_2d),
    JS_CFUNC_DEF("texSubImage2D", 9, js_gl_tex_sub_image_2d)
};

static const JSCFunctionListEntry webgl2_tex_funcs[] = {
    JS_CFUNC_DEF("texStorage2D", 5, js_gl2_tex_storage_2d),
    JS_CFUNC_DEF("texStorage3D", 6, js_gl2_tex_storage_3d),
    JS_CFUNC_DEF("texImage3D", 10, js_gl2_tex_image_3d),
    JS_CFUNC_DEF("texSubImage3D", 11, js_gl2_tex_sub_image_3d),
    JS_CFUNC_DEF("copyTexSubImage3D", 9, js_gl2_copy_tex_sub_image_3d),
    JS_CFUNC_DEF("compressedTexImage3D", 9, js_gl2_compressed_tex_image_3d),
    JS_CFUNC_DEF("compressedTexSubImage3D", 10, js_gl2_compressed_tex_sub_image_3d)
};

int script_webgl_install_tex_methods(JSContext *ctx, JSValueConst gl1_proto, JSValueConst gl2_proto)
{
    int n_common = (int)(sizeof(webgl_tex_common_funcs) / sizeof(webgl_tex_common_funcs[0]));
    int n_gl2    = (int)(sizeof(webgl2_tex_funcs) / sizeof(webgl2_tex_funcs[0]));

    if (JS_IsObject(gl1_proto)) {
        if (JS_SetPropertyFunctionList(ctx, gl1_proto, webgl_tex_common_funcs, n_common) < 0) {
            return -1;
        }
    }
    if (JS_IsObject(gl2_proto)) {
        if (JS_SetPropertyFunctionList(ctx, gl2_proto, webgl_tex_common_funcs, n_common) < 0) {
            return -1;
        }
        if (JS_SetPropertyFunctionList(ctx, gl2_proto, webgl2_tex_funcs, n_gl2) < 0) {
            return -1;
        }
    }
    return 0;
}

#else
typedef int aster_webgl_tex_unused_t;
#endif /* ASTER_WEBGL_ENABLE */
