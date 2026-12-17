/*
 * Aster | A S T E R
 * Shared OpenGL 3.3 Core / OpenGL ES 3.0 RHI Implementation | 2026-12-13
 * Single zero-dependency C11 engine driving both Desktop GL 3.3+ and GLES 3.0+.
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "gpu_gl_common.h"
#include "gpu_gl_shaders.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct AsterGpuTexture {
    AsterGLuint         id;
    uint32_t            w, h;
    AsterGpuPixelFormat fmt;
    bool                owned;
    void               *ext_handle;
};

struct AsterGpuRenderTarget {
    AsterGLuint     fbo;
    AsterGpuTexture color;
};

typedef struct {
    AsterGpuBackendKind kind;
    AsterGlProcs        gl;
    AsterGlHostHooks    host;
    AsterGLuint         programs[ASTER_GPU_SHADER_COUNT];
    AsterGLuint         vao;
    AsterGLuint         vbo;
    AsterGLuint         ibo;
    AsterGLuint         ubo;
    AsterGLuint         dummy_tex;
    size_t              vbo_cap;
    size_t              ibo_cap;
    AsterGLuint         cur_prog;
    int                 cur_blend;
    AsterGpuRenderTarget *active_rt;
    uint32_t            max_tex_size;
    char                renderer_name[128];
} GlGpuCtx;

static void swizzle_rb_rows(uint32_t *dst, const uint32_t *src, uint32_t w, uint32_t h,
                            uint32_t dst_stride_px, uint32_t src_stride_px)
{
    for (uint32_t y = 0u; y < h; ++y) {
        const uint32_t *s = src + (size_t)y * src_stride_px;
        uint32_t *d = dst + (size_t)y * dst_stride_px;
        for (uint32_t x = 0u; x < w; ++x) {
            uint32_t p = s[x];
            d[x] = (p & 0xFF00FF00u) | ((p & 0x00FF0000u) >> 16) | ((p & 0x000000FFu) << 16);
        }
    }
}

static bool load_gl_procs(AsterGlProcs *p, AsterGlGetProcFn gp, void *lctx)
{
#define LOAD(fn) do { \
    void *sym = gp(lctx, "gl" #fn); \
    if (!sym) return false; \
    memcpy(&p->fn, &sym, sizeof(sym)); \
} while (0)
    LOAD(GetString); LOAD(GetIntegerv); LOAD(Enable); LOAD(Disable);
    LOAD(Viewport); LOAD(Scissor); LOAD(ClearColor); LOAD(Clear);
    LOAD(BlendEquation); LOAD(BlendFuncSeparate); LOAD(PixelStorei);
    LOAD(Flush); LOAD(Finish);
    LOAD(GenTextures); LOAD(DeleteTextures); LOAD(ActiveTexture); LOAD(BindTexture);
    LOAD(TexParameteri); LOAD(TexImage2D); LOAD(TexSubImage2D);
    LOAD(GenFramebuffers); LOAD(DeleteFramebuffers); LOAD(BindFramebuffer);
    LOAD(FramebufferTexture2D); LOAD(CheckFramebufferStatus); LOAD(BlitFramebuffer);
    LOAD(ReadPixels);
    LOAD(GenVertexArrays); LOAD(DeleteVertexArrays); LOAD(BindVertexArray);
    LOAD(GenBuffers); LOAD(DeleteBuffers); LOAD(BindBuffer); LOAD(BufferData); LOAD(BufferSubData);
    LOAD(BindBufferBase); LOAD(EnableVertexAttribArray); LOAD(VertexAttribPointer);
    LOAD(DrawElements);
    LOAD(CreateShader); LOAD(ShaderSource); LOAD(CompileShader); LOAD(GetShaderiv);
    LOAD(GetShaderInfoLog); LOAD(DeleteShader);
    LOAD(CreateProgram); LOAD(AttachShader); LOAD(LinkProgram); LOAD(GetProgramiv);
    LOAD(GetProgramInfoLog); LOAD(UseProgram); LOAD(DeleteProgram);
    LOAD(GetUniformLocation); LOAD(Uniform1i);
    LOAD(GetUniformBlockIndex); LOAD(UniformBlockBinding);
#undef LOAD
    return true;
}

static AsterGLuint compile_shader(const AsterGlProcs *gl, AsterGLenum type,
                                  const char *const *parts, AsterGLsizei count)
{
    AsterGLuint sh = gl->CreateShader(type);
    if (!sh) return 0u;
    gl->ShaderSource(sh, count, parts, NULL);
    gl->CompileShader(sh);
    AsterGLint ok = 0;
    gl->GetShaderiv(sh, ASTER_GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        AsterGLsizei len = 0;
        gl->GetShaderInfoLog(sh, (AsterGLsizei)sizeof(log), &len, log);
        fprintf(stderr, "[aster_gpu_gl] shader compile error: %s\n", log);
        gl->DeleteShader(sh);
        return 0u;
    }
    return sh;
}

static bool build_programs(GlGpuCtx *c)
{
    const char *hdr = c->host.is_gles ? kGlslHeaderEssl300 : kGlslHeaderCore330;
    const char *vs_parts[3] = { hdr, kGlslUniformBlock, kGlslVertexBody };
    AsterGLuint vs = compile_shader(&c->gl, ASTER_GL_VERTEX_SHADER, vs_parts, 3);
    if (!vs) return false;

    static const char *const frag_bodies[ASTER_GPU_SHADER_COUNT] = {
        kGlslFragSolidSdf, kGlslFragPath, kGlslFragTexture,
        kGlslFragBlur, kGlslFragBlend, kGlslFragYuvVideo
    };

    for (int i = 0; i < ASTER_GPU_SHADER_COUNT; ++i) {
        const char *fs_parts[4] = { hdr, kGlslUniformBlock, kGlslFragHelpers, frag_bodies[i] };
        AsterGLuint fs = compile_shader(&c->gl, ASTER_GL_FRAGMENT_SHADER, fs_parts, 4);
        if (!fs) { c->gl.DeleteShader(vs); return false; }

        AsterGLuint prog = c->gl.CreateProgram();
        c->gl.AttachShader(prog, vs);
        c->gl.AttachShader(prog, fs);
        c->gl.LinkProgram(prog);
        c->gl.DeleteShader(fs);

        AsterGLint ok = 0;
        c->gl.GetProgramiv(prog, ASTER_GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[512];
            AsterGLsizei len = 0;
            c->gl.GetProgramInfoLog(prog, (AsterGLsizei)sizeof(log), &len, log);
            fprintf(stderr, "[aster_gpu_gl] program #%d link error: %s\n", i, log);
            c->gl.DeleteProgram(prog);
            c->gl.DeleteShader(vs);
            return false;
        }
        AsterGLuint ubi = c->gl.GetUniformBlockIndex(prog, "AsterUniforms");
        if (ubi != ASTER_GL_INVALID_INDEX) c->gl.UniformBlockBinding(prog, ubi, 0u);
        c->gl.UseProgram(prog);
        AsterGLint t0 = c->gl.GetUniformLocation(prog, "u_tex0");
        AsterGLint t1 = c->gl.GetUniformLocation(prog, "u_tex1");
        AsterGLint t2 = c->gl.GetUniformLocation(prog, "u_tex2");
        if (t0 >= 0) c->gl.Uniform1i(t0, 0);
        if (t1 >= 0) c->gl.Uniform1i(t1, 1);
        if (t2 >= 0) c->gl.Uniform1i(t2, 2);
        c->programs[i] = prog;
    }
    c->gl.DeleteShader(vs);
    c->gl.UseProgram(0u);
    return true;
}

static void apply_blend(const AsterGlProcs *gl, AsterGpuBlendOp bl)
{
    if (bl == ASTER_GPU_BLEND_SRC) {
        gl->Disable(ASTER_GL_BLEND);
        return;
    }
    gl->Enable(ASTER_GL_BLEND);
    gl->BlendEquation(ASTER_GL_FUNC_ADD);
    switch (bl) {
    case ASTER_GPU_BLEND_DEST_OUT:
        gl->BlendFuncSeparate(ASTER_GL_ZERO, ASTER_GL_ONE_MINUS_SRC_ALPHA,
                              ASTER_GL_ZERO, ASTER_GL_ONE_MINUS_SRC_ALPHA);
        break;
    case ASTER_GPU_BLEND_DEST_IN:
        gl->BlendFuncSeparate(ASTER_GL_ZERO, ASTER_GL_SRC_ALPHA,
                              ASTER_GL_ZERO, ASTER_GL_SRC_ALPHA);
        break;
    case ASTER_GPU_BLEND_PLUS_LIGHTER:
        gl->BlendFuncSeparate(ASTER_GL_ONE, ASTER_GL_ONE, ASTER_GL_ONE, ASTER_GL_ONE);
        break;
    case ASTER_GPU_BLEND_MULTIPLY:
        gl->BlendFuncSeparate(ASTER_GL_DST_COLOR, ASTER_GL_ONE_MINUS_SRC_ALPHA,
                              ASTER_GL_ONE, ASTER_GL_ONE_MINUS_SRC_ALPHA);
        break;
    case ASTER_GPU_BLEND_SCREEN:
        gl->BlendFuncSeparate(ASTER_GL_ONE, ASTER_GL_ONE_MINUS_SRC_COLOR,
                              ASTER_GL_ONE, ASTER_GL_ONE_MINUS_SRC_ALPHA);
        break;
    default:
        gl->BlendFuncSeparate(ASTER_GL_ONE, ASTER_GL_ONE_MINUS_SRC_ALPHA,
                              ASTER_GL_ONE, ASTER_GL_ONE_MINUS_SRC_ALPHA);
        break;
    }
}

static AsterStatus gl_get_caps(void *ctx, AsterGpuCaps *out_caps)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !out_caps) return ASTER_INVALID;
    memset(out_caps, 0, sizeof(*out_caps));
    out_caps->abi_version = ASTER_GPU_ABI_VERSION;
    out_caps->struct_size = sizeof(*out_caps);
    out_caps->kind = c->kind;
    out_caps->backend_name = c->host.is_gles ? "gles3" : "gl33";
    out_caps->renderer_name = c->renderer_name;
    out_caps->max_texture_size = c->max_tex_size ? c->max_tex_size : 4096u;
    out_caps->caps_flags = ASTER_GPU_CAP_YUV_VIDEO |
                           (c->host.import_external ? ASTER_GPU_CAP_EXTERNAL_TEXTURE : 0u) |
                           (c->host.swap_buffers ? ASTER_GPU_CAP_DIRECT_PRESENT : 0u);
    return ASTER_OK;
}

static void gl_destroy(void *ctx)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c) return;
    if (!c->host.make_current || c->host.make_current(c->host.host_ctx)) {
        for (int i = 0; i < ASTER_GPU_SHADER_COUNT; ++i) {
            if (c->programs[i]) c->gl.DeleteProgram(c->programs[i]);
        }
        if (c->dummy_tex) c->gl.DeleteTextures(1, &c->dummy_tex);
        if (c->ubo) c->gl.DeleteBuffers(1, &c->ubo);
        if (c->ibo) c->gl.DeleteBuffers(1, &c->ibo);
        if (c->vbo) c->gl.DeleteBuffers(1, &c->vbo);
        if (c->vao) c->gl.DeleteVertexArrays(1, &c->vao);
    }
    if (c->host.destroy_host) c->host.destroy_host(c->host.host_ctx);
    free(c);
}

static AsterStatus gl_upload_2d(GlGpuCtx *c, AsterGLuint id, AsterGpuPixelFormat fmt,
                                bool create_storage, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                const void *pixels, uint32_t stride_bytes)
{
    AsterGLint ifmt = ASTER_GL_RGBA8;
    AsterGLenum efmt = ASTER_GL_RGBA;
    uint32_t bpp = 4u;
    bool need_swizzle = false;

    if (fmt == ASTER_GPU_FMT_R8) {
        ifmt = ASTER_GL_R8; efmt = ASTER_GL_RED; bpp = 1u;
    } else if (fmt == ASTER_GPU_FMT_RG8) {
        ifmt = ASTER_GL_RG8; efmt = ASTER_GL_RG; bpp = 2u;
    } else if (fmt == ASTER_GPU_FMT_BGRA8_PREMUL) {
        ifmt = ASTER_GL_RGBA8;
        if (c->host.has_bgra) {
            efmt = ASTER_GL_BGRA;
        } else {
            efmt = ASTER_GL_RGBA;
            need_swizzle = true;
        }
    }

    uint32_t *tmp = NULL;
    const void *upload_ptr = pixels;
    uint32_t row_pixels = 0u;
    if (pixels) {
        uint32_t src_stride = stride_bytes ? stride_bytes : (w * bpp);
        if (need_swizzle) {
            tmp = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
            if (!tmp) return ASTER_NOMEM;
            swizzle_rb_rows(tmp, (const uint32_t *)pixels, w, h, w, src_stride / 4u);
            upload_ptr = tmp;
            row_pixels = 0u;
        } else if (src_stride != w * bpp) {
            row_pixels = src_stride / bpp;
        }
    }

    c->gl.BindTexture(ASTER_GL_TEXTURE_2D, id);
    c->gl.PixelStorei(ASTER_GL_UNPACK_ALIGNMENT, (bpp == 4u) ? 4 : 1);
    c->gl.PixelStorei(ASTER_GL_UNPACK_ROW_LENGTH, (AsterGLint)row_pixels);
    if (create_storage) {
        c->gl.TexImage2D(ASTER_GL_TEXTURE_2D, 0, ifmt, (AsterGLsizei)w, (AsterGLsizei)h, 0,
                         efmt, ASTER_GL_UNSIGNED_BYTE, upload_ptr);
        c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_MIN_FILTER, ASTER_GL_LINEAR);
        c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_MAG_FILTER, ASTER_GL_LINEAR);
        c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_WRAP_S, ASTER_GL_CLAMP_TO_EDGE);
        c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_WRAP_T, ASTER_GL_CLAMP_TO_EDGE);
    } else if (upload_ptr) {
        c->gl.TexSubImage2D(ASTER_GL_TEXTURE_2D, 0, (AsterGLint)x, (AsterGLint)y,
                            (AsterGLsizei)w, (AsterGLsizei)h, efmt, ASTER_GL_UNSIGNED_BYTE, upload_ptr);
    }
    c->gl.PixelStorei(ASTER_GL_UNPACK_ROW_LENGTH, 0);
    c->gl.BindTexture(ASTER_GL_TEXTURE_2D, 0u);
    free(tmp);
    return ASTER_OK;
}

static AsterStatus gl_create_tex(void *ctx, uint32_t w, uint32_t h, AsterGpuPixelFormat fmt,
                                 const void *initial_pixels, uint32_t stride_bytes,
                                 AsterGpuTexture **out_tex)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !w || !h || !out_tex) return ASTER_INVALID;
    *out_tex = NULL;
    uint32_t max_dim = c->max_tex_size ? c->max_tex_size : 4096u;
    if (w > max_dim || h > max_dim) return ASTER_LIMIT;
    if (c->host.make_current && !c->host.make_current(c->host.host_ctx)) return ASTER_IO;

    AsterGpuTexture *t = (AsterGpuTexture *)calloc(1u, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    c->gl.GenTextures(1, &t->id);
    if (!t->id) { free(t); return ASTER_IO; }
    t->w = w; t->h = h; t->fmt = fmt; t->owned = true;
    AsterStatus st = gl_upload_2d(c, t->id, fmt, true, 0u, 0u, w, h, initial_pixels, stride_bytes);
    if (st != ASTER_OK) {
        c->gl.DeleteTextures(1, &t->id);
        free(t);
        return st;
    }
    *out_tex = t;
    return ASTER_OK;
}

static AsterStatus gl_update_tex(void *ctx, AsterGpuTexture *tex,
                                 uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                 const void *pixels, uint32_t stride_bytes)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !tex || !tex->id || !pixels || !w || !h) return ASTER_INVALID;
    if (c->host.make_current && !c->host.make_current(c->host.host_ctx)) return ASTER_IO;
    return gl_upload_2d(c, tex->id, tex->fmt, false, x, y, w, h, pixels, stride_bytes);
}

static AsterStatus gl_import_ext_tex(void *ctx, const AsterGpuExternalTextureDesc *desc,
                                     AsterGpuTexture **out_tex)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !desc || !desc->width || !desc->height || !out_tex) return ASTER_INVALID;
    *out_tex = NULL;
    if (c->host.make_current && !c->host.make_current(c->host.host_ctx)) return ASTER_IO;

    AsterGpuTexture *t = (AsterGpuTexture *)calloc(1u, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    if (desc->kind == ASTER_GPU_EXT_GL_TEXTURE) {
        t->id = (AsterGLuint)(uintptr_t)desc->handle;
        t->owned = false;
    } else if (c->host.import_external) {
        AsterStatus st = c->host.import_external(c->host.host_ctx, desc, &t->id, &t->ext_handle);
        if (st != ASTER_OK) { free(t); return st; }
        t->owned = true;
    } else {
        free(t);
        return ASTER_UNSUPPORTED;
    }
    t->w = desc->width; t->h = desc->height; t->fmt = desc->format;
    *out_tex = t;
    return ASTER_OK;
}

static void gl_destroy_tex(void *ctx, AsterGpuTexture *tex)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !tex) return;
    if (!c->host.make_current || c->host.make_current(c->host.host_ctx)) {
        if (tex->owned && tex->id) c->gl.DeleteTextures(1, &tex->id);
    }
    if (tex->ext_handle && c->host.release_external) {
        c->host.release_external(c->host.host_ctx, tex->ext_handle);
    }
    free(tex);
}

static AsterStatus gl_create_rt(void *ctx, uint32_t w, uint32_t h,
                                AsterGpuRenderTarget **out_rt, AsterGpuTexture **out_color_tex)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !w || !h || !out_rt) return ASTER_INVALID;
    *out_rt = NULL;
    if (out_color_tex) *out_color_tex = NULL;
    uint32_t max_dim = c->max_tex_size ? c->max_tex_size : 4096u;
    if (w > max_dim || h > max_dim) return ASTER_LIMIT;
    if (c->host.make_current && !c->host.make_current(c->host.host_ctx)) return ASTER_IO;

    AsterGpuRenderTarget *rt = (AsterGpuRenderTarget *)calloc(1u, sizeof(*rt));
    if (!rt) return ASTER_NOMEM;
    c->gl.GenTextures(1, &rt->color.id);
    c->gl.BindTexture(ASTER_GL_TEXTURE_2D, rt->color.id);
    c->gl.TexImage2D(ASTER_GL_TEXTURE_2D, 0, ASTER_GL_RGBA8, (AsterGLsizei)w, (AsterGLsizei)h, 0,
                     ASTER_GL_RGBA, ASTER_GL_UNSIGNED_BYTE, NULL);
    c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_MIN_FILTER, ASTER_GL_LINEAR);
    c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_MAG_FILTER, ASTER_GL_LINEAR);
    c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_WRAP_S, ASTER_GL_CLAMP_TO_EDGE);
    c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_WRAP_T, ASTER_GL_CLAMP_TO_EDGE);
    c->gl.BindTexture(ASTER_GL_TEXTURE_2D, 0u);

    c->gl.GenFramebuffers(1, &rt->fbo);
    c->gl.BindFramebuffer(ASTER_GL_FRAMEBUFFER, rt->fbo);
    c->gl.FramebufferTexture2D(ASTER_GL_FRAMEBUFFER, ASTER_GL_COLOR_ATTACHMENT0,
                               ASTER_GL_TEXTURE_2D, rt->color.id, 0);
    AsterGLenum st = c->gl.CheckFramebufferStatus(ASTER_GL_FRAMEBUFFER);
    c->gl.BindFramebuffer(ASTER_GL_FRAMEBUFFER, 0u);
    if (st != ASTER_GL_FRAMEBUFFER_COMPLETE) {
        c->gl.DeleteFramebuffers(1, &rt->fbo);
        c->gl.DeleteTextures(1, &rt->color.id);
        free(rt);
        return ASTER_IO;
    }

    rt->color.w = w; rt->color.h = h;
    rt->color.fmt = ASTER_GPU_FMT_RGBA8_PREMUL;
    rt->color.owned = true;
    *out_rt = rt;
    if (out_color_tex) *out_color_tex = &rt->color;
    return ASTER_OK;
}

static void gl_destroy_rt(void *ctx, AsterGpuRenderTarget *rt)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !rt) return;
    if (!c->host.make_current || c->host.make_current(c->host.host_ctx)) {
        if (rt->fbo) c->gl.DeleteFramebuffers(1, &rt->fbo);
        if (rt->color.id) c->gl.DeleteTextures(1, &rt->color.id);
    }
    free(rt);
}

static AsterStatus gl_begin_frame(void *ctx)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c) return ASTER_INVALID;
    if (c->host.make_current && !c->host.make_current(c->host.host_ctx)) return ASTER_IO;
    c->gl.Disable(ASTER_GL_DEPTH_TEST);
    c->gl.Disable(ASTER_GL_CULL_FACE);
    return ASTER_OK;
}

static AsterStatus gl_begin_pass(void *ctx, AsterGpuRenderTarget *rt, const AsterGpuPassDesc *desc)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !rt || !desc) return ASTER_INVALID;
    c->active_rt = rt;
    c->gl.BindFramebuffer(ASTER_GL_FRAMEBUFFER, rt->fbo);
    c->gl.Viewport(0, 0, (AsterGLsizei)rt->color.w, (AsterGLsizei)rt->color.h);
    if (desc->has_scissor && desc->scissor.width && desc->scissor.height) {
        c->gl.Enable(ASTER_GL_SCISSOR_TEST);
        c->gl.Scissor((AsterGLint)desc->scissor.x, (AsterGLint)desc->scissor.y,
                      (AsterGLsizei)desc->scissor.width, (AsterGLsizei)desc->scissor.height);
    } else {
        c->gl.Disable(ASTER_GL_SCISSOR_TEST);
    }
    if (desc->clear) {
        float a = (float)desc->clear_color.a / 255.0f;
        c->gl.ClearColor(((float)desc->clear_color.r / 255.0f) * a,
                         ((float)desc->clear_color.g / 255.0f) * a,
                         ((float)desc->clear_color.b / 255.0f) * a, a);
        c->gl.Clear(ASTER_GL_COLOR_BUFFER_BIT);
    }
    return ASTER_OK;
}

static AsterStatus gl_draw_mesh(void *ctx, const AsterGpuDrawCmd *cmd)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !cmd || !cmd->vertices || !cmd->indices ||
        !cmd->vertex_count || !cmd->index_count || !cmd->uniforms ||
        cmd->shader >= ASTER_GPU_SHADER_COUNT) {
        return ASTER_INVALID;
    }

    if (cmd->has_scissor && cmd->scissor.width && cmd->scissor.height) {
        c->gl.Enable(ASTER_GL_SCISSOR_TEST);
        c->gl.Scissor((AsterGLint)cmd->scissor.x, (AsterGLint)cmd->scissor.y,
                      (AsterGLsizei)cmd->scissor.width, (AsterGLsizei)cmd->scissor.height);
    } else {
        c->gl.Disable(ASTER_GL_SCISSOR_TEST);
    }

    if (c->cur_blend != (int)cmd->blend) {
        apply_blend(&c->gl, cmd->blend);
        c->cur_blend = (int)cmd->blend;
    }
    AsterGLuint prog = c->programs[cmd->shader];
    if (c->cur_prog != prog) {
        c->gl.UseProgram(prog);
        c->cur_prog = prog;
    }

    c->gl.BindBuffer(ASTER_GL_UNIFORM_BUFFER, c->ubo);
    c->gl.BufferData(ASTER_GL_UNIFORM_BUFFER, (AsterGLsizeiptr)sizeof(AsterGpuUniforms),
                     cmd->uniforms, ASTER_GL_STREAM_DRAW);
    c->gl.BindBufferBase(ASTER_GL_UNIFORM_BUFFER, 0u, c->ubo);

    AsterGLint flt = (cmd->filter == ASTER_GPU_FILTER_NEAREST) ? ASTER_GL_NEAREST : ASTER_GL_LINEAR;
    AsterGLint wrp = (cmd->wrap == ASTER_GPU_WRAP_REPEAT) ? ASTER_GL_REPEAT : ASTER_GL_CLAMP_TO_EDGE;
    for (int i = 0; i < 3; ++i) {
        c->gl.ActiveTexture((AsterGLenum)(ASTER_GL_TEXTURE0 + (unsigned)i));
        if (cmd->textures[i] && cmd->textures[i]->id) {
            c->gl.BindTexture(ASTER_GL_TEXTURE_2D, cmd->textures[i]->id);
            c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_MIN_FILTER, flt);
            c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_MAG_FILTER, flt);
            c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_WRAP_S, wrp);
            c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_WRAP_T, wrp);
        } else {
            c->gl.BindTexture(ASTER_GL_TEXTURE_2D, c->dummy_tex);
        }
    }

    size_t vbytes = (size_t)cmd->vertex_count * sizeof(AsterGpuVertex);
    size_t ibytes = (size_t)cmd->index_count * sizeof(uint16_t);
    c->gl.BindVertexArray(c->vao);
    c->gl.BindBuffer(ASTER_GL_ARRAY_BUFFER, c->vbo);
    c->gl.BufferData(ASTER_GL_ARRAY_BUFFER, (AsterGLsizeiptr)vbytes, cmd->vertices, ASTER_GL_STREAM_DRAW);

    c->gl.BindBuffer(ASTER_GL_ELEMENT_ARRAY_BUFFER, c->ibo);
    c->gl.BufferData(ASTER_GL_ELEMENT_ARRAY_BUFFER, (AsterGLsizeiptr)ibytes, cmd->indices, ASTER_GL_STREAM_DRAW);

    c->gl.DrawElements(ASTER_GL_TRIANGLES, (AsterGLsizei)cmd->index_count, ASTER_GL_UNSIGNED_SHORT, NULL);
    return ASTER_OK;
}

static AsterStatus gl_end_pass(void *ctx)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c) return ASTER_INVALID;
    c->gl.BindFramebuffer(ASTER_GL_FRAMEBUFFER, 0u);
    c->active_rt = NULL;
    return ASTER_OK;
}

static AsterStatus gl_end_frame(void *ctx)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c) return ASTER_INVALID;
    c->gl.Flush();
    return ASTER_OK;
}

static AsterStatus gl_present(void *ctx, AsterGpuRenderTarget *rt, void *native_surface)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !rt || !c->host.swap_buffers) return ASTER_UNSUPPORTED;
    if (c->host.make_current && !c->host.make_current(c->host.host_ctx)) return ASTER_IO;
    /* Flip Y on final blit from top-left FBO to default bottom-left window framebuffer */
    c->gl.BindFramebuffer(ASTER_GL_READ_FRAMEBUFFER, rt->fbo);
    c->gl.BindFramebuffer(ASTER_GL_DRAW_FRAMEBUFFER, 0u);
    c->gl.BlitFramebuffer(0, (AsterGLint)rt->color.h, (AsterGLint)rt->color.w, 0,
                          0, 0, (AsterGLint)rt->color.w, (AsterGLint)rt->color.h,
                          ASTER_GL_COLOR_BUFFER_BIT, ASTER_GL_NEAREST);
    c->gl.BindFramebuffer(ASTER_GL_FRAMEBUFFER, 0u);
    c->host.swap_buffers(c->host.host_ctx, native_surface);
    return ASTER_OK;
}

