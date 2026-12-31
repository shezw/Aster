/* Aster | WebGL 1.0 & 2.0 Core XJS Bindings (Zero-Alloc C11 Hot Paths) | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../3d/web3d_internal.h"

#if ASTER_WEBGL_ENABLE

#include "../dom/canvas.h"
#include "webgl_bytecode.inc"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ==========================================================================
 * Standard OpenGL ES 2.0 / 3.0 & WebGL 1.0 / 2.0 Symbolic Constants
 * ========================================================================== */
#define GL_FALSE                                     0u
#define GL_TRUE                                      1u
#define GL_NONE                                      0u
#define GL_ZERO                                      0u
#define GL_ONE                                       1u
#define GL_INVALID_INDEX                             0xFFFFFFFFu
#define GL_TIMEOUT_IGNORED                           0xFFFFFFFFFFFFFFFFULL

#define GL_NO_ERROR                                  0x0000u
#define GL_INVALID_ENUM                              0x0500u
#define GL_INVALID_VALUE                             0x0501u
#define GL_INVALID_OPERATION                         0x0502u
#define GL_OUT_OF_MEMORY                             0x0505u
#define GL_INVALID_FRAMEBUFFER_OPERATION             0x0506u
#define GL_CONTEXT_LOST_WEBGL                        0x9242u

#define GL_DEPTH_BUFFER_BIT                          0x00000100u
#define GL_STENCIL_BUFFER_BIT                        0x00000400u
#define GL_COLOR_BUFFER_BIT                          0x00004000u

#define GL_FRONT                                     0x0404u
#define GL_BACK                                      0x0405u
#define GL_FRONT_AND_BACK                            0x0408u
#define GL_CW                                        0x0900u
#define GL_CCW                                       0x0901u
#define GL_LINE_WIDTH                                0x0B21u
#define GL_CULL_FACE                                 0x0B44u
#define GL_CULL_FACE_MODE                            0x0B45u
#define GL_FRONT_FACE                                0x0B46u
#define GL_DEPTH_RANGE                               0x0B70u
#define GL_DEPTH_TEST                                0x0B71u
#define GL_DEPTH_WRITEMASK                           0x0B72u
#define GL_DEPTH_CLEAR_VALUE                         0x0B73u
#define GL_DEPTH_FUNC                                0x0B74u
#define GL_STENCIL_TEST                              0x0B90u
#define GL_STENCIL_CLEAR_VALUE                       0x0B91u
#define GL_STENCIL_FUNC                              0x0B92u
#define GL_STENCIL_VALUE_MASK                        0x0B93u
#define GL_STENCIL_FAIL                              0x0B94u
#define GL_STENCIL_PASS_DEPTH_FAIL                   0x0B95u
#define GL_STENCIL_PASS_DEPTH_PASS                   0x0B96u
#define GL_STENCIL_REF                               0x0B97u
#define GL_STENCIL_WRITEMASK                         0x0B98u
#define GL_VIEWPORT                                  0x0BA2u
#define GL_DITHER                                    0x0BD0u
#define GL_BLEND                                     0x0BE2u
#define GL_READ_BUFFER                               0x0C02u
#define GL_SCISSOR_BOX                               0x0C10u
#define GL_SCISSOR_TEST                              0x0C11u
#define GL_COLOR_CLEAR_VALUE                         0x0C22u
#define GL_COLOR_WRITEMASK                           0x0C23u
#define GL_UNPACK_ROW_LENGTH                         0x0CF2u
#define GL_UNPACK_SKIP_ROWS                          0x0CF3u
#define GL_UNPACK_SKIP_PIXELS                        0x0CF4u
#define GL_UNPACK_ALIGNMENT                          0x0CF5u
#define GL_PACK_ROW_LENGTH                           0x0D02u
#define GL_PACK_SKIP_ROWS                            0x0D03u
#define GL_PACK_SKIP_PIXELS                          0x0D04u
#define GL_PACK_ALIGNMENT                            0x0D05u
#define GL_MAX_TEXTURE_SIZE                          0x0D33u
#define GL_MAX_VIEWPORT_DIMS                         0x0D3Au
#define GL_SUBPIXEL_BITS                             0x0D50u
#define GL_RED_BITS                                  0x0D52u
#define GL_GREEN_BITS                                0x0D53u
#define GL_BLUE_BITS                                 0x0D54u
#define GL_ALPHA_BITS                                0x0D55u
#define GL_DEPTH_BITS                                0x0D56u
#define GL_STENCIL_BITS                              0x0D57u
#define GL_TEXTURE_2D                                0x0DE1u
#define GL_DONT_CARE                                 0x1100u
#define GL_FASTEST                                   0x1101u
#define GL_NICEST                                    0x1102u
#define GL_BYTE                                      0x1400u
#define GL_UNSIGNED_BYTE                             0x1401u
#define GL_SHORT                                     0x1402u
#define GL_UNSIGNED_SHORT                            0x1403u
#define GL_INT                                       0x1404u
#define GL_UNSIGNED_INT                              0x1405u
#define GL_FLOAT                                     0x1406u
#define GL_HALF_FLOAT                                0x140Bu
#define GL_TEXTURE                                   0x1702u
#define GL_COLOR                                     0x1800u
#define GL_DEPTH                                     0x1801u
#define GL_STENCIL                                   0x1802u
#define GL_VENDOR                                    0x1F00u
#define GL_RENDERER                                  0x1F01u
#define GL_VERSION                                   0x1F02u
#define GL_EXTENSIONS                                0x1F03u
#define GL_POLYGON_OFFSET_UNITS                      0x2A00u
#define GL_BLEND_COLOR                               0x8005u
#define GL_BLEND_EQUATION                            0x8009u
#define GL_BLEND_EQUATION_RGB                        0x8009u
#define GL_POLYGON_OFFSET_FILL                       0x8037u
#define GL_POLYGON_OFFSET_FACTOR                     0x8038u
#define GL_RGB8                                      0x8051u
#define GL_RGBA4                                     0x8056u
#define GL_RGB5_A1                                   0x8057u
#define GL_RGBA8                                     0x8058u
#define GL_RGB10_A2                                  0x8059u
#define GL_TEXTURE_BINDING_2D                        0x8069u
#define GL_TEXTURE_BINDING_3D                        0x806Au
#define GL_UNPACK_SKIP_IMAGES                        0x806Du
#define GL_UNPACK_IMAGE_HEIGHT                       0x806Eu
#define GL_TEXTURE_3D                                0x806Fu
#define GL_MAX_3D_TEXTURE_SIZE                       0x8073u
#define GL_SAMPLE_ALPHA_TO_COVERAGE                  0x809Eu
#define GL_SAMPLE_COVERAGE                           0x80A0u
#define GL_SAMPLE_BUFFERS                            0x80A8u
#define GL_SAMPLES                                   0x80A9u
#define GL_SAMPLE_COVERAGE_VALUE                     0x80AAu
#define GL_SAMPLE_COVERAGE_INVERT                    0x80ABu
#define GL_BLEND_DST_RGB                             0x80C8u
#define GL_BLEND_SRC_RGB                             0x80C9u
#define GL_BLEND_DST_ALPHA                           0x80CAu
#define GL_BLEND_SRC_ALPHA                           0x80CBu
#define GL_MAX_ELEMENTS_VERTICES                     0x80E8u
#define GL_MAX_ELEMENTS_INDICES                      0x80E9u
#define GL_TEXTURE_MIN_LOD                           0x813Au
#define GL_TEXTURE_MAX_LOD                           0x813Bu
#define GL_GENERATE_MIPMAP_HINT                      0x8192u
#define GL_DEPTH_COMPONENT16                         0x81A5u
#define GL_DEPTH_COMPONENT24                         0x81A6u
#define GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING     0x8210u
#define GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE     0x8211u
#define GL_FRAMEBUFFER_DEFAULT                       0x8218u
#define GL_DEPTH_STENCIL_ATTACHMENT                  0x821Au
#define GL_R8                                        0x8229u
#define GL_RG8                                       0x822Bu
#define GL_R16F                                      0x822Du
#define GL_R32F                                      0x822Eu
#define GL_RG16F                                     0x822Fu
#define GL_RG32F                                     0x8230u
#define GL_R8I                                       0x8231u
#define GL_R8UI                                      0x8232u
#define GL_R16I                                      0x8233u
#define GL_R16UI                                     0x8234u
#define GL_R32I                                      0x8235u
#define GL_R32UI                                     0x8236u
#define GL_RG8I                                      0x8237u
#define GL_RG8UI                                     0x8238u
#define GL_RG16I                                     0x8239u
#define GL_RG16UI                                    0x823Au
#define GL_RG32I                                     0x823Bu
#define GL_RG32UI                                    0x823Cu
#define GL_ALIASED_POINT_SIZE_RANGE                  0x846Du
#define GL_ALIASED_LINE_WIDTH_RANGE                  0x846Eu
#define GL_ACTIVE_TEXTURE                            0x84E0u
#define GL_MAX_RENDERBUFFER_SIZE                     0x84E8u
#define GL_DEPTH_STENCIL                             0x84F9u
#define GL_MAX_TEXTURE_LOD_BIAS                      0x84FDu
#define GL_TEXTURE_MAX_ANISOTROPY_EXT                0x84FEu
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT            0x84FFu
#define GL_TEXTURE_CUBE_MAP                          0x8513u
#define GL_TEXTURE_BINDING_CUBE_MAP                  0x8514u
#define GL_MAX_CUBE_MAP_TEXTURE_SIZE                 0x851Cu
#define GL_VERTEX_ARRAY_BINDING                      0x85B5u
#define GL_VERTEX_ATTRIB_ARRAY_ENABLED               0x8622u
#define GL_VERTEX_ATTRIB_ARRAY_SIZE                  0x8623u
#define GL_VERTEX_ATTRIB_ARRAY_STRIDE                0x8624u
#define GL_VERTEX_ATTRIB_ARRAY_TYPE                  0x8625u
#define GL_CURRENT_VERTEX_ATTRIB                     0x8626u
#define GL_VERTEX_ATTRIB_ARRAY_POINTER               0x8645u
#define GL_COMPRESSED_TEXTURE_FORMATS                0x86A3u
#define GL_BUFFER_SIZE                               0x8764u
#define GL_BUFFER_USAGE                              0x8765u
#define GL_STENCIL_BACK_FUNC                         0x8800u
#define GL_STENCIL_BACK_FAIL                         0x8801u
#define GL_STENCIL_BACK_PASS_DEPTH_FAIL              0x8802u
#define GL_STENCIL_BACK_PASS_DEPTH_PASS              0x8803u
#define GL_RGBA32F                                   0x8814u
#define GL_RGB32F                                    0x8815u
#define GL_RGBA16F                                   0x881Au
#define GL_RGB16F                                    0x881Bu
#define GL_MAX_DRAW_BUFFERS                          0x8824u
#define GL_DRAW_BUFFER0                              0x8825u
#define GL_DRAW_BUFFER15                             0x8834u
#define GL_BLEND_EQUATION_ALPHA                      0x883Du
#define GL_CURRENT_QUERY                             0x8865u
#define GL_QUERY_RESULT                              0x8866u
#define GL_QUERY_RESULT_AVAILABLE                    0x8867u
#define GL_MAX_VERTEX_ATTRIBS                        0x8869u
#define GL_VERTEX_ATTRIB_ARRAY_NORMALIZED            0x886Au
#define GL_MAX_TEXTURE_IMAGE_UNITS                   0x8872u
#define GL_ARRAY_BUFFER                              0x8892u
#define GL_ELEMENT_ARRAY_BUFFER                      0x8893u
#define GL_ARRAY_BUFFER_BINDING                      0x8894u
#define GL_ELEMENT_ARRAY_BUFFER_BINDING              0x8895u
#define GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING        0x889Fu
#define GL_PIXEL_PACK_BUFFER                         0x88EBu
#define GL_PIXEL_UNPACK_BUFFER                       0x88ECu
#define GL_PIXEL_PACK_BUFFER_BINDING                 0x88EDu
#define GL_PIXEL_UNPACK_BUFFER_BINDING               0x88EFu
#define GL_DEPTH24_STENCIL8                          0x88F0u
#define GL_VERTEX_ATTRIB_ARRAY_INTEGER               0x88FDu
#define GL_VERTEX_ATTRIB_ARRAY_DIVISOR               0x88FEu
#define GL_MAX_ARRAY_TEXTURE_LAYERS                  0x88FFu
#define GL_MIN_PROGRAM_TEXEL_OFFSET                  0x8904u
#define GL_MAX_PROGRAM_TEXEL_OFFSET                  0x8905u
#define GL_SAMPLER_BINDING                           0x8919u
#define GL_UNIFORM_BUFFER                            0x8A11u
#define GL_UNIFORM_BUFFER_BINDING                    0x8A28u
#define GL_UNIFORM_BUFFER_START                      0x8A29u
#define GL_UNIFORM_BUFFER_SIZE                       0x8A2Au
#define GL_MAX_VERTEX_UNIFORM_BLOCKS                 0x8A2Bu
#define GL_MAX_FRAGMENT_UNIFORM_BLOCKS               0x8A2Du
#define GL_MAX_COMBINED_UNIFORM_BLOCKS               0x8A2Eu
#define GL_MAX_UNIFORM_BUFFER_BINDINGS               0x8A2Fu
#define GL_MAX_UNIFORM_BLOCK_SIZE                    0x8A30u
#define GL_MAX_COMBINED_VERTEX_UNIFORM_COMPONENTS    0x8A31u
#define GL_MAX_COMBINED_FRAGMENT_UNIFORM_COMPONENTS  0x8A33u
#define GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT           0x8A34u
#define GL_ACTIVE_UNIFORM_BLOCKS                     0x8A36u
#define GL_UNIFORM_TYPE                              0x8A37u
#define GL_UNIFORM_SIZE                              0x8A38u
#define GL_UNIFORM_BLOCK_INDEX                       0x8A3Au
#define GL_UNIFORM_OFFSET                            0x8A3Bu
#define GL_UNIFORM_ARRAY_STRIDE                      0x8A3Cu
#define GL_UNIFORM_MATRIX_STRIDE                     0x8A3Du
#define GL_UNIFORM_IS_ROW_MAJOR                      0x8A3Eu
#define GL_UNIFORM_BLOCK_BINDING                     0x8A3Fu
#define GL_UNIFORM_BLOCK_DATA_SIZE                   0x8A40u
#define GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS             0x8A42u
#define GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES      0x8A43u
#define GL_UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER 0x8A44u
#define GL_UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER 0x8A46u
#define GL_FRAGMENT_SHADER                           0x8B30u
#define GL_VERTEX_SHADER                             0x8B31u
#define GL_MAX_FRAGMENT_UNIFORM_COMPONENTS           0x8B49u
#define GL_MAX_VERTEX_UNIFORM_COMPONENTS             0x8B4Au
#define GL_MAX_VARYING_COMPONENTS                    0x8B4Bu
#define GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS            0x8B4Cu
#define GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS          0x8B4Du
#define GL_SHADER_TYPE                               0x8B4Fu
#define GL_FLOAT_VEC2                                0x8B50u
#define GL_FLOAT_VEC3                                0x8B51u
#define GL_FLOAT_VEC4                                0x8B52u
#define GL_INT_VEC2                                  0x8B53u
#define GL_INT_VEC3                                  0x8B54u
#define GL_INT_VEC4                                  0x8B55u
#define GL_BOOL                                      0x8B56u
#define GL_BOOL_VEC2                                 0x8B57u
#define GL_BOOL_VEC3                                 0x8B58u
#define GL_BOOL_VEC4                                 0x8B59u
#define GL_FLOAT_MAT2                                0x8B5Au
#define GL_FLOAT_MAT3                                0x8B5Bu
#define GL_FLOAT_MAT4                                0x8B5Cu
#define GL_FLOAT_MAT2x3                              0x8B65u
#define GL_FLOAT_MAT2x4                              0x8B66u
#define GL_FLOAT_MAT3x2                              0x8B67u
#define GL_FLOAT_MAT3x4                              0x8B68u
#define GL_FLOAT_MAT4x2                              0x8B69u
#define GL_FLOAT_MAT4x3                              0x8B6Au
#define GL_DELETE_STATUS                             0x8B80u
#define GL_COMPILE_STATUS                            0x8B81u
#define GL_LINK_STATUS                               0x8B82u
#define GL_VALIDATE_STATUS                           0x8B83u
#define GL_ATTACHED_SHADERS                          0x8B85u
#define GL_ACTIVE_UNIFORMS                           0x8B86u
#define GL_ACTIVE_ATTRIBUTES                         0x8B89u
#define GL_FRAGMENT_SHADER_DERIVATIVE_HINT           0x8B8Bu
#define GL_SHADING_LANGUAGE_VERSION                  0x8B8Cu
#define GL_CURRENT_PROGRAM                           0x8B8Du
#define GL_IMPLEMENTATION_COLOR_READ_TYPE            0x8B9Au
#define GL_IMPLEMENTATION_COLOR_READ_FORMAT          0x8B9Bu
#define GL_TEXTURE_2D_ARRAY                          0x8C1Au
#define GL_TEXTURE_BINDING_2D_ARRAY                  0x8C1Du
#define GL_R11F_G11F_B10F                            0x8C3Au
#define GL_SRGB8_ALPHA8                              0x8C43u
#define GL_TRANSFORM_FEEDBACK_BUFFER_MODE            0x8C7Fu
#define GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_COMPONENTS 0x8C80u
#define GL_TRANSFORM_FEEDBACK_VARYINGS               0x8C83u
#define GL_TRANSFORM_FEEDBACK_BUFFER_START           0x8C84u
#define GL_TRANSFORM_FEEDBACK_BUFFER_SIZE            0x8C85u
#define GL_RASTERIZER_DISCARD                        0x8C89u
#define GL_MAX_TRANSFORM_FEEDBACK_INTERLEAVED_COMPONENTS 0x8C8Au
#define GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS   0x8C8Bu
#define GL_TRANSFORM_FEEDBACK_BUFFER                 0x8C8Eu
#define GL_TRANSFORM_FEEDBACK_BUFFER_BINDING         0x8C8Fu
#define GL_STENCIL_BACK_REF                          0x8CA3u
#define GL_STENCIL_BACK_VALUE_MASK                   0x8CA4u
#define GL_STENCIL_BACK_WRITEMASK                    0x8CA5u
#define GL_FRAMEBUFFER_BINDING                       0x8CA6u
#define GL_RENDERBUFFER_BINDING                      0x8CA7u
#define GL_READ_FRAMEBUFFER                          0x8CA8u
#define GL_DRAW_FRAMEBUFFER                          0x8CA9u
#define GL_READ_FRAMEBUFFER_BINDING                  0x8CAAu
#define GL_RENDERBUFFER_SAMPLES                      0x8CABu
#define GL_DEPTH_COMPONENT32F                        0x8CACu
#define GL_DEPTH32F_STENCIL8                         0x8CADu
#define GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE        0x8CD0u
#define GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME        0x8CD1u
#define GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL      0x8CD2u
#define GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE 0x8CD3u
#define GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LAYER      0x8CD4u
#define GL_FRAMEBUFFER_UNSUPPORTED                   0x8CDDu
#define GL_MAX_COLOR_ATTACHMENTS                     0x8CDFu
#define GL_COLOR_ATTACHMENT0                         0x8CE0u
#define GL_COLOR_ATTACHMENT1                         0x8CE1u
#define GL_COLOR_ATTACHMENT15                        0x8CEFu
#define GL_DEPTH_ATTACHMENT                          0x8D00u
#define GL_STENCIL_ATTACHMENT                        0x8D20u
#define GL_FRAMEBUFFER                               0x8D40u
#define GL_RENDERBUFFER                              0x8D41u
#define GL_RENDERBUFFER_INTERNAL_FORMAT              0x8D44u
#define GL_STENCIL_INDEX8                            0x8D48u
#define GL_MAX_SAMPLES                               0x8D57u
#define GL_RGB565                                    0x8D62u
#define GL_PRIMITIVE_RESTART_FIXED_INDEX             0x8D69u
#define GL_MAX_ELEMENT_INDEX                         0x8D6Bu
#define GL_RGBA32UI                                  0x8D70u
#define GL_RGBA16UI                                  0x8D76u
#define GL_RGBA8UI                                   0x8D7Cu
#define GL_RGBA32I                                   0x8D82u
#define GL_RGBA16I                                   0x8D88u
#define GL_RGBA8I                                    0x8D8Eu
#define GL_UNSIGNED_INT_VEC2                         0x8DC6u
#define GL_UNSIGNED_INT_VEC3                         0x8DC7u
#define GL_UNSIGNED_INT_VEC4                         0x8DC8u
#define GL_MAX_VERTEX_UNIFORM_VECTORS                0x8DFBu
#define GL_MAX_VARYING_VECTORS                       0x8DFCu
#define GL_MAX_FRAGMENT_UNIFORM_VECTORS              0x8DFDu
#define GL_TRANSFORM_FEEDBACK                        0x8E22u
#define GL_TRANSFORM_FEEDBACK_PAUSED                 0x8E23u
#define GL_TRANSFORM_FEEDBACK_ACTIVE                 0x8E24u
#define GL_TRANSFORM_FEEDBACK_BINDING                0x8E25u
#define GL_COPY_READ_BUFFER_BINDING                  0x8F36u
#define GL_COPY_WRITE_BUFFER_BINDING                 0x8F37u
#define GL_GPU_DISJOINT_EXT                          0x8FBBu
#define GL_RGB10_A2UI                                0x906Fu
#define GL_MAX_SERVER_WAIT_TIMEOUT                   0x9111u
#define GL_WAIT_FAILED                               0x911Du
#define GL_MAX_VERTEX_OUTPUT_COMPONENTS              0x9122u
#define GL_MAX_FRAGMENT_INPUT_COMPONENTS             0x9125u
#define GL_UNPACK_FLIP_Y_WEBGL                       0x9240u
#define GL_UNPACK_PREMULTIPLY_ALPHA_WEBGL            0x9241u
#define GL_UNPACK_COLORSPACE_CONVERSION_WEBGL        0x9243u
#define GL_UNMASKED_VENDOR_WEBGL                     0x9245u
#define GL_UNMASKED_RENDERER_WEBGL                   0x9246u
#define GL_MAX_CLIENT_WAIT_TIMEOUT_WEBGL             0x9247u

#define WGL_MAX_WAIT_TIMEOUT_NS                      UINT64_C(1000000000)

/* ==========================================================================
 * WebGL Wrapper Classes & Per-Context / Per-Realm State
 * ========================================================================== */
typedef enum {
    WGL_OBJ_BUFFER = 0,
    WGL_OBJ_FRAMEBUFFER,
    WGL_OBJ_PROGRAM,
    WGL_OBJ_RENDERBUFFER,
    WGL_OBJ_SHADER,
    WGL_OBJ_TEXTURE,
    WGL_OBJ_VAO,
    WGL_OBJ_QUERY,
    WGL_OBJ_SAMPLER,
    WGL_OBJ_SYNC,
    WGL_OBJ_XFB,
    WGL_OBJ_KIND_COUNT
} WglObjKind;

typedef struct {
    WglObjKind kind;
    uint32_t   ctx_id;
    uint64_t   ctx_epoch;
    X3dGLuint  id;
    X3dGLsync  sync;
    uint32_t   link_epoch;
    X3dGLuint  attached_vs_id;
    X3dGLuint  attached_fs_id;
    bool       deleted;
} ScriptWebGLObj;

typedef struct {
    uint32_t  ctx_id;
    uint64_t  ctx_epoch;
    X3dGLuint program_id;
    uint32_t  program_link_epoch;
    X3dGLint  location;
    X3dGLenum gl_type;
} ScriptWebGLUniformLoc;

typedef struct {
    char      name[256];
    X3dGLint  size;
    X3dGLenum type;
} ScriptWebGLActiveInfo;

typedef struct {
    X3dGLint range_min;
    X3dGLint range_max;
    X3dGLint precision;
} ScriptWebGLPrecisionFmt;

typedef struct {
    X3dGLuint buf_id;
    int64_t   offset;
    int64_t   size;
} WglIndexedBufSlot;

typedef struct {
    WglIndexedBufSlot bindings[8];
} WglXfbState;

typedef struct {
    JSValue  *items;
    uint32_t  cap;
} WglObjTable;

typedef struct {
    JSValue           canvas;
    AsterScript      *script;
    uint32_t          ctx_id;
    uint64_t          ctx_epoch;
    bool              is_webgl2;
    bool              was_lost;
    X3dGLuint         epoch_sentinel_rbo;
    uint8_t           power_pref;         /* 0=default, 1=low-power, 2=high-performance */
    bool              desynchronized;
    bool              xr_compatible;
    uint8_t           draw_color_space;   /* 0=srgb, 1=display-p3 */
    uint8_t           unpack_color_space; /* 0=srgb, 1=display-p3 */
    uint32_t          next_link_epoch;
    uint32_t         *prog_link_epochs;
    uint32_t          prog_epoch_cap;
    uint8_t           generic_attrib_kind[16]; /* 0=float, 1=sint, 2=uint */
    WglIndexedBufSlot ubo_bindings[16];
    WglIndexedBufSlot default_xfb_bindings[8];
    WglXfbState      *xfb_states;
    uint32_t          xfb_state_cap;
    WglObjTable       tables[WGL_OBJ_KIND_COUNT];
} ScriptWebGLCtx;

typedef struct {
    uint32_t next_ctx_id;
    JSAtom   ctx_cache_atom;
    JSValue  dataview_ctor;
    JSValue  gl1_proto;
    JSValue  gl2_proto;
} ScriptWebGLBinding;

static JSClassID wgl_ctx1_class;
static JSClassID wgl_ctx2_class;
static JSClassID wgl_base_obj_class;
static JSClassID wgl_obj_classes[WGL_OBJ_KIND_COUNT];
static JSClassID wgl_uniloc_class;
static JSClassID wgl_active_info_class;
static JSClassID wgl_prec_fmt_class;

/* ==========================================================================
 * Finalizers, GC Marking, Error Latching & Context Epoch Synchronization
 * ========================================================================== */

static void wgl_clear_ctx_caches_rt(JSRuntime *rt, ScriptWebGLCtx *c)
{
    for (int k = 0; k < (int)WGL_OBJ_KIND_COUNT; ++k) {
        WglObjTable *t = &c->tables[k];
        if (t->items) {
            for (uint32_t i = 0; i < t->cap; ++i) {
                if (!JS_IsUndefined(t->items[i])) {
                    ScriptWebGLObj *o = JS_GetOpaque(t->items[i], wgl_obj_classes[k]);
                    if (o) o->deleted = true;
                    JS_FreeValueRT(rt, t->items[i]);
                    t->items[i] = JS_UNDEFINED;
                }
            }
            js_free_rt(rt, t->items);
            t->items = NULL;
            t->cap = 0;
        }
    }
    if (c->prog_link_epochs) {
        js_free_rt(rt, c->prog_link_epochs);
        c->prog_link_epochs = NULL;
        c->prog_epoch_cap = 0;
    }
    if (c->xfb_states) {
        js_free_rt(rt, c->xfb_states);
        c->xfb_states = NULL;
        c->xfb_state_cap = 0;
    }
    memset(c->generic_attrib_kind, 0, sizeof(c->generic_attrib_kind));
    memset(c->ubo_bindings, 0, sizeof(c->ubo_bindings));
    memset(c->default_xfb_bindings, 0, sizeof(c->default_xfb_bindings));
}

