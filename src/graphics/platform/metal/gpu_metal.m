/*
 * Aster | A S T E R
 * Apple Metal GPU Backend (src/graphics/platform/metal/gpu_metal.m) | 2026-12-13
 * Implements AsterGpuDevice RHI with runtime-compiled MSL 2.0 shaders (all 6 slots),
 * BGRA8 native premul render targets, IOSurface zero-copy import, and CAMetalLayer present.
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <IOSurface/IOSurface.h>
#include <os/lock.h>

#include "../../gpu_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Embedded MSL 2.0 Shaders (Exact byte-for-byte AsterGpuUniforms layout)
 * ========================================================================= */

static const char *const kAsterMetalShaders =
"#include <metal_stdlib>\n"
"using namespace metal;\n"
"\n"
"struct GpuVertex {\n"
"    packed_float2 pos;\n"
"    packed_float2 uv;\n"
"    uint          color;\n"
"};\n"
"\n"
"struct GpuUniforms {\n"
"    float4 viewport;\n"
"    float4 rect;\n"
"    float4 radii;\n"
"    float4 params0;\n"
"    float4 params1;\n"
"    float4 params2;\n"
"    float4 color0;\n"
"    float4 color1;\n"
"    float4 cmat[4];\n"
"    float4 cmat_bias;\n"
"    float4 stop_pos[2];\n"
"    float4 stop_col[8];\n"
"};\n"
"\n"
"struct VsOut {\n"
"    float4 pos [[position]];\n"
"    float2 uv;\n"
"    float2 px;\n"
"    float4 col;\n"
"};\n"
"\n"
"static inline float4 unpack_argb(uint c) {\n"
"    float a = float((c >> 24) & 0xFFu) / 255.0;\n"
"    float r = float((c >> 16) & 0xFFu) / 255.0;\n"
"    float g = float((c >>  8) & 0xFFu) / 255.0;\n"
"    float b = float((c      ) & 0xFFu) / 255.0;\n"
"    return float4(r, g, b, a);\n"
"}\n"
"\n"
"vertex VsOut vs_main(uint vid [[vertex_id]],\n"
"                     const device GpuVertex *verts [[buffer(0)]],\n"
"                     constant GpuUniforms &u [[buffer(1)]]) {\n"
"    GpuVertex v = verts[vid];\n"
"    VsOut o;\n"
"    if (u.color1.w > 0.5) {\n"
"        float px = u.params1.x * v.pos.x + u.params1.y * v.pos.y + u.params1.z;\n"
"        float py = u.params1.w * v.pos.x + u.params2.x * v.pos.y + u.params2.y;\n"
"        float pw = u.params2.z * v.pos.x + u.params2.w * v.pos.y + u.color1.x;\n"
"        float clip_x = (px * u.viewport.z) * 2.0 - pw;\n"
"        float clip_y = pw - (py * u.viewport.w) * 2.0;\n"
"        o.pos = float4(clip_x, clip_y, 0.0, pw);\n"
"        o.px  = float2(px, py) / max(pw, 1e-5);\n"
"    } else {\n"
"        float ndc_x = (v.pos.x * u.viewport.z) * 2.0 - 1.0;\n"
"        float ndc_y = 1.0 - (v.pos.y * u.viewport.w) * 2.0;\n"
"        o.pos = float4(ndc_x, ndc_y, 0.0, 1.0);\n"
"        o.px  = v.pos;\n"
"    }\n"
"    o.uv  = v.uv;\n"
"    o.col = unpack_argb(v.color);\n"
"    return o;\n"
"}\n"
"\n"
"static inline float sd_round_box(float2 p, float2 half_sz, float4 r) {\n"
"    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y) : ((p.y > 0.0) ? r.w : r.x);\n"
"    rad = min(rad, min(half_sz.x, half_sz.y));\n"
"    float2 q = abs(p) - half_sz + float2(rad);\n"
"    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;\n"
"}\n"
"\n"
"static inline float erf_approx(float x) {\n"
"    float s = (x < 0.0) ? -1.0 : 1.0;\n"
"    float a = abs(x);\n"
"    float t = 1.0 + (0.278393 + (0.230389 + 0.078108 * (a * a)) * a) * a;\n"
"    t *= t;\n"
"    return s - s / (t * t);\n"
"}\n"
"\n"
"static inline float eval_rrect_shadow(float2 p, float2 hs, float4 r, float sigma) {\n"
"    if (sigma < 0.25) {\n"
"        return clamp(0.5 - sd_round_box(p, hs, r), 0.0, 1.0);\n"
"    }\n"
"    float low  = max(-hs.y, p.y - 3.0 * sigma);\n"
"    float high = min( hs.y, p.y + 3.0 * sigma);\n"
"    if (high <= low) return 0.0;\n"
"    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y) : ((p.y > 0.0) ? r.w : r.x);\n"
"    rad = min(rad, min(hs.x, hs.y));\n"
"    float step_y = (high - low) * 0.125;\n"
"    float inv_s_sqrt2 = 0.70710678 / sigma;\n"
"    float inv_2s2 = -0.5 / (sigma * sigma);\n"
"    float norm = step_y * (0.39894228 / sigma);\n"
"    float acc = 0.0;\n"
"    for (int i = 0; i < 8; ++i) {\n"
"        float ys = low + (float(i) + 0.5) * step_y;\n"
"        float dyc = max(0.0, abs(ys) - (hs.y - rad));\n"
"        float rx = hs.x - rad + sqrt(max(0.0, rad * rad - dyc * dyc));\n"
"        float hx = 0.5 * (erf_approx((p.x + rx) * inv_s_sqrt2) - erf_approx((p.x - rx) * inv_s_sqrt2));\n"
"        float dy = p.y - ys;\n"
"        acc += hx * exp(dy * dy * inv_2s2);\n"
"    }\n"
"    return clamp(acc * norm, 0.0, 1.0);\n"
"}\n"
"\n"
"static inline float apply_spread(float t, float spread) {\n"
"    if (spread < 0.5) return clamp(t, 0.0, 1.0);\n"
"    if (spread < 1.5) {\n"
"        float m = fract(t * 0.5) * 2.0;\n"
"        return (m > 1.0) ? (2.0 - m) : m;\n"
"    }\n"
"    return fract(t);\n"
"}\n"
"\n"
"static inline float4 eval_stops(constant GpuUniforms &u, float t) {\n"
"    int n = int(u.params2.y + 0.5);\n"
"    if (n <= 0) return float4(0.0);\n"
"    float stops[8];\n"
"    stops[0] = u.stop_pos[0].x; stops[1] = u.stop_pos[0].y;\n"
"    stops[2] = u.stop_pos[0].z; stops[3] = u.stop_pos[0].w;\n"
"    stops[4] = u.stop_pos[1].x; stops[5] = u.stop_pos[1].y;\n"
"    stops[6] = u.stop_pos[1].z; stops[7] = u.stop_pos[1].w;\n"
"    if (t <= stops[0]) return u.stop_col[0];\n"
"    for (int i = 1; i < 8; ++i) {\n"
"        if (i >= n) break;\n"
"        if (t <= stops[i]) {\n"
"            float span = max(stops[i] - stops[i - 1], 1e-6);\n"
"            float f = clamp((t - stops[i - 1]) / span, 0.0, 1.0);\n"
"            return mix(u.stop_col[i - 1], u.stop_col[i], f);\n"
"        }\n"
"    }\n"
"    return u.stop_col[min(n - 1, 7)];\n"
"}\n"
"\n"
"static inline float4 eval_brush(constant GpuUniforms &u, float2 px, float4 vcol) {\n"
"    float mode = u.params0.x;\n"
"    if (mode < 0.5) return vcol;\n"
"    float2 gp = float2(u.cmat[0].x * px.x + u.cmat[0].y * px.y + u.cmat[0].z,\n"
"                       u.cmat[1].x * px.x + u.cmat[1].y * px.y + u.cmat[1].z);\n"
"    float t = 0.0;\n"
"    if (mode < 1.5) {\n"
"        float2 p0 = u.params1.xy;\n"
"        float2 d  = u.params1.zw - p0;\n"
"        float len2 = dot(d, d);\n"
"        t = (len2 > 1e-8) ? dot(gp - p0, d) / len2 : 0.0;\n"
"    } else {\n"
"        float2 c1 = u.params1.xy;\n"
"        float  r1 = max(u.params1.z, 1e-6);\n"
"        if (u.params1.w > 0.5) {\n"
"            float2 c0 = u.params2.zw;\n"
"            float  r0 = u.cmat_bias.x;\n"
"            float2 dc = c1 - c0;\n"
"            float  dr = r1 - r0;\n"
"            float2 pd = gp - c0;\n"
"            float A = dot(dc, dc) - dr * dr;\n"
"            float B = -2.0 * (dot(pd, dc) + r0 * dr);\n"
"            float C = dot(pd, pd) - r0 * r0;\n"
"            if (abs(A) < 1e-6) {\n"
"                t = (abs(B) > 1e-6) ? (-C / B) : 0.0;\n"
"            } else {\n"
"                float disc = B * B - 4.0 * A * C;\n"
"                if (disc < 0.0) return float4(0.0);\n"
"                float sq = sqrt(disc);\n"
"                float t1 = (-B + sq) / (2.0 * A);\n"
"                float t2 = (-B - sq) / (2.0 * A);\n"
"                float hi = max(t1, t2), lo = min(t1, t2);\n"
"                t = (r0 + hi * dr >= 0.0) ? hi : lo;\n"
"            }\n"
"        } else {\n"
"            t = length(gp - c1) / r1;\n"
"        }\n"
"    }\n"
"    return eval_stops(u, apply_spread(t, u.params2.x));\n"
"}\n"
"\n"
"fragment float4 fs_solid_sdf(VsOut in [[stage_in]], constant GpuUniforms &u [[buffer(0)]]) {\n"
"    float2 half_sz = u.rect.zw * 0.5;\n"
"    float2 center  = u.rect.xy + half_sz;\n"
"    float d = sd_round_box(in.px - center, half_sz, u.radii);\n"
"    float cov = 1.0;\n"
"    if (u.params0.y < 0.5) {\n"
"        cov = clamp(0.5 - d, 0.0, 1.0);\n"
"    } else if (u.params0.y < 1.5) {\n"
"        float hw = u.params0.z * 0.5;\n"
"        cov = clamp(0.5 - (abs(d) - hw), 0.0, 1.0);\n"
"    } else {\n"
"        cov = eval_rrect_shadow(in.px - center, half_sz, u.radii, u.params0.z);\n"
"        if (u.params0.y >= 2.5) {\n"
"            cov *= clamp(0.5 + d, 0.0, 1.0);\n"
"        }\n"
"    }\n"
"    float4 c = eval_brush(u, in.px, in.col);\n"
"    return c * (cov * u.params0.w);\n"
"}\n"
"\n"
"fragment float4 fs_path(VsOut in [[stage_in]], constant GpuUniforms &u [[buffer(0)]]) {\n"
"    float cov = 1.0;\n"
"    if (u.params0.y > 0.5) {\n"
"        float2 spx = (u.color1.w > 0.5) ? in.pos.xy : in.px;\n"
"        float2 hs = u.rect.zw * 0.5;\n"
"        float d = sd_round_box(spx - (u.rect.xy + hs), hs, u.radii);\n"
"        cov = clamp(0.5 - d, 0.0, 1.0);\n"
"    }\n"
"    float4 c = eval_brush(u, in.px, in.col);\n"
"    return c * (cov * u.params0.w);\n"
"}\n"
"\n"
"fragment float4 fs_texture(VsOut in [[stage_in]],\n"
"                           constant GpuUniforms &u [[buffer(0)]],\n"
"                           texture2d<float> tex0 [[texture(0)]],\n"
"                           sampler smp [[sampler(0)]]) {\n"
"    float4 s = tex0.sample(smp, in.uv);\n"
"    if (u.params0.x > 0.5 && u.params0.x < 1.5) {\n"
"        s = in.col * s.r;\n"
"    } else if (u.params0.x >= 1.5) {\n"
"        float a = s.a;\n"
"        float3 rgb = (a > 1e-5) ? (s.rgb / a) : float3(0.0);\n"
"        float4 unp = float4(rgb, a);\n"
"        float4 outc = float4(dot(u.cmat[0], unp), dot(u.cmat[1], unp),\n"
"                             dot(u.cmat[2], unp), dot(u.cmat[3], unp)) + u.cmat_bias;\n"
"        outc = clamp(outc, 0.0, 1.0);\n"
"        s = float4(outc.rgb * outc.a, outc.a);\n"
"    }\n"
"    float cov = 1.0;\n"
"    if (u.params0.y > 0.5) {\n"
"        float2 spx = (u.color1.w > 0.5) ? in.pos.xy : in.px;\n"
"        float2 hs = u.rect.zw * 0.5;\n"
"        float d = sd_round_box(spx - (u.rect.xy + hs), hs, u.radii);\n"
"        cov = clamp(0.5 - d, 0.0, 1.0);\n"
"    }\n"
"    return s * (cov * u.params0.w);\n"
"}\n"
"\n"
"fragment float4 fs_blur(VsOut in [[stage_in]],\n"
"                        constant GpuUniforms &u [[buffer(0)]],\n"
"                        texture2d<float> tex0 [[texture(0)]],\n"
"                        sampler smp [[sampler(0)]]) {\n"
"    float2 step_uv = u.params1.xy;\n"
"    float  sigma   = max(u.params1.z, 0.5);\n"
"    int    taps    = clamp(int(u.params1.w + 0.5), 1, 16);\n"
"    float  inv2s2  = -0.5 / (sigma * sigma);\n"
"    float4 acc     = tex0.sample(smp, in.uv);\n"
"    float  wsum    = 1.0;\n"
"    for (int i = 1; i <= 16; ++i) {\n"
"        if (i > taps) break;\n"
"        float fi = float(i);\n"
"        float w = exp(fi * fi * inv2s2);\n"
"        acc += (tex0.sample(smp, in.uv + step_uv * fi) + tex0.sample(smp, in.uv - step_uv * fi)) * w;\n"
"        wsum += 2.0 * w;\n"
"    }\n"
"    return acc / wsum;\n"
"}\n"
"\n"
"fragment float4 fs_blend(VsOut in [[stage_in]],\n"
"                         constant GpuUniforms &u [[buffer(0)]],\n"
"                         texture2d<float> tex0 [[texture(0)]],\n"
"                         texture2d<float> tex1 [[texture(1)]],\n"
"                         texture2d<float> tex2 [[texture(2)]],\n"
"                         sampler smp [[sampler(0)]]) {\n"
"    float4 src = tex0.sample(smp, in.uv);\n"
"    float4 aux = tex1.sample(smp, in.uv);\n"
"    if (u.params0.x < 0.5) {\n"
"        return src * (aux.a * u.params0.w);\n"
"    }\n"
"    if (u.params0.x >= 9.5) {\n"
"        int pd = int(u.params0.x - 10.0 + 0.5);\n"
"        float sa = src.a, da = aux.a;\n"
"        float4 r = src;\n"
"        if (pd == 0) r = src + aux * (1.0 - sa);\n"
"        else if (pd == 1) r = src * da;\n"
"        else if (pd == 2) r = src * (1.0 - da);\n"
"        else if (pd == 3) r = src * da + aux * (1.0 - sa);\n"
"        else if (pd == 4) r = aux + src * (1.0 - da);\n"
"        else if (pd == 5) r = aux * sa;\n"
"        else if (pd == 6) r = aux * (1.0 - sa);\n"
"        else if (pd == 7) r = aux * sa + src * (1.0 - da);\n"
"        else if (pd == 8) r = min(src + aux, float4(1.0));\n"
"        else if (pd == 9) r = src;\n"
"        else if (pd == 10) r = src * (1.0 - da) + aux * (1.0 - sa);\n"
"        else {\n"
"            float3 sc = (sa > 1e-5) ? (src.rgb / sa) : float3(0.0);\n"
"            float3 dc = (da > 1e-5) ? (aux.rgb / da) : float3(0.0);\n"
"            float3 bc = (pd == 11) ? (sc * dc) : (sc + dc - sc * dc);\n"
"            r = float4(bc * sa * da + sc * sa * (1.0 - da) + dc * da * (1.0 - sa), sa + da * (1.0 - sa));\n"
"        }\n"
"        float m = 1.0;\n"
"        if (u.params0.y > 1.5) {\n"
"            m = tex2.sample(smp, in.uv).a;\n"
"        } else if (u.params0.y > 0.5) {\n"
"            float2 p0 = clamp(u.rect.xy - (in.px - 0.5), 0.0, 1.0);\n"
"            float2 p1 = clamp((u.rect.xy + u.rect.zw) - (in.px - 0.5), 0.0, 1.0);\n"
"            m = max(0.0, p1.x - p0.x) * max(0.0, p1.y - p0.y);\n"
"        }\n"
"        return mix(aux, r, m);\n"
"    }\n"
"    float3 sc = (src.a > 1e-5) ? (src.rgb / src.a) : float3(0.0);\n"
"    float3 dc = (aux.a > 1e-5) ? (aux.rgb / aux.a) : float3(0.0);\n"
"    float3 bc = sc;\n"
"    int bm = int(u.params0.x + 0.5);\n"
"    if (bm == 1) bc = sc * dc;\n"
"    else if (bm == 2) bc = sc + dc - sc * dc;\n"
"    else if (bm == 3) bc = select(1.0 - 2.0 * (1.0 - sc) * (1.0 - dc), 2.0 * sc * dc, dc < 0.5);\n"
"    else if (bm == 4) bc = min(sc, dc);\n"
"    else if (bm == 5) bc = max(sc, dc);\n"
"    float sa = src.a * u.params0.w;\n"
"    float3 rgb = bc * sa * aux.a + sc * sa * (1.0 - aux.a) + dc * aux.a * (1.0 - sa);\n"
"    float out_a = sa + aux.a * (1.0 - sa);\n"
"    return float4(rgb, out_a);\n"
"}\n"
"\n"
"fragment float4 fs_yuv_video(VsOut in [[stage_in]],\n"
"                             constant GpuUniforms &u [[buffer(0)]],\n"
"                             texture2d<float> texY [[texture(0)]],\n"
"                             texture2d<float> texU [[texture(1)]],\n"
"                             texture2d<float> texV [[texture(2)]],\n"
"                             sampler smp [[sampler(0)]]) {\n"
"    float y = texY.sample(smp, in.uv).r;\n"
"    float cb, cr;\n"
"    if (u.params0.x < 0.5) {\n"
"        cb = texU.sample(smp, in.uv).r - 0.5;\n"
"        cr = texV.sample(smp, in.uv).r - 0.5;\n"
"    } else {\n"
"        float2 uv = texU.sample(smp, in.uv).rg - float2(0.5);\n"
"        cb = uv.x; cr = uv.y;\n"
"    }\n"
"    float3 rgb;\n"
"    if (u.params0.z > 0.5) {\n"
"        rgb = float3(y + 1.402 * cr, y - 0.344136 * cb - 0.714136 * cr, y + 1.772 * cb);\n"
"    } else {\n"
"        float ys = 1.164383 * (y - 16.0 / 255.0);\n"
"        rgb = float3(ys + 1.596027 * cr, ys - 0.391762 * cb - 0.812968 * cr, ys + 2.017232 * cb);\n"
"    }\n"
"    rgb = clamp(rgb, 0.0, 1.0);\n"
"    float cov = 1.0;\n"
"    if (u.params0.y > 0.5) {\n"
"        float2 spx = (u.color1.w > 0.5) ? in.pos.xy : in.px;\n"
"        float2 hs = u.rect.zw * 0.5;\n"
"        float d = sd_round_box(spx - (u.rect.xy + hs), hs, u.radii);\n"
"        cov = clamp(0.5 - d, 0.0, 1.0);\n"
"    }\n"
"    float a = cov * u.params0.w;\n"
"    return float4(rgb * a, a);\n"
"}\n";