static AsterStatus gl_readback(void *ctx, AsterGpuRenderTarget *rt,
                               AsterPixelRect rect, uint32_t *dst_pixels, uint32_t dst_stride_pixels)
{
    GlGpuCtx *c = (GlGpuCtx *)ctx;
    if (!c || !rt || !dst_pixels || !rect.width || !rect.height) return ASTER_INVALID;
    if (c->host.make_current && !c->host.make_current(c->host.host_ctx)) return ASTER_IO;

    c->gl.BindFramebuffer(ASTER_GL_FRAMEBUFFER, rt->fbo);
    c->gl.PixelStorei(ASTER_GL_PACK_ALIGNMENT, 4);
    if (c->host.has_bgra) {
        c->gl.PixelStorei(ASTER_GL_PACK_ROW_LENGTH, (AsterGLint)dst_stride_pixels);
        c->gl.ReadPixels((AsterGLint)rect.x, (AsterGLint)rect.y,
                         (AsterGLsizei)rect.width, (AsterGLsizei)rect.height,
                         ASTER_GL_BGRA, ASTER_GL_UNSIGNED_BYTE, dst_pixels);
        c->gl.PixelStorei(ASTER_GL_PACK_ROW_LENGTH, 0);
    } else {
        uint32_t *tmp = (uint32_t *)malloc((size_t)rect.width * (size_t)rect.height * sizeof(uint32_t));
        if (!tmp) { c->gl.BindFramebuffer(ASTER_GL_FRAMEBUFFER, 0u); return ASTER_NOMEM; }
        c->gl.PixelStorei(ASTER_GL_PACK_ROW_LENGTH, 0);
        c->gl.ReadPixels((AsterGLint)rect.x, (AsterGLint)rect.y,
                         (AsterGLsizei)rect.width, (AsterGLsizei)rect.height,
                         ASTER_GL_RGBA, ASTER_GL_UNSIGNED_BYTE, tmp);
        swizzle_rb_rows(dst_pixels, tmp, rect.width, rect.height, dst_stride_pixels, rect.width);
        free(tmp);
    }
    c->gl.BindFramebuffer(ASTER_GL_FRAMEBUFFER, 0u);
    return ASTER_OK;
}