static void wgl_ctx_finalize(JSRuntime *rt, JSValue val)
{
    ScriptWebGLCtx *c = JS_GetOpaque(val, wgl_ctx1_class);
    if (!c) c = JS_GetOpaque(val, wgl_ctx2_class);
    if (!c) return;
    wgl_clear_ctx_caches_rt(rt, c);
    JS_FreeValueRT(rt, c->canvas);
    js_free_rt(rt, c);
}

static void wgl_ctx_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark)
{
    ScriptWebGLCtx *c = JS_GetOpaque(val, wgl_ctx1_class);
    if (!c) c = JS_GetOpaque(val, wgl_ctx2_class);
    if (!c) return;
    JS_MarkValue(rt, c->canvas, mark);
    for (int k = 0; k < (int)WGL_OBJ_KIND_COUNT; ++k) {
        WglObjTable *t = &c->tables[k];
        for (uint32_t i = 0; i < t->cap; ++i) {
            if (!JS_IsUndefined(t->items[i])) {
                JS_MarkValue(rt, t->items[i], mark);
            }
        }
    }
}

static void wgl_obj_finalize(JSRuntime *rt, JSValue val)
{
    for (int k = 0; k < (int)WGL_OBJ_KIND_COUNT; ++k) {
        ScriptWebGLObj *o = JS_GetOpaque(val, wgl_obj_classes[k]);
        if (o) {
            js_free_rt(rt, o);
            return;
        }
    }
}

static void wgl_uniloc_finalize(JSRuntime *rt, JSValue val)
{
    ScriptWebGLUniformLoc *u = JS_GetOpaque(val, wgl_uniloc_class);
    if (u) js_free_rt(rt, u);
}

static void wgl_active_info_finalize(JSRuntime *rt, JSValue val)
{
    ScriptWebGLActiveInfo *a = JS_GetOpaque(val, wgl_active_info_class);
    if (a) js_free_rt(rt, a);
}

static void wgl_prec_fmt_finalize(JSRuntime *rt, JSValue val)
{
    ScriptWebGLPrecisionFmt *p = JS_GetOpaque(val, wgl_prec_fmt_class);
    if (p) js_free_rt(rt, p);
}

static void wgl_set_gl_error(X3dGlContext *gl, X3dGLenum err)
{
    if (!gl || x3d_gl_is_context_lost(gl)) return;
    if (err == GL_INVALID_ENUM) {
        x3d_gl_enable(gl, 0xFFFFFFFFu);
    } else if (err == GL_INVALID_VALUE) {
        x3d_gl_line_width(gl, -1.0f);
    } else if (err == GL_INVALID_OPERATION) {
        x3d_gl_depth_range(gl, 1.0f, 0.0f);
    }
}

static void wgl_mark_if_default_fbo(X3dGlContext *gl, AsterNode *canvas_node)
{
    if (!gl || !canvas_node || x3d_gl_is_context_lost(gl)) return;
    X3dGLint fbo = 0;
    x3d_gl_get_integerv(gl, GL_FRAMEBUFFER_BINDING, &fbo);
    if (fbo == 0) {
        dom_canvas_3d_mark_dirty(canvas_node);
    }
}

static void wgl_sync_epoch(JSContext *ctx, ScriptWebGLCtx *c, X3dGlContext *gl)
{
    if (!c || !gl) return;
    if (x3d_gl_is_context_lost(gl)) {
        if (!c->was_lost) {
            c->was_lost = true;
            c->ctx_epoch++;
            c->epoch_sentinel_rbo = 0u;
            wgl_clear_ctx_caches_rt(JS_GetRuntime(ctx), c);
        }
        return;
    }
    if (c->was_lost || (c->epoch_sentinel_rbo != 0u && !x3d_gl_is_renderbuffer(gl, c->epoch_sentinel_rbo))) {
        if (!c->was_lost) {
            c->ctx_epoch++;
            wgl_clear_ctx_caches_rt(JS_GetRuntime(ctx), c);
        }
        c->was_lost = false;
        c->epoch_sentinel_rbo = x3d_gl_create_renderbuffer(gl);
    } else if (c->epoch_sentinel_rbo == 0u) {
        c->epoch_sentinel_rbo = x3d_gl_create_renderbuffer(gl);
    }
}

static ScriptWebGLCtx *wgl_get_ctx(JSContext *ctx, JSValueConst this_val, bool require_webgl2,
                                   AsterNode **out_canvas, X3dGlContext **out_gl)
{
    ScriptWebGLCtx *c = NULL;
    if (!require_webgl2) {
        c = JS_GetOpaque(this_val, wgl_ctx1_class);
        if (!c) c = JS_GetOpaque(this_val, wgl_ctx2_class);
        if (!c) {
            JS_ThrowTypeError(ctx, "Illegal WebGLRenderingContext receiver");
            return NULL;
        }
    } else {
        c = JS_GetOpaque2(ctx, this_val, wgl_ctx2_class);
        if (!c) return NULL;
    }
    AsterNode *n = script_node(ctx, c->canvas);
    if (!n || !n->canvas_3d || !n->canvas_3d->gl) {
        JS_ThrowTypeError(ctx, "Detached WebGL canvas receiver");
        return NULL;
    }
    X3dGlContext *gl = n->canvas_3d->gl;
    wgl_sync_epoch(ctx, c, gl);
    if (out_canvas) *out_canvas = n;
    if (out_gl) *out_gl = gl;
    return c;
}

X3dGlContext *script_webgl_unwrap(JSContext *ctx, JSValueConst this_val,
                                  AsterNode **out_canvas, bool *out_is_webgl2)
{
    AsterNode *n = NULL;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, &n, &gl);
    if (!c) return NULL;
    if (out_canvas) *out_canvas = n;
    if (out_is_webgl2) *out_is_webgl2 = c->is_webgl2;
    return gl;
}

/* ==========================================================================
 * WebGLObject Handle Caching, Wrapping & Unwrapping
 * ========================================================================== */

typedef enum {
    WGL_UNWRAP_USE = 0,
    WGL_UNWRAP_DELETE = 1,
    WGL_UNWRAP_IS = 2
} WglUnwrapMode;

static bool wgl_table_ensure(JSContext *ctx, WglObjTable *t, uint32_t id)
{
    if (id < t->cap) return true;
    uint32_t ncap = t->cap ? t->cap * 2u : 32u;
    while (ncap <= id) ncap *= 2u;
    JSValue *ni = (JSValue *)js_realloc(ctx, t->items, (size_t)ncap * sizeof(JSValue));
    if (!ni) return false;
    for (uint32_t i = t->cap; i < ncap; ++i) ni[i] = JS_UNDEFINED;
    t->items = ni;
    t->cap = ncap;
    return true;
}

static void wgl_invalidate_slot(JSContext *ctx, ScriptWebGLCtx *c, WglObjKind kind, X3dGLuint id)
{
    WglObjTable *t = &c->tables[kind];
    if (id < t->cap && !JS_IsUndefined(t->items[id])) {
        ScriptWebGLObj *old_o = JS_GetOpaque(t->items[id], wgl_obj_classes[kind]);
        if (old_o) old_o->deleted = true;
        JS_FreeValue(ctx, t->items[id]);
        t->items[id] = JS_UNDEFINED;
    }
}

static JSValue wgl_wrap_handle(JSContext *ctx, ScriptWebGLCtx *c, WglObjKind kind,
                               X3dGLuint id, bool force_fresh)
{
    if (!c || id == 0u) return JS_NULL;
    WglObjTable *t = &c->tables[kind];
    if (!force_fresh && id < t->cap && !JS_IsUndefined(t->items[id])) {
        return JS_DupValue(ctx, t->items[id]);
    }
    if (force_fresh) {
        wgl_invalidate_slot(ctx, c, kind, id);
    }
    if (!wgl_table_ensure(ctx, t, id)) return JS_EXCEPTION;

    JSValue obj = JS_NewObjectClass(ctx, (int)wgl_obj_classes[kind]);
    if (JS_IsException(obj)) return obj;
    ScriptWebGLObj *o = (ScriptWebGLObj *)js_mallocz(ctx, sizeof(*o));
    if (!o) {
        JS_FreeValue(ctx, obj);
        return JS_EXCEPTION;
    }
    o->kind = kind;
    o->ctx_id = c->ctx_id;
    o->ctx_epoch = c->ctx_epoch;
    o->id = id;
    JS_SetOpaque(obj, o);
    t->items[id] = JS_DupValue(ctx, obj);
    return obj;
}

static X3dGLuint wgl_unwrap_handle(JSContext *ctx, ScriptWebGLCtx *c, X3dGlContext *gl,
                                   WglObjKind kind, JSValueConst val,
                                   WglUnwrapMode mode, ScriptWebGLObj **out_obj, bool *out_valid)
{
    if (out_obj) *out_obj = NULL;
    if (JS_IsNull(val) || JS_IsUndefined(val)) {
        *out_valid = (mode == WGL_UNWRAP_USE);
        return 0u;
    }
    ScriptWebGLObj *o = JS_GetOpaque(val, wgl_obj_classes[kind]);
    if (!o) {
        JS_ThrowTypeError(ctx, "Invalid WebGLObject argument type");
        *out_valid = false;
        return 0u;
    }
    if (x3d_gl_is_context_lost(gl)) {
        *out_valid = false;
        return 0u;
    }
    if (o->ctx_id != c->ctx_id) {
        if (mode != WGL_UNWRAP_IS) wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        *out_valid = false;
        return 0u;
    }
    if (o->ctx_epoch != c->ctx_epoch || o->deleted) {
        if (mode == WGL_UNWRAP_USE) wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        *out_valid = false;
        return 0u;
    }
    if (out_obj) *out_obj = o;
    *out_valid = true;
    return o->id;
}

JSValue script_webgl_wrap_tex(JSContext *ctx, JSValueConst this_val, X3dGLuint tex_id)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (tex_id == 0u || x3d_gl_is_context_lost(gl)) return JS_NULL;
    bool fresh = !x3d_gl_is_texture(gl, tex_id);
    return wgl_wrap_handle(ctx, c, WGL_OBJ_TEXTURE, tex_id, fresh);
}

static X3dGLuint wgl_unwrap_shared_ext(JSContext *ctx, JSValueConst this_val,
                                       WglObjKind kind, JSValueConst obj_val, bool *out_valid)
{
    if (out_valid) *out_valid = false;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return 0u;
    if (JS_IsNull(obj_val) || JS_IsUndefined(obj_val)) {
        if (out_valid) *out_valid = true;
        return 0u;
    }
    ScriptWebGLObj *o = JS_GetOpaque(obj_val, wgl_obj_classes[kind]);
    if (!o) {
        JS_ThrowTypeError(ctx, "Invalid WebGLObject argument");
        return 0u;
    }
    if (x3d_gl_is_context_lost(gl)) return 0u;
    if (o->ctx_id != c->ctx_id) {
        wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        return 0u;
    }
    if (o->ctx_epoch != c->ctx_epoch || o->deleted) {
        if (out_valid) *out_valid = true;
        return 0xFFFFFFFFu;
    }
    if (out_valid) *out_valid = true;
    return o->id;
}

X3dGLuint script_webgl_unwrap_tex(JSContext *ctx, JSValueConst this_val, JSValueConst tex_obj, bool *out_valid)
{
    return wgl_unwrap_shared_ext(ctx, this_val, WGL_OBJ_TEXTURE, tex_obj, out_valid);
}

JSValue script_webgl_wrap_vao(JSContext *ctx, JSValueConst this_val, X3dGLuint vao_id)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (vao_id == 0u || x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLint cur_vao = 0;
    x3d_gl_get_integerv(gl, GL_VERTEX_ARRAY_BINDING, &cur_vao);
    bool fresh = ((X3dGLuint)cur_vao != vao_id);
    return wgl_wrap_handle(ctx, c, WGL_OBJ_VAO, vao_id, fresh);
}

X3dGLuint script_webgl_unwrap_vao(JSContext *ctx, JSValueConst this_val, JSValueConst vao_obj, bool *out_valid)
{
    return wgl_unwrap_shared_ext(ctx, this_val, WGL_OBJ_VAO, vao_obj, out_valid);
}

JSValue script_webgl_wrap_query(JSContext *ctx, JSValueConst this_val, X3dGLuint q_id)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (q_id == 0u || x3d_gl_is_context_lost(gl)) return JS_NULL;
    bool fresh = !x3d_gl_is_query(gl, q_id);
    return wgl_wrap_handle(ctx, c, WGL_OBJ_QUERY, q_id, fresh);
}

X3dGLuint script_webgl_unwrap_query(JSContext *ctx, JSValueConst this_val, JSValueConst q_obj, bool *out_valid)
{
    return wgl_unwrap_shared_ext(ctx, this_val, WGL_OBJ_QUERY, q_obj, out_valid);
}

/* ==========================================================================
 * BufferSource / ArrayBuffer / TypedArray / DataView Slice Helpers
 * ========================================================================== */

static bool wgl_extract_buffer_raw(JSContext *ctx, JSValueConst val,
                                   uint32_t elem_offset, uint32_t elem_length,
                                   bool has_offset, bool has_length,
                                   uint8_t **out_ptr, size_t *out_byte_len)
{
    static uint8_t s_empty_byte = 0;
    if (out_ptr) *out_ptr = NULL;
    if (out_byte_len) *out_byte_len = 0;
    if (!JS_IsObject(val)) {
        JS_ThrowTypeError(ctx, "Expected BufferSource");
        return false;
    }

    uint8_t *ab_ptr = NULL;
    size_t ab_size = 0;
    size_t view_off = 0;
    size_t view_len = 0;
    size_t bpe = 1;

    if (JS_GetTypedArrayType(val) >= 0) {
        JSValue ab = JS_GetTypedArrayBuffer(ctx, val, &view_off, &view_len, &bpe);
        if (JS_IsException(ab)) return false;
        ab_ptr = JS_GetArrayBuffer(ctx, &ab_size, ab);
        JS_FreeValue(ctx, ab);
        if (JS_HasException(ctx)) return false;
    } else if (JS_IsArrayBuffer(val)) {
        if (has_offset || has_length) {
            JS_ThrowTypeError(ctx, "Expected ArrayBufferView for offset/length overload");
            return false;
        }
        ab_ptr = JS_GetArrayBuffer(ctx, &ab_size, val);
        if (JS_HasException(ctx)) return false;
        view_off = 0;
        view_len = ab_size;
        bpe = 1;
    } else {
        AsterScript *s = script_context(ctx);
        ScriptWebGLBinding *wb = s ? (ScriptWebGLBinding *)s->webgl_binding : NULL;
        int is_dv = (wb && !JS_IsUndefined(wb->dataview_ctor))
                        ? JS_IsInstanceOf(ctx, val, wb->dataview_ctor)
                        : 0;
        if (is_dv < 0) return false;
        if (is_dv > 0) {
            JSValue ab = JS_GetPropertyStr(ctx, val, "buffer");
            if (JS_IsException(ab)) return false;
            JSValue joff = JS_GetPropertyStr(ctx, val, "byteOffset");
            if (JS_IsException(joff)) { JS_FreeValue(ctx, ab); return false; }
            JSValue jlen = JS_GetPropertyStr(ctx, val, "byteLength");
            if (JS_IsException(jlen)) { JS_FreeValue(ctx, joff); JS_FreeValue(ctx, ab); return false; }
            uint32_t uoff = 0, ulen = 0;
            int rc1 = JS_ToUint32(ctx, &uoff, joff);
            int rc2 = (rc1 == 0) ? JS_ToUint32(ctx, &ulen, jlen) : -1;
            JS_FreeValue(ctx, joff);
            JS_FreeValue(ctx, jlen);
            if (rc1 < 0 || rc2 < 0) { JS_FreeValue(ctx, ab); return false; }
            ab_ptr = JS_GetArrayBuffer(ctx, &ab_size, ab);
            JS_FreeValue(ctx, ab);
            if (JS_HasException(ctx)) return false;
            view_off = (size_t)uoff;
            view_len = (size_t)ulen;
            bpe = 1;
        } else {
            if (has_offset || has_length) {
                JS_ThrowTypeError(ctx, "Expected ArrayBufferView");
                return false;
            }
            ab_ptr = JS_GetArrayBuffer(ctx, &ab_size, val);
            if (JS_HasException(ctx)) return false;
            view_off = 0;
            view_len = ab_size;
            bpe = 1;
        }
    }

    if (view_off > ab_size || view_len > ab_size - view_off || bpe == 0) {
        JS_ThrowTypeError(ctx, "Invalid buffer view bounds");
        return false;
    }
    if (!ab_ptr) ab_ptr = &s_empty_byte;

    size_t total_elems = view_len / bpe;
    size_t e_off = has_offset ? (size_t)elem_offset : 0u;
    if (e_off > total_elems) return false;
    size_t e_len = (!has_length || elem_length == 0u)
                       ? (total_elems - e_off)
                       : (size_t)elem_length;
    if (e_len > total_elems - e_off) return false;

    if (out_ptr) *out_ptr = ab_ptr + view_off + e_off * bpe;
    if (out_byte_len) *out_byte_len = e_len * bpe;
    return true;
}

bool script_webgl_buffer_slice(JSContext *ctx, JSValueConst val,
                               uint32_t src_elem_offset, uint32_t src_elem_length,
                               bool has_offset, bool has_length,
                               const uint8_t **out_ptr, size_t *out_byte_len)
{
    uint8_t *p = NULL;
    if (!wgl_extract_buffer_raw(ctx, val, src_elem_offset, src_elem_length,
                                has_offset, has_length, &p, out_byte_len)) {
        if (out_ptr) *out_ptr = NULL;
        return false;
    }
    if (out_ptr) *out_ptr = p;
    return true;
}

bool script_webgl_buffer_mut_slice(JSContext *ctx, JSValueConst val,
                                   uint32_t dst_elem_offset, uint32_t dst_elem_length,
                                   bool has_offset, bool has_length,
                                   uint8_t **out_ptr, size_t *out_byte_len)
{
    return wgl_extract_buffer_raw(ctx, val, dst_elem_offset, dst_elem_length,
                                  has_offset, has_length, out_ptr, out_byte_len);
}

static JSValue wgl_new_typed_copy(JSContext *ctx, const void *data, uint32_t count,
                                  size_t elem_bytes, JSTypedArrayEnum kind)
{
    if (count == 0u) {
        JSValueConst z = JS_NewInt32(ctx, 0);
        return JS_NewTypedArray(ctx, 1, &z, kind);
    }
    JSValue ab = JS_NewArrayBufferCopy(ctx, (const uint8_t *)data, (size_t)count * elem_bytes);
    if (JS_IsException(ab)) return JS_EXCEPTION;
    JSValueConst arg = ab;
    JSValue ta = JS_NewTypedArray(ctx, 1, &arg, kind);
    JS_FreeValue(ctx, ab);
    return ta;
}

static JSValue wgl_new_i32_array(JSContext *ctx, const X3dGLint *vals, uint32_t count)
{
    return wgl_new_typed_copy(ctx, vals, count, sizeof(X3dGLint), JS_TYPED_ARRAY_INT32);
}

static JSValue wgl_new_u32_array(JSContext *ctx, const X3dGLuint *vals, uint32_t count)
{
    return wgl_new_typed_copy(ctx, vals, count, sizeof(X3dGLuint), JS_TYPED_ARRAY_UINT32);
}

static JSValue wgl_new_f32_array(JSContext *ctx, const float *vals, uint32_t count)
{
    return wgl_new_typed_copy(ctx, vals, count, sizeof(float), JS_TYPED_ARRAY_FLOAT32);
}

static JSValue wgl_new_bool_array(JSContext *ctx, const X3dGLint *vals, uint32_t count)
{
    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) return arr;
    for (uint32_t i = 0; i < count; ++i) {
        if (JS_DefinePropertyValueUint32(ctx, arr, i, JS_NewBool(ctx, vals[i] != 0), JS_PROP_C_W_E) < 0) {
            JS_FreeValue(ctx, arr);
            return JS_EXCEPTION;
        }
    }
    return arr;
}

/* ==========================================================================
 * WebGLActiveInfo, WebGLShaderPrecisionFormat & Context Properties
 * ========================================================================== */

static JSValue wgl_make_active_info(JSContext *ctx, const char *name, X3dGLint size, X3dGLenum type)
{
    JSValue obj = JS_NewObjectClass(ctx, (int)wgl_active_info_class);
    if (JS_IsException(obj)) return obj;
    ScriptWebGLActiveInfo *a = (ScriptWebGLActiveInfo *)js_mallocz(ctx, sizeof(*a));
    if (!a) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    snprintf(a->name, sizeof(a->name), "%s", name ? name : "");
    a->size = size;
    a->type = type;
    JS_SetOpaque(obj, a);
    return obj;
}

static JSValue wgl_active_info_get(JSContext *ctx, JSValueConst this_val, int magic)
{
    ScriptWebGLActiveInfo *a = JS_GetOpaque2(ctx, this_val, wgl_active_info_class);
    if (!a) return JS_EXCEPTION;
    if (magic == 0) return JS_NewString(ctx, a->name);
    if (magic == 1) return JS_NewInt32(ctx, a->size);
    return JS_NewUint32(ctx, a->type);
}

static JSValue wgl_make_prec_fmt(JSContext *ctx, X3dGLint rmin, X3dGLint rmax, X3dGLint prec)
{
    JSValue obj = JS_NewObjectClass(ctx, (int)wgl_prec_fmt_class);
    if (JS_IsException(obj)) return obj;
    ScriptWebGLPrecisionFmt *p = (ScriptWebGLPrecisionFmt *)js_mallocz(ctx, sizeof(*p));
    if (!p) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    p->range_min = rmin;
    p->range_max = rmax;
    p->precision = prec;
    JS_SetOpaque(obj, p);
    return obj;
}

static JSValue wgl_prec_fmt_get(JSContext *ctx, JSValueConst this_val, int magic)
{
    ScriptWebGLPrecisionFmt *p = JS_GetOpaque2(ctx, this_val, wgl_prec_fmt_class);
    if (!p) return JS_EXCEPTION;
    if (magic == 0) return JS_NewInt32(ctx, p->range_min);
    if (magic == 1) return JS_NewInt32(ctx, p->range_max);
    return JS_NewInt32(ctx, p->precision);
}

static JSValue wgl_canvas_get(JSContext *ctx, JSValueConst this_val)
{
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, NULL);
    return c ? JS_DupValue(ctx, c->canvas) : JS_EXCEPTION;
}

static JSValue wgl_drawing_buf_dim_get(JSContext *ctx, JSValueConst this_val, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    uint32_t w = 0, h = 0;
    x3d_gl_get_drawing_buffer_size(gl, &w, &h);
    return JS_NewInt32(ctx, (int32_t)(magic ? h : w));
}

static JSValue wgl_colorspace_get(JSContext *ctx, JSValueConst this_val, int magic)
{
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, NULL);
    if (!c) return JS_EXCEPTION;
    uint8_t v = magic ? c->unpack_color_space : c->draw_color_space;
    return JS_NewString(ctx, v == 1u ? "display-p3" : "srgb");
}

static JSValue wgl_colorspace_set(JSContext *ctx, JSValueConst this_val, JSValueConst val, int magic)
{
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, NULL);
    if (!c) return JS_EXCEPTION;
    const char *s = JS_ToCString(ctx, val);
    if (!s) return JS_EXCEPTION;
    uint8_t parsed = 255u;
    if (strcmp(s, "srgb") == 0) parsed = 0u;
    else if (strcmp(s, "display-p3") == 0) parsed = 1u;
    JS_FreeCString(ctx, s);
    if (parsed != 255u) {
        if (magic) c->unpack_color_space = parsed;
        else c->draw_color_space = parsed;
    }
    return JS_UNDEFINED;
}