/* =========================================================================
 * Metal Context, Texture & RenderTarget Wrappers
 * ========================================================================= */

struct AsterGpuTexture {
    id<MTLTexture> tex;
    uint32_t       w, h;
    AsterGpuPixelFormat fmt;
    bool           owned;
};

struct AsterGpuRenderTarget {
    AsterGpuTexture color;
};

enum { MTL_RING_SLOTS = 3, MTL_RING_BYTES = 2u * 1024u * 1024u };

/* Process-wide cache for default Metal device, compiled MSL library, and PSOs. */
static os_unfair_lock             g_mtl_cache_lock = OS_UNFAIR_LOCK_INIT;
static id<MTLDevice>              g_mtl_cached_dev = nil;
static id<MTLLibrary>             g_mtl_cached_lib = nil;
static id<MTLRenderPipelineState> g_mtl_cached_pso[ASTER_GPU_SHADER_COUNT][ASTER_GPU_BLEND_COUNT];

typedef struct {
    id<MTLDevice>               device;
    id<MTLCommandQueue>         queue;
    id<MTLLibrary>              library;
    id<MTLRenderPipelineState>  pipelines[ASTER_GPU_SHADER_COUNT][ASTER_GPU_BLEND_COUNT];
    id<MTLSamplerState>         smp_linear;
    id<MTLSamplerState>         smp_nearest;
    id<MTLBuffer>               ring_bufs[MTL_RING_SLOTS];
    id<MTLCommandBuffer>        ring_cmds[MTL_RING_SLOTS];
    uint8_t                    *ring_ptrs[MTL_RING_SLOTS];
    size_t                      ring_off;
    int                         ring_idx;
    id<MTLCommandBuffer>        cmd_buf;
    id<MTLCommandBuffer>        last_cmd_buf;
    id<MTLRenderCommandEncoder> encoder;
    id<MTLRenderPipelineState>  bound_pso;
    int                         bound_filter;
    AsterGpuRenderTarget       *active_rt;
    bool                        use_shared_cache;
    char                        renderer_name[128];
} MetalGpuCtx;

