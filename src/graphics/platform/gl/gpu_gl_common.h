/*
 * Aster | A S T E R
 * Shared OpenGL 3.3 Core / OpenGL ES 3.0 Dynamic Proc Table & State | 2026-12-13
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_GPU_GL_COMMON_H
#define ASTER_GPU_GL_COMMON_H

#include "../../gpu_internal.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int   AsterGLenum;
typedef unsigned char  AsterGLboolean;
typedef unsigned int   AsterGLbitfield;
typedef int            AsterGLint;
typedef int            AsterGLsizei;
typedef unsigned int   AsterGLuint;
typedef float          AsterGLfloat;
typedef ptrdiff_t      AsterGLsizeiptr;
typedef ptrdiff_t      AsterGLintptr;
typedef char           AsterGLchar;

/* Standard GL/GLES 3.x constants */
#define ASTER_GL_FALSE                     0
#define ASTER_GL_TRUE                      1
#define ASTER_GL_TRIANGLES                 0x0004
#define ASTER_GL_UNSIGNED_BYTE             0x1401
#define ASTER_GL_UNSIGNED_SHORT            0x1403
#define ASTER_GL_FLOAT                     0x1406
#define ASTER_GL_COLOR_BUFFER_BIT          0x00004000
#define ASTER_GL_ZERO                      0
#define ASTER_GL_ONE                       1
#define ASTER_GL_ONE_MINUS_SRC_COLOR       0x0301
#define ASTER_GL_SRC_ALPHA                 0x0302
#define ASTER_GL_ONE_MINUS_SRC_ALPHA       0x0303
#define ASTER_GL_DST_COLOR                 0x0306
#define ASTER_GL_FUNC_ADD                  0x8006
#define ASTER_GL_BLEND                     0x0BE2
#define ASTER_GL_SCISSOR_TEST              0x0C11
#define ASTER_GL_CULL_FACE                 0x0B44
#define ASTER_GL_DEPTH_TEST                0x0B71
#define ASTER_GL_UNPACK_ALIGNMENT          0x0CF5
#define ASTER_GL_UNPACK_ROW_LENGTH         0x0CF2
#define ASTER_GL_PACK_ALIGNMENT            0x0D05
#define ASTER_GL_PACK_ROW_LENGTH           0x0D02
#define ASTER_GL_TEXTURE_2D                0x0DE1
#define ASTER_GL_TEXTURE0                  0x84C0
#define ASTER_GL_TEXTURE_MAG_FILTER        0x2800
#define ASTER_GL_TEXTURE_MIN_FILTER        0x2801
#define ASTER_GL_TEXTURE_WRAP_S            0x2802
#define ASTER_GL_TEXTURE_WRAP_T            0x2803
#define ASTER_GL_NEAREST                   0x2600
#define ASTER_GL_LINEAR                    0x2601
#define ASTER_GL_CLAMP_TO_EDGE             0x812F
#define ASTER_GL_REPEAT                    0x2901
#define ASTER_GL_RED                       0x1903
#define ASTER_GL_RG                        0x8227
#define ASTER_GL_RGBA                      0x1908
#define ASTER_GL_BGRA                      0x80E1
#define ASTER_GL_R8                        0x8229
#define ASTER_GL_RG8                       0x822B
#define ASTER_GL_RGBA8                     0x8058
#define ASTER_GL_ARRAY_BUFFER              0x8892
#define ASTER_GL_ELEMENT_ARRAY_BUFFER      0x8893
#define ASTER_GL_UNIFORM_BUFFER            0x8A11
#define ASTER_GL_STREAM_DRAW               0x88E0
#define ASTER_GL_FRAGMENT_SHADER           0x8B30
#define ASTER_GL_VERTEX_SHADER             0x8B31
#define ASTER_GL_COMPILE_STATUS            0x8B81
#define ASTER_GL_LINK_STATUS               0x8B82
#define ASTER_GL_RENDERER                  0x1F01
#define ASTER_GL_EXTENSIONS                0x1F03
#define ASTER_GL_MAX_TEXTURE_SIZE          0x0D33
#define ASTER_GL_FRAMEBUFFER               0x8D40
#define ASTER_GL_READ_FRAMEBUFFER          0x8CA8
#define ASTER_GL_DRAW_FRAMEBUFFER          0x8CA9
#define ASTER_GL_COLOR_ATTACHMENT0         0x8CE0
#define ASTER_GL_FRAMEBUFFER_COMPLETE      0x8CD5
#define ASTER_GL_INVALID_INDEX             0xFFFFFFFFu