static JSValue wgl_get_context_attributes(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    const X3dGlConfig *cfg = x3d_gl_get_config(gl);
    if (!cfg) return JS_NULL;

    X3dGLint samples = 0;
    x3d_gl_get_integerv(gl, GL_SAMPLES, &samples);
    static const char *const k_prefs[3] = { "default", "low-power", "high-performance" };
    uint8_t pref = c->power_pref & 3u;

    JSValue obj = JS_NewObject(ctx);
    if (JS_IsException(obj)) return obj;
    JS_DefinePropertyValueStr(ctx, obj, "alpha", JS_NewBool(ctx, cfg->alpha), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(ctx, obj, "depth", JS_NewBool(ctx, cfg->depth), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(ctx, obj, "stencil", JS_NewBool(ctx, cfg->stencil), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(ctx, obj, "antialias", JS_NewBool(ctx, samples > 1), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(ctx, obj, "premultipliedAlpha", JS_NewBool(ctx, cfg->premultiplied_alpha), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(ctx, obj, "preserveDrawingBuffer", JS_NewBool(ctx, cfg->preserve_drawing_buffer), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(ctx, obj, "powerPreference", JS_NewString(ctx, k_prefs[pref < 3u ? pref : 0u]), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(ctx, obj, "failIfMajorPerformanceCaveat", JS_NewBool(ctx, cfg->fail_if_major_performance_caveat), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(ctx, obj, "desynchronized", JS_NewBool(ctx, c->desynchronized), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(ctx, obj, "xrCompatible", JS_NewBool(ctx, c->xr_compatible), JS_PROP_C_W_E);
    return obj;
}

static JSValue wgl_is_context_lost(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    return JS_NewBool(ctx, x3d_gl_is_context_lost(gl));
}

static JSValue wgl_get_error(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    return JS_NewUint32(ctx, x3d_gl_get_error(gl));
}

static JSValue wgl_flush_finish(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (magic) x3d_gl_finish(gl);
    else x3d_gl_flush(gl);
    return JS_UNDEFINED;
}

/* ==========================================================================
 * Core GL State & Clear Operations
 * ========================================================================== */

static JSValue wgl_cap_op(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t cap = 0;
    if (JS_ToUint32(ctx, &cap, argv[0]) < 0) return JS_EXCEPTION;
    if (magic == 0) { x3d_gl_enable(gl, cap); return JS_UNDEFINED; }
    if (magic == 1) { x3d_gl_disable(gl, cap); return JS_UNDEFINED; }
    return JS_NewBool(ctx, x3d_gl_is_enabled(gl, cap));
}

static JSValue wgl_enum1_op(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, magic == 4, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t v = 0;
    if (JS_ToUint32(ctx, &v, argv[0]) < 0) return JS_EXCEPTION;
    switch (magic) {
        case 0: x3d_gl_blend_equation(gl, v); break;
        case 1: x3d_gl_cull_face(gl, v); break;
        case 2: x3d_gl_depth_func(gl, v); break;
        case 3: x3d_gl_front_face(gl, v); break;
        case 4: x3d_gl_read_buffer(gl, v); break;
        default: x3d_gl_stencil_mask(gl, v); break;
    }
    return JS_UNDEFINED;
}

static JSValue wgl_enum2_op(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t a = 0, b = 0;
    if (JS_ToUint32(ctx, &a, argv[0]) < 0 || JS_ToUint32(ctx, &b, argv[1]) < 0) return JS_EXCEPTION;
    if (magic == 0) x3d_gl_blend_equation_separate(gl, a, b);
    else if (magic == 1) x3d_gl_blend_func(gl, a, b);
    else if (magic == 2) x3d_gl_stencil_mask_separate(gl, a, b);
    else {
        if (!c->is_webgl2 && a == GL_FRAGMENT_SHADER_DERIVATIVE_HINT &&
            script_webgl_ext_enabled(ctx, this_val, "OES_standard_derivatives")) {
            if (x3d_gl_is_context_lost(gl)) return JS_UNDEFINED;
            if (b != GL_DONT_CARE && b != GL_FASTEST && b != GL_NICEST) {
                wgl_set_gl_error(gl, GL_INVALID_ENUM);
            } else {
                uint8_t code = (b == GL_FASTEST) ? 1u : ((b == GL_NICEST) ? 2u : 0u);
                c->power_pref = (uint8_t)((c->power_pref & 3u) | (code << 4u));
            }
            return JS_UNDEFINED;
        }
        x3d_gl_hint(gl, a, b);
    }
    return JS_UNDEFINED;
}

static JSValue wgl_blend_func_separate(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 4) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t srgb = 0, drgb = 0, sa = 0, da = 0;
    if (JS_ToUint32(ctx, &srgb, argv[0]) < 0 || JS_ToUint32(ctx, &drgb, argv[1]) < 0 ||
        JS_ToUint32(ctx, &sa, argv[2]) < 0 || JS_ToUint32(ctx, &da, argv[3]) < 0) return JS_EXCEPTION;
    x3d_gl_blend_func_separate(gl, srgb, drgb, sa, da);
    return JS_UNDEFINED;
}

static JSValue wgl_float4_op(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 4) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double r, g, b, a;
    if (JS_ToFloat64(ctx, &r, argv[0]) < 0 || JS_ToFloat64(ctx, &g, argv[1]) < 0 ||
        JS_ToFloat64(ctx, &b, argv[2]) < 0 || JS_ToFloat64(ctx, &a, argv[3]) < 0) return JS_EXCEPTION;
    if (magic == 0) x3d_gl_blend_color(gl, (float)r, (float)g, (float)b, (float)a);
    else x3d_gl_clear_color(gl, (float)r, (float)g, (float)b, (float)a);
    return JS_UNDEFINED;
}

static JSValue wgl_float1_op(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double v;
    if (JS_ToFloat64(ctx, &v, argv[0]) < 0) return JS_EXCEPTION;
    if (magic == 0) x3d_gl_clear_depth(gl, (float)v);
    else x3d_gl_line_width(gl, (float)v);
    return JS_UNDEFINED;
}

static JSValue wgl_float2_op(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double a, b;
    if (JS_ToFloat64(ctx, &a, argv[0]) < 0 || JS_ToFloat64(ctx, &b, argv[1]) < 0) return JS_EXCEPTION;
    if (magic == 0) x3d_gl_depth_range(gl, (float)a, (float)b);
    else x3d_gl_polygon_offset(gl, (float)a, (float)b);
    return JS_UNDEFINED;
}

static JSValue wgl_clear_stencil(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    int32_t s = 0;
    if (JS_ToInt32(ctx, &s, argv[0]) < 0) return JS_EXCEPTION;
    x3d_gl_clear_stencil(gl, s);
    return JS_UNDEFINED;
}

static JSValue wgl_clear(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    AsterNode *n = NULL;
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, &n, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t mask = 0;
    if (JS_ToUint32(ctx, &mask, argv[0]) < 0) return JS_EXCEPTION;
    x3d_gl_clear(gl, mask);
    wgl_mark_if_default_fbo(gl, n);
    return JS_UNDEFINED;
}

static JSValue wgl_color_mask(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 4) return JS_ThrowTypeError(ctx, "Not enough arguments");
    int r = JS_ToBool(ctx, argv[0]), g = JS_ToBool(ctx, argv[1]);
    int b = JS_ToBool(ctx, argv[2]), a = JS_ToBool(ctx, argv[3]);
    if ((r | g | b | a) < 0) return JS_EXCEPTION;
    x3d_gl_color_mask(gl, r != 0, g != 0, b != 0, a != 0);
    return JS_UNDEFINED;
}

static JSValue wgl_depth_mask(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    int flag = JS_ToBool(ctx, argv[0]);
    if (flag < 0) return JS_EXCEPTION;
    x3d_gl_depth_mask(gl, flag != 0);
    return JS_UNDEFINED;
}

static JSValue wgl_sample_coverage(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    double val;
    if (JS_ToFloat64(ctx, &val, argv[0]) < 0) return JS_EXCEPTION;
    int inv = JS_ToBool(ctx, argv[1]);
    if (inv < 0) return JS_EXCEPTION;
    x3d_gl_sample_coverage(gl, (float)val, inv != 0);
    return JS_UNDEFINED;
}

static JSValue wgl_rect4_op(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 4) return JS_ThrowTypeError(ctx, "Not enough arguments");
    int32_t x, y, w, h;
    if (JS_ToInt32(ctx, &x, argv[0]) < 0 || JS_ToInt32(ctx, &y, argv[1]) < 0 ||
        JS_ToInt32(ctx, &w, argv[2]) < 0 || JS_ToInt32(ctx, &h, argv[3]) < 0) return JS_EXCEPTION;
    if (magic == 0) x3d_gl_scissor(gl, x, y, w, h);
    else x3d_gl_viewport(gl, x, y, w, h);
    return JS_UNDEFINED;
}

static JSValue wgl_stencil_func(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < (magic ? 4 : 3)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    int base = magic ? 1 : 0;
    uint32_t face = GL_FRONT_AND_BACK, func = 0, mask = 0;
    int32_t ref = 0;
    if (magic && JS_ToUint32(ctx, &face, argv[0]) < 0) return JS_EXCEPTION;
    if (JS_ToUint32(ctx, &func, argv[base]) < 0 ||
        JS_ToInt32(ctx, &ref, argv[base + 1]) < 0 ||
        JS_ToUint32(ctx, &mask, argv[base + 2]) < 0) return JS_EXCEPTION;
    if (magic) x3d_gl_stencil_func_separate(gl, face, func, ref, mask);
    else x3d_gl_stencil_func(gl, func, ref, mask);
    return JS_UNDEFINED;
}

static JSValue wgl_stencil_op(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < (magic ? 4 : 3)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    int base = magic ? 1 : 0;
    uint32_t face = GL_FRONT_AND_BACK, fail = 0, zfail = 0, zpass = 0;
    if (magic && JS_ToUint32(ctx, &face, argv[0]) < 0) return JS_EXCEPTION;
    if (JS_ToUint32(ctx, &fail, argv[base]) < 0 ||
        JS_ToUint32(ctx, &zfail, argv[base + 1]) < 0 ||
        JS_ToUint32(ctx, &zpass, argv[base + 2]) < 0) return JS_EXCEPTION;
    if (magic) x3d_gl_stencil_op_separate(gl, face, fail, zfail, zpass);
    else x3d_gl_stencil_op(gl, fail, zfail, zpass);
    return JS_UNDEFINED;
}

static JSValue wgl_clear_buffer_vec(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    /* magic: 0=fv, 1=iv, 2=uiv */
    AsterNode *n = NULL;
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, &n, &gl)) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t buffer = 0, src_off = 0;
    int32_t drawbuf = 0;
    if (JS_ToUint32(ctx, &buffer, argv[0]) < 0 || JS_ToInt32(ctx, &drawbuf, argv[1]) < 0) return JS_EXCEPTION;
    if (argc > 3 && !JS_IsUndefined(argv[3]) && JS_ToUint32(ctx, &src_off, argv[3]) < 0) return JS_EXCEPTION;
    if (!JS_IsObject(argv[2])) return JS_ThrowTypeError(ctx, "Expected array or TypedArray");

    uint32_t need = (buffer == GL_DEPTH || buffer == GL_STENCIL) ? 1u : 4u;
    int want_ta = (magic == 0) ? JS_TYPED_ARRAY_FLOAT32 : ((magic == 1) ? JS_TYPED_ARRAY_INT32 : JS_TYPED_ARRAY_UINT32);
    if (JS_GetTypedArrayType(argv[2]) == want_ta) {
        const uint8_t *ptr = NULL;
        size_t blen = 0;
        if (!script_webgl_buffer_slice(ctx, argv[2], src_off, need, true, true, &ptr, &blen)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            wgl_set_gl_error(gl, GL_INVALID_VALUE);
            return JS_UNDEFINED;
        }
        if (magic == 0) x3d_gl_clear_bufferfv(gl, buffer, drawbuf, (const float *)ptr);
        else if (magic == 1) x3d_gl_clear_bufferiv(gl, buffer, drawbuf, (const X3dGLint *)ptr);
        else x3d_gl_clear_bufferuiv(gl, buffer, drawbuf, (const X3dGLuint *)ptr);
        wgl_mark_if_default_fbo(gl, n);
        return JS_UNDEFINED;
    }

    JSValue jlen = JS_GetPropertyStr(ctx, argv[2], "length");
    if (JS_IsException(jlen)) return JS_EXCEPTION;
    uint32_t alen = 0;
    int rc = JS_ToUint32(ctx, &alen, jlen);
    JS_FreeValue(ctx, jlen);
    if (rc < 0) return JS_EXCEPTION;
    if (src_off > alen || alen - src_off < need) {
        wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_UNDEFINED;
    }
    float fv[4] = {0};
    X3dGLint iv[4] = {0};
    X3dGLuint uv[4] = {0};
    for (uint32_t i = 0; i < need; ++i) {
        JSValue el = JS_GetPropertyUint32(ctx, argv[2], src_off + i);
        if (JS_IsException(el)) return JS_EXCEPTION;
        int ok = 0;
        if (magic == 0) { double d; ok = JS_ToFloat64(ctx, &d, el); fv[i] = (float)d; }
        else if (magic == 1) ok = JS_ToInt32(ctx, &iv[i], el);
        else ok = JS_ToUint32(ctx, &uv[i], el);
        JS_FreeValue(ctx, el);
        if (ok < 0) return JS_EXCEPTION;
    }
    if (magic == 0) x3d_gl_clear_bufferfv(gl, buffer, drawbuf, fv);
    else if (magic == 1) x3d_gl_clear_bufferiv(gl, buffer, drawbuf, iv);
    else x3d_gl_clear_bufferuiv(gl, buffer, drawbuf, uv);
    wgl_mark_if_default_fbo(gl, n);
    return JS_UNDEFINED;
}

static JSValue wgl_clear_bufferfi(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    AsterNode *n = NULL;
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, &n, &gl)) return JS_EXCEPTION;
    if (argc < 4) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t buffer = 0;
    int32_t drawbuf = 0, stencil = 0;
    double depth = 0.0;
    if (JS_ToUint32(ctx, &buffer, argv[0]) < 0 || JS_ToInt32(ctx, &drawbuf, argv[1]) < 0 ||
        JS_ToFloat64(ctx, &depth, argv[2]) < 0 || JS_ToInt32(ctx, &stencil, argv[3]) < 0) return JS_EXCEPTION;
    x3d_gl_clear_bufferfi(gl, buffer, drawbuf, (float)depth, stencil);
    wgl_mark_if_default_fbo(gl, n);
    return JS_UNDEFINED;
}

/* ==========================================================================
 * Buffer Objects & WebGL 2.0 Uniform Buffer Objects (UBOs)
 * ========================================================================== */

#define WGL_I32_SENTINEL ((X3dGLint)(-2139062143))

static WglIndexedBufSlot *wgl_cur_xfb_slots(JSContext *ctx, ScriptWebGLCtx *c, X3dGlContext *gl)
{
    X3dGLint xfb_id = 0;
    x3d_gl_get_integerv(gl, GL_TRANSFORM_FEEDBACK_BINDING, &xfb_id);
    if (xfb_id <= 0) return c->default_xfb_bindings;
    uint32_t uid = (uint32_t)xfb_id;
    if (uid >= c->xfb_state_cap) {
        uint32_t ncap = c->xfb_state_cap ? c->xfb_state_cap * 2u : 8u;
        while (ncap <= uid) ncap *= 2u;
        WglXfbState *ns = (WglXfbState *)js_realloc(ctx, c->xfb_states, (size_t)ncap * sizeof(WglXfbState));
        if (!ns) return NULL;
        memset(ns + c->xfb_state_cap, 0, (size_t)(ncap - c->xfb_state_cap) * sizeof(WglXfbState));
        c->xfb_states = ns;
        c->xfb_state_cap = ncap;
    }
    return c->xfb_states[uid].bindings;
}

static JSValue wgl_create_buffer(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_buffer(gl);
    return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_BUFFER, id, true) : JS_NULL;
}

static JSValue wgl_delete_buffer(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_BUFFER, argv[0], WGL_UNWRAP_DELETE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    if (c->is_webgl2) {
        X3dGLint xfb_act = 0;
        x3d_gl_get_integerv(gl, GL_TRANSFORM_FEEDBACK_ACTIVE, &xfb_act);
        if (xfb_act) {
            WglIndexedBufSlot *xs = wgl_cur_xfb_slots(ctx, c, gl);
            for (int i = 0; xs && i < 8; ++i) {
                if (xs[i].buf_id == id) {
                    x3d_gl_delete_buffer(gl, id);
                    return JS_UNDEFINED;
                }
            }
        }
    }
    x3d_gl_delete_buffer(gl, id);
    wgl_invalidate_slot(ctx, c, WGL_OBJ_BUFFER, id);
    o->deleted = true;
    for (int i = 0; i < 16; ++i) {
        if (c->ubo_bindings[i].buf_id == id) memset(&c->ubo_bindings[i], 0, sizeof(WglIndexedBufSlot));
    }
    for (int i = 0; i < 8; ++i) {
        if (c->default_xfb_bindings[i].buf_id == id) memset(&c->default_xfb_bindings[i], 0, sizeof(WglIndexedBufSlot));
    }
    for (uint32_t s = 0; s < c->xfb_state_cap; ++s) {
        for (int i = 0; i < 8; ++i) {
            if (c->xfb_states[s].bindings[i].buf_id == id) {
                memset(&c->xfb_states[s].bindings[i], 0, sizeof(WglIndexedBufSlot));
            }
        }
    }
    return JS_UNDEFINED;
}

static JSValue wgl_is_buffer(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_BUFFER, argv[0], WGL_UNWRAP_IS, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
    return JS_NewBool(ctx, x3d_gl_is_buffer(gl, id));
}

static JSValue wgl_bind_buffer(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_BUFFER, argv[1], WGL_UNWRAP_USE, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_bind_buffer(gl, target, id);
    return JS_UNDEFINED;
}

static JSValue wgl_buffer_data(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, usage = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToUint32(ctx, &usage, argv[2]) < 0) return JS_EXCEPTION;

    if (c->is_webgl2 && argc >= 4) {
        uint32_t src_off = 0, src_len = 0;
        bool has_len = (argc >= 5 && !JS_IsUndefined(argv[4]));
        if (JS_ToUint32(ctx, &src_off, argv[3]) < 0) return JS_EXCEPTION;
        if (has_len && JS_ToUint32(ctx, &src_len, argv[4]) < 0) return JS_EXCEPTION;
        const uint8_t *ptr = NULL;
        size_t blen = 0;
        if (!script_webgl_buffer_slice(ctx, argv[1], src_off, src_len, true, has_len, &ptr, &blen)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            wgl_set_gl_error(gl, GL_INVALID_VALUE);
            return JS_UNDEFINED;
        }
        x3d_gl_buffer_data(gl, target, (X3dGLsizeiptr)blen, ptr, usage);
        return JS_UNDEFINED;
    }

    if (JS_IsNull(argv[1])) {
        wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_UNDEFINED;
    }
    if (JS_IsNumber(argv[1])) {
        int64_t sz = 0;
        if (JS_ToInt64(ctx, &sz, argv[1]) < 0) return JS_EXCEPTION;
        x3d_gl_buffer_data(gl, target, (X3dGLsizeiptr)sz, NULL, usage);
        return JS_UNDEFINED;
    }
    const uint8_t *ptr = NULL;
    size_t blen = 0;
    if (!script_webgl_buffer_slice(ctx, argv[1], 0, 0, false, false, &ptr, &blen)) {
        if (JS_HasException(ctx)) return JS_EXCEPTION;
        wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_UNDEFINED;
    }
    x3d_gl_buffer_data(gl, target, (X3dGLsizeiptr)blen, ptr, usage);
    return JS_UNDEFINED;
}

static JSValue wgl_buffer_sub_data(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0;
    int64_t dst_off = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToInt64(ctx, &dst_off, argv[1]) < 0) return JS_EXCEPTION;

    if (c->is_webgl2 && argc >= 4) {
        uint32_t src_off = 0, src_len = 0;
        bool has_len = (argc >= 5 && !JS_IsUndefined(argv[4]));
        if (JS_ToUint32(ctx, &src_off, argv[3]) < 0) return JS_EXCEPTION;
        if (has_len && JS_ToUint32(ctx, &src_len, argv[4]) < 0) return JS_EXCEPTION;
        const uint8_t *ptr = NULL;
        size_t blen = 0;
        if (!script_webgl_buffer_slice(ctx, argv[2], src_off, src_len, true, has_len, &ptr, &blen)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            wgl_set_gl_error(gl, GL_INVALID_VALUE);
            return JS_UNDEFINED;
        }
        x3d_gl_buffer_sub_data(gl, target, (X3dGLintptr)dst_off, (X3dGLsizeiptr)blen, ptr);
        return JS_UNDEFINED;
    }

    if (JS_IsNull(argv[2])) {
        if (c->is_webgl2) return JS_ThrowTypeError(ctx, "srcData cannot be null in WebGL2");
        x3d_gl_buffer_sub_data(gl, target, (X3dGLintptr)dst_off, 0, NULL);
        return JS_UNDEFINED;
    }
    const uint8_t *ptr = NULL;
    size_t blen = 0;
    if (!script_webgl_buffer_slice(ctx, argv[2], 0, 0, false, false, &ptr, &blen)) {
        if (JS_HasException(ctx)) return JS_EXCEPTION;
        wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_UNDEFINED;
    }
    x3d_gl_buffer_sub_data(gl, target, (X3dGLintptr)dst_off, (X3dGLsizeiptr)blen, ptr);
    return JS_UNDEFINED;
}

static JSValue wgl_copy_buffer_sub_data(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 5) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t rt = 0, wt = 0;
    int64_t ro = 0, wo = 0, sz = 0;
    if (JS_ToUint32(ctx, &rt, argv[0]) < 0 || JS_ToUint32(ctx, &wt, argv[1]) < 0 ||
        JS_ToInt64(ctx, &ro, argv[2]) < 0 || JS_ToInt64(ctx, &wo, argv[3]) < 0 ||
        JS_ToInt64(ctx, &sz, argv[4]) < 0) return JS_EXCEPTION;
    x3d_gl_copy_buffer_sub_data(gl, rt, wt, (X3dGLintptr)ro, (X3dGLintptr)wo, (X3dGLsizeiptr)sz);
    return JS_UNDEFINED;
}

static JSValue wgl_get_buffer_sub_data(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, dst_off = 0, dst_len = 0;
    int64_t src_byte_off = 0;
    bool has_off = (argc >= 4 && !JS_IsUndefined(argv[3]));
    bool has_len = (argc >= 5 && !JS_IsUndefined(argv[4]));
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToInt64(ctx, &src_byte_off, argv[1]) < 0) return JS_EXCEPTION;
    if (has_off && JS_ToUint32(ctx, &dst_off, argv[3]) < 0) return JS_EXCEPTION;
    if (has_len && JS_ToUint32(ctx, &dst_len, argv[4]) < 0) return JS_EXCEPTION;
    if (JS_IsArrayBuffer(argv[2])) return JS_ThrowTypeError(ctx, "Expected ArrayBufferView");

    uint8_t *ptr = NULL;
    size_t blen = 0;
    if (!script_webgl_buffer_mut_slice(ctx, argv[2], dst_off, dst_len, has_off || true, has_len, &ptr, &blen)) {
        if (JS_HasException(ctx)) return JS_EXCEPTION;
        wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_UNDEFINED;
    }
    x3d_gl_get_buffer_sub_data(gl, target, (X3dGLintptr)src_byte_off, (X3dGLsizeiptr)blen, ptr);
    return JS_UNDEFINED;
}

static JSValue wgl_get_buffer_parameter(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, pname = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    X3dGLint val = WGL_I32_SENTINEL;
    x3d_gl_get_buffer_parameteriv(gl, target, pname, &val);
    if (val == WGL_I32_SENTINEL) return JS_NULL;
    return (pname == GL_BUFFER_USAGE) ? JS_NewUint32(ctx, (uint32_t)val) : JS_NewInt32(ctx, val);
}

static JSValue wgl_bind_buffer_indexed(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    /* magic: 0=bindBufferBase, 1=bindBufferRange */
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < (magic ? 5 : 3)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, index = 0;
    int64_t off = 0, sz = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToUint32(ctx, &index, argv[1]) < 0) return JS_EXCEPTION;
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_BUFFER, argv[2], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (magic && (JS_ToInt64(ctx, &off, argv[3]) < 0 || JS_ToInt64(ctx, &sz, argv[4]) < 0)) return JS_EXCEPTION;
    if (!valid) return JS_UNDEFINED;

    if (magic) x3d_gl_bind_buffer_range(gl, target, index, id, (X3dGLintptr)off, (X3dGLsizeiptr)sz);
    else x3d_gl_bind_buffer_base(gl, target, index, id);

    if (target == GL_UNIFORM_BUFFER && index < 16u) {
        X3dGLint cur = 0;
        x3d_gl_get_integerv(gl, GL_UNIFORM_BUFFER_BINDING, &cur);
        if ((X3dGLuint)cur == id) {
            c->ubo_bindings[index].buf_id = id;
            c->ubo_bindings[index].offset = (magic && id) ? off : 0;
            c->ubo_bindings[index].size = (magic && id) ? sz : 0;
        }
    } else if (target == GL_TRANSFORM_FEEDBACK_BUFFER && index < 8u) {
        X3dGLint cur = 0;
        x3d_gl_get_integerv(gl, GL_TRANSFORM_FEEDBACK_BUFFER_BINDING, &cur);
        if ((X3dGLuint)cur == id) {
            WglIndexedBufSlot *xs = wgl_cur_xfb_slots(ctx, c, gl);
            if (xs) {
                xs[index].buf_id = id;
                xs[index].offset = (magic && id) ? off : 0;
                xs[index].size = (magic && id) ? sz : 0;
            }
        }
    }
    return JS_UNDEFINED;
}

static JSValue wgl_get_uniform_block_index(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint prog = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    const char *name = JS_ToCString(ctx, argv[1]);
    if (!name) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) {
        JS_FreeCString(ctx, name);
        return JS_NewUint32(ctx, GL_INVALID_INDEX);
    }
    X3dGLuint idx = x3d_gl_get_uniform_block_index(gl, prog, name);
    JS_FreeCString(ctx, name);
    return JS_NewUint32(ctx, idx);
}

static JSValue wgl_uniform_block_binding(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint prog = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t bidx = 0, bbind = 0;
    if (JS_ToUint32(ctx, &bidx, argv[1]) < 0 || JS_ToUint32(ctx, &bbind, argv[2]) < 0) return JS_EXCEPTION;
    if (valid) x3d_gl_uniform_block_binding(gl, prog, bidx, bbind);
    return JS_UNDEFINED;
}

static JSValue wgl_get_active_uniform_block_parameter(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint prog = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t bidx = 0, pname = 0;
    if (JS_ToUint32(ctx, &bidx, argv[1]) < 0 || JS_ToUint32(ctx, &pname, argv[2]) < 0) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (prog == 0u) { wgl_set_gl_error(gl, GL_INVALID_VALUE); return JS_NULL; }

    if (pname == GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES) {
        X3dGLint cnt = WGL_I32_SENTINEL;
        x3d_gl_get_active_uniform_blockiv(gl, prog, bidx, GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS, &cnt);
        if (cnt == WGL_I32_SENTINEL || cnt < 0) return JS_NULL;
        if (cnt == 0) return wgl_new_u32_array(ctx, NULL, 0);
        X3dGLint stack_idx[64];
        X3dGLint *ibuf = (cnt <= 64) ? stack_idx : (X3dGLint *)js_malloc(ctx, (size_t)cnt * sizeof(X3dGLint));
        if (!ibuf) return JS_EXCEPTION;
        x3d_gl_get_active_uniform_blockiv(gl, prog, bidx, GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES, ibuf);
        JSValue res = wgl_new_u32_array(ctx, (const X3dGLuint *)ibuf, (uint32_t)cnt);
        if (ibuf != stack_idx) js_free(ctx, ibuf);
        return res;
    }

    X3dGLint val = WGL_I32_SENTINEL;
    x3d_gl_get_active_uniform_blockiv(gl, prog, bidx, pname, &val);
    if (val == WGL_I32_SENTINEL) return JS_NULL;
    if (pname == GL_UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER ||
        pname == GL_UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER) {
        return JS_NewBool(ctx, val != 0);
    }
    return JS_NewUint32(ctx, (uint32_t)val);
}

static JSValue wgl_get_active_uniform_block_name(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint prog = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t bidx = 0;
    if (JS_ToUint32(ctx, &bidx, argv[1]) < 0) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLint check = WGL_I32_SENTINEL;
    x3d_gl_get_active_uniform_blockiv(gl, prog, bidx, GL_UNIFORM_BLOCK_DATA_SIZE, &check);
    if (check == WGL_I32_SENTINEL) return JS_NULL;
    const char *nm = x3d_gl_get_active_uniform_block_name(gl, prog, bidx);
    return JS_NewString(ctx, nm ? nm : "");
}

static JSValue wgl_get_uniform_indices(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint prog = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!JS_IsObject(argv[1])) return JS_ThrowTypeError(ctx, "Expected sequence of uniform names");
    JSValue jlen = JS_GetPropertyStr(ctx, argv[1], "length");
    if (JS_IsException(jlen)) return JS_EXCEPTION;
    uint32_t count = 0;
    int rc = JS_ToUint32(ctx, &count, jlen);
    JS_FreeValue(ctx, jlen);
    if (rc < 0) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;

    X3dGLint link_ok = WGL_I32_SENTINEL;
    x3d_gl_get_programiv(gl, prog, GL_LINK_STATUS, &link_ok);
    if (link_ok == WGL_I32_SENTINEL || !link_ok) {
        if (link_ok == 0) wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        return JS_NULL;
    }

    const char **names = count ? (const char **)js_mallocz(ctx, (size_t)count * sizeof(char *)) : NULL;
    X3dGLuint *indices = count ? (X3dGLuint *)js_malloc(ctx, (size_t)count * sizeof(X3dGLuint)) : NULL;
    if (count && (!names || !indices)) {
        js_free(ctx, (void *)names);
        js_free(ctx, indices);
        return JS_EXCEPTION;
    }
    for (uint32_t i = 0; i < count; ++i) {
        JSValue el = JS_GetPropertyUint32(ctx, argv[1], i);
        if (JS_IsException(el)) goto fail;
        names[i] = JS_ToCString(ctx, el);
        JS_FreeValue(ctx, el);
        if (!names[i]) goto fail;
    }
    x3d_gl_get_uniform_indices(gl, prog, (X3dGLsizei)count, names, indices);
    for (uint32_t i = 0; i < count; ++i) JS_FreeCString(ctx, names[i]);
    js_free(ctx, (void *)names);

    JSValue arr = JS_NewArray(ctx);
    if (!JS_IsException(arr)) {
        for (uint32_t i = 0; i < count; ++i) {
            if (JS_DefinePropertyValueUint32(ctx, arr, i, JS_NewUint32(ctx, indices[i]), JS_PROP_C_W_E) < 0) {
                JS_FreeValue(ctx, arr);
                arr = JS_EXCEPTION;
                break;
            }
        }
    }
    js_free(ctx, indices);
    return arr;