static MTLPixelFormat map_mtl_fmt(AsterGpuPixelFormat fmt)
{
    switch (fmt) {
    case ASTER_GPU_FMT_BGRA8_PREMUL: return MTLPixelFormatBGRA8Unorm;
    case ASTER_GPU_FMT_RGBA8_PREMUL: return MTLPixelFormatRGBA8Unorm;
    case ASTER_GPU_FMT_R8:           return MTLPixelFormatR8Unorm;
    case ASTER_GPU_FMT_RG8:          return MTLPixelFormatRG8Unorm;
    default:                         return MTLPixelFormatBGRA8Unorm;
    }
}

static id<MTLRenderPipelineState> mtl_get_pipeline(MetalGpuCtx *m, AsterGpuShaderKind sh, AsterGpuBlendOp bl)
{
    if (sh >= ASTER_GPU_SHADER_COUNT || bl >= ASTER_GPU_BLEND_COUNT) return nil;
    if (m->pipelines[sh][bl]) return m->pipelines[sh][bl];
    if (m->use_shared_cache) {
        os_unfair_lock_lock(&g_mtl_cache_lock);
        id<MTLRenderPipelineState> cached = g_mtl_cached_pso[sh][bl];
        os_unfair_lock_unlock(&g_mtl_cache_lock);
        if (cached) {
            m->pipelines[sh][bl] = cached;
            return cached;
        }
    }

    static NSString *const frag_names[ASTER_GPU_SHADER_COUNT] = {
        @"fs_solid_sdf", @"fs_path", @"fs_texture", @"fs_blur", @"fs_blend", @"fs_yuv_video"
    };
    @autoreleasepool {
        id<MTLFunction> vf = [m->library newFunctionWithName:@"vs_main"];
        id<MTLFunction> ff = [m->library newFunctionWithName:frag_names[sh]];
        if (!vf || !ff) return nil;

        MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
        desc.vertexFunction = vf;
        desc.fragmentFunction = ff;
        MTLRenderPipelineColorAttachmentDescriptor *ca = desc.colorAttachments[0];
        ca.pixelFormat = MTLPixelFormatBGRA8Unorm;

        if (bl == ASTER_GPU_BLEND_SRC) {
            ca.blendingEnabled = NO;
        } else {
            ca.blendingEnabled = YES;
            ca.rgbBlendOperation = MTLBlendOperationAdd;
            ca.alphaBlendOperation = MTLBlendOperationAdd;
            switch (bl) {
            case ASTER_GPU_BLEND_DEST_OUT:
                ca.sourceRGBBlendFactor = MTLBlendFactorZero;
                ca.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
                ca.sourceAlphaBlendFactor = MTLBlendFactorZero;
                ca.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
                break;
            case ASTER_GPU_BLEND_DEST_IN:
                ca.sourceRGBBlendFactor = MTLBlendFactorZero;
                ca.destinationRGBBlendFactor = MTLBlendFactorSourceAlpha;
                ca.sourceAlphaBlendFactor = MTLBlendFactorZero;
                ca.destinationAlphaBlendFactor = MTLBlendFactorSourceAlpha;
                break;
            case ASTER_GPU_BLEND_PLUS_LIGHTER:
                ca.sourceRGBBlendFactor = MTLBlendFactorOne;
                ca.destinationRGBBlendFactor = MTLBlendFactorOne;
                ca.sourceAlphaBlendFactor = MTLBlendFactorOne;
                ca.destinationAlphaBlendFactor = MTLBlendFactorOne;
                break;
            case ASTER_GPU_BLEND_MULTIPLY:
                ca.sourceRGBBlendFactor = MTLBlendFactorDestinationColor;
                ca.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
                ca.sourceAlphaBlendFactor = MTLBlendFactorOne;
                ca.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
                break;
            case ASTER_GPU_BLEND_SCREEN:
                ca.sourceRGBBlendFactor = MTLBlendFactorOne;
                ca.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceColor;
                ca.sourceAlphaBlendFactor = MTLBlendFactorOne;
                ca.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
                break;
            default: /* SRC_OVER premultiplied */
                ca.sourceRGBBlendFactor = MTLBlendFactorOne;
                ca.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
                ca.sourceAlphaBlendFactor = MTLBlendFactorOne;
                ca.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
                break;
            }
        }

        NSError *err = nil;
        id<MTLRenderPipelineState> pso = [m->device newRenderPipelineStateWithDescriptor:desc error:&err];
        if (!pso && err) {
            fprintf(stderr, "[aster_gpu_metal] pipeline error: %s\n", [[err localizedDescription] UTF8String]);
        }
        m->pipelines[sh][bl] = pso;
        if (pso && m->use_shared_cache) {
            os_unfair_lock_lock(&g_mtl_cache_lock);
            g_mtl_cached_pso[sh][bl] = pso;
            os_unfair_lock_unlock(&g_mtl_cache_lock);
        }
        return pso;
    }
}