AsterStatus aster_gpu_gl_common_init(AsterGpuBackendKind kind,
                                     AsterGlGetProcFn get_proc, void *loader_ctx,
                                     const AsterGlHostHooks *hooks,
                                     AsterGpuDevice *out_dev)
{
    if (!get_proc || !hooks || !out_dev) return ASTER_INVALID;
    memset(out_dev, 0, sizeof(*out_dev));

    GlGpuCtx *c = (GlGpuCtx *)calloc(1u, sizeof(*c));
    if (!c) {
        if (hooks->destroy_host) hooks->destroy_host(hooks->host_ctx);
        return ASTER_NOMEM;
    }
    c->kind = kind;
    c->host = *hooks;

    if (c->host.make_current && !c->host.make_current(c->host.host_ctx)) {
        if (c->host.destroy_host) c->host.destroy_host(c->host.host_ctx);
        free(c);
        return ASTER_IO;
    }
    if (!load_gl_procs(&c->gl, get_proc, loader_ctx)) {
        gl_destroy(c);
        return ASTER_UNSUPPORTED;
    }

    const unsigned char *rstr = c->gl.GetString(ASTER_GL_RENDERER);
    snprintf(c->renderer_name, sizeof(c->renderer_name), "%s",
             rstr ? (const char *)rstr : (c->host.is_gles ? "OpenGL ES 3.0" : "OpenGL 3.3 Core"));
    AsterGLint mts = 4096;
    c->gl.GetIntegerv(ASTER_GL_MAX_TEXTURE_SIZE, &mts);
    c->max_tex_size = mts > 0 ? (uint32_t)mts : 4096u;

    if (!build_programs(c)) {
        gl_destroy(c);
        return ASTER_IO;
    }

    c->gl.GenVertexArrays(1, &c->vao);
    c->gl.GenBuffers(1, &c->vbo);
    c->gl.GenBuffers(1, &c->ibo);
    c->gl.GenBuffers(1, &c->ubo);

    c->gl.BindVertexArray(c->vao);
    c->gl.BindBuffer(ASTER_GL_ARRAY_BUFFER, c->vbo);
    c->gl.EnableVertexAttribArray(0u);
    c->gl.VertexAttribPointer(0u, 2, ASTER_GL_FLOAT, ASTER_GL_FALSE,
                              (AsterGLsizei)sizeof(AsterGpuVertex), (const void *)offsetof(AsterGpuVertex, x));
    c->gl.EnableVertexAttribArray(1u);
    c->gl.VertexAttribPointer(1u, 2, ASTER_GL_FLOAT, ASTER_GL_FALSE,
                              (AsterGLsizei)sizeof(AsterGpuVertex), (const void *)offsetof(AsterGpuVertex, u));
    c->gl.EnableVertexAttribArray(2u);
    c->gl.VertexAttribPointer(2u, 4, ASTER_GL_UNSIGNED_BYTE, ASTER_GL_TRUE,
                              (AsterGLsizei)sizeof(AsterGpuVertex), (const void *)offsetof(AsterGpuVertex, color));
    c->gl.BindVertexArray(0u);
    c->gl.BindBuffer(ASTER_GL_UNIFORM_BUFFER, c->ubo);
    c->gl.BufferData(ASTER_GL_UNIFORM_BUFFER, (AsterGLsizeiptr)sizeof(AsterGpuUniforms), NULL, ASTER_GL_STREAM_DRAW);
    c->gl.BindBuffer(ASTER_GL_ARRAY_BUFFER, c->vbo);
    c->vbo_cap = 262144u;
    c->gl.BufferData(ASTER_GL_ARRAY_BUFFER, (AsterGLsizeiptr)c->vbo_cap, NULL, ASTER_GL_STREAM_DRAW);
    c->gl.BindBuffer(ASTER_GL_ELEMENT_ARRAY_BUFFER, c->ibo);
    c->ibo_cap = 131072u;
    c->gl.BufferData(ASTER_GL_ELEMENT_ARRAY_BUFFER, (AsterGLsizeiptr)c->ibo_cap, NULL, ASTER_GL_STREAM_DRAW);
    c->cur_prog = 0u;
    c->cur_blend = -1;

    uint32_t white_px = 0xFFFFFFFFu;
    c->gl.GenTextures(1, &c->dummy_tex);
    c->gl.BindTexture(ASTER_GL_TEXTURE_2D, c->dummy_tex);
    c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_MIN_FILTER, ASTER_GL_NEAREST);
    c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_MAG_FILTER, ASTER_GL_NEAREST);
    c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_WRAP_S, ASTER_GL_CLAMP_TO_EDGE);
    c->gl.TexParameteri(ASTER_GL_TEXTURE_2D, ASTER_GL_TEXTURE_WRAP_T, ASTER_GL_CLAMP_TO_EDGE);
    c->gl.TexImage2D(ASTER_GL_TEXTURE_2D, 0, ASTER_GL_RGBA8, 1, 1, 0, ASTER_GL_RGBA, ASTER_GL_UNSIGNED_BYTE, &white_px);
    c->gl.BindTexture(ASTER_GL_TEXTURE_2D, 0u);

    out_dev->abi_version = ASTER_GPU_ABI_VERSION;
    out_dev->struct_size = sizeof(*out_dev);
    out_dev->kind = kind;
    out_dev->context = c;
    out_dev->get_caps = gl_get_caps;
    out_dev->destroy = gl_destroy;
    out_dev->create_texture = gl_create_tex;
    out_dev->update_texture = gl_update_tex;
    out_dev->import_external_texture = gl_import_ext_tex;
    out_dev->destroy_texture = gl_destroy_tex;
    out_dev->create_render_target = gl_create_rt;
    out_dev->destroy_render_target = gl_destroy_rt;
    out_dev->begin_frame = gl_begin_frame;
    out_dev->begin_pass = gl_begin_pass;
    out_dev->draw_mesh = gl_draw_mesh;
    out_dev->end_pass = gl_end_pass;
    out_dev->end_frame = gl_end_frame;
    out_dev->present = gl_present;
    out_dev->readback = gl_readback;
    return ASTER_OK;
}