fail:
    for (uint32_t i = 0; i < count; ++i) if (names[i]) JS_FreeCString(ctx, names[i]);
    js_free(ctx, (void *)names);
    js_free(ctx, indices);
    return JS_EXCEPTION;
}

static JSValue wgl_get_active_uniforms(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint prog = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!JS_IsObject(argv[1])) return JS_ThrowTypeError(ctx, "Expected sequence of uniform indices");
    uint32_t pname = 0, count = 0;
    JSValue jlen = JS_GetPropertyStr(ctx, argv[1], "length");
    if (JS_IsException(jlen)) return JS_EXCEPTION;
    int rc = JS_ToUint32(ctx, &count, jlen);
    JS_FreeValue(ctx, jlen);
    if (rc < 0 || JS_ToUint32(ctx, &pname, argv[2]) < 0) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;

    X3dGLint act_cnt = WGL_I32_SENTINEL;
    x3d_gl_get_programiv(gl, prog, GL_ACTIVE_UNIFORMS, &act_cnt);
    if (act_cnt == WGL_I32_SENTINEL) return JS_NULL;

    X3dGLuint stack_idx[64];
    X3dGLint stack_out[64];
    X3dGLuint *indices = (count <= 64u) ? stack_idx : (X3dGLuint *)js_malloc(ctx, (size_t)count * sizeof(X3dGLuint));
    X3dGLint *params = (count <= 64u) ? stack_out : (X3dGLint *)js_malloc(ctx, (size_t)count * sizeof(X3dGLint));
    if (count > 64u && (!indices || !params)) {
        if (indices != stack_idx) js_free(ctx, indices);
        if (params != stack_out) js_free(ctx, params);
        return JS_EXCEPTION;
    }
    for (uint32_t i = 0; i < count; ++i) {
        JSValue el = JS_GetPropertyUint32(ctx, argv[1], i);
        int ok = JS_IsException(el) ? -1 : JS_ToUint32(ctx, &indices[i], el);
        JS_FreeValue(ctx, el);
        if (ok < 0) {
            if (indices != stack_idx) js_free(ctx, indices);
            if (params != stack_out) js_free(ctx, params);
            return JS_EXCEPTION;
        }
        params[i] = WGL_I32_SENTINEL;
    }
    x3d_gl_get_active_uniformsiv(gl, prog, (X3dGLsizei)count, indices, pname, params);
    bool err = (count > 0u && params[0] == WGL_I32_SENTINEL);
    if (!err && count == 0u) {
        switch (pname) {
            case GL_UNIFORM_TYPE: case GL_UNIFORM_SIZE: case GL_UNIFORM_BLOCK_INDEX:
            case GL_UNIFORM_OFFSET: case GL_UNIFORM_ARRAY_STRIDE: case GL_UNIFORM_MATRIX_STRIDE:
            case GL_UNIFORM_IS_ROW_MAJOR: break;
            default: wgl_set_gl_error(gl, GL_INVALID_ENUM); err = true; break;
        }
    }
    JSValue res = err ? JS_NULL : JS_NewArray(ctx);
    if (!err && !JS_IsException(res)) {
        for (uint32_t i = 0; i < count; ++i) {
            JSValue v;
            if (pname == GL_UNIFORM_IS_ROW_MAJOR) v = JS_NewBool(ctx, params[i] != 0);
            else if (pname == GL_UNIFORM_TYPE || pname == GL_UNIFORM_SIZE) v = JS_NewUint32(ctx, (uint32_t)params[i]);
            else v = JS_NewInt32(ctx, params[i]);
            if (JS_DefinePropertyValueUint32(ctx, res, i, v, JS_PROP_C_W_E) < 0) {
                JS_FreeValue(ctx, res);
                res = JS_EXCEPTION;
                break;
            }
        }
    }
    if (indices != stack_idx) js_free(ctx, indices);
    if (params != stack_out) js_free(ctx, params);
    return res;
}

/* ==========================================================================
 * Shaders, Programs & WebGLUniformLocation Epoch Tracking
 * ========================================================================== */

static bool wgl_bump_prog_epoch(JSContext *ctx, ScriptWebGLCtx *c, X3dGLuint prog_id)
{
    if (prog_id >= c->prog_epoch_cap) {
        uint32_t ncap = c->prog_epoch_cap ? c->prog_epoch_cap * 2u : 16u;
        while (ncap <= prog_id) ncap *= 2u;
        uint32_t *ne = (uint32_t *)js_realloc(ctx, c->prog_link_epochs, (size_t)ncap * sizeof(uint32_t));
        if (!ne) return false;
        memset(ne + c->prog_epoch_cap, 0, (size_t)(ncap - c->prog_epoch_cap) * sizeof(uint32_t));
        c->prog_link_epochs = ne;
        c->prog_epoch_cap = ncap;
    }
    c->prog_link_epochs[prog_id] = ++c->next_link_epoch;
    return true;
}

static JSValue wgl_create_shader(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t type = 0;
    if (JS_ToUint32(ctx, &type, argv[0]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_shader(gl, type);
    return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_SHADER, id, true) : JS_NULL;
}

static JSValue wgl_delete_shader(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SHADER, argv[0], WGL_UNWRAP_DELETE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_delete_shader(gl, id);
    if (!x3d_gl_is_shader(gl, id)) {
        wgl_invalidate_slot(ctx, c, WGL_OBJ_SHADER, id);
        o->deleted = true;
    }
    return JS_UNDEFINED;
}

static JSValue wgl_is_shader(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SHADER, argv[0], WGL_UNWRAP_IS, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
    return JS_NewBool(ctx, x3d_gl_is_shader(gl, id));
}

static JSValue wgl_shader_source(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SHADER, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    size_t len = 0;
    const char *src = JS_ToCStringLen(ctx, &len, argv[1]);
    if (!src) return JS_EXCEPTION;
    if (valid) x3d_gl_shader_source(gl, id, src, len);
    JS_FreeCString(ctx, src);
    return JS_UNDEFINED;
}

static JSValue wgl_compile_shader(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SHADER, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_compile_shader(gl, id);
    return JS_UNDEFINED;
}

static JSValue wgl_get_shader_parameter(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SHADER, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t pname = 0;
    if (JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (pname != GL_SHADER_TYPE && pname != GL_DELETE_STATUS && pname != GL_COMPILE_STATUS) {
        if (!x3d_gl_is_shader(gl, id)) wgl_set_gl_error(gl, GL_INVALID_VALUE);
        else wgl_set_gl_error(gl, GL_INVALID_ENUM);
        return JS_NULL;
    }
    X3dGLint val = WGL_I32_SENTINEL;
    x3d_gl_get_shaderiv(gl, id, pname, &val);
    if (val == WGL_I32_SENTINEL) return JS_NULL;
    return (pname == GL_SHADER_TYPE) ? JS_NewUint32(ctx, (uint32_t)val) : JS_NewBool(ctx, val != 0);
}

static JSValue wgl_get_shader_str(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SHADER, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (!x3d_gl_is_shader(gl, id)) {
        wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_NULL;
    }
    const char *s = magic ? x3d_gl_get_shader_source(gl, id) : x3d_gl_get_shader_info_log(gl, id);
    return JS_NewString(ctx, s ? s : "");
}

static JSValue wgl_get_shader_precision_format(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t stype = 0, ptype = 0;
    if (JS_ToUint32(ctx, &stype, argv[0]) < 0 || JS_ToUint32(ctx, &ptype, argv[1]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLint range[2] = { WGL_I32_SENTINEL, 0 };
    X3dGLint prec = WGL_I32_SENTINEL;
    x3d_gl_get_shader_precision_format(gl, stype, ptype, range, &prec);
    if (range[0] == WGL_I32_SENTINEL || prec == WGL_I32_SENTINEL) return JS_NULL;
    return wgl_make_prec_fmt(ctx, range[0], range[1], prec);
}

static JSValue wgl_create_program(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_program(gl);
    if (!id) return JS_NULL;
    if (!wgl_bump_prog_epoch(ctx, c, id)) return JS_EXCEPTION;
    return wgl_wrap_handle(ctx, c, WGL_OBJ_PROGRAM, id, true);
}

static JSValue wgl_delete_program(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_DELETE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    X3dGLuint vs = o->attached_vs_id, fs = o->attached_fs_id;
    x3d_gl_delete_program(gl, id);
    if (!x3d_gl_is_program(gl, id)) {
        wgl_invalidate_slot(ctx, c, WGL_OBJ_PROGRAM, id);
        o->deleted = true;
        if (vs && !x3d_gl_is_shader(gl, vs)) wgl_invalidate_slot(ctx, c, WGL_OBJ_SHADER, vs);
        if (fs && !x3d_gl_is_shader(gl, fs)) wgl_invalidate_slot(ctx, c, WGL_OBJ_SHADER, fs);
    }
    return JS_UNDEFINED;
}

static JSValue wgl_is_program(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_IS, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
    return JS_NewBool(ctx, x3d_gl_is_program(gl, id));
}

static JSValue wgl_attach_detach_shader(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool vp = false, vs = false;
    ScriptWebGLObj *po = NULL;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, &po, &vp);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    X3dGLuint sid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SHADER, argv[1], WGL_UNWRAP_USE, NULL, &vs);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!vp || !vs) return JS_UNDEFINED;

    X3dGLint before = 0, after = 0, stype = 0;
    if (pid && sid) {
        x3d_gl_get_programiv(gl, pid, GL_ATTACHED_SHADERS, &before);
        x3d_gl_get_shaderiv(gl, sid, GL_SHADER_TYPE, &stype);
    }
    if (magic == 0) x3d_gl_attach_shader(gl, pid, sid);
    else x3d_gl_detach_shader(gl, pid, sid);
    if (po && pid && sid) {
        x3d_gl_get_programiv(gl, pid, GL_ATTACHED_SHADERS, &after);
        if (magic == 0 && after > before) {
            if ((uint32_t)stype == GL_VERTEX_SHADER) po->attached_vs_id = sid;
            else if ((uint32_t)stype == GL_FRAGMENT_SHADER) po->attached_fs_id = sid;
        } else if (magic == 1 && after < before) {
            if (po->attached_vs_id == sid) po->attached_vs_id = 0u;
            if (po->attached_fs_id == sid) po->attached_fs_id = 0u;
            if (!x3d_gl_is_shader(gl, sid)) wgl_invalidate_slot(ctx, c, WGL_OBJ_SHADER, sid);
        }
    }
    return JS_UNDEFINED;
}

static JSValue wgl_bind_attrib_location(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[1]) < 0) return JS_EXCEPTION;
    const char *name = JS_ToCString(ctx, argv[2]);
    if (!name) return JS_EXCEPTION;
    if (valid) x3d_gl_bind_attrib_location(gl, pid, idx, name);
    JS_FreeCString(ctx, name);
    return JS_UNDEFINED;
}

static JSValue wgl_program_op1(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    /* magic: 0=linkProgram, 1=useProgram, 2=validateProgram */
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    if (magic == 0) {
        if (pid != 0u && !wgl_bump_prog_epoch(ctx, c, pid)) return JS_EXCEPTION;
        x3d_gl_link_program(gl, pid);
    } else if (magic == 1) {
        X3dGLint prev_prog = 0;
        x3d_gl_get_integerv(gl, GL_CURRENT_PROGRAM, &prev_prog);
        x3d_gl_use_program(gl, pid);
        if (prev_prog > 0 && (X3dGLuint)prev_prog != pid && !x3d_gl_is_program(gl, (X3dGLuint)prev_prog)) {
            wgl_invalidate_slot(ctx, c, WGL_OBJ_PROGRAM, (X3dGLuint)prev_prog);
        }
    } else {
        x3d_gl_validate_program(gl, pid);
    }
    return JS_UNDEFINED;
}

static JSValue wgl_get_program_parameter(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t pname = 0;
    if (JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;

    bool allowed = (pname == GL_DELETE_STATUS || pname == GL_LINK_STATUS || pname == GL_VALIDATE_STATUS ||
                    pname == GL_ATTACHED_SHADERS || pname == GL_ACTIVE_ATTRIBUTES || pname == GL_ACTIVE_UNIFORMS) ||
                   (c->is_webgl2 && (pname == GL_TRANSFORM_FEEDBACK_BUFFER_MODE ||
                                     pname == GL_TRANSFORM_FEEDBACK_VARYINGS ||
                                     pname == GL_ACTIVE_UNIFORM_BLOCKS));
    if (!allowed) {
        if (!x3d_gl_is_program(gl, pid)) wgl_set_gl_error(gl, GL_INVALID_VALUE);
        else wgl_set_gl_error(gl, GL_INVALID_ENUM);
        return JS_NULL;
    }
    X3dGLint val = WGL_I32_SENTINEL;
    x3d_gl_get_programiv(gl, pid, pname, &val);
    if (val == WGL_I32_SENTINEL) return JS_NULL;
    if (pname == GL_DELETE_STATUS || pname == GL_LINK_STATUS || pname == GL_VALIDATE_STATUS) {
        return JS_NewBool(ctx, val != 0);
    }
    if (pname == GL_TRANSFORM_FEEDBACK_BUFFER_MODE) return JS_NewUint32(ctx, (uint32_t)val);
    return JS_NewInt32(ctx, val);
}

static JSValue wgl_get_program_info_log(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (!x3d_gl_is_program(gl, pid)) {
        wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_NULL;
    }
    const char *s = x3d_gl_get_program_info_log(gl, pid);
    return JS_NewString(ctx, s ? s : "");
}

static JSValue wgl_get_attached_shaders(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *po = NULL;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, &po, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (!po || !x3d_gl_is_program(gl, pid)) {
        wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_NULL;
    }
    JSValue arr = JS_NewArray(ctx);
    if (JS_IsException(arr)) return arr;
    uint32_t idx = 0;
    if (po->attached_vs_id && x3d_gl_is_shader(gl, po->attached_vs_id)) {
        JS_DefinePropertyValueUint32(ctx, arr, idx++, wgl_wrap_handle(ctx, c, WGL_OBJ_SHADER, po->attached_vs_id, false), JS_PROP_C_W_E);
    }
    if (po->attached_fs_id && x3d_gl_is_shader(gl, po->attached_fs_id)) {
        JS_DefinePropertyValueUint32(ctx, arr, idx++, wgl_wrap_handle(ctx, c, WGL_OBJ_SHADER, po->attached_fs_id, false), JS_PROP_C_W_E);
    }
    return arr;
}

static JSValue wgl_get_active_var(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    /* magic: 0=attrib, 1=uniform, 2=transformFeedbackVarying */
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, magic == 2, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[1]) < 0) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;

    char name_buf[256];
    X3dGLint sz = 0;
    X3dGLenum type = 0;
    bool ok = false;
    if (magic == 0) ok = x3d_gl_get_active_attrib(gl, pid, idx, name_buf, sizeof(name_buf), &sz, &type);
    else if (magic == 1) ok = x3d_gl_get_active_uniform(gl, pid, idx, name_buf, sizeof(name_buf), &sz, &type);
    else ok = x3d_gl_get_transform_feedback_varying(gl, pid, idx, name_buf, sizeof(name_buf), &sz, &type);
    return ok ? wgl_make_active_info(ctx, name_buf, sz, type) : JS_NULL;
}

static JSValue wgl_get_attrib_location(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    const char *name = JS_ToCString(ctx, argv[1]);
    if (!name) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) {
        JS_FreeCString(ctx, name);
        return JS_NewInt32(ctx, -1);
    }
    X3dGLint loc = x3d_gl_get_attrib_location(gl, pid, name);
    JS_FreeCString(ctx, name);
    return JS_NewInt32(ctx, loc);
}

static X3dGLenum wgl_find_uniform_type(X3dGlContext *gl, X3dGLuint pid, X3dGLint loc)
{
    X3dGLint cnt = 0;
    x3d_gl_get_programiv(gl, pid, GL_ACTIVE_UNIFORMS, &cnt);
    char nm[256];
    for (X3dGLint i = 0; i < cnt; ++i) {
        X3dGLint sz = 0;
        X3dGLenum tp = GL_FLOAT;
        if (!x3d_gl_get_active_uniform(gl, pid, (X3dGLuint)i, nm, sizeof(nm), &sz, &tp)) continue;
        size_t nl = strlen(nm);
        if (nl > 3u && strcmp(nm + nl - 3u, "[0]") == 0) nm[nl - 3u] = '\0';
        X3dGLint base = x3d_gl_get_uniform_location(gl, pid, nm);
        if (base >= 0 && loc >= base && loc < base + (sz > 0 ? sz : 1)) return tp;
    }
    return GL_FLOAT;
}

static JSValue wgl_get_uniform_location(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    const char *name = JS_ToCString(ctx, argv[1]);
    if (!name) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) {
        JS_FreeCString(ctx, name);
        return JS_NULL;
    }
    X3dGLint loc = x3d_gl_get_uniform_location(gl, pid, name);
    JS_FreeCString(ctx, name);
    if (loc < 0) return JS_NULL;

    JSValue obj = JS_NewObjectClass(ctx, (int)wgl_uniloc_class);
    if (JS_IsException(obj)) return obj;
    ScriptWebGLUniformLoc *u = (ScriptWebGLUniformLoc *)js_mallocz(ctx, sizeof(*u));
    if (!u) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    u->ctx_id = c->ctx_id;
    u->ctx_epoch = c->ctx_epoch;
    u->program_id = pid;
    u->program_link_epoch = (pid < c->prog_epoch_cap) ? c->prog_link_epochs[pid] : 0u;
    u->location = loc;
    u->gl_type = wgl_find_uniform_type(gl, pid, loc);
    JS_SetOpaque(obj, u);
    return obj;
}

static JSValue wgl_get_uniform(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool vp = false;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &vp);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (JS_IsNull(argv[1]) || JS_IsUndefined(argv[1])) {
        if (vp && !x3d_gl_is_context_lost(gl)) {
            wgl_set_gl_error(gl, pid == 0u ? GL_INVALID_VALUE : GL_INVALID_OPERATION);
        }
        return JS_NULL;
    }
    ScriptWebGLUniformLoc *ul = JS_GetOpaque(argv[1], wgl_uniloc_class);
    if (!ul) return JS_ThrowTypeError(ctx, "Expected WebGLUniformLocation");
    if (!vp || x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (pid == 0u) { wgl_set_gl_error(gl, GL_INVALID_VALUE); return JS_NULL; }
    if (ul->ctx_id != c->ctx_id || ul->ctx_epoch != c->ctx_epoch ||
        ul->program_id != pid || pid >= c->prog_epoch_cap ||
        ul->program_link_epoch != c->prog_link_epochs[pid]) {
        wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        return JS_NULL;
    }

    X3dGLenum gt = ul->gl_type;
    if (gt == GL_FLOAT || (gt >= GL_FLOAT_VEC2 && gt <= GL_FLOAT_VEC4) ||
        (gt >= GL_FLOAT_MAT2 && gt <= GL_FLOAT_MAT4) ||
        (gt >= GL_FLOAT_MAT2x3 && gt <= GL_FLOAT_MAT4x3)) {
        float fv[16];
        uint32_t n = 0;
        if (!x3d_gl_get_uniformfv(gl, pid, ul->location, fv, &n)) return JS_NULL;
        return (gt == GL_FLOAT) ? JS_NewFloat64(ctx, fv[0]) : wgl_new_f32_array(ctx, fv, n);
    }
    if (gt == GL_UNSIGNED_INT || (gt >= GL_UNSIGNED_INT_VEC2 && gt <= GL_UNSIGNED_INT_VEC4)) {
        X3dGLuint uv[4];
        uint32_t n = 0;
        if (!x3d_gl_get_uniformuiv(gl, pid, ul->location, uv, &n)) return JS_NULL;
        return (gt == GL_UNSIGNED_INT) ? JS_NewUint32(ctx, uv[0]) : wgl_new_u32_array(ctx, uv, n);
    }
    X3dGLint iv[4];
    uint32_t n = 0;
    if (!x3d_gl_get_uniformiv(gl, pid, ul->location, iv, &n)) return JS_NULL;
    if (gt == GL_BOOL) return JS_NewBool(ctx, iv[0] != 0);
    if (gt >= GL_BOOL_VEC2 && gt <= GL_BOOL_VEC4) return wgl_new_bool_array(ctx, iv, n);
    if (gt >= GL_INT_VEC2 && gt <= GL_INT_VEC4) return wgl_new_i32_array(ctx, iv, n);
    return JS_NewInt32(ctx, iv[0]);
}

static JSValue wgl_get_frag_data_location(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *po = NULL;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, &po, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    const char *name = JS_ToCString(ctx, argv[1]);
    if (!name) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) {
        JS_FreeCString(ctx, name);
        return JS_NewInt32(ctx, -1);
    }
    X3dGLint link_ok = WGL_I32_SENTINEL;
    x3d_gl_get_programiv(gl, pid, GL_LINK_STATUS, &link_ok);
    if (link_ok == WGL_I32_SENTINEL) {
        JS_FreeCString(ctx, name);
        return JS_NewInt32(ctx, -1);
    }
    if (!link_ok || !po || !po->attached_fs_id) {
        wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        JS_FreeCString(ctx, name);
        return JS_NewInt32(ctx, -1);
    }
    if (strncmp(name, "gl_", 3u) == 0) {
        JS_FreeCString(ctx, name);
        return JS_NewInt32(ctx, -1);
    }
    const char *fsrc = x3d_gl_get_shader_source(gl, po->attached_fs_id);
    X3dGLint found_loc = -1;
    if (fsrc && fsrc[0]) {
        X3dCompileOptions opts;
        x3d_compile_options_init(&opts, X3D_SHADER_LANG_GLSL_ES_300, X3D_STAGE_FRAGMENT, X3D_TARGET_MSL);
        X3dCompileResult cr;
        memset(&cr, 0, sizeof(cr));
        X3dAllocator alloc = aster_x3d_allocator(c->script->owner);
        if (x3d_compile_shader(&alloc, fsrc, strlen(fsrc), &opts, &cr) == X3D_OK) {
            size_t nlen = strlen(name);
            const char *lb = (nlen >= 4u && name[nlen - 1u] == ']') ? strrchr(name, '[') : NULL;
            for (uint32_t i = 0; i < cr.reflection.output_count; ++i) {
                const X3dReflStageVar *ov = &cr.reflection.outputs[i];
                int32_t base_loc = (ov->location >= 0) ? ov->location : (int32_t)i;
                if (strcmp(ov->name, name) == 0) { found_loc = base_loc; break; }
                if (lb && (size_t)(lb - name) == strlen(ov->name) &&
                    memcmp(ov->name, name, (size_t)(lb - name)) == 0) {
                    char *endp = NULL;
                    unsigned long elem = strtoul(lb + 1, &endp, 10);
                    if (endp == name + nlen - 1u && elem < (ov->array_size ? ov->array_size : 1u)) {
                        found_loc = base_loc + (X3dGLint)elem;
                        break;
                    }
                }
            }
        }
        x3d_compile_result_free(&cr);
    }
    JS_FreeCString(ctx, name);
    return JS_NewInt32(ctx, found_loc);
}

/* ==========================================================================
 * Zero-Alloc Uniform Setters (Scalars, Vectors & Matrices)
 * ========================================================================== */

static bool wgl_resolve_uniform_loc(JSContext *ctx, ScriptWebGLCtx *c, X3dGlContext *gl,
                                    JSValueConst val, X3dGLint *out_loc, bool *out_noop)
{
    *out_loc = -1;
    *out_noop = false;
    if (JS_IsNull(val) || JS_IsUndefined(val)) {
        if (x3d_gl_is_context_lost(gl)) *out_noop = true;
        return true;
    }
    ScriptWebGLUniformLoc *ul = JS_GetOpaque(val, wgl_uniloc_class);
    if (!ul) {
        JS_ThrowTypeError(ctx, "Expected WebGLUniformLocation");
        return false;
    }
    if (x3d_gl_is_context_lost(gl)) {
        *out_noop = true;
        return true;
    }
    X3dGLint cur_prog = 0;
    x3d_gl_get_integerv(gl, GL_CURRENT_PROGRAM, &cur_prog);
    if (ul->ctx_id != c->ctx_id || ul->ctx_epoch != c->ctx_epoch ||
        cur_prog <= 0 || ul->program_id != (X3dGLuint)cur_prog ||
        ul->program_id >= c->prog_epoch_cap ||
        ul->program_link_epoch != c->prog_link_epochs[ul->program_id]) {
        wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        *out_noop = true;
        return true;
    }
    *out_loc = ul->location;
    return true;
}

static JSValue wgl_uniform_f(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int comps)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1 + comps) return JS_ThrowTypeError(ctx, "Not enough arguments");
    X3dGLint loc = -1;
    bool noop = false;
    if (!wgl_resolve_uniform_loc(ctx, c, gl, argv[0], &loc, &noop)) return JS_EXCEPTION;
    float v[4] = {0};
    for (int i = 0; i < comps; ++i) {
        double d;
        if (JS_ToFloat64(ctx, &d, argv[1 + i]) < 0) return JS_EXCEPTION;
        v[i] = (float)d;
    }
    if (!noop) x3d_gl_uniform_f(gl, loc, (uint8_t)comps, 1, v);
    return JS_UNDEFINED;
}

static JSValue wgl_uniform_i(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int comps)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1 + comps) return JS_ThrowTypeError(ctx, "Not enough arguments");
    X3dGLint loc = -1;
    bool noop = false;
    if (!wgl_resolve_uniform_loc(ctx, c, gl, argv[0], &loc, &noop)) return JS_EXCEPTION;
    X3dGLint v[4] = {0};
    for (int i = 0; i < comps; ++i) {
        if (JS_ToInt32(ctx, &v[i], argv[1 + i]) < 0) return JS_EXCEPTION;
    }
    if (!noop) x3d_gl_uniform_i(gl, loc, (uint8_t)comps, 1, v);
    return JS_UNDEFINED;
}

static JSValue wgl_uniform_ui(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int comps)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1 + comps) return JS_ThrowTypeError(ctx, "Not enough arguments");
    X3dGLint loc = -1;
    bool noop = false;
    if (!wgl_resolve_uniform_loc(ctx, c, gl, argv[0], &loc, &noop)) return JS_EXCEPTION;
    X3dGLuint v[4] = {0};
    for (int i = 0; i < comps; ++i) {
        if (JS_ToUint32(ctx, &v[i], argv[1 + i]) < 0) return JS_EXCEPTION;
    }
    if (!noop) x3d_gl_uniform_ui(gl, loc, (uint8_t)comps, 1, v);
    return JS_UNDEFINED;
}