static size_t mtl_ring_alloc(MetalGpuCtx *m, size_t bytes, size_t align, id<MTLBuffer> *out_buf)
{
    size_t off = (m->ring_off + align - 1u) & ~(align - 1u);
    if (off + bytes <= MTL_RING_BYTES && m->ring_bufs[m->ring_idx]) {
        m->ring_off = off + bytes;
        *out_buf = m->ring_bufs[m->ring_idx];
        return off;
    }
    *out_buf = nil;
    return 0u;
}

/* =========================================================================
 * AsterGpuDevice vtable Implementation
 * ========================================================================= */

static AsterStatus mtl_get_caps(void *ctx, AsterGpuCaps *out_caps)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !out_caps) return ASTER_INVALID;
    memset(out_caps, 0, sizeof(*out_caps));
    out_caps->abi_version = ASTER_GPU_ABI_VERSION;
    out_caps->struct_size = sizeof(*out_caps);
    out_caps->kind = ASTER_GPU_METAL;
    out_caps->backend_name = "metal";
    out_caps->renderer_name = m->renderer_name;
    out_caps->max_texture_size = 16384u;
    out_caps->caps_flags = ASTER_GPU_CAP_EXTERNAL_TEXTURE | ASTER_GPU_CAP_YUV_VIDEO | ASTER_GPU_CAP_DIRECT_PRESENT;
    return ASTER_OK;
}