typedef struct {
    const unsigned char *(*GetString)(AsterGLenum name);
    void (*GetIntegerv)(AsterGLenum pname, AsterGLint *data);
    void (*Enable)(AsterGLenum cap);
    void (*Disable)(AsterGLenum cap);
    void (*Viewport)(AsterGLint x, AsterGLint y, AsterGLsizei w, AsterGLsizei h);
    void (*Scissor)(AsterGLint x, AsterGLint y, AsterGLsizei w, AsterGLsizei h);
    void (*ClearColor)(AsterGLfloat r, AsterGLfloat g, AsterGLfloat b, AsterGLfloat a);
    void (*Clear)(AsterGLbitfield mask);
    void (*BlendEquation)(AsterGLenum mode);
    void (*BlendFuncSeparate)(AsterGLenum srgb, AsterGLenum drgb, AsterGLenum sa, AsterGLenum da);
    void (*PixelStorei)(AsterGLenum pname, AsterGLint param);
    void (*Flush)(void);
    void (*Finish)(void);

    void (*GenTextures)(AsterGLsizei n, AsterGLuint *textures);
    void (*DeleteTextures)(AsterGLsizei n, const AsterGLuint *textures);
    void (*ActiveTexture)(AsterGLenum texture);
    void (*BindTexture)(AsterGLenum target, AsterGLuint texture);
    void (*TexParameteri)(AsterGLenum target, AsterGLenum pname, AsterGLint param);
    void (*TexImage2D)(AsterGLenum target, AsterGLint level, AsterGLint internalformat,
                       AsterGLsizei w, AsterGLsizei h, AsterGLint border,
                       AsterGLenum format, AsterGLenum type, const void *pixels);
    void (*TexSubImage2D)(AsterGLenum target, AsterGLint level, AsterGLint xoff, AsterGLint yoff,
                          AsterGLsizei w, AsterGLsizei h, AsterGLenum format, AsterGLenum type, const void *pixels);

    void (*GenFramebuffers)(AsterGLsizei n, AsterGLuint *fbs);
    void (*DeleteFramebuffers)(AsterGLsizei n, const AsterGLuint *fbs);
    void (*BindFramebuffer)(AsterGLenum target, AsterGLuint fb);
    void (*FramebufferTexture2D)(AsterGLenum target, AsterGLenum attachment, AsterGLenum textarget,
                                 AsterGLuint texture, AsterGLint level);
    AsterGLenum (*CheckFramebufferStatus)(AsterGLenum target);
    void (*BlitFramebuffer)(AsterGLint sx0, AsterGLint sy0, AsterGLint sx1, AsterGLint sy1,
                            AsterGLint dx0, AsterGLint dy0, AsterGLint dx1, AsterGLint dy1,
                            AsterGLbitfield mask, AsterGLenum filter);
    void (*ReadPixels)(AsterGLint x, AsterGLint y, AsterGLsizei w, AsterGLsizei h,
                       AsterGLenum format, AsterGLenum type, void *pixels);

    void (*GenVertexArrays)(AsterGLsizei n, AsterGLuint *arrays);
    void (*DeleteVertexArrays)(AsterGLsizei n, const AsterGLuint *arrays);
    void (*BindVertexArray)(AsterGLuint array);
    void (*GenBuffers)(AsterGLsizei n, AsterGLuint *buffers);
    void (*DeleteBuffers)(AsterGLsizei n, const AsterGLuint *buffers);
    void (*BindBuffer)(AsterGLenum target, AsterGLuint buffer);
    void (*BufferData)(AsterGLenum target, AsterGLsizeiptr size, const void *data, AsterGLenum usage);
    void (*BufferSubData)(AsterGLenum target, AsterGLintptr offset, AsterGLsizeiptr size, const void *data);
    void (*BindBufferBase)(AsterGLenum target, AsterGLuint index, AsterGLuint buffer);
    void (*EnableVertexAttribArray)(AsterGLuint index);
    void (*VertexAttribPointer)(AsterGLuint index, AsterGLint size, AsterGLenum type,
                                AsterGLboolean normalized, AsterGLsizei stride, const void *pointer);
    void (*DrawElements)(AsterGLenum mode, AsterGLsizei count, AsterGLenum type, const void *indices);

    AsterGLuint (*CreateShader)(AsterGLenum type);
    void (*ShaderSource)(AsterGLuint shader, AsterGLsizei count, const AsterGLchar *const *string, const AsterGLint *length);
    void (*CompileShader)(AsterGLuint shader);
    void (*GetShaderiv)(AsterGLuint shader, AsterGLenum pname, AsterGLint *params);
    void (*GetShaderInfoLog)(AsterGLuint shader, AsterGLsizei maxLength, AsterGLsizei *length, AsterGLchar *infoLog);
    void (*DeleteShader)(AsterGLuint shader);

    AsterGLuint (*CreateProgram)(void);
    void (*AttachShader)(AsterGLuint program, AsterGLuint shader);
    void (*LinkProgram)(AsterGLuint program);
    void (*GetProgramiv)(AsterGLuint program, AsterGLenum pname, AsterGLint *params);
    void (*GetProgramInfoLog)(AsterGLuint program, AsterGLsizei maxLength, AsterGLsizei *length, AsterGLchar *infoLog);
    void (*UseProgram)(AsterGLuint program);
    void (*DeleteProgram)(AsterGLuint program);
    AsterGLint (*GetUniformLocation)(AsterGLuint program, const AsterGLchar *name);
    void (*Uniform1i)(AsterGLint location, AsterGLint v0);
    AsterGLuint (*GetUniformBlockIndex)(AsterGLuint program, const AsterGLchar *name);
    void (*UniformBlockBinding)(AsterGLuint program, AsterGLuint idx, AsterGLuint binding);
} AsterGlProcs;

typedef void *(*AsterGlGetProcFn)(void *loader_ctx, const char *name);

typedef struct {
    void *host_ctx;
    bool  is_gles;
    bool  has_bgra;
    bool (*make_current)(void *host_ctx);
    void (*swap_buffers)(void *host_ctx, void *native_surface);
    AsterStatus (*import_external)(void *host_ctx, const AsterGpuExternalTextureDesc *desc,
                                   AsterGLuint *out_tex, void **out_ext_handle);
    void (*release_external)(void *host_ctx, void *ext_handle);
    void (*destroy_host)(void *host_ctx);
} AsterGlHostHooks;

AsterStatus aster_gpu_gl_common_init(AsterGpuBackendKind kind,
                                     AsterGlGetProcFn get_proc, void *loader_ctx,
                                     const AsterGlHostHooks *hooks,
                                     AsterGpuDevice *out_dev);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_GPU_GL_COMMON_H */