static JSValue wgl_uniform_vec(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    /* magic: (kind << 4) | comps; kind: 0=fv, 1=iv, 2=uiv */
    int kind = (magic >> 4) & 3;
    uint32_t comps = (uint32_t)(magic & 7);
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, kind == 2, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    X3dGLint loc = -1;
    bool noop = false;
    if (!wgl_resolve_uniform_loc(ctx, c, gl, argv[0], &loc, &noop)) return JS_EXCEPTION;
    if (!JS_IsObject(argv[1])) return JS_ThrowTypeError(ctx, "Expected sequence or TypedArray");

    uint32_t src_off = 0, src_len = 0;
    bool has_off = (c->is_webgl2 && argc >= 3 && !JS_IsUndefined(argv[2]));
    bool has_len = (c->is_webgl2 && argc >= 4 && !JS_IsUndefined(argv[3]));
    if (has_off && JS_ToUint32(ctx, &src_off, argv[2]) < 0) return JS_EXCEPTION;
    if (has_len && JS_ToUint32(ctx, &src_len, argv[3]) < 0) return JS_EXCEPTION;

    int want_ta = (kind == 0) ? JS_TYPED_ARRAY_FLOAT32 : ((kind == 1) ? JS_TYPED_ARRAY_INT32 : JS_TYPED_ARRAY_UINT32);
    if (JS_GetTypedArrayType(argv[1]) == want_ta) {
        const uint8_t *ptr = NULL;
        size_t blen = 0;
        if (!script_webgl_buffer_slice(ctx, argv[1], src_off, src_len, has_off, has_len, &ptr, &blen)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            if (!noop) wgl_set_gl_error(gl, GL_INVALID_VALUE);
            return JS_UNDEFINED;
        }
        size_t n_elems = blen / 4u;
        if ((!c->is_webgl2 && n_elems == 0u) || (n_elems % comps) != 0u) {
            if (!noop) wgl_set_gl_error(gl, GL_INVALID_VALUE);
            return JS_UNDEFINED;
        }
        if (!noop && n_elems > 0u) {
            X3dGLsizei cnt = (X3dGLsizei)(n_elems / comps);
            if (kind == 0) x3d_gl_uniform_f(gl, loc, (uint8_t)comps, cnt, (const float *)ptr);
            else if (kind == 1) x3d_gl_uniform_i(gl, loc, (uint8_t)comps, cnt, (const X3dGLint *)ptr);
            else x3d_gl_uniform_ui(gl, loc, (uint8_t)comps, cnt, (const X3dGLuint *)ptr);
        } else if (!noop && loc == -1) {
            X3dGLint cur_prog = 0;
            x3d_gl_get_integerv(gl, GL_CURRENT_PROGRAM, &cur_prog);
            if (cur_prog == 0) wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        }
        return JS_UNDEFINED;
    }

    JSValue jlen = JS_GetPropertyStr(ctx, argv[1], "length");
    if (JS_IsException(jlen)) return JS_EXCEPTION;
    uint32_t total = 0;
    int rc = JS_ToUint32(ctx, &total, jlen);
    JS_FreeValue(ctx, jlen);
    if (rc < 0) return JS_EXCEPTION;

    uint32_t e_off = has_off ? src_off : 0u;
    if (e_off > total) {
        if (!noop) wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_UNDEFINED;
    }
    uint32_t e_len = (!has_len || src_len == 0u) ? (total - e_off) : src_len;
    if (e_len > total - e_off || (!c->is_webgl2 && e_len == 0u) || (e_len % comps) != 0u) {
        if (!noop) wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_UNDEFINED;
    }

    uint32_t stack_words[64];
    uint32_t *buf = (e_len <= 64u) ? stack_words : (uint32_t *)js_malloc(ctx, (size_t)e_len * 4u);
    if (e_len > 64u && !buf) return JS_EXCEPTION;

    for (uint32_t i = 0; i < e_len; ++i) {
        JSValue el = JS_GetPropertyUint32(ctx, argv[1], e_off + i);
        if (JS_IsException(el)) { if (buf != stack_words) js_free(ctx, buf); return JS_EXCEPTION; }
        int ok = 0;
        if (kind == 0) { double d; ok = JS_ToFloat64(ctx, &d, el); float fv = (float)d; memcpy(&buf[i], &fv, 4u); }
        else if (kind == 1) { X3dGLint iv = 0; ok = JS_ToInt32(ctx, &iv, el); memcpy(&buf[i], &iv, 4u); }
        else { ok = JS_ToUint32(ctx, &buf[i], el); }
        JS_FreeValue(ctx, el);
        if (ok < 0) { if (buf != stack_words) js_free(ctx, buf); return JS_EXCEPTION; }
    }
    if (!noop && e_len > 0u) {
        X3dGLsizei cnt = (X3dGLsizei)(e_len / comps);
        if (kind == 0) x3d_gl_uniform_f(gl, loc, (uint8_t)comps, cnt, (const float *)buf);
        else if (kind == 1) x3d_gl_uniform_i(gl, loc, (uint8_t)comps, cnt, (const X3dGLint *)buf);
        else x3d_gl_uniform_ui(gl, loc, (uint8_t)comps, cnt, (const X3dGLuint *)buf);
    }
    if (buf != stack_words) js_free(ctx, buf);
    return JS_UNDEFINED;
}

static JSValue wgl_uniform_mat(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    uint32_t cols = (uint32_t)((magic >> 4) & 7);
    uint32_t rows = (uint32_t)(magic & 7);
    uint32_t unit = cols * rows;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, cols != rows, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    X3dGLint loc = -1;
    bool noop = false;
    if (!wgl_resolve_uniform_loc(ctx, c, gl, argv[0], &loc, &noop)) return JS_EXCEPTION;
    int tr = JS_ToBool(ctx, argv[1]);
    if (tr < 0) return JS_EXCEPTION;
    if (!JS_IsObject(argv[2])) return JS_ThrowTypeError(ctx, "Expected Float32Array or sequence");

    uint32_t src_off = 0, src_len = 0;
    bool has_off = (c->is_webgl2 && argc >= 4 && !JS_IsUndefined(argv[3]));
    bool has_len = (c->is_webgl2 && argc >= 5 && !JS_IsUndefined(argv[4]));
    if (has_off && JS_ToUint32(ctx, &src_off, argv[3]) < 0) return JS_EXCEPTION;
    if (has_len && JS_ToUint32(ctx, &src_len, argv[4]) < 0) return JS_EXCEPTION;

    if (JS_GetTypedArrayType(argv[2]) == JS_TYPED_ARRAY_FLOAT32) {
        const uint8_t *ptr = NULL;
        size_t blen = 0;
        if (!script_webgl_buffer_slice(ctx, argv[2], src_off, src_len, has_off, has_len, &ptr, &blen)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            if (!noop) wgl_set_gl_error(gl, GL_INVALID_VALUE);
            return JS_UNDEFINED;
        }
        size_t n_elems = blen / 4u;
        if ((!c->is_webgl2 && n_elems == 0u) || (n_elems % unit) != 0u) {
            if (!noop) wgl_set_gl_error(gl, GL_INVALID_VALUE);
            return JS_UNDEFINED;
        }
        if (!noop && (n_elems > 0u || (!c->is_webgl2 && tr != 0))) {
            x3d_gl_uniform_matrix(gl, loc, (uint8_t)cols, (uint8_t)rows,
                                  (X3dGLsizei)(n_elems / unit), tr != 0, (const float *)ptr);
        }
        return JS_UNDEFINED;
    }

    JSValue jlen = JS_GetPropertyStr(ctx, argv[2], "length");
    if (JS_IsException(jlen)) return JS_EXCEPTION;
    uint32_t total = 0;
    int rc = JS_ToUint32(ctx, &total, jlen);
    JS_FreeValue(ctx, jlen);
    if (rc < 0) return JS_EXCEPTION;

    uint32_t e_off = has_off ? src_off : 0u;
    if (e_off > total) {
        if (!noop) wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_UNDEFINED;
    }
    uint32_t e_len = (!has_len || src_len == 0u) ? (total - e_off) : src_len;
    if (e_len > total - e_off || (!c->is_webgl2 && e_len == 0u) || (e_len % unit) != 0u) {
        if (!noop) wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return JS_UNDEFINED;
    }

    float stack_f[64];
    float *buf = (e_len <= 64u) ? stack_f : (float *)js_malloc(ctx, (size_t)e_len * sizeof(float));
    if (e_len > 64u && !buf) return JS_EXCEPTION;
    for (uint32_t i = 0; i < e_len; ++i) {
        JSValue el = JS_GetPropertyUint32(ctx, argv[2], e_off + i);
        double d = 0.0;
        int ok = JS_IsException(el) ? -1 : JS_ToFloat64(ctx, &d, el);
        JS_FreeValue(ctx, el);
        if (ok < 0) { if (buf != stack_f) js_free(ctx, buf); return JS_EXCEPTION; }
        buf[i] = (float)d;
    }
    if (!noop && (e_len > 0u || (!c->is_webgl2 && tr != 0))) {
        x3d_gl_uniform_matrix(gl, loc, (uint8_t)cols, (uint8_t)rows,
                              (X3dGLsizei)(e_len / unit), tr != 0, buf);
    }
    if (buf != stack_f) js_free(ctx, buf);
    return JS_UNDEFINED;
}

/* ==========================================================================
 * Vertex Attributes & Vertex Array Objects (VAOs)
 * ========================================================================== */

static JSValue wgl_vertex_attrib_enable(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0) return JS_EXCEPTION;
    if (magic) x3d_gl_enable_vertex_attrib_array(gl, idx);
    else x3d_gl_disable_vertex_attrib_array(gl, idx);
    return JS_UNDEFINED;
}

static JSValue wgl_vertex_attrib_f(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int comps)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1 + comps) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0) return JS_EXCEPTION;
    float v[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    for (int i = 0; i < comps; ++i) {
        double d;
        if (JS_ToFloat64(ctx, &d, argv[1 + i]) < 0) return JS_EXCEPTION;
        v[i] = (float)d;
    }
    x3d_gl_vertex_attrib4f(gl, idx, v[0], v[1], v[2], v[3]);
    if (idx < 16u && !x3d_gl_is_context_lost(gl)) c->generic_attrib_kind[idx] = 0u;
    return JS_UNDEFINED;
}

static JSValue wgl_vertex_attrib_fv(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int comps)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0) return JS_EXCEPTION;
    if (!JS_IsObject(argv[1])) return JS_ThrowTypeError(ctx, "Expected Float32Array or sequence");

    float v[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    if (JS_GetTypedArrayType(argv[1]) == JS_TYPED_ARRAY_FLOAT32) {
        const uint8_t *ptr = NULL;
        size_t blen = 0;
        if (!script_webgl_buffer_slice(ctx, argv[1], 0, (uint32_t)comps, true, true, &ptr, &blen)) {
            if (JS_HasException(ctx)) return JS_EXCEPTION;
            wgl_set_gl_error(gl, GL_INVALID_VALUE);
            return JS_UNDEFINED;
        }
        memcpy(v, ptr, (size_t)comps * sizeof(float));
    } else {
        JSValue jlen = JS_GetPropertyStr(ctx, argv[1], "length");
        if (JS_IsException(jlen)) return JS_EXCEPTION;
        uint32_t alen = 0;
        int rc = JS_ToUint32(ctx, &alen, jlen);
        JS_FreeValue(ctx, jlen);
        if (rc < 0) return JS_EXCEPTION;
        if (alen < (uint32_t)comps) {
            wgl_set_gl_error(gl, GL_INVALID_VALUE);
            return JS_UNDEFINED;
        }
        for (int i = 0; i < comps; ++i) {
            JSValue el = JS_GetPropertyUint32(ctx, argv[1], (uint32_t)i);
            double d = 0.0;
            int ok = JS_IsException(el) ? -1 : JS_ToFloat64(ctx, &d, el);
            JS_FreeValue(ctx, el);
            if (ok < 0) return JS_EXCEPTION;
            v[i] = (float)d;
        }
    }
    x3d_gl_vertex_attrib4f(gl, idx, v[0], v[1], v[2], v[3]);
    if (idx < 16u && !x3d_gl_is_context_lost(gl)) c->generic_attrib_kind[idx] = 0u;
    return JS_UNDEFINED;
}

static JSValue wgl_vertex_attrib_i4(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    /* magic: 0=I4i, 1=I4ui, 2=I4iv, 3=I4uiv */
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    bool is_vec = (magic >= 2);
    bool is_u = (magic & 1) != 0;
    if (argc < (is_vec ? 2 : 5)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t idx = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0) return JS_EXCEPTION;

    X3dGLint iv[4] = {0};
    X3dGLuint uv[4] = {0};
    if (!is_vec) {
        for (int i = 0; i < 4; ++i) {
            int ok = is_u ? JS_ToUint32(ctx, &uv[i], argv[1 + i]) : JS_ToInt32(ctx, &iv[i], argv[1 + i]);
            if (ok < 0) return JS_EXCEPTION;
        }
    } else {
        if (!JS_IsObject(argv[1])) return JS_ThrowTypeError(ctx, "Expected TypedArray or sequence");
        int want_ta = is_u ? JS_TYPED_ARRAY_UINT32 : JS_TYPED_ARRAY_INT32;
        if (JS_GetTypedArrayType(argv[1]) == want_ta) {
            const uint8_t *ptr = NULL;
            size_t blen = 0;
            if (!script_webgl_buffer_slice(ctx, argv[1], 0, 4, true, true, &ptr, &blen)) {
                if (JS_HasException(ctx)) return JS_EXCEPTION;
                wgl_set_gl_error(gl, GL_INVALID_VALUE);
                return JS_UNDEFINED;
            }
            if (is_u) memcpy(uv, ptr, 16u);
            else memcpy(iv, ptr, 16u);
        } else {
            JSValue jlen = JS_GetPropertyStr(ctx, argv[1], "length");
            if (JS_IsException(jlen)) return JS_EXCEPTION;
            uint32_t alen = 0;
            int rc = JS_ToUint32(ctx, &alen, jlen);
            JS_FreeValue(ctx, jlen);
            if (rc < 0) return JS_EXCEPTION;
            if (alen < 4u) {
                wgl_set_gl_error(gl, GL_INVALID_VALUE);
                return JS_UNDEFINED;
            }
            for (int i = 0; i < 4; ++i) {
                JSValue el = JS_GetPropertyUint32(ctx, argv[1], (uint32_t)i);
                int ok = JS_IsException(el) ? -1 : (is_u ? JS_ToUint32(ctx, &uv[i], el) : JS_ToInt32(ctx, &iv[i], el));
                JS_FreeValue(ctx, el);
                if (ok < 0) return JS_EXCEPTION;
            }
        }
    }
    if (is_u) x3d_gl_vertex_attrib_i4ui(gl, idx, uv[0], uv[1], uv[2], uv[3]);
    else x3d_gl_vertex_attrib_i4i(gl, idx, iv[0], iv[1], iv[2], iv[3]);
    if (idx < 16u && !x3d_gl_is_context_lost(gl)) c->generic_attrib_kind[idx] = is_u ? 2u : 1u;
    return JS_UNDEFINED;
}

static JSValue wgl_vertex_attrib_pointer(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int is_int)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, is_int != 0, NULL, &gl)) return JS_EXCEPTION;
    if (argc < (is_int ? 5 : 6)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t idx = 0, type = 0;
    int32_t size = 0, stride = 0;
    int64_t off = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0 ||
        JS_ToInt32(ctx, &size, argv[1]) < 0 ||
        JS_ToUint32(ctx, &type, argv[2]) < 0) return JS_EXCEPTION;
    if (is_int) {
        if (JS_ToInt32(ctx, &stride, argv[3]) < 0 || JS_ToInt64(ctx, &off, argv[4]) < 0) return JS_EXCEPTION;
        x3d_gl_vertex_attrib_ipointer(gl, idx, size, type, stride, (X3dGLintptr)off);
    } else {
        int norm = JS_ToBool(ctx, argv[3]);
        if (norm < 0 || JS_ToInt32(ctx, &stride, argv[4]) < 0 || JS_ToInt64(ctx, &off, argv[5]) < 0) return JS_EXCEPTION;
        x3d_gl_vertex_attrib_pointer(gl, idx, size, type, norm != 0, stride, (X3dGLintptr)off);
    }
    return JS_UNDEFINED;
}

static JSValue wgl_vertex_attrib_divisor(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t idx = 0, div = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0 || JS_ToUint32(ctx, &div, argv[1]) < 0) return JS_EXCEPTION;
    x3d_gl_vertex_attrib_divisor(gl, idx, div);
    return JS_UNDEFINED;
}

static JSValue wgl_get_vertex_attrib(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t idx = 0, pname = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0 || JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (idx >= 16u) { wgl_set_gl_error(gl, GL_INVALID_VALUE); return JS_NULL; }

    if (pname == GL_VERTEX_ATTRIB_ARRAY_DIVISOR && !c->is_webgl2 &&
        !script_webgl_ext_enabled(ctx, this_val, "ANGLE_instanced_arrays")) {
        wgl_set_gl_error(gl, GL_INVALID_ENUM);
        return JS_NULL;
    }
    if (pname == GL_CURRENT_VERTEX_ATTRIB) {
        uint8_t k = c->generic_attrib_kind[idx];
        if (c->is_webgl2 && k == 1u) {
            X3dGLint iv[4] = {0};
            x3d_gl_get_vertex_attribiv(gl, idx, pname, iv);
            return wgl_new_i32_array(ctx, iv, 4);
        }
        if (c->is_webgl2 && k == 2u) {
            X3dGLint iv[4] = {0};
            x3d_gl_get_vertex_attribiv(gl, idx, pname, iv);
            return wgl_new_u32_array(ctx, (const X3dGLuint *)iv, 4);
        }
        float fv[4] = {0};
        x3d_gl_get_vertex_attribfv(gl, idx, pname, fv);
        return wgl_new_f32_array(ctx, fv, 4);
    }

    X3dGLint val = WGL_I32_SENTINEL;
    x3d_gl_get_vertex_attribiv(gl, idx, pname, &val);
    if (val == WGL_I32_SENTINEL) return JS_NULL;
    switch (pname) {
        case GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING:
            return val ? wgl_wrap_handle(ctx, c, WGL_OBJ_BUFFER, (X3dGLuint)val, false) : JS_NULL;
        case GL_VERTEX_ATTRIB_ARRAY_ENABLED:
        case GL_VERTEX_ATTRIB_ARRAY_NORMALIZED:
        case GL_VERTEX_ATTRIB_ARRAY_INTEGER:
            return JS_NewBool(ctx, val != 0);
        case GL_VERTEX_ATTRIB_ARRAY_TYPE:
        case GL_VERTEX_ATTRIB_ARRAY_DIVISOR:
            return JS_NewUint32(ctx, (uint32_t)val);
        default:
            return JS_NewInt32(ctx, val);
    }
}

static JSValue wgl_get_vertex_attrib_offset(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t idx = 0, pname = 0;
    if (JS_ToUint32(ctx, &idx, argv[0]) < 0 || JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NewInt32(ctx, 0);
    if (pname != GL_VERTEX_ATTRIB_ARRAY_POINTER) {
        wgl_set_gl_error(gl, GL_INVALID_ENUM);
        return JS_NewInt32(ctx, 0);
    }
    return JS_NewInt64(ctx, (int64_t)x3d_gl_get_vertex_attrib_offset(gl, idx));
}

static JSValue wgl_create_vao(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_vertex_array(gl);
    return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_VAO, id, true) : JS_NULL;
}

static JSValue wgl_delete_vao(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_VAO, argv[0], WGL_UNWRAP_DELETE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_delete_vertex_array(gl, id);
    wgl_invalidate_slot(ctx, c, WGL_OBJ_VAO, id);
    o->deleted = true;
    return JS_UNDEFINED;
}

static JSValue wgl_is_vao(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_VAO, argv[0], WGL_UNWRAP_IS, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
    return JS_NewBool(ctx, o && o->link_epoch != 0u && x3d_gl_is_vertex_array(gl, id));
}

static JSValue wgl_bind_vao(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_VAO, argv[0], WGL_UNWRAP_USE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_bind_vertex_array(gl, id);
    if (o) o->link_epoch = 1u;
    return JS_UNDEFINED;
}

/* ==========================================================================
 * Framebuffers & Renderbuffers
 * ========================================================================== */

static JSValue wgl_create_fbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_framebuffer(gl);
    return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_FRAMEBUFFER, id, true) : JS_NULL;
}

static JSValue wgl_delete_fbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_FRAMEBUFFER, argv[0], WGL_UNWRAP_DELETE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_delete_framebuffer(gl, id);
    wgl_invalidate_slot(ctx, c, WGL_OBJ_FRAMEBUFFER, id);
    o->deleted = true;
    return JS_UNDEFINED;
}

static JSValue wgl_is_fbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_FRAMEBUFFER, argv[0], WGL_UNWRAP_IS, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
    return JS_NewBool(ctx, o && o->link_epoch != 0u && x3d_gl_is_framebuffer(gl, id));
}

static JSValue wgl_bind_fbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_FRAMEBUFFER, argv[1], WGL_UNWRAP_USE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_bind_framebuffer(gl, target, id);
    if (o && (target == GL_FRAMEBUFFER || (c->is_webgl2 && (target == GL_DRAW_FRAMEBUFFER || target == GL_READ_FRAMEBUFFER)))) {
        o->link_epoch = 1u;
    }
    return JS_UNDEFINED;
}

static JSValue wgl_check_fbo_status(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    return JS_NewUint32(ctx, x3d_gl_check_framebuffer_status(gl, target));
}

static JSValue wgl_fbo_renderbuffer(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 4) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, att = 0, rbtarget = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToUint32(ctx, &att, argv[1]) < 0 ||
        JS_ToUint32(ctx, &rbtarget, argv[2]) < 0) return JS_EXCEPTION;
    bool valid = false;
    X3dGLuint rbid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_RENDERBUFFER, argv[3], WGL_UNWRAP_USE, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    if (!c->is_webgl2 && att >= GL_COLOR_ATTACHMENT1 && att <= GL_COLOR_ATTACHMENT15 &&
        !script_webgl_ext_enabled(ctx, this_val, "WEBGL_draw_buffers")) {
        wgl_set_gl_error(gl, GL_INVALID_ENUM);
        return JS_UNDEFINED;
    }
    x3d_gl_framebuffer_renderbuffer(gl, target, att, rbtarget, rbid);
    return JS_UNDEFINED;
}

static JSValue wgl_fbo_texture_2d(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 5) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, att = 0, textarget = 0;
    int32_t level = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToUint32(ctx, &att, argv[1]) < 0 ||
        JS_ToUint32(ctx, &textarget, argv[2]) < 0) return JS_EXCEPTION;
    bool valid = false;
    X3dGLuint texid = script_webgl_unwrap_tex(ctx, this_val, argv[3], &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (JS_ToInt32(ctx, &level, argv[4]) < 0) return JS_EXCEPTION;
    if (!valid) return JS_UNDEFINED;
    if (!c->is_webgl2 && att >= GL_COLOR_ATTACHMENT1 && att <= GL_COLOR_ATTACHMENT15 &&
        !script_webgl_ext_enabled(ctx, this_val, "WEBGL_draw_buffers")) {
        wgl_set_gl_error(gl, GL_INVALID_ENUM);
        return JS_UNDEFINED;
    }
    x3d_gl_framebuffer_texture_2d(gl, target, att, textarget, texid, level);
    return JS_UNDEFINED;
}

static JSValue wgl_fbo_texture_layer(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 5) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, att = 0;
    int32_t level = 0, layer = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToUint32(ctx, &att, argv[1]) < 0) return JS_EXCEPTION;
    bool valid = false;
    X3dGLuint texid = script_webgl_unwrap_tex(ctx, this_val, argv[2], &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (JS_ToInt32(ctx, &level, argv[3]) < 0 || JS_ToInt32(ctx, &layer, argv[4]) < 0) return JS_EXCEPTION;
    if (valid) x3d_gl_framebuffer_texture_layer(gl, target, att, texid, level, layer);
    return JS_UNDEFINED;
}

static JSValue wgl_get_fbo_attachment_param(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, att = 0, pname = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToUint32(ctx, &att, argv[1]) < 0 ||
        JS_ToUint32(ctx, &pname, argv[2]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (!c->is_webgl2 && att >= GL_COLOR_ATTACHMENT1 && att <= GL_COLOR_ATTACHMENT15 &&
        !script_webgl_ext_enabled(ctx, this_val, "WEBGL_draw_buffers")) {
        wgl_set_gl_error(gl, GL_INVALID_ENUM);
        return JS_NULL;
    }

    if (pname == GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME) {
        X3dGLint otype = WGL_I32_SENTINEL;
        x3d_gl_get_framebuffer_attachment_parameteriv(gl, target, att, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &otype);
        if (otype == WGL_I32_SENTINEL) return JS_NULL;
        X3dGLint oid = WGL_I32_SENTINEL;
        x3d_gl_get_framebuffer_attachment_parameteriv(gl, target, att, pname, &oid);
        if (oid == WGL_I32_SENTINEL || oid == 0) return JS_NULL;
        if ((uint32_t)otype == GL_TEXTURE) return script_webgl_wrap_tex(ctx, this_val, (X3dGLuint)oid);
        if ((uint32_t)otype == GL_RENDERBUFFER) return wgl_wrap_handle(ctx, c, WGL_OBJ_RENDERBUFFER, (X3dGLuint)oid, false);
        return JS_NULL;
    }

    X3dGLint val = WGL_I32_SENTINEL;
    x3d_gl_get_framebuffer_attachment_parameteriv(gl, target, att, pname, &val);
    if (val == WGL_I32_SENTINEL) return JS_NULL;
    if (pname == GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE ||
        pname == GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING ||
        pname == GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE ||
        (pname == GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE && val != 0)) {
        return JS_NewUint32(ctx, (uint32_t)val);
    }
    return JS_NewInt32(ctx, val);
}

static JSValue wgl_invalidate_fbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int is_sub)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, NULL, &gl)) return JS_EXCEPTION;
    if (argc < (is_sub ? 6 : 2)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, count = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    if (!JS_IsObject(argv[1])) return JS_ThrowTypeError(ctx, "Expected sequence of attachments");
    JSValue jlen = JS_GetPropertyStr(ctx, argv[1], "length");
    if (JS_IsException(jlen)) return JS_EXCEPTION;
    int rc = JS_ToUint32(ctx, &count, jlen);
    JS_FreeValue(ctx, jlen);
    if (rc < 0) return JS_EXCEPTION;

    int32_t x = 0, y = 0, w = 0, h = 0;
    if (is_sub) {
        if (JS_ToInt32(ctx, &x, argv[2]) < 0 || JS_ToInt32(ctx, &y, argv[3]) < 0 ||
            JS_ToInt32(ctx, &w, argv[4]) < 0 || JS_ToInt32(ctx, &h, argv[5]) < 0) return JS_EXCEPTION;
    }

    X3dGLenum stack_att[16];
    X3dGLenum *atts = (count <= 16u) ? stack_att : (X3dGLenum *)js_malloc(ctx, (size_t)count * sizeof(X3dGLenum));
    if (count > 16u && !atts) return JS_EXCEPTION;
    for (uint32_t i = 0; i < count; ++i) {
        JSValue el = JS_GetPropertyUint32(ctx, argv[1], i);
        int ok = JS_IsException(el) ? -1 : JS_ToUint32(ctx, &atts[i], el);
        JS_FreeValue(ctx, el);
        if (ok < 0) { if (atts != stack_att) js_free(ctx, atts); return JS_EXCEPTION; }
    }
    if (is_sub && (w < 0 || h < 0)) {
        wgl_set_gl_error(gl, GL_INVALID_VALUE);
    } else {
        x3d_gl_invalidate_framebuffer(gl, target, (X3dGLsizei)count, atts);
    }
    if (atts != stack_att) js_free(ctx, atts);
    return JS_UNDEFINED;
}