static void mtl_destroy(void *ctx)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m) return;
    @autoreleasepool {
        if (m->encoder) { [m->encoder endEncoding]; m->encoder = nil; }
        if (m->cmd_buf) { [m->cmd_buf commit]; [m->cmd_buf waitUntilCompleted]; m->cmd_buf = nil; }
        if (m->last_cmd_buf) { [m->last_cmd_buf waitUntilCompleted]; m->last_cmd_buf = nil; }
        for (int i = 0; i < MTL_RING_SLOTS; ++i) {
            if (m->ring_cmds[i]) { [m->ring_cmds[i] waitUntilCompleted]; m->ring_cmds[i] = nil; }
            m->ring_bufs[i] = nil;
            m->ring_ptrs[i] = NULL;
        }
        for (int s = 0; s < ASTER_GPU_SHADER_COUNT; ++s) {
            for (int b = 0; b < ASTER_GPU_BLEND_COUNT; ++b) {
                m->pipelines[s][b] = nil;
            }
        }
        m->bound_pso = nil;
        m->smp_linear = nil;
        m->smp_nearest = nil;
        m->library = nil;
        m->queue = nil;
        m->device = nil;
    }
    free(m);
}

#define MTL_MAX_TEXTURE_DIM 16384u

static AsterStatus mtl_create_tex(void *ctx, uint32_t width, uint32_t height,
                                  AsterGpuPixelFormat fmt, const void *initial_pixels,
                                  uint32_t stride_bytes, AsterGpuTexture **out_tex)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !width || !height || !out_tex) return ASTER_INVALID;
    *out_tex = NULL;
    if (width > MTL_MAX_TEXTURE_DIM || height > MTL_MAX_TEXTURE_DIM) return ASTER_LIMIT;
    AsterGpuTexture *t = (AsterGpuTexture *)calloc(1u, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    @autoreleasepool {
        MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:map_mtl_fmt(fmt)
                                                                                      width:width
                                                                                     height:height
                                                                                  mipmapped:NO];
        td.usage = MTLTextureUsageShaderRead;
        td.storageMode = MTLStorageModeShared;
        id<MTLTexture> mt = [m->device newTextureWithDescriptor:td];
        if (!mt) { free(t); return ASTER_NOMEM; }
        if (initial_pixels) {
            uint32_t bpp = (fmt == ASTER_GPU_FMT_R8) ? 1u : ((fmt == ASTER_GPU_FMT_RG8) ? 2u : 4u);
            uint32_t bpr = stride_bytes ? stride_bytes : width * bpp;
            [mt replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0 withBytes:initial_pixels bytesPerRow:bpr];
        }
        t->tex = mt;
        t->w = width; t->h = height; t->fmt = fmt; t->owned = true;
    }
    *out_tex = t;
    return ASTER_OK;
}

static AsterStatus mtl_update_tex(void *ctx, AsterGpuTexture *tex,
                                  uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                                  const void *pixels, uint32_t stride_bytes)
{
    (void)ctx;
    if (!tex || !tex->tex || !pixels || !width || !height) return ASTER_INVALID;
    uint32_t bpp = (tex->fmt == ASTER_GPU_FMT_R8) ? 1u : ((tex->fmt == ASTER_GPU_FMT_RG8) ? 2u : 4u);
    uint32_t bpr = stride_bytes ? stride_bytes : width * bpp;
    [tex->tex replaceRegion:MTLRegionMake2D(x, y, width, height) mipmapLevel:0 withBytes:pixels bytesPerRow:bpr];
    return ASTER_OK;
}