static JSValue wgl_draw_buffers(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    if (!JS_IsObject(argv[0])) return JS_ThrowTypeError(ctx, "Expected sequence of draw buffers");
    JSValue jlen = JS_GetPropertyStr(ctx, argv[0], "length");
    if (JS_IsException(jlen)) return JS_EXCEPTION;
    uint32_t count = 0;
    int rc = JS_ToUint32(ctx, &count, jlen);
    JS_FreeValue(ctx, jlen);
    if (rc < 0) return JS_EXCEPTION;

    X3dGLenum stack_buf[16];
    X3dGLenum *bufs = (count <= 16u) ? stack_buf : (X3dGLenum *)js_malloc(ctx, (size_t)count * sizeof(X3dGLenum));
    if (count > 16u && !bufs) return JS_EXCEPTION;
    for (uint32_t i = 0; i < count; ++i) {
        JSValue el = JS_GetPropertyUint32(ctx, argv[0], i);
        int ok = JS_IsException(el) ? -1 : JS_ToUint32(ctx, &bufs[i], el);
        JS_FreeValue(ctx, el);
        if (ok < 0) { if (bufs != stack_buf) js_free(ctx, bufs); return JS_EXCEPTION; }
    }
    x3d_gl_draw_buffers(gl, (X3dGLsizei)count, bufs);
    if (bufs != stack_buf) js_free(ctx, bufs);
    return JS_UNDEFINED;
}

static JSValue wgl_blit_fbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    AsterNode *n = NULL;
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, &n, &gl)) return JS_EXCEPTION;
    if (argc < 10) return JS_ThrowTypeError(ctx, "Not enough arguments");
    int32_t c0[8];
    for (int i = 0; i < 8; ++i) {
        if (JS_ToInt32(ctx, &c0[i], argv[i]) < 0) return JS_EXCEPTION;
    }
    uint32_t mask = 0, filter = 0;
    if (JS_ToUint32(ctx, &mask, argv[8]) < 0 || JS_ToUint32(ctx, &filter, argv[9]) < 0) return JS_EXCEPTION;
    x3d_gl_blit_framebuffer(gl, c0[0], c0[1], c0[2], c0[3], c0[4], c0[5], c0[6], c0[7], mask, filter);
    wgl_mark_if_default_fbo(gl, n);
    return JS_UNDEFINED;
}

static JSValue wgl_create_rbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_renderbuffer(gl);
    return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_RENDERBUFFER, id, true) : JS_NULL;
}

static JSValue wgl_delete_rbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_RENDERBUFFER, argv[0], WGL_UNWRAP_DELETE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_delete_renderbuffer(gl, id);
    wgl_invalidate_slot(ctx, c, WGL_OBJ_RENDERBUFFER, id);
    o->deleted = true;
    return JS_UNDEFINED;
}

static JSValue wgl_is_rbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_RENDERBUFFER, argv[0], WGL_UNWRAP_IS, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
    return JS_NewBool(ctx, o && o->link_epoch != 0u && x3d_gl_is_renderbuffer(gl, id));
}

static JSValue wgl_bind_rbo(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_RENDERBUFFER, argv[1], WGL_UNWRAP_USE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_bind_renderbuffer(gl, target, id);
    if (o && target == GL_RENDERBUFFER) o->link_epoch = 1u;
    return JS_UNDEFINED;
}

static JSValue wgl_rbo_storage(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int is_msaa)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, is_msaa != 0, NULL, &gl)) return JS_EXCEPTION;
    if (argc < (is_msaa ? 5 : 4)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, intfmt = 0;
    int32_t samples = 0, w = 0, h = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    if (is_msaa) {
        if (JS_ToInt32(ctx, &samples, argv[1]) < 0 || JS_ToUint32(ctx, &intfmt, argv[2]) < 0 ||
            JS_ToInt32(ctx, &w, argv[3]) < 0 || JS_ToInt32(ctx, &h, argv[4]) < 0) return JS_EXCEPTION;
        x3d_gl_renderbuffer_storage_multisample(gl, target, samples, intfmt, w, h);
    } else {
        if (JS_ToUint32(ctx, &intfmt, argv[1]) < 0 ||
            JS_ToInt32(ctx, &w, argv[2]) < 0 || JS_ToInt32(ctx, &h, argv[3]) < 0) return JS_EXCEPTION;
        x3d_gl_renderbuffer_storage(gl, target, intfmt, w, h);
    }
    return JS_UNDEFINED;
}

static JSValue wgl_get_rbo_param(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, false, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, pname = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    X3dGLint val = WGL_I32_SENTINEL;
    x3d_gl_get_renderbuffer_parameteriv(gl, target, pname, &val);
    if (val == WGL_I32_SENTINEL) return JS_NULL;
    return (pname == GL_RENDERBUFFER_INTERNAL_FORMAT) ? JS_NewUint32(ctx, (uint32_t)val) : JS_NewInt32(ctx, val);
}

static JSValue wgl_get_internalformat_param(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, intfmt = 0, pname = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 ||
        JS_ToUint32(ctx, &intfmt, argv[1]) < 0 ||
        JS_ToUint32(ctx, &pname, argv[2]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (target != GL_RENDERBUFFER || pname != GL_SAMPLES) {
        wgl_set_gl_error(gl, GL_INVALID_ENUM);
        return JS_NULL;
    }

    int fmt_kind = 0; /* 0=invalid, 1=multisample-ok, 2=integer (no MSAA) */
    switch (intfmt) {
        case GL_R8: case GL_RG8: case GL_RGB8: case GL_RGBA8:
        case GL_RGB565: case GL_RGBA4: case GL_RGB5_A1:
        case GL_RGB10_A2: case GL_SRGB8_ALPHA8:
        case GL_DEPTH_COMPONENT16: case GL_DEPTH_COMPONENT24: case GL_DEPTH_COMPONENT32F:
        case GL_DEPTH24_STENCIL8: case GL_DEPTH32F_STENCIL8: case GL_STENCIL_INDEX8:
        case GL_DEPTH_STENCIL:
            fmt_kind = 1; break;
        case GL_R16F: case GL_RG16F: case GL_RGBA16F:
        case GL_R32F: case GL_RG32F: case GL_RGBA32F: case GL_R11F_G11F_B10F:
            if (script_webgl_ext_enabled(ctx, this_val, "EXT_color_buffer_float") ||
                script_webgl_ext_enabled(ctx, this_val, "EXT_color_buffer_half_float")) {
                fmt_kind = 1;
            }
            break;
        case GL_R8I: case GL_R8UI: case GL_R16I: case GL_R16UI: case GL_R32I: case GL_R32UI:
        case GL_RG8I: case GL_RG8UI: case GL_RG16I: case GL_RG16UI: case GL_RG32I: case GL_RG32UI:
        case GL_RGBA8I: case GL_RGBA8UI: case GL_RGBA16I: case GL_RGBA16UI:
        case GL_RGBA32I: case GL_RGBA32UI: case GL_RGB10_A2UI:
            fmt_kind = 2; break;
        default:
            break;
    }
    if (fmt_kind == 0) {
        wgl_set_gl_error(gl, GL_INVALID_ENUM);
        return JS_NULL;
    }
    if (fmt_kind == 2) return wgl_new_i32_array(ctx, NULL, 0);

    X3dGLint max_smp = 0;
    x3d_gl_get_integerv(gl, GL_MAX_SAMPLES, &max_smp);
    if (max_smp >= 4) {
        static const X3dGLint k_smp[2] = { 4, 1 };
        return wgl_new_i32_array(ctx, k_smp, 2);
    }
    static const X3dGLint k_smp1[1] = { 1 };
    return wgl_new_i32_array(ctx, k_smp1, 1);
}

/* ==========================================================================
 * Samplers, Transform Feedback, Queries, Sync Fences & Draw Calls
 * ========================================================================== */

static JSValue wgl_create_sampler(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_sampler(gl);
    return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_SAMPLER, id, true) : JS_NULL;
}

static JSValue wgl_delete_sampler(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SAMPLER, argv[0], WGL_UNWRAP_DELETE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_delete_sampler(gl, id);
    wgl_invalidate_slot(ctx, c, WGL_OBJ_SAMPLER, id);
    o->deleted = true;
    return JS_UNDEFINED;
}

static JSValue wgl_is_sampler(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SAMPLER, argv[0], WGL_UNWRAP_IS, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
    return JS_NewBool(ctx, x3d_gl_is_sampler(gl, id));
}

static JSValue wgl_bind_sampler(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t unit = 0;
    if (JS_ToUint32(ctx, &unit, argv[0]) < 0) return JS_EXCEPTION;
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SAMPLER, argv[1], WGL_UNWRAP_USE, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_bind_sampler(gl, unit, id);
    return JS_UNDEFINED;
}

static JSValue wgl_sampler_param(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int is_f)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SAMPLER, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t pname = 0;
    if (JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    if (is_f) {
        double fp = 0.0;
        if (JS_ToFloat64(ctx, &fp, argv[2]) < 0) return JS_EXCEPTION;
        if (valid) x3d_gl_sampler_parameterf(gl, id, pname, (float)fp);
    } else {
        int32_t ip = 0;
        if (JS_ToInt32(ctx, &ip, argv[2]) < 0) return JS_EXCEPTION;
        if (valid) x3d_gl_sampler_parameteri(gl, id, pname, ip);
    }
    return JS_UNDEFINED;
}

static JSValue wgl_get_sampler_param(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_SAMPLER, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t pname = 0;
    if (JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;
    if (pname == GL_TEXTURE_MIN_LOD || pname == GL_TEXTURE_MAX_LOD || pname == GL_TEXTURE_MAX_ANISOTROPY_EXT) {
        float fv = -987654.0f;
        x3d_gl_get_sampler_parameterfv(gl, id, pname, &fv);
        return (fv == -987654.0f) ? JS_NULL : JS_NewFloat64(ctx, fv);
    }
    X3dGLint iv = WGL_I32_SENTINEL;
    x3d_gl_get_sampler_parameteriv(gl, id, pname, &iv);
    return (iv == WGL_I32_SENTINEL) ? JS_NULL : JS_NewUint32(ctx, (uint32_t)iv);
}

static JSValue wgl_create_xfb(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_transform_feedback(gl);
    return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_XFB, id, true) : JS_NULL;
}

static JSValue wgl_delete_xfb(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_XFB, argv[0], WGL_UNWRAP_DELETE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_delete_transform_feedback(gl, id);
    if (!x3d_gl_is_transform_feedback(gl, id)) {
        wgl_invalidate_slot(ctx, c, WGL_OBJ_XFB, id);
        o->deleted = true;
        if (id < c->xfb_state_cap) memset(&c->xfb_states[id], 0, sizeof(WglXfbState));
    }
    return JS_UNDEFINED;
}

static JSValue wgl_is_xfb(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_XFB, argv[0], WGL_UNWRAP_IS, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
    return JS_NewBool(ctx, o && o->link_epoch != 0u && x3d_gl_is_transform_feedback(gl, id));
}

static JSValue wgl_bind_xfb(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_XFB, argv[1], WGL_UNWRAP_USE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_bind_transform_feedback(gl, target, id);
    if (o && target == GL_TRANSFORM_FEEDBACK) {
        X3dGLint cur = 0;
        x3d_gl_get_integerv(gl, GL_TRANSFORM_FEEDBACK_BINDING, &cur);
        if ((X3dGLuint)cur == id) o->link_epoch = 1u;
    }
    return JS_UNDEFINED;
}

static JSValue wgl_xfb_ctrl(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    /* magic: 0=begin, 1=end, 2=pause, 3=resume */
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, NULL, &gl)) return JS_EXCEPTION;
    if (magic == 0) {
        if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
        uint32_t mode = 0;
        if (JS_ToUint32(ctx, &mode, argv[0]) < 0) return JS_EXCEPTION;
        x3d_gl_begin_transform_feedback(gl, mode);
    } else if (magic == 1) x3d_gl_end_transform_feedback(gl);
    else if (magic == 2) x3d_gl_pause_transform_feedback(gl);
    else x3d_gl_resume_transform_feedback(gl);
    return JS_UNDEFINED;
}

static JSValue wgl_xfb_varyings(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint pid = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_PROGRAM, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (!JS_IsObject(argv[1])) return JS_ThrowTypeError(ctx, "Expected sequence of varying names");
    JSValue jlen = JS_GetPropertyStr(ctx, argv[1], "length");
    if (JS_IsException(jlen)) return JS_EXCEPTION;
    uint32_t count = 0, buf_mode = 0;
    int rc = JS_ToUint32(ctx, &count, jlen);
    JS_FreeValue(ctx, jlen);
    if (rc < 0 || JS_ToUint32(ctx, &buf_mode, argv[2]) < 0) return JS_EXCEPTION;

    const char **names = count ? (const char **)js_mallocz(ctx, (size_t)count * sizeof(char *)) : NULL;
    if (count && !names) return JS_EXCEPTION;
    for (uint32_t i = 0; i < count; ++i) {
        JSValue el = JS_GetPropertyUint32(ctx, argv[1], i);
        if (JS_IsException(el)) goto fail;
        names[i] = JS_ToCString(ctx, el);
        JS_FreeValue(ctx, el);
        if (!names[i]) goto fail;
    }
    if (valid) x3d_gl_transform_feedback_varyings(gl, pid, (X3dGLsizei)count, names, buf_mode);
    for (uint32_t i = 0; i < count; ++i) JS_FreeCString(ctx, names[i]);
    js_free(ctx, (void *)names);
    return JS_UNDEFINED;

fail:
    for (uint32_t i = 0; i < count; ++i) if (names[i]) JS_FreeCString(ctx, names[i]);
    js_free(ctx, (void *)names);
    return JS_EXCEPTION;
}

static JSValue wgl_create_query(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)argc; (void)argv;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint id = x3d_gl_create_query(gl);
    return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_QUERY, id, true) : JS_NULL;
}

static JSValue wgl_delete_query(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    ScriptWebGLObj *o = NULL;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_QUERY, argv[0], WGL_UNWRAP_DELETE, &o, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_delete_query(gl, id);
    wgl_invalidate_slot(ctx, c, WGL_OBJ_QUERY, id);
    o->deleted = true;
    return JS_UNDEFINED;
}

static JSValue wgl_is_query(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_QUERY, argv[0], WGL_UNWRAP_IS, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
    return JS_NewBool(ctx, x3d_gl_is_query(gl, id));
}

static JSValue wgl_begin_query(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_QUERY, argv[1], WGL_UNWRAP_USE, NULL, &valid);
    if (!valid) return JS_HasException(ctx) ? JS_EXCEPTION : JS_UNDEFINED;
    x3d_gl_begin_query(gl, target, id);
    return JS_UNDEFINED;
}

static JSValue wgl_end_query(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, true, NULL, &gl)) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0) return JS_EXCEPTION;
    x3d_gl_end_query(gl, target);
    return JS_UNDEFINED;
}

static JSValue wgl_get_query(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, pname = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint qid = x3d_gl_get_query(gl, target, pname);
    return qid ? wgl_wrap_handle(ctx, c, WGL_OBJ_QUERY, qid, false) : JS_NULL;
}

static JSValue wgl_get_query_param(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    bool valid = false;
    X3dGLuint id = wgl_unwrap_handle(ctx, c, gl, WGL_OBJ_QUERY, argv[0], WGL_UNWRAP_USE, NULL, &valid);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t pname = 0;
    if (JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    if (!valid || x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLuint64 v64 = UINT64_MAX - 1337ULL;
    x3d_gl_get_query_objectui64v(gl, id, pname, &v64);
    if (v64 == UINT64_MAX - 1337ULL) return JS_NULL;
    if (pname == GL_QUERY_RESULT_AVAILABLE) return JS_NewBool(ctx, v64 != 0ULL);
    return (v64 <= 0xFFFFFFFFULL) ? JS_NewUint32(ctx, (uint32_t)v64) : JS_NewFloat64(ctx, (double)v64);
}

static X3dGLsync wgl_unwrap_sync(JSContext *ctx, ScriptWebGLCtx *c, X3dGlContext *gl,
                                 JSValueConst val, WglUnwrapMode mode, ScriptWebGLObj **out_obj)
{
    if (out_obj) *out_obj = NULL;
    if (JS_IsNull(val) || JS_IsUndefined(val)) {
        if (mode == WGL_UNWRAP_USE && !x3d_gl_is_context_lost(gl)) wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return NULL;
    }
    ScriptWebGLObj *o = JS_GetOpaque(val, wgl_obj_classes[WGL_OBJ_SYNC]);
    if (!o) {
        JS_ThrowTypeError(ctx, "Expected WebGLSync");
        return NULL;
    }
    if (x3d_gl_is_context_lost(gl)) return NULL;
    if (o->ctx_id != c->ctx_id) {
        if (mode != WGL_UNWRAP_IS) wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        return NULL;
    }
    if (o->ctx_epoch != c->ctx_epoch || o->deleted || !o->sync) {
        if (mode == WGL_UNWRAP_USE) wgl_set_gl_error(gl, GL_INVALID_VALUE);
        return NULL;
    }
    if (out_obj) *out_obj = o;
    return o->sync;
}

static JSValue wgl_fence_sync(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t cond = 0, flags = 0;
    if (JS_ToUint32(ctx, &cond, argv[0]) < 0 || JS_ToUint32(ctx, &flags, argv[1]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLsync s = x3d_gl_fence_sync(gl, cond, flags);
    if (!s) return JS_NULL;
    JSValue obj = JS_NewObjectClass(ctx, (int)wgl_obj_classes[WGL_OBJ_SYNC]);
    if (JS_IsException(obj)) return obj;
    ScriptWebGLObj *o = (ScriptWebGLObj *)js_mallocz(ctx, sizeof(*o));
    if (!o) { JS_FreeValue(ctx, obj); return JS_EXCEPTION; }
    o->kind = WGL_OBJ_SYNC;
    o->ctx_id = c->ctx_id;
    o->ctx_epoch = c->ctx_epoch;
    o->sync = s;
    JS_SetOpaque(obj, o);
    return obj;
}

static JSValue wgl_is_sync(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    X3dGLsync s = wgl_unwrap_sync(ctx, c, gl, argv[0], WGL_UNWRAP_IS, NULL);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    return JS_NewBool(ctx, s != NULL && x3d_gl_is_sync(gl, s));
}

static JSValue wgl_delete_sync(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    ScriptWebGLObj *o = NULL;
    X3dGLsync s = wgl_unwrap_sync(ctx, c, gl, argv[0], WGL_UNWRAP_DELETE, &o);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    if (s && o) {
        x3d_gl_delete_sync(gl, s);
        o->sync = NULL;
        o->deleted = true;
    }
    return JS_UNDEFINED;
}

static JSValue wgl_client_wait_sync(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    X3dGLsync s = wgl_unwrap_sync(ctx, c, gl, argv[0], WGL_UNWRAP_USE, NULL);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t flags = 0;
    double timeout_d = 0.0;
    if (JS_ToUint32(ctx, &flags, argv[1]) < 0 || JS_ToFloat64(ctx, &timeout_d, argv[2]) < 0) return JS_EXCEPTION;
    if (timeout_d < 0.0 || !isfinite(timeout_d)) return JS_ThrowTypeError(ctx, "Invalid timeout");
    if (x3d_gl_is_context_lost(gl) || !s) return JS_NewUint32(ctx, GL_WAIT_FAILED);
    if (timeout_d > (double)WGL_MAX_WAIT_TIMEOUT_NS) {
        wgl_set_gl_error(gl, GL_INVALID_OPERATION);
        return JS_NewUint32(ctx, GL_WAIT_FAILED);
    }
    return JS_NewUint32(ctx, x3d_gl_client_wait_sync(gl, s, flags, (X3dGLuint64)timeout_d));
}

static JSValue wgl_wait_sync(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 3) return JS_ThrowTypeError(ctx, "Not enough arguments");
    X3dGLsync s = wgl_unwrap_sync(ctx, c, gl, argv[0], WGL_UNWRAP_USE, NULL);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t flags = 0;
    double timeout_d = 0.0;
    if (JS_ToUint32(ctx, &flags, argv[1]) < 0 || JS_ToFloat64(ctx, &timeout_d, argv[2]) < 0) return JS_EXCEPTION;
    if (!s || x3d_gl_is_context_lost(gl)) return JS_UNDEFINED;
    X3dGLuint64 tns = (timeout_d == -1.0) ? GL_TIMEOUT_IGNORED : 0ULL;
    x3d_gl_wait_sync(gl, s, flags, tns);
    return JS_UNDEFINED;
}

static JSValue wgl_get_sync_param(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    X3dGLsync s = wgl_unwrap_sync(ctx, c, gl, argv[0], WGL_UNWRAP_USE, NULL);
    if (JS_HasException(ctx)) return JS_EXCEPTION;
    uint32_t pname = 0;
    if (JS_ToUint32(ctx, &pname, argv[1]) < 0) return JS_EXCEPTION;
    if (!s || x3d_gl_is_context_lost(gl)) return JS_NULL;
    X3dGLint val = WGL_I32_SENTINEL;
    x3d_gl_get_synciv(gl, s, pname, &val);
    return (val == WGL_I32_SENTINEL) ? JS_NULL : JS_NewUint32(ctx, (uint32_t)val);
}

static JSValue wgl_draw_arrays(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int instanced)
{
    AsterNode *n = NULL;
    X3dGlContext *gl = NULL;
    if (!wgl_get_ctx(ctx, this_val, instanced != 0, &n, &gl)) return JS_EXCEPTION;
    if (argc < (instanced ? 4 : 3)) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t mode = 0;
    int32_t first = 0, count = 0, primcount = 1;
    if (JS_ToUint32(ctx, &mode, argv[0]) < 0 ||
        JS_ToInt32(ctx, &first, argv[1]) < 0 ||
        JS_ToInt32(ctx, &count, argv[2]) < 0) return JS_EXCEPTION;
    if (instanced && JS_ToInt32(ctx, &primcount, argv[3]) < 0) return JS_EXCEPTION;
    if (instanced) x3d_gl_draw_arrays_instanced(gl, mode, first, count, primcount);
    else x3d_gl_draw_arrays(gl, mode, first, count);
    wgl_mark_if_default_fbo(gl, n);
    return JS_UNDEFINED;
}

static JSValue wgl_draw_elements(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
    /* magic: 0=drawElements, 1=drawElementsInstanced, 2=drawRangeElements */
    AsterNode *n = NULL;
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, magic != 0, &n, &gl);
    if (!c) return JS_EXCEPTION;
    int req = (magic == 0) ? 4 : ((magic == 1) ? 5 : 6);
    if (argc < req) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t mode = 0, start = 0, end = 0, type = 0;
    int32_t count = 0, primcount = 1;
    int64_t off = 0;
    if (JS_ToUint32(ctx, &mode, argv[0]) < 0) return JS_EXCEPTION;
    if (magic == 2) {
        if (JS_ToUint32(ctx, &start, argv[1]) < 0 || JS_ToUint32(ctx, &end, argv[2]) < 0 ||
            JS_ToInt32(ctx, &count, argv[3]) < 0 || JS_ToUint32(ctx, &type, argv[4]) < 0 ||
            JS_ToInt64(ctx, &off, argv[5]) < 0) return JS_EXCEPTION;
        x3d_gl_draw_range_elements(gl, mode, start, end, count, type, (X3dGLintptr)off);
    } else {
        if (JS_ToInt32(ctx, &count, argv[1]) < 0 || JS_ToUint32(ctx, &type, argv[2]) < 0 ||
            JS_ToInt64(ctx, &off, argv[3]) < 0) return JS_EXCEPTION;
        if (magic == 1 && JS_ToInt32(ctx, &primcount, argv[4]) < 0) return JS_EXCEPTION;
        if (!c->is_webgl2 && type == GL_UNSIGNED_INT &&
            !script_webgl_ext_enabled(ctx, this_val, "OES_element_index_uint")) {
            wgl_set_gl_error(gl, GL_INVALID_ENUM);
            return JS_UNDEFINED;
        }
        if (magic == 1) x3d_gl_draw_elements_instanced(gl, mode, count, type, (X3dGLintptr)off, primcount);
        else x3d_gl_draw_elements(gl, mode, count, type, (X3dGLintptr)off);
    }
    wgl_mark_if_default_fbo(gl, n);
    return JS_UNDEFINED;
}

/* ==========================================================================
 * Comprehensive WebGL 1.0 & 2.0 getParameter & getIndexedParameter
 * ========================================================================== */

static JSValue wgl_compressed_formats_array(JSContext *ctx, JSValueConst this_val)
{
    X3dGLuint fmts[32];
    uint32_t n = 0;
    if (script_webgl_ext_enabled(ctx, this_val, "WEBGL_compressed_texture_s3tc")) {
        fmts[n++] = 0x83F0u; fmts[n++] = 0x83F1u; fmts[n++] = 0x83F2u; fmts[n++] = 0x83F3u;
    }
    if (script_webgl_ext_enabled(ctx, this_val, "WEBGL_compressed_texture_s3tc_srgb")) {
        fmts[n++] = 0x8C4Cu; fmts[n++] = 0x8C4Du; fmts[n++] = 0x8C4Eu; fmts[n++] = 0x8C4Fu;
    }
    if (script_webgl_ext_enabled(ctx, this_val, "EXT_texture_compression_bptc")) {
        fmts[n++] = 0x8E8Cu; fmts[n++] = 0x8E8Du; fmts[n++] = 0x8E8Eu; fmts[n++] = 0x8E8Fu;
    }
    if (script_webgl_ext_enabled(ctx, this_val, "WEBGL_compressed_texture_etc")) {
        fmts[n++] = 0x9270u; fmts[n++] = 0x9271u; fmts[n++] = 0x9272u; fmts[n++] = 0x9273u;
        fmts[n++] = 0x9274u; fmts[n++] = 0x9275u; fmts[n++] = 0x9276u; fmts[n++] = 0x9277u;
        fmts[n++] = 0x9278u; fmts[n++] = 0x9279u;
    }
    if (script_webgl_ext_enabled(ctx, this_val, "WEBGL_compressed_texture_astc")) {
        fmts[n++] = 0x93B0u; fmts[n++] = 0x93D0u;
    }
    return wgl_new_u32_array(ctx, fmts, n);
}

static JSValue wgl_get_parameter(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, false, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 1) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t pname = 0;
    if (JS_ToUint32(ctx, &pname, argv[0]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;

    switch (pname) {
        case GL_EXTENSIONS:
            wgl_set_gl_error(gl, GL_INVALID_ENUM);
            return JS_NULL;
        case GL_VENDOR:
        case GL_RENDERER:
        case GL_VERSION:
        case GL_SHADING_LANGUAGE_VERSION: {
            const char *s = x3d_gl_get_string(gl, pname);
            return s ? JS_NewString(ctx, s) : JS_NULL;
        }
        case GL_UNMASKED_VENDOR_WEBGL:
        case GL_UNMASKED_RENDERER_WEBGL: {
            if (!script_webgl_ext_enabled(ctx, this_val, "WEBGL_debug_renderer_info")) {
                wgl_set_gl_error(gl, GL_INVALID_ENUM);
                return JS_NULL;
            }
            const char *s = x3d_gl_get_string(gl, pname);
            return s ? JS_NewString(ctx, s) : JS_NULL;
        }
        case GL_COMPRESSED_TEXTURE_FORMATS:
            return wgl_compressed_formats_array(ctx, this_val);

        /* Wrapped WebGL object bindings */
        case GL_ARRAY_BUFFER_BINDING:
        case GL_ELEMENT_ARRAY_BUFFER_BINDING:
        case GL_COPY_READ_BUFFER_BINDING:
        case GL_COPY_WRITE_BUFFER_BINDING:
        case GL_PIXEL_PACK_BUFFER_BINDING:
        case GL_PIXEL_UNPACK_BUFFER_BINDING:
        case GL_TRANSFORM_FEEDBACK_BUFFER_BINDING:
        case GL_UNIFORM_BUFFER_BINDING: {
            X3dGLint id = WGL_I32_SENTINEL;
            x3d_gl_get_integerv(gl, pname, &id);
            if (id == WGL_I32_SENTINEL || id == 0) return JS_NULL;
            return wgl_wrap_handle(ctx, c, WGL_OBJ_BUFFER, (X3dGLuint)id, false);
        }
        case GL_CURRENT_PROGRAM: {
            X3dGLint id = 0;
            x3d_gl_get_integerv(gl, pname, &id);
            return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_PROGRAM, (X3dGLuint)id, false) : JS_NULL;
        }
        case GL_FRAMEBUFFER_BINDING:
        case GL_READ_FRAMEBUFFER_BINDING: {
            X3dGLint id = WGL_I32_SENTINEL;
            x3d_gl_get_integerv(gl, pname, &id);
            if (id == WGL_I32_SENTINEL || id == 0) return JS_NULL;
            return wgl_wrap_handle(ctx, c, WGL_OBJ_FRAMEBUFFER, (X3dGLuint)id, false);
        }
        case GL_RENDERBUFFER_BINDING: {
            X3dGLint id = 0;
            x3d_gl_get_integerv(gl, pname, &id);
            return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_RENDERBUFFER, (X3dGLuint)id, false) : JS_NULL;
        }
        case GL_TEXTURE_BINDING_2D:
        case GL_TEXTURE_BINDING_CUBE_MAP:
        case GL_TEXTURE_BINDING_3D:
        case GL_TEXTURE_BINDING_2D_ARRAY: {
            X3dGLint id = WGL_I32_SENTINEL;
            x3d_gl_get_integerv(gl, pname, &id);
            if (id == WGL_I32_SENTINEL || id == 0) return JS_NULL;
            return script_webgl_wrap_tex(ctx, this_val, (X3dGLuint)id);
        }
        case GL_VERTEX_ARRAY_BINDING: {
            if (!c->is_webgl2 && !script_webgl_ext_enabled(ctx, this_val, "OES_vertex_array_object")) {
                wgl_set_gl_error(gl, GL_INVALID_ENUM);
                return JS_NULL;
            }
            X3dGLint id = 0;
            x3d_gl_get_integerv(gl, pname, &id);
            return id ? wgl_wrap_handle(ctx, c, WGL_OBJ_VAO, (X3dGLuint)id, false) : JS_NULL;
        }
        case GL_SAMPLER_BINDING: {
            X3dGLint id = WGL_I32_SENTINEL;
            x3d_gl_get_integerv(gl, pname, &id);
            if (id == WGL_I32_SENTINEL || id == 0) return JS_NULL;
            return wgl_wrap_handle(ctx, c, WGL_OBJ_SAMPLER, (X3dGLuint)id, false);
        }
        case GL_TRANSFORM_FEEDBACK_BINDING: {
            X3dGLint id = WGL_I32_SENTINEL;
            x3d_gl_get_integerv(gl, pname, &id);
            if (id == WGL_I32_SENTINEL || id == 0) return JS_NULL;
            return wgl_wrap_handle(ctx, c, WGL_OBJ_XFB, (X3dGLuint)id, false);
        }

        /* Vector / TypedArray state queries */
        case GL_VIEWPORT:
        case GL_SCISSOR_BOX: {
            X3dGLint iv[4] = {0};
            x3d_gl_get_integerv(gl, pname, iv);
            return wgl_new_i32_array(ctx, iv, 4);
        }
        case GL_MAX_VIEWPORT_DIMS: {
            X3dGLint iv[2] = {0};
            x3d_gl_get_integerv(gl, pname, iv);
            return wgl_new_i32_array(ctx, iv, 2);
        }
        case GL_COLOR_CLEAR_VALUE:
        case GL_BLEND_COLOR: {
            float fv[4] = {0};
            x3d_gl_get_floatv(gl, pname, fv);
            return wgl_new_f32_array(ctx, fv, 4);
        }
        case GL_DEPTH_RANGE:
        case GL_ALIASED_POINT_SIZE_RANGE:
        case GL_ALIASED_LINE_WIDTH_RANGE: {
            float fv[2] = {0};
            x3d_gl_get_floatv(gl, pname, fv);
            return wgl_new_f32_array(ctx, fv, 2);
        }
        case GL_COLOR_WRITEMASK: {
            X3dGLint iv[4] = {0};
            x3d_gl_get_integerv(gl, pname, iv);
            return wgl_new_bool_array(ctx, iv, 4);
        }

        /* Float scalars */
        case GL_DEPTH_CLEAR_VALUE:
        case GL_LINE_WIDTH:
        case GL_POLYGON_OFFSET_FACTOR:
        case GL_POLYGON_OFFSET_UNITS:
        case GL_SAMPLE_COVERAGE_VALUE:
        case GL_MAX_TEXTURE_LOD_BIAS: {
            float fv = -987654.0f;
            x3d_gl_get_floatv(gl, pname, &fv);
            return (fv == -987654.0f) ? JS_NULL : JS_NewFloat64(ctx, fv);
        }
        case GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT: {
            if (!script_webgl_ext_enabled(ctx, this_val, "EXT_texture_filter_anisotropic")) {
                wgl_set_gl_error(gl, GL_INVALID_ENUM);
                return JS_NULL;
            }
            float fv = 1.0f;
            x3d_gl_get_floatv(gl, pname, &fv);
            return JS_NewFloat64(ctx, fv);
        }

        /* Booleans */
        case GL_BLEND:
        case GL_CULL_FACE:
        case GL_DEPTH_TEST:
        case GL_DEPTH_WRITEMASK:
        case GL_DITHER:
        case GL_POLYGON_OFFSET_FILL:
        case GL_SAMPLE_ALPHA_TO_COVERAGE:
        case GL_SAMPLE_COVERAGE:
        case GL_SAMPLE_COVERAGE_INVERT:
        case GL_SCISSOR_TEST:
        case GL_STENCIL_TEST:
        case GL_UNPACK_FLIP_Y_WEBGL:
        case GL_UNPACK_PREMULTIPLY_ALPHA_WEBGL:
        case GL_RASTERIZER_DISCARD:
        case GL_PRIMITIVE_RESTART_FIXED_INDEX:
        case GL_TRANSFORM_FEEDBACK_ACTIVE:
        case GL_TRANSFORM_FEEDBACK_PAUSED: {
            X3dGLint iv = WGL_I32_SENTINEL;
            x3d_gl_get_integerv(gl, pname, &iv);
            return (iv == WGL_I32_SENTINEL) ? JS_NULL : JS_NewBool(ctx, iv != 0);
        }
        case GL_GPU_DISJOINT_EXT:
            if (script_webgl_ext_enabled(ctx, this_val, "EXT_disjoint_timer_query") ||
                script_webgl_ext_enabled(ctx, this_val, "EXT_disjoint_timer_query_webgl2")) {
                return JS_FALSE;
            }
            wgl_set_gl_error(gl, GL_INVALID_ENUM);
            return JS_NULL;

        /* Extension-gated enums & extra WebGL 2 limits */
        case GL_FRAGMENT_SHADER_DERIVATIVE_HINT: {
            if (!c->is_webgl2) {
                if (!script_webgl_ext_enabled(ctx, this_val, "OES_standard_derivatives")) {
                    wgl_set_gl_error(gl, GL_INVALID_ENUM);
                    return JS_NULL;
                }
                uint8_t code = (c->power_pref >> 4u) & 3u;
                return JS_NewUint32(ctx, code == 1u ? GL_FASTEST : (code == 2u ? GL_NICEST : GL_DONT_CARE));
            }
            X3dGLint iv = GL_DONT_CARE;
            x3d_gl_get_integerv(gl, pname, &iv);
            return JS_NewUint32(ctx, (uint32_t)iv);
        }
        case GL_MAX_COLOR_ATTACHMENTS:
        case GL_MAX_DRAW_BUFFERS: {
            if (!c->is_webgl2 && !script_webgl_ext_enabled(ctx, this_val, "WEBGL_draw_buffers")) {
                wgl_set_gl_error(gl, GL_INVALID_ENUM);
                return JS_NULL;
            }
            X3dGLint iv = 1;
            x3d_gl_get_integerv(gl, pname, &iv);
            return JS_NewInt32(ctx, iv);
        }
        case GL_MAX_CLIENT_WAIT_TIMEOUT_WEBGL:
            if (!c->is_webgl2) { wgl_set_gl_error(gl, GL_INVALID_ENUM); return JS_NULL; }
            return JS_NewInt64(ctx, (int64_t)WGL_MAX_WAIT_TIMEOUT_NS);
        case GL_MAX_SERVER_WAIT_TIMEOUT:
            if (!c->is_webgl2) { wgl_set_gl_error(gl, GL_INVALID_ENUM); return JS_NULL; }
            return JS_NewInt32(ctx, 0);
        case GL_MAX_ELEMENT_INDEX:
            if (!c->is_webgl2) { wgl_set_gl_error(gl, GL_INVALID_ENUM); return JS_NULL; }
            return JS_NewInt64(ctx, 0xFFFFFFFFLL);
        case GL_MAX_COMBINED_VERTEX_UNIFORM_COMPONENTS:
        case GL_MAX_COMBINED_FRAGMENT_UNIFORM_COMPONENTS: {
            if (!c->is_webgl2) { wgl_set_gl_error(gl, GL_INVALID_ENUM); return JS_NULL; }
            X3dGLint ubo_sz = 16384;
            x3d_gl_get_integerv(gl, GL_MAX_UNIFORM_BLOCK_SIZE, &ubo_sz);
            return JS_NewInt64(ctx, 12LL * ((int64_t)ubo_sz / 4LL) + 4096LL);
        }
        case GL_MAX_VARYING_COMPONENTS:
        case GL_MAX_VERTEX_OUTPUT_COMPONENTS:
        case GL_MAX_FRAGMENT_INPUT_COMPONENTS:
            if (!c->is_webgl2) { wgl_set_gl_error(gl, GL_INVALID_ENUM); return JS_NULL; }
            return JS_NewInt32(ctx, 64);
        case GL_MIN_PROGRAM_TEXEL_OFFSET:
            if (!c->is_webgl2) { wgl_set_gl_error(gl, GL_INVALID_ENUM); return JS_NULL; }
            return JS_NewInt32(ctx, -8);
        case GL_MAX_PROGRAM_TEXEL_OFFSET:
            if (!c->is_webgl2) { wgl_set_gl_error(gl, GL_INVALID_ENUM); return JS_NULL; }
            return JS_NewInt32(ctx, 7);

        default:
            break;
    }

    if (pname >= GL_DRAW_BUFFER0 && pname <= GL_DRAW_BUFFER15) {
        if (!c->is_webgl2 && !script_webgl_ext_enabled(ctx, this_val, "WEBGL_draw_buffers")) {
            wgl_set_gl_error(gl, GL_INVALID_ENUM);
            return JS_NULL;
        }
        X3dGLint max_db = 8;
        x3d_gl_get_integerv(gl, GL_MAX_DRAW_BUFFERS, &max_db);
        if ((int32_t)(pname - GL_DRAW_BUFFER0) >= max_db) {
            wgl_set_gl_error(gl, GL_INVALID_OPERATION);
            return JS_NULL;
        }
        X3dGLint iv = GL_NONE;
        x3d_gl_get_integerv(gl, pname, &iv);
        return JS_NewUint32(ctx, (uint32_t)iv);
    }

    X3dGLint iv = WGL_I32_SENTINEL;
    x3d_gl_get_integerv(gl, pname, &iv);
    if (iv == WGL_I32_SENTINEL) return JS_NULL;

    switch (pname) {
        case GL_STENCIL_VALUE_MASK:
        case GL_STENCIL_WRITEMASK:
        case GL_STENCIL_BACK_VALUE_MASK:
        case GL_STENCIL_BACK_WRITEMASK:
        case GL_ACTIVE_TEXTURE:
        case GL_BLEND_DST_ALPHA:
        case GL_BLEND_DST_RGB:
        case GL_BLEND_EQUATION_ALPHA:
        case GL_BLEND_EQUATION_RGB:
        case GL_BLEND_SRC_ALPHA:
        case GL_BLEND_SRC_RGB:
        case GL_CULL_FACE_MODE:
        case GL_DEPTH_FUNC:
        case GL_FRONT_FACE:
        case GL_GENERATE_MIPMAP_HINT:
        case GL_IMPLEMENTATION_COLOR_READ_FORMAT:
        case GL_IMPLEMENTATION_COLOR_READ_TYPE:
        case GL_READ_BUFFER:
        case GL_STENCIL_BACK_FAIL:
        case GL_STENCIL_BACK_FUNC:
        case GL_STENCIL_BACK_PASS_DEPTH_FAIL:
        case GL_STENCIL_BACK_PASS_DEPTH_PASS:
        case GL_STENCIL_FAIL:
        case GL_STENCIL_FUNC:
        case GL_STENCIL_PASS_DEPTH_FAIL:
        case GL_STENCIL_PASS_DEPTH_PASS:
        case GL_UNPACK_COLORSPACE_CONVERSION_WEBGL:
            return JS_NewUint32(ctx, (uint32_t)iv);
        default:
            return JS_NewInt32(ctx, iv);
    }
}

static JSValue wgl_get_indexed_parameter(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    X3dGlContext *gl = NULL;
    ScriptWebGLCtx *c = wgl_get_ctx(ctx, this_val, true, NULL, &gl);
    if (!c) return JS_EXCEPTION;
    if (argc < 2) return JS_ThrowTypeError(ctx, "Not enough arguments");
    uint32_t target = 0, idx = 0;
    if (JS_ToUint32(ctx, &target, argv[0]) < 0 || JS_ToUint32(ctx, &idx, argv[1]) < 0) return JS_EXCEPTION;
    if (x3d_gl_is_context_lost(gl)) return JS_NULL;

    if (target == GL_UNIFORM_BUFFER_BINDING || target == GL_UNIFORM_BUFFER_START || target == GL_UNIFORM_BUFFER_SIZE) {
        if (idx >= 16u) { wgl_set_gl_error(gl, GL_INVALID_VALUE); return JS_NULL; }
        const WglIndexedBufSlot *s = &c->ubo_bindings[idx];
        if (target == GL_UNIFORM_BUFFER_BINDING) {
            return s->buf_id ? wgl_wrap_handle(ctx, c, WGL_OBJ_BUFFER, s->buf_id, false) : JS_NULL;
        }
        return JS_NewInt64(ctx, target == GL_UNIFORM_BUFFER_START ? s->offset : s->size);
    }
    if (target == GL_TRANSFORM_FEEDBACK_BUFFER_BINDING || target == GL_TRANSFORM_FEEDBACK_BUFFER_START ||
        target == GL_TRANSFORM_FEEDBACK_BUFFER_SIZE) {
        if (idx >= 8u) { wgl_set_gl_error(gl, GL_INVALID_VALUE); return JS_NULL; }
        WglIndexedBufSlot *xs = wgl_cur_xfb_slots(ctx, c, gl);
        if (!xs) return JS_EXCEPTION;
        if (target == GL_TRANSFORM_FEEDBACK_BUFFER_BINDING) {
            return xs[idx].buf_id ? wgl_wrap_handle(ctx, c, WGL_OBJ_BUFFER, xs[idx].buf_id, false) : JS_NULL;
        }
        return JS_NewInt64(ctx, target == GL_TRANSFORM_FEEDBACK_BUFFER_START ? xs[idx].offset : xs[idx].size);
    }
    wgl_set_gl_error(gl, GL_INVALID_ENUM);
    return JS_NULL;
}

/* ==========================================================================
 * Prototype Function Tables, Context Creation & Module Lifecycle
 * ========================================================================== */

#define WGL_FN(nm, ln, fn) \
    { nm, JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u = { .func = { ln, JS_CFUNC_generic, { .generic = fn } } } }
#define WGL_FN_M(nm, ln, fn, mg) \
    { nm, JS_PROP_C_W_E, JS_DEF_CFUNC, (int16_t)(mg), .u = { .func = { ln, JS_CFUNC_generic_magic, { .generic_magic = fn } } } }
#define WGL_GET(nm, gfn) \
    { nm, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u = { .getset = { .get = { .getter = gfn }, .set = { .setter = NULL } } } }
#define WGL_GET_M(nm, gfn, mg) \
    { nm, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, (int16_t)(mg), .u = { .getset = { .get = { .getter_magic = gfn }, .set = { .setter_magic = NULL } } } }
#define WGL_GETSET_M(nm, gfn, sfn, mg) \
    { nm, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, (int16_t)(mg), .u = { .getset = { .get = { .getter_magic = gfn }, .set = { .setter_magic = sfn } } } }

static JSValue wgl_illegal_ctor(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val; (void)argc; (void)argv;
    return JS_ThrowTypeError(ctx, "Illegal constructor");
}

static const JSCFunctionListEntry wgl_active_info_entries[] = {
    WGL_GET_M("name", wgl_active_info_get, 0),
    WGL_GET_M("size", wgl_active_info_get, 1),
    WGL_GET_M("type", wgl_active_info_get, 2),
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "WebGLActiveInfo", JS_PROP_CONFIGURABLE)
};

static const JSCFunctionListEntry wgl_prec_fmt_entries[] = {
    WGL_GET_M("rangeMin", wgl_prec_fmt_get, 0),
    WGL_GET_M("rangeMax", wgl_prec_fmt_get, 1),
    WGL_GET_M("precision", wgl_prec_fmt_get, 2),
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "WebGLShaderPrecisionFormat", JS_PROP_CONFIGURABLE)
};

static const JSCFunctionListEntry wgl_gl1_entries[] = {
    WGL_GET("canvas", wgl_canvas_get),
    WGL_GET_M("drawingBufferWidth", wgl_drawing_buf_dim_get, 0),
    WGL_GET_M("drawingBufferHeight", wgl_drawing_buf_dim_get, 1),
    WGL_GETSET_M("drawingBufferColorSpace", wgl_colorspace_get, wgl_colorspace_set, 0),
    WGL_GETSET_M("unpackColorSpace", wgl_colorspace_get, wgl_colorspace_set, 1),
    WGL_FN("getContextAttributes", 0, wgl_get_context_attributes),
    WGL_FN("isContextLost", 0, wgl_is_context_lost),
    WGL_FN("getError", 0, wgl_get_error),
    WGL_FN_M("flush", 0, wgl_flush_finish, 0),
    WGL_FN_M("finish", 0, wgl_flush_finish, 1),

    WGL_FN_M("enable", 1, wgl_cap_op, 0),
    WGL_FN_M("disable", 1, wgl_cap_op, 1),
    WGL_FN_M("isEnabled", 1, wgl_cap_op, 2),
    WGL_FN_M("blendColor", 4, wgl_float4_op, 0),
    WGL_FN_M("blendEquation", 1, wgl_enum1_op, 0),
    WGL_FN_M("blendEquationSeparate", 2, wgl_enum2_op, 0),
    WGL_FN_M("blendFunc", 2, wgl_enum2_op, 1),
    WGL_FN("blendFuncSeparate", 4, wgl_blend_func_separate),
    WGL_FN("clear", 1, wgl_clear),
    WGL_FN_M("clearColor", 4, wgl_float4_op, 1),
    WGL_FN_M("clearDepth", 1, wgl_float1_op, 0),
    WGL_FN("clearStencil", 1, wgl_clear_stencil),
    WGL_FN("colorMask", 4, wgl_color_mask),
    WGL_FN_M("cullFace", 1, wgl_enum1_op, 1),
    WGL_FN_M("depthFunc", 1, wgl_enum1_op, 2),
    WGL_FN("depthMask", 1, wgl_depth_mask),
    WGL_FN_M("depthRange", 2, wgl_float2_op, 0),
    WGL_FN_M("frontFace", 1, wgl_enum1_op, 3),
    WGL_FN_M("hint", 2, wgl_enum2_op, 3),
    WGL_FN_M("lineWidth", 1, wgl_float1_op, 1),
    WGL_FN_M("polygonOffset", 2, wgl_float2_op, 1),
    WGL_FN("sampleCoverage", 2, wgl_sample_coverage),
    WGL_FN_M("scissor", 4, wgl_rect4_op, 0),
    WGL_FN_M("stencilFunc", 3, wgl_stencil_func, 0),
    WGL_FN_M("stencilFuncSeparate", 4, wgl_stencil_func, 1),
    WGL_FN_M("stencilMask", 1, wgl_enum1_op, 5),
    WGL_FN_M("stencilMaskSeparate", 2, wgl_enum2_op, 2),
    WGL_FN_M("stencilOp", 3, wgl_stencil_op, 0),
    WGL_FN_M("stencilOpSeparate", 4, wgl_stencil_op, 1),
    WGL_FN_M("viewport", 4, wgl_rect4_op, 1),

    WGL_FN("createBuffer", 0, wgl_create_buffer),
    WGL_FN("deleteBuffer", 1, wgl_delete_buffer),
    WGL_FN("isBuffer", 1, wgl_is_buffer),
    WGL_FN("bindBuffer", 2, wgl_bind_buffer),
    WGL_FN("bufferData", 3, wgl_buffer_data),
    WGL_FN("bufferSubData", 3, wgl_buffer_sub_data),
    WGL_FN("getBufferParameter", 2, wgl_get_buffer_parameter),

    WGL_FN("createShader", 1, wgl_create_shader),
    WGL_FN("deleteShader", 1, wgl_delete_shader),
    WGL_FN("isShader", 1, wgl_is_shader),
    WGL_FN("shaderSource", 2, wgl_shader_source),
    WGL_FN("compileShader", 1, wgl_compile_shader),
    WGL_FN("getShaderParameter", 2, wgl_get_shader_parameter),
    WGL_FN_M("getShaderInfoLog", 1, wgl_get_shader_str, 0),
    WGL_FN_M("getShaderSource", 1, wgl_get_shader_str, 1),
    WGL_FN("getShaderPrecisionFormat", 2, wgl_get_shader_precision_format),

    WGL_FN("createProgram", 0, wgl_create_program),
    WGL_FN("deleteProgram", 1, wgl_delete_program),
    WGL_FN("isProgram", 1, wgl_is_program),
    WGL_FN_M("attachShader", 2, wgl_attach_detach_shader, 0),
    WGL_FN_M("detachShader", 2, wgl_attach_detach_shader, 1),
    WGL_FN("bindAttribLocation", 3, wgl_bind_attrib_location),
    WGL_FN_M("linkProgram", 1, wgl_program_op1, 0),
    WGL_FN_M("useProgram", 1, wgl_program_op1, 1),
    WGL_FN_M("validateProgram", 1, wgl_program_op1, 2),
    WGL_FN("getProgramParameter", 2, wgl_get_program_parameter),
    WGL_FN("getProgramInfoLog", 1, wgl_get_program_info_log),
    WGL_FN("getAttachedShaders", 1, wgl_get_attached_shaders),
    WGL_FN_M("getActiveAttrib", 2, wgl_get_active_var, 0),
    WGL_FN_M("getActiveUniform", 2, wgl_get_active_var, 1),
    WGL_FN("getAttribLocation", 2, wgl_get_attrib_location),
    WGL_FN("getUniformLocation", 2, wgl_get_uniform_location),
    WGL_FN("getUniform", 2, wgl_get_uniform),

    WGL_FN_M("uniform1f", 2, wgl_uniform_f, 1),
    WGL_FN_M("uniform2f", 3, wgl_uniform_f, 2),
    WGL_FN_M("uniform3f", 4, wgl_uniform_f, 3),
    WGL_FN_M("uniform4f", 5, wgl_uniform_f, 4),
    WGL_FN_M("uniform1i", 2, wgl_uniform_i, 1),
    WGL_FN_M("uniform2i", 3, wgl_uniform_i, 2),
    WGL_FN_M("uniform3i", 4, wgl_uniform_i, 3),
    WGL_FN_M("uniform4i", 5, wgl_uniform_i, 4),
    WGL_FN_M("uniform1fv", 2, wgl_uniform_vec, 0x01),
    WGL_FN_M("uniform2fv", 2, wgl_uniform_vec, 0x02),
    WGL_FN_M("uniform3fv", 2, wgl_uniform_vec, 0x03),
    WGL_FN_M("uniform4fv", 2, wgl_uniform_vec, 0x04),
    WGL_FN_M("uniform1iv", 2, wgl_uniform_vec, 0x11),
    WGL_FN_M("uniform2iv", 2, wgl_uniform_vec, 0x12),
    WGL_FN_M("uniform3iv", 2, wgl_uniform_vec, 0x13),
    WGL_FN_M("uniform4iv", 2, wgl_uniform_vec, 0x14),
    WGL_FN_M("uniformMatrix2fv", 3, wgl_uniform_mat, 0x22),
    WGL_FN_M("uniformMatrix3fv", 3, wgl_uniform_mat, 0x33),
    WGL_FN_M("uniformMatrix4fv", 3, wgl_uniform_mat, 0x44),

    WGL_FN_M("disableVertexAttribArray", 1, wgl_vertex_attrib_enable, 0),
    WGL_FN_M("enableVertexAttribArray", 1, wgl_vertex_attrib_enable, 1),
    WGL_FN_M("vertexAttrib1f", 2, wgl_vertex_attrib_f, 1),
    WGL_FN_M("vertexAttrib2f", 3, wgl_vertex_attrib_f, 2),
    WGL_FN_M("vertexAttrib3f", 4, wgl_vertex_attrib_f, 3),
    WGL_FN_M("vertexAttrib4f", 5, wgl_vertex_attrib_f, 4),
    WGL_FN_M("vertexAttrib1fv", 2, wgl_vertex_attrib_fv, 1),
    WGL_FN_M("vertexAttrib2fv", 2, wgl_vertex_attrib_fv, 2),
    WGL_FN_M("vertexAttrib3fv", 2, wgl_vertex_attrib_fv, 3),
    WGL_FN_M("vertexAttrib4fv", 2, wgl_vertex_attrib_fv, 4),
    WGL_FN_M("vertexAttribPointer", 6, wgl_vertex_attrib_pointer, 0),
    WGL_FN("getVertexAttrib", 2, wgl_get_vertex_attrib),
    WGL_FN("getVertexAttribOffset", 2, wgl_get_vertex_attrib_offset),

    WGL_FN("createFramebuffer", 0, wgl_create_fbo),
    WGL_FN("deleteFramebuffer", 1, wgl_delete_fbo),
    WGL_FN("isFramebuffer", 1, wgl_is_fbo),
    WGL_FN("bindFramebuffer", 2, wgl_bind_fbo),
    WGL_FN("checkFramebufferStatus", 1, wgl_check_fbo_status),
    WGL_FN("framebufferRenderbuffer", 4, wgl_fbo_renderbuffer),
    WGL_FN("framebufferTexture2D", 5, wgl_fbo_texture_2d),
    WGL_FN("getFramebufferAttachmentParameter", 3, wgl_get_fbo_attachment_param),

    WGL_FN("createRenderbuffer", 0, wgl_create_rbo),
    WGL_FN("deleteRenderbuffer", 1, wgl_delete_rbo),
    WGL_FN("isRenderbuffer", 1, wgl_is_rbo),
    WGL_FN("bindRenderbuffer", 2, wgl_bind_rbo),
    WGL_FN_M("renderbufferStorage", 4, wgl_rbo_storage, 0),
    WGL_FN("getRenderbufferParameter", 2, wgl_get_rbo_param),

    WGL_FN_M("drawArrays", 3, wgl_draw_arrays, 0),
    WGL_FN_M("drawElements", 4, wgl_draw_elements, 0),
    WGL_FN("getParameter", 1, wgl_get_parameter)
};