static AsterStatus mtl_import_ext_tex(void *ctx, const AsterGpuExternalTextureDesc *desc,
                                      AsterGpuTexture **out_tex)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !desc || !desc->handle || !desc->width || !desc->height || !out_tex) return ASTER_INVALID;
    *out_tex = NULL;
    AsterGpuTexture *t = (AsterGpuTexture *)calloc(1u, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    @autoreleasepool {
        if (desc->kind == ASTER_GPU_EXT_IOSURFACE) {
            MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:map_mtl_fmt(desc->format)
                                                                                          width:desc->width
                                                                                         height:desc->height
                                                                                      mipmapped:NO];
            td.usage = MTLTextureUsageShaderRead;
            td.storageMode = MTLStorageModeShared;
            t->tex = [m->device newTextureWithDescriptor:td iosurface:(IOSurfaceRef)desc->handle plane:0];
            t->owned = true;
        } else if (desc->kind == ASTER_GPU_EXT_MTL_TEXTURE) {
            t->tex = (__bridge id<MTLTexture>)desc->handle;
            t->owned = false;
        } else {
            free(t);
            return ASTER_UNSUPPORTED;
        }
        if (!t->tex) { free(t); return ASTER_IO; }
        t->w = desc->width; t->h = desc->height; t->fmt = desc->format;
    }
    *out_tex = t;
    return ASTER_OK;
}

static void mtl_destroy_tex(void *ctx, AsterGpuTexture *tex)
{
    (void)ctx;
    if (!tex) return;
    @autoreleasepool { tex->tex = nil; }
    free(tex);
}

static AsterStatus mtl_create_rt(void *ctx, uint32_t width, uint32_t height,
                                 AsterGpuRenderTarget **out_rt, AsterGpuTexture **out_color_tex)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !width || !height || !out_rt) return ASTER_INVALID;
    *out_rt = NULL;
    if (out_color_tex) *out_color_tex = NULL;
    if (width > MTL_MAX_TEXTURE_DIM || height > MTL_MAX_TEXTURE_DIM) return ASTER_LIMIT;
    AsterGpuRenderTarget *rt = (AsterGpuRenderTarget *)calloc(1u, sizeof(*rt));
    if (!rt) return ASTER_NOMEM;
    @autoreleasepool {
        MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                      width:width
                                                                                     height:height
                                                                                  mipmapped:NO];
        td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        td.storageMode = MTLStorageModeShared;
        id<MTLTexture> mt = [m->device newTextureWithDescriptor:td];
        if (!mt) { free(rt); return ASTER_NOMEM; }
        rt->color.tex = mt;
        rt->color.w = width; rt->color.h = height;
        rt->color.fmt = ASTER_GPU_FMT_BGRA8_PREMUL;
        rt->color.owned = true;
    }
    *out_rt = rt;
    if (out_color_tex) *out_color_tex = &rt->color;
    return ASTER_OK;
}

static void mtl_destroy_rt(void *ctx, AsterGpuRenderTarget *rt)
{
    (void)ctx;
    if (!rt) return;
    @autoreleasepool { rt->color.tex = nil; }
    free(rt);
}

static AsterStatus mtl_begin_frame(void *ctx)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !m->queue) return ASTER_INVALID;
    @autoreleasepool {
        if (m->encoder) {
            [m->encoder endEncoding];
            m->encoder = nil;
            m->active_rt = nil;
        }
        if (m->cmd_buf) {
            [m->cmd_buf commit];
            m->ring_cmds[m->ring_idx] = m->cmd_buf;
            m->last_cmd_buf = m->cmd_buf;
            m->cmd_buf = nil;
        }
        m->ring_idx = (m->ring_idx + 1) % MTL_RING_SLOTS;
        if (m->ring_cmds[m->ring_idx]) {
            [m->ring_cmds[m->ring_idx] waitUntilCompleted];
            m->ring_cmds[m->ring_idx] = nil;
        }
        m->ring_off = 0u;
        m->cmd_buf = [m->queue commandBuffer];
        if (!m->cmd_buf) return ASTER_IO;
    }
    return ASTER_OK;
}

static AsterStatus mtl_begin_pass(void *ctx, AsterGpuRenderTarget *rt, const AsterGpuPassDesc *desc)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !m->cmd_buf || !rt || !rt->color.tex || !desc) return ASTER_INVALID;
    @autoreleasepool {
        if (m->encoder) {
            [m->encoder endEncoding];
            m->encoder = nil;
            m->active_rt = nil;
        }
        MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
        MTLRenderPassColorAttachmentDescriptor *ca = rpd.colorAttachments[0];
        ca.texture = rt->color.tex;
        ca.storeAction = MTLStoreActionStore;
        if (desc->clear) {
            double a = (double)desc->clear_color.a / 255.0;
            ca.loadAction = MTLLoadActionClear;
            ca.clearColor = MTLClearColorMake(((double)desc->clear_color.r / 255.0) * a,
                                              ((double)desc->clear_color.g / 255.0) * a,
                                              ((double)desc->clear_color.b / 255.0) * a, a);
        } else {
            ca.loadAction = MTLLoadActionLoad;
        }
        m->encoder = [m->cmd_buf renderCommandEncoderWithDescriptor:rpd];
        if (!m->encoder) return ASTER_IO;
        m->active_rt = rt;
        m->bound_pso = nil;
        m->bound_filter = -1;
        MTLViewport vp = { 0.0, 0.0, (double)rt->color.w, (double)rt->color.h, 0.0, 1.0 };
        [m->encoder setViewport:vp];
        if (desc->has_scissor && desc->scissor.width > 0u && desc->scissor.height > 0u) {
            uint32_t sx = desc->scissor.x < rt->color.w ? desc->scissor.x : rt->color.w;
            uint32_t sy = desc->scissor.y < rt->color.h ? desc->scissor.y : rt->color.h;
            uint32_t sw = (sx + desc->scissor.width  <= rt->color.w) ? desc->scissor.width  : (rt->color.w - sx);
            uint32_t sh = (sy + desc->scissor.height <= rt->color.h) ? desc->scissor.height : (rt->color.h - sy);
            MTLScissorRect sc = (sw > 0u && sh > 0u) ? (MTLScissorRect){ sx, sy, sw, sh } : (MTLScissorRect){ 0u, 0u, 0u, 0u };
            [m->encoder setScissorRect:sc];
        }
    }
    return ASTER_OK;
}