static const JSCFunctionListEntry wgl_gl2_entries[] = {
    WGL_FN_M("clearBufferfv", 3, wgl_clear_buffer_vec, 0),
    WGL_FN_M("clearBufferiv", 3, wgl_clear_buffer_vec, 1),
    WGL_FN_M("clearBufferuiv", 3, wgl_clear_buffer_vec, 2),
    WGL_FN("clearBufferfi", 4, wgl_clear_bufferfi),

    WGL_FN("copyBufferSubData", 5, wgl_copy_buffer_sub_data),
    WGL_FN("getBufferSubData", 3, wgl_get_buffer_sub_data),
    WGL_FN_M("bindBufferBase", 3, wgl_bind_buffer_indexed, 0),
    WGL_FN_M("bindBufferRange", 5, wgl_bind_buffer_indexed, 1),
    WGL_FN("getUniformBlockIndex", 2, wgl_get_uniform_block_index),
    WGL_FN("uniformBlockBinding", 3, wgl_uniform_block_binding),
    WGL_FN("getActiveUniformBlockParameter", 3, wgl_get_active_uniform_block_parameter),
    WGL_FN("getActiveUniformBlockName", 2, wgl_get_active_uniform_block_name),
    WGL_FN("getUniformIndices", 2, wgl_get_uniform_indices),
    WGL_FN("getActiveUniforms", 3, wgl_get_active_uniforms),

    WGL_FN("getFragDataLocation", 2, wgl_get_frag_data_location),
    WGL_FN_M("uniform1ui", 2, wgl_uniform_ui, 1),
    WGL_FN_M("uniform2ui", 3, wgl_uniform_ui, 2),
    WGL_FN_M("uniform3ui", 4, wgl_uniform_ui, 3),
    WGL_FN_M("uniform4ui", 5, wgl_uniform_ui, 4),
    WGL_FN_M("uniform1uiv", 2, wgl_uniform_vec, 0x21),
    WGL_FN_M("uniform2uiv", 2, wgl_uniform_vec, 0x22),
    WGL_FN_M("uniform3uiv", 2, wgl_uniform_vec, 0x23),
    WGL_FN_M("uniform4uiv", 2, wgl_uniform_vec, 0x24),
    WGL_FN_M("uniformMatrix2x3fv", 3, wgl_uniform_mat, 0x23),
    WGL_FN_M("uniformMatrix3x2fv", 3, wgl_uniform_mat, 0x32),
    WGL_FN_M("uniformMatrix2x4fv", 3, wgl_uniform_mat, 0x24),
    WGL_FN_M("uniformMatrix4x2fv", 3, wgl_uniform_mat, 0x42),
    WGL_FN_M("uniformMatrix3x4fv", 3, wgl_uniform_mat, 0x34),
    WGL_FN_M("uniformMatrix4x3fv", 3, wgl_uniform_mat, 0x43),

    WGL_FN_M("vertexAttribI4i", 5, wgl_vertex_attrib_i4, 0),
    WGL_FN_M("vertexAttribI4ui", 5, wgl_vertex_attrib_i4, 1),
    WGL_FN_M("vertexAttribI4iv", 2, wgl_vertex_attrib_i4, 2),
    WGL_FN_M("vertexAttribI4uiv", 2, wgl_vertex_attrib_i4, 3),
    WGL_FN_M("vertexAttribIPointer", 5, wgl_vertex_attrib_pointer, 1),
    WGL_FN("vertexAttribDivisor", 2, wgl_vertex_attrib_divisor),
    WGL_FN("createVertexArray", 0, wgl_create_vao),
    WGL_FN("deleteVertexArray", 1, wgl_delete_vao),
    WGL_FN("isVertexArray", 1, wgl_is_vao),
    WGL_FN("bindVertexArray", 1, wgl_bind_vao),

    WGL_FN("framebufferTextureLayer", 5, wgl_fbo_texture_layer),
    WGL_FN_M("invalidateFramebuffer", 2, wgl_invalidate_fbo, 0),
    WGL_FN_M("invalidateSubFramebuffer", 6, wgl_invalidate_fbo, 1),
    WGL_FN_M("subInvalidateFramebuffer", 6, wgl_invalidate_fbo, 1),
    WGL_FN_M("readBuffer", 1, wgl_enum1_op, 4),
    WGL_FN("drawBuffers", 1, wgl_draw_buffers),
    WGL_FN("blitFramebuffer", 10, wgl_blit_fbo),
    WGL_FN_M("renderbufferStorageMultisample", 5, wgl_rbo_storage, 1),
    WGL_FN("getInternalformatParameter", 3, wgl_get_internalformat_param),

    WGL_FN("createSampler", 0, wgl_create_sampler),
    WGL_FN("deleteSampler", 1, wgl_delete_sampler),
    WGL_FN("isSampler", 1, wgl_is_sampler),
    WGL_FN("bindSampler", 2, wgl_bind_sampler),
    WGL_FN_M("samplerParameteri", 3, wgl_sampler_param, 0),
    WGL_FN_M("samplerParameterf", 3, wgl_sampler_param, 1),
    WGL_FN("getSamplerParameter", 2, wgl_get_sampler_param),

    WGL_FN("createTransformFeedback", 0, wgl_create_xfb),
    WGL_FN("deleteTransformFeedback", 1, wgl_delete_xfb),
    WGL_FN("isTransformFeedback", 1, wgl_is_xfb),
    WGL_FN("bindTransformFeedback", 2, wgl_bind_xfb),
    WGL_FN_M("beginTransformFeedback", 1, wgl_xfb_ctrl, 0),
    WGL_FN_M("endTransformFeedback", 0, wgl_xfb_ctrl, 1),
    WGL_FN_M("pauseTransformFeedback", 0, wgl_xfb_ctrl, 2),
    WGL_FN_M("resumeTransformFeedback", 0, wgl_xfb_ctrl, 3),
    WGL_FN("transformFeedbackVaryings", 3, wgl_xfb_varyings),
    WGL_FN_M("getTransformFeedbackVarying", 2, wgl_get_active_var, 2),

    WGL_FN("createQuery", 0, wgl_create_query),
    WGL_FN("deleteQuery", 1, wgl_delete_query),
    WGL_FN("isQuery", 1, wgl_is_query),
    WGL_FN("beginQuery", 2, wgl_begin_query),
    WGL_FN("endQuery", 1, wgl_end_query),
    WGL_FN("getQuery", 2, wgl_get_query),
    WGL_FN("getQueryParameter", 2, wgl_get_query_param),

    WGL_FN("fenceSync", 2, wgl_fence_sync),
    WGL_FN("isSync", 1, wgl_is_sync),
    WGL_FN("deleteSync", 1, wgl_delete_sync),
    WGL_FN("clientWaitSync", 3, wgl_client_wait_sync),
    WGL_FN("waitSync", 3, wgl_wait_sync),
    WGL_FN("getSyncParameter", 2, wgl_get_sync_param),

    WGL_FN_M("drawArraysInstanced", 4, wgl_draw_arrays, 1),
    WGL_FN_M("drawElementsInstanced", 5, wgl_draw_elements, 1),
    WGL_FN_M("drawRangeElements", 6, wgl_draw_elements, 2),
    WGL_FN("getIndexedParameter", 2, wgl_get_indexed_parameter)
};

static bool wgl_opt_bool(JSContext *ctx, JSValueConst opts, const char *key, bool def_val, bool *out)
{
    JSValue v = JS_GetPropertyStr(ctx, opts, key);
    if (JS_IsException(v)) return false;
    if (JS_IsUndefined(v)) {
        *out = def_val;
        return true;
    }
    int b = JS_ToBool(ctx, v);
    JS_FreeValue(ctx, v);
    if (b < 0) return false;
    *out = (b != 0);
    return true;
}

JSValue script_webgl_get_context(JSContext *ctx, AsterNode *canvas_node, bool is_webgl2, JSValueConst options)
{
    if (!canvas_node || !dom_is(canvas_node, "canvas") || canvas_node->canvas != NULL) {
        return JS_NULL;
    }
    AsterScript *s = script_context(ctx);
    ScriptWebGLBinding *wb = s ? (ScriptWebGLBinding *)s->webgl_binding : NULL;
    if (!wb) return JS_NULL;

    DomCanvas3DMode want = is_webgl2 ? DOM_CANVAS_3D_WEBGL2 : DOM_CANVAS_3D_WEBGL1;
    if (canvas_node->canvas_3d != NULL && canvas_node->canvas_3d->mode != DOM_CANVAS_3D_NONE) {
        if (canvas_node->canvas_3d->mode != want) return JS_NULL;
        JSValue cjs = script_wrap(s, canvas_node);
        if (JS_IsException(cjs)) return cjs;
        JSValue cached = JS_GetProperty(ctx, cjs, wb->ctx_cache_atom);
        JS_FreeValue(ctx, cjs);
        if (JS_IsException(cached)) return cached;
        if (JS_IsObject(cached)) return cached;
        JS_FreeValue(ctx, cached);
    }

    bool alpha = true, depth = true, stencil = false, antialias = true;
    bool premul = true, preserve = false, caveat = false, desync = false, xr = false;
    uint8_t power_pref = 0u;

    if (!JS_IsUndefined(options) && !JS_IsNull(options)) {
        if (!JS_IsObject(options)) {
            return JS_ThrowTypeError(ctx, "WebGLContextAttributes must be an object");
        }
        if (!wgl_opt_bool(ctx, options, "alpha", true, &alpha) ||
            !wgl_opt_bool(ctx, options, "depth", true, &depth) ||
            !wgl_opt_bool(ctx, options, "stencil", false, &stencil) ||
            !wgl_opt_bool(ctx, options, "antialias", true, &antialias) ||
            !wgl_opt_bool(ctx, options, "premultipliedAlpha", true, &premul) ||
            !wgl_opt_bool(ctx, options, "preserveDrawingBuffer", false, &preserve)) {
            return JS_EXCEPTION;
        }
        JSValue pp = JS_GetPropertyStr(ctx, options, "powerPreference");
        if (JS_IsException(pp)) return JS_EXCEPTION;
        if (!JS_IsUndefined(pp)) {
            const char *ps = JS_ToCString(ctx, pp);
            JS_FreeValue(ctx, pp);
            if (!ps) return JS_EXCEPTION;
            if (strcmp(ps, "default") == 0) power_pref = 0u;
            else if (strcmp(ps, "low-power") == 0) power_pref = 1u;
            else if (strcmp(ps, "high-performance") == 0) power_pref = 2u;
            else {
                JS_FreeCString(ctx, ps);
                return JS_ThrowTypeError(ctx, "Invalid WebGLPowerPreference value");
            }
            JS_FreeCString(ctx, ps);
        }
        if (!wgl_opt_bool(ctx, options, "failIfMajorPerformanceCaveat", false, &caveat) ||
            !wgl_opt_bool(ctx, options, "desynchronized", false, &desync) ||
            !wgl_opt_bool(ctx, options, "xrCompatible", false, &xr)) {
            return JS_EXCEPTION;
        }
    }

    if (!canvas_node->canvas_3d || canvas_node->canvas_3d->mode == DOM_CANVAS_3D_NONE) {
        X3dGlConfig cfg;
        x3d_gl_config_init(&cfg, is_webgl2,
                           dom_canvas_dimension(canvas_node, false),
                           dom_canvas_dimension(canvas_node, true));
        cfg.alpha = alpha;
        cfg.depth = depth;
        cfg.stencil = stencil;
        cfg.antialias = antialias;
        cfg.premultiplied_alpha = premul;
        cfg.preserve_drawing_buffer = preserve;
        cfg.fail_if_major_performance_caveat = caveat;
        cfg.allocator = aster_x3d_allocator(canvas_node->document->owner);
        cfg.shared_device = aster_web3d_shared_device(canvas_node->document->owner);

        DomCanvas3D *c3d = NULL;
        AsterStatus st = dom_canvas_3d_attach_webgl(canvas_node, is_webgl2, &cfg, &c3d);
        if (st != ASTER_OK || !c3d || !c3d->gl) return JS_NULL;
    }

    JSValue cjs = script_wrap(s, canvas_node);
    if (JS_IsException(cjs)) return cjs;

    JSValue gl_obj = JS_NewObjectClass(ctx, (int)(is_webgl2 ? wgl_ctx2_class : wgl_ctx1_class));
    if (JS_IsException(gl_obj)) {
        JS_FreeValue(ctx, cjs);
        return gl_obj;
    }
    ScriptWebGLCtx *c = (ScriptWebGLCtx *)js_mallocz(ctx, sizeof(*c));
    if (!c) {
        JS_FreeValue(ctx, gl_obj);
        JS_FreeValue(ctx, cjs);
        return JS_EXCEPTION;
    }
    c->canvas = cjs;
    c->script = s;
    c->ctx_id = ++wb->next_ctx_id;
    c->ctx_epoch = 1ULL;
    c->is_webgl2 = is_webgl2;
    c->power_pref = power_pref;
    c->desynchronized = desync;
    c->xr_compatible = xr;
    c->epoch_sentinel_rbo = x3d_gl_create_renderbuffer(canvas_node->canvas_3d->gl);
    JS_SetOpaque(gl_obj, c);

    if (JS_DefinePropertyValue(ctx, c->canvas, wb->ctx_cache_atom,
                               JS_DupValue(ctx, gl_obj), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) {
        JS_FreeValue(ctx, gl_obj);
        return JS_EXCEPTION;
    }
    return gl_obj;
}

static int wgl_register_simple_interface(JSContext *ctx, JSRuntime *rt, JSValueConst global,
                                         JSClassID *cid, const char *name,
                                         JSClassFinalizer *fin, JSValueConst parent_proto,
                                         JSValueConst parent_ctor,
                                         const JSCFunctionListEntry *entries, int entry_count,
                                         JSValue *out_proto)
{
    JS_NewClassID(cid);
    JSClassDef def = { .class_name = name, .finalizer = fin };
    if (script_ensure_class(rt, *cid, &def) < 0) return -1;

    JSValue proto = JS_IsUndefined(parent_proto) ? JS_NewObject(ctx) : JS_NewObjectProto(ctx, parent_proto);
    JSValue ctor = JS_NewCFunction2(ctx, wgl_illegal_ctor, name, 0, JS_CFUNC_constructor, 0);
    if (JS_IsException(proto) || JS_IsException(ctor)) {
        JS_FreeValue(ctx, proto);
        JS_FreeValue(ctx, ctor);
        return -1;
    }
    if (!JS_IsUndefined(parent_ctor)) {
        JS_SetPrototype(ctx, ctor, parent_ctor);
    }
    if (entries && entry_count > 0) {
        if (JS_SetPropertyFunctionList(ctx, proto, entries, entry_count) < 0) {
            JS_FreeValue(ctx, proto);
            JS_FreeValue(ctx, ctor);
            return -1;
        }
    } else {
        JSCFunctionListEntry tag = JS_PROP_STRING_DEF("[Symbol.toStringTag]", name, JS_PROP_CONFIGURABLE);
        if (JS_SetPropertyFunctionList(ctx, proto, &tag, 1) < 0) {
            JS_FreeValue(ctx, proto);
            JS_FreeValue(ctx, ctor);
            return -1;
        }
    }
    if (JS_SetConstructor(ctx, ctor, proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, name, ctor, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0) {
        JS_FreeValue(ctx, proto);
        return -1;
    }
    JS_SetClassProto(ctx, *cid, JS_DupValue(ctx, proto));
    if (out_proto) *out_proto = proto;
    else JS_FreeValue(ctx, proto);
    return 0;
}

int script_webgl_init(AsterScript *s)
{
    if (!s || !s->context) return -1;
    JSContext *ctx = s->context;
    JSRuntime *rt = s->runtime;

    ScriptWebGLBinding *wb = (ScriptWebGLBinding *)aster_allocate(s->owner, sizeof(*wb));
    if (!wb) return -1;
    *wb = (ScriptWebGLBinding){
        .next_ctx_id = 0u,
        .ctx_cache_atom = JS_ATOM_NULL,
        .dataview_ctor = JS_UNDEFINED,
        .gl1_proto = JS_UNDEFINED,
        .gl2_proto = JS_UNDEFINED
    };
    s->webgl_binding = wb;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue wgl_obj_proto = JS_UNDEFINED;
    JSValue wgl_obj_ctor = JS_UNDEFINED;
    JSValue gl1_ctor = JS_UNDEFINED;
    JSValue gl2_ctor = JS_UNDEFINED;
    int err = -1;

    if (JS_IsException(global)) goto fail;

    JSValue sym = JS_Eval(ctx, "Symbol('aster.webgl')", 21, "<webgl>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(sym)) goto fail;
    wb->ctx_cache_atom = JS_ValueToAtom(ctx, sym);
    JS_FreeValue(ctx, sym);
    if (wb->ctx_cache_atom == JS_ATOM_NULL) goto fail;

    wb->dataview_ctor = JS_GetPropertyStr(ctx, global, "DataView");
    if (JS_IsException(wb->dataview_ctor)) { wb->dataview_ctor = JS_UNDEFINED; goto fail; }
#if defined(ASTER_JS_ENGINE_XJS)
    wb->dataview_ctor = JS_DupValue(ctx, wb->dataview_ctor);
#endif

    /* WebGLObject base + 11 subclasses */
    if (wgl_register_simple_interface(ctx, rt, global, &wgl_base_obj_class, "WebGLObject",
                                      NULL, JS_UNDEFINED, JS_UNDEFINED, NULL, 0, &wgl_obj_proto) < 0) goto fail;
    wgl_obj_ctor = JS_GetPropertyStr(ctx, global, "WebGLObject");
    if (JS_IsException(wgl_obj_ctor)) goto fail;

    static const char *const k_sub_names[WGL_OBJ_KIND_COUNT] = {
        "WebGLBuffer", "WebGLFramebuffer", "WebGLProgram", "WebGLRenderbuffer",
        "WebGLShader", "WebGLTexture", "WebGLVertexArrayObject", "WebGLQuery",
        "WebGLSampler", "WebGLSync", "WebGLTransformFeedback"
    };
    for (int k = 0; k < (int)WGL_OBJ_KIND_COUNT; ++k) {
        if (wgl_register_simple_interface(ctx, rt, global, &wgl_obj_classes[k], k_sub_names[k],
                                          wgl_obj_finalize, wgl_obj_proto, wgl_obj_ctor, NULL, 0, NULL) < 0) {
            goto fail;
        }
    }

    /* WebGLUniformLocation, WebGLActiveInfo, WebGLShaderPrecisionFormat */
    if (wgl_register_simple_interface(ctx, rt, global, &wgl_uniloc_class, "WebGLUniformLocation",
                                      wgl_uniloc_finalize, JS_UNDEFINED, JS_UNDEFINED, NULL, 0, NULL) < 0 ||
        wgl_register_simple_interface(ctx, rt, global, &wgl_active_info_class, "WebGLActiveInfo",
                                      wgl_active_info_finalize, JS_UNDEFINED, JS_UNDEFINED,
                                      wgl_active_info_entries, (int)(sizeof(wgl_active_info_entries) / sizeof(*wgl_active_info_entries)), NULL) < 0 ||
        wgl_register_simple_interface(ctx, rt, global, &wgl_prec_fmt_class, "WebGLShaderPrecisionFormat",
                                      wgl_prec_fmt_finalize, JS_UNDEFINED, JS_UNDEFINED,
                                      wgl_prec_fmt_entries, (int)(sizeof(wgl_prec_fmt_entries) / sizeof(*wgl_prec_fmt_entries)), NULL) < 0) {
        goto fail;
    }

    /* WebGLRenderingContext & WebGL2RenderingContext */
    JS_NewClassID(&wgl_ctx1_class);
    JS_NewClassID(&wgl_ctx2_class);
    JSClassDef c1_def = { .class_name = "WebGLRenderingContext", .finalizer = wgl_ctx_finalize, .gc_mark = wgl_ctx_mark };
    JSClassDef c2_def = { .class_name = "WebGL2RenderingContext", .finalizer = wgl_ctx_finalize, .gc_mark = wgl_ctx_mark };
    if (script_ensure_class(rt, wgl_ctx1_class, &c1_def) < 0 ||
        script_ensure_class(rt, wgl_ctx2_class, &c2_def) < 0) goto fail;

    wb->gl1_proto = JS_NewObject(ctx);
    wb->gl2_proto = JS_NewObject(ctx);
    gl1_ctor = JS_NewCFunction2(ctx, wgl_illegal_ctor, "WebGLRenderingContext", 0, JS_CFUNC_constructor, 0);
    gl2_ctor = JS_NewCFunction2(ctx, wgl_illegal_ctor, "WebGL2RenderingContext", 0, JS_CFUNC_constructor, 0);
    if (JS_IsException(wb->gl1_proto) || JS_IsException(wb->gl2_proto) ||
        JS_IsException(gl1_ctor) || JS_IsException(gl2_ctor)) goto fail;
#if defined(ASTER_JS_ENGINE_XJS)
    wb->gl1_proto = JS_DupValue(ctx, wb->gl1_proto);
    wb->gl2_proto = JS_DupValue(ctx, wb->gl2_proto);
#endif

    static const JSCFunctionListEntry tag1 = JS_PROP_STRING_DEF("[Symbol.toStringTag]", "WebGLRenderingContext", JS_PROP_CONFIGURABLE);
    static const JSCFunctionListEntry tag2 = JS_PROP_STRING_DEF("[Symbol.toStringTag]", "WebGL2RenderingContext", JS_PROP_CONFIGURABLE);
    int gl1_n = (int)(sizeof(wgl_gl1_entries) / sizeof(*wgl_gl1_entries));
    int gl2_n = (int)(sizeof(wgl_gl2_entries) / sizeof(*wgl_gl2_entries));

    if (JS_SetPropertyFunctionList(ctx, wb->gl1_proto, wgl_gl1_entries, gl1_n) < 0 ||
        JS_SetPropertyFunctionList(ctx, wb->gl1_proto, &tag1, 1) < 0 ||
        JS_SetPropertyFunctionList(ctx, wb->gl2_proto, wgl_gl1_entries, gl1_n) < 0 ||
        JS_SetPropertyFunctionList(ctx, wb->gl2_proto, wgl_gl2_entries, gl2_n) < 0 ||
        JS_SetPropertyFunctionList(ctx, wb->gl2_proto, &tag2, 1) < 0) goto fail;

    if (JS_SetConstructor(ctx, gl1_ctor, wb->gl1_proto) < 0 ||
        JS_SetConstructor(ctx, gl2_ctor, wb->gl2_proto) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "WebGLRenderingContext", JS_DupValue(ctx, gl1_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0 ||
        JS_DefinePropertyValueStr(ctx, global, "WebGL2RenderingContext", JS_DupValue(ctx, gl2_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0) {
        goto fail;
    }
    JS_SetClassProto(ctx, wgl_ctx1_class, JS_DupValue(ctx, wb->gl1_proto));
    JS_SetClassProto(ctx, wgl_ctx2_class, JS_DupValue(ctx, wb->gl2_proto));

    /* Evaluate webgl.js builtin (installs all GL1/GL2 constants & WebGLContextEvent) */
    {
        JSValue init_fn = script_eval_builtin(ctx, webgl_bytecode, sizeof(webgl_bytecode));
        if (JS_IsException(init_fn)) goto fail;
        JSValueConst args[4] = { gl1_ctor, wb->gl1_proto, gl2_ctor, wb->gl2_proto };
        JSValue res = JS_Call(ctx, init_fn, JS_UNDEFINED, 4, args);
        JS_FreeValue(ctx, init_fn);
        if (JS_IsException(res)) goto fail;
        JS_FreeValue(ctx, res);
    }

    if (script_webgl_install_tex_methods(ctx, wb->gl1_proto, wb->gl2_proto) < 0 ||
        script_webgl_install_extensions(s, wb->gl1_proto, wb->gl2_proto) < 0) {
        goto fail;
    }

    err = 0;

fail:
    JS_FreeValue(ctx, gl1_ctor);
    JS_FreeValue(ctx, gl2_ctor);
    JS_FreeValue(ctx, wgl_obj_ctor);
    JS_FreeValue(ctx, wgl_obj_proto);
    JS_FreeValue(ctx, global);
    if (err < 0) script_webgl_destroy(s);
    return err;
}

void script_webgl_destroy(AsterScript *s)
{
    if (!s || !s->webgl_binding) return;
    ScriptWebGLBinding *wb = (ScriptWebGLBinding *)s->webgl_binding;
    s->webgl_binding = NULL;
    if (s->context) {
        if (wb->ctx_cache_atom != JS_ATOM_NULL) JS_FreeAtom(s->context, wb->ctx_cache_atom);
        JS_FreeValue(s->context, wb->dataview_ctor);
        JS_FreeValue(s->context, wb->gl1_proto);
        JS_FreeValue(s->context, wb->gl2_proto);
    }
    aster_free(s->owner, wb);
}

#else
typedef int aster_webgl_core_unused_t;
#endif /* ASTER_WEBGL_ENABLE */