static AsterStatus mtl_draw_mesh(void *ctx, const AsterGpuDrawCmd *cmd)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !m->encoder || !cmd || !cmd->vertices || !cmd->indices ||
        !cmd->vertex_count || !cmd->index_count || !cmd->uniforms) {
        return ASTER_INVALID;
    }
    id<MTLRenderPipelineState> pso = mtl_get_pipeline(m, cmd->shader, cmd->blend);
    if (!pso) return ASTER_IO;

    @autoreleasepool {
        if (m->bound_pso != pso) {
            [m->encoder setRenderPipelineState:pso];
            m->bound_pso = pso;
        }
        if (m->active_rt) {
            if (cmd->has_scissor && cmd->scissor.width > 0u && cmd->scissor.height > 0u) {
                uint32_t sx = cmd->scissor.x < m->active_rt->color.w ? cmd->scissor.x : m->active_rt->color.w;
                uint32_t sy = cmd->scissor.y < m->active_rt->color.h ? cmd->scissor.y : m->active_rt->color.h;
                uint32_t sw = (sx + cmd->scissor.width  <= m->active_rt->color.w) ? cmd->scissor.width  : (m->active_rt->color.w - sx);
                uint32_t sh = (sy + cmd->scissor.height <= m->active_rt->color.h) ? cmd->scissor.height : (m->active_rt->color.h - sy);
                if (sw == 0u || sh == 0u) return ASTER_OK;
                MTLScissorRect sc = { sx, sy, sw, sh };
                [m->encoder setScissorRect:sc];
            } else {
                MTLScissorRect sc = { 0u, 0u, m->active_rt->color.w, m->active_rt->color.h };
                [m->encoder setScissorRect:sc];
            }
        }

        size_t vbytes = (size_t)cmd->vertex_count * sizeof(AsterGpuVertex);
        size_t ibytes = (size_t)cmd->index_count * sizeof(uint16_t);
        id<MTLBuffer> rbuf = nil;
        size_t voff = mtl_ring_alloc(m, vbytes, 16u, &rbuf);
        if (rbuf) {
            memcpy(m->ring_ptrs[m->ring_idx] + voff, cmd->vertices, vbytes);
            [m->encoder setVertexBuffer:rbuf offset:voff atIndex:0];
        } else if (vbytes <= 4096u) {
            [m->encoder setVertexBytes:cmd->vertices length:vbytes atIndex:0];
        } else {
            id<MTLBuffer> vb = [m->device newBufferWithBytes:cmd->vertices length:vbytes options:MTLResourceStorageModeShared];
            [m->encoder setVertexBuffer:vb offset:0 atIndex:0];
        }

        id<MTLBuffer> ubuf = nil;
        size_t uoff = mtl_ring_alloc(m, sizeof(AsterGpuUniforms), 256u, &ubuf);
        if (ubuf) {
            memcpy(m->ring_ptrs[m->ring_idx] + uoff, cmd->uniforms, sizeof(AsterGpuUniforms));
            [m->encoder setVertexBuffer:ubuf offset:uoff atIndex:1];
            [m->encoder setFragmentBuffer:ubuf offset:uoff atIndex:0];
        } else {
            [m->encoder setVertexBytes:cmd->uniforms length:sizeof(AsterGpuUniforms) atIndex:1];
            [m->encoder setFragmentBytes:cmd->uniforms length:sizeof(AsterGpuUniforms) atIndex:0];
        }

        int flt = (cmd->filter == ASTER_GPU_FILTER_NEAREST) ? 1 : 0;
        if (m->bound_filter != flt) {
            [m->encoder setFragmentSamplerState:(flt ? m->smp_nearest : m->smp_linear) atIndex:0];
            m->bound_filter = flt;
        }

        for (int i = 0; i < 3; ++i) {
            if (cmd->textures[i] && cmd->textures[i]->tex) {
                [m->encoder setFragmentTexture:cmd->textures[i]->tex atIndex:(NSUInteger)i];
            }
        }

        id<MTLBuffer> ibuf = nil;
        size_t ioff = mtl_ring_alloc(m, ibytes, 4u, &ibuf);
        if (ibuf) {
            memcpy(m->ring_ptrs[m->ring_idx] + ioff, cmd->indices, ibytes);
            [m->encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                   indexCount:cmd->index_count
                                    indexType:MTLIndexTypeUInt16
                                  indexBuffer:ibuf
                            indexBufferOffset:ioff];
        } else {
            id<MTLBuffer> ib = [m->device newBufferWithBytes:cmd->indices length:ibytes options:MTLResourceStorageModeShared];
            [m->encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                   indexCount:cmd->index_count
                                    indexType:MTLIndexTypeUInt16
                                  indexBuffer:ib
                            indexBufferOffset:0];
        }
    }
    return ASTER_OK;
}

static AsterStatus mtl_end_pass(void *ctx)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m) return ASTER_INVALID;
    if (m->encoder) {
        [m->encoder endEncoding];
        m->encoder = nil;
    }
    m->active_rt = nil;
    return ASTER_OK;
}

static AsterStatus mtl_end_frame(void *ctx)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !m->cmd_buf) return ASTER_INVALID;
    @autoreleasepool {
        if (m->encoder) {
            [m->encoder endEncoding];
            m->encoder = nil;
            m->active_rt = nil;
        }
        [m->cmd_buf commit];
        m->ring_cmds[m->ring_idx] = m->cmd_buf;
        m->last_cmd_buf = m->cmd_buf;
        m->cmd_buf = nil;
    }
    return ASTER_OK;
}

static AsterStatus mtl_present(void *ctx, AsterGpuRenderTarget *rt, void *native_surface)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !rt || !rt->color.tex || !native_surface) return ASTER_INVALID;
    @autoreleasepool {
        CAMetalLayer *layer = (__bridge CAMetalLayer *)native_surface;
        if (!layer.device) layer.device = m->device;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        CGSize want_size = CGSizeMake((CGFloat)rt->color.w, (CGFloat)rt->color.h);
        if (layer.drawableSize.width != want_size.width || layer.drawableSize.height != want_size.height) {
            layer.drawableSize = want_size;
        }
        id<CAMetalDrawable> dr = [layer nextDrawable];
        if (!dr || !dr.texture) return ASTER_BUSY;
        id<MTLCommandBuffer> cb = [m->queue commandBuffer];
        id<MTLBlitCommandEncoder> bl = [cb blitCommandEncoder];
        NSUInteger cw = rt->color.w < dr.texture.width  ? rt->color.w : dr.texture.width;
        NSUInteger ch = rt->color.h < dr.texture.height ? rt->color.h : dr.texture.height;
        [bl copyFromTexture:rt->color.tex sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
                 sourceSize:MTLSizeMake(cw, ch, 1)
                  toTexture:dr.texture destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
        [bl endEncoding];
        [cb presentDrawable:dr];
        [cb commit];
    }
    return ASTER_OK;
}

static AsterStatus mtl_readback(void *ctx, AsterGpuRenderTarget *rt,
                                AsterPixelRect rect, uint32_t *dst_pixels, uint32_t dst_stride_pixels)
{
    MetalGpuCtx *m = (MetalGpuCtx *)ctx;
    if (!m || !rt || !rt->color.tex || !dst_pixels || !rect.width || !rect.height) return ASTER_INVALID;
    @autoreleasepool {
        if (m->last_cmd_buf) {
            [m->last_cmd_buf waitUntilCompleted];
            m->last_cmd_buf = nil;
        }
        [rt->color.tex getBytes:dst_pixels
                    bytesPerRow:(NSUInteger)dst_stride_pixels * 4u
                     fromRegion:MTLRegionMake2D(rect.x, rect.y, rect.width, rect.height)
                    mipmapLevel:0];
    }
    return ASTER_OK;
}

AsterStatus aster_gpu_metal_create(const AsterGpuConfig *cfg, AsterGpuDevice *out_dev)
{
    if (!out_dev) return ASTER_INVALID;
    memset(out_dev, 0, sizeof(*out_dev));

    MetalGpuCtx *m = (MetalGpuCtx *)calloc(1u, sizeof(*m));
    if (!m) return ASTER_NOMEM;

    @autoreleasepool {
        if (cfg && cfg->native_device) {
            m->device = (__bridge id<MTLDevice>)cfg->native_device;
            m->use_shared_cache = false;
        } else {
            os_unfair_lock_lock(&g_mtl_cache_lock);
            if (!g_mtl_cached_dev) g_mtl_cached_dev = MTLCreateSystemDefaultDevice();
            m->device = g_mtl_cached_dev;
            os_unfair_lock_unlock(&g_mtl_cache_lock);
            m->use_shared_cache = true;
        }
        if (!m->device) { free(m); return ASTER_UNSUPPORTED; }

        m->queue = [m->device newCommandQueue];
        if (!m->queue) { mtl_destroy(m); return ASTER_IO; }

        if (m->use_shared_cache) {
            os_unfair_lock_lock(&g_mtl_cache_lock);
            if (!g_mtl_cached_lib) {
                NSString *src = [NSString stringWithUTF8String:kAsterMetalShaders];
                NSError *err = nil;
                g_mtl_cached_lib = [m->device newLibraryWithSource:src options:nil error:&err];
                if (!g_mtl_cached_lib && err) {
                    fprintf(stderr, "[aster_gpu_metal] shader compile failed: %s\n", [[err localizedDescription] UTF8String]);
                }
            }
            m->library = g_mtl_cached_lib;
            os_unfair_lock_unlock(&g_mtl_cache_lock);
        } else {
            NSString *src = [NSString stringWithUTF8String:kAsterMetalShaders];
            NSError *err = nil;
            m->library = [m->device newLibraryWithSource:src options:nil error:&err];
            if (!m->library && err) {
                fprintf(stderr, "[aster_gpu_metal] shader compile failed: %s\n", [[err localizedDescription] UTF8String]);
            }
        }
        if (!m->library) { mtl_destroy(m); return ASTER_IO; }

        for (int i = 0; i < MTL_RING_SLOTS; ++i) {
            m->ring_bufs[i] = [m->device newBufferWithLength:MTL_RING_BYTES options:MTLResourceStorageModeShared];
            if (m->ring_bufs[i]) m->ring_ptrs[i] = (uint8_t *)[m->ring_bufs[i] contents];
        }

        MTLSamplerDescriptor *sd = [[MTLSamplerDescriptor alloc] init];
        sd.minFilter = MTLSamplerMinMagFilterLinear;
        sd.magFilter = MTLSamplerMinMagFilterLinear;
        sd.sAddressMode = MTLSamplerAddressModeClampToEdge;
        sd.tAddressMode = MTLSamplerAddressModeClampToEdge;
        m->smp_linear = [m->device newSamplerStateWithDescriptor:sd];

        sd.minFilter = MTLSamplerMinMagFilterNearest;
        sd.magFilter = MTLSamplerMinMagFilterNearest;
        m->smp_nearest = [m->device newSamplerStateWithDescriptor:sd];

        const char *dname = [[m->device name] UTF8String];
        snprintf(m->renderer_name, sizeof(m->renderer_name), "%s", dname ? dname : "Apple Metal GPU");
    }

    out_dev->abi_version = ASTER_GPU_ABI_VERSION;
    out_dev->struct_size = sizeof(*out_dev);
    out_dev->kind = ASTER_GPU_METAL;
    out_dev->context = m;
    out_dev->get_caps = mtl_get_caps;
    out_dev->destroy = mtl_destroy;
    out_dev->create_texture = mtl_create_tex;
    out_dev->update_texture = mtl_update_tex;
    out_dev->import_external_texture = mtl_import_ext_tex;
    out_dev->destroy_texture = mtl_destroy_tex;
    out_dev->create_render_target = mtl_create_rt;
    out_dev->destroy_render_target = mtl_destroy_rt;
    out_dev->begin_frame = mtl_begin_frame;
    out_dev->begin_pass = mtl_begin_pass;
    out_dev->draw_mesh = mtl_draw_mesh;
    out_dev->end_pass = mtl_end_pass;
    out_dev->end_frame = mtl_end_frame;
    out_dev->present = mtl_present;
    out_dev->readback = mtl_readback;
    return ASTER_OK;
}
