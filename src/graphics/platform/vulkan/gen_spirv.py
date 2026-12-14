#!/usr/bin/env python3
"""Generate Vulkan GLSL 450 shader sources & spec-valid SPIR-V 1.0 binary modules for Aster Vulkan backend.

Emits 7 distinct SPIR-V 1.0 modules matching Aster's Vulkan RHI pipeline layout:
  - Vertex inputs: loc 0 vec2 a_pos, loc 1 vec2 a_uv, loc 2 vec4 a_col (B8G8R8A8_UNORM -> RGBA)
  - Descriptor Set 0:
      binding 0: std140 UBO AsterGpuUniforms (368 bytes)
      binding 1: sampler2D u_tex0 (main / Y / src)
      binding 2: sampler2D u_tex1 (U / UV / dst)
      binding 3: sampler2D u_tex2 (V / mask)

If `glslc` or `glslangValidator` is on PATH, compiles the canonical GLSL 450 sources directly;
otherwise synthesizes all 7 functional SPIR-V 1.0 modules using the built-in pure-Python
SPIR-V 1.0 assembler and validates every emitted binary.
"""
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

OUT_DIR = Path(__file__).resolve().parent
HEADER = OUT_DIR / "gpu_vulkan_shaders.h"

# ---------------------------------------------------------------------------
# Canonical GLSL 450 sources (compiled automatically when glslc/glslangValidator exists)
# ---------------------------------------------------------------------------
GLSL_UBO_DECL = """
layout(set = 0, binding = 0, std140) uniform AsterUniforms {
    vec4 viewport;
    vec4 rect;
    vec4 radii;
    vec4 params0;
    vec4 params1;
    vec4 params2;
    vec4 color0;
    vec4 color1;
    vec4 cmat[4];
    vec4 cmat_bias;
    vec4 stop_pos[2];
    vec4 stop_col[8];
} u;
"""

GLSL_SDF_FUNC = """
float sd_round_box(vec2 p, vec2 half_sz, vec4 r) {
    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y) : ((p.y > 0.0) ? r.w : r.x);
    rad = min(rad, min(half_sz.x, half_sz.y));
    vec2 q = abs(p) - half_sz + vec2(rad);
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - rad;
}
float clip_cov(vec2 px) {
    if (u.rect.z <= 0.0 || u.rect.w <= 0.0) return 1.0;
    vec2 half_sz = u.rect.zw * 0.5;
    vec2 center = u.rect.xy + half_sz;
    return clamp(0.5 - sd_round_box(px - center, half_sz, u.radii), 0.0, 1.0);
}
"""

GLSL_SOURCES = {
    "vert": "#version 450\n" + GLSL_UBO_DECL + """
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_col;
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec2 v_px;
layout(location = 2) out vec4 v_col;
void main() {
    if (u.color1.w > 0.5) {
        float px = u.params1.x * a_pos.x + u.params1.y * a_pos.y + u.params1.z;
        float py = u.params1.w * a_pos.x + u.params2.x * a_pos.y + u.params2.y;
        float pw = u.params2.z * a_pos.x + u.params2.w * a_pos.y + u.color1.x;
        float cx = (px * u.viewport.z) * 2.0 - pw;
        float cy = (py * u.viewport.w) * 2.0 - pw;
        gl_Position = vec4(cx, cy, 0.0, pw);
        v_px = vec2(px, py) / max(pw, 1e-5);
    } else {
        float nx = (a_pos.x * u.viewport.z) * 2.0 - 1.0;
        float ny = (a_pos.y * u.viewport.w) * 2.0 - 1.0;
        gl_Position = vec4(nx, ny, 0.0, 1.0);
        v_px = a_pos;
    }
    v_uv = a_uv;
    v_col = a_col;
}
""",
    "solid_sdf": "#version 450\n" + GLSL_UBO_DECL + GLSL_SDF_FUNC + """
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_px;
layout(location = 2) in vec4 v_col;
layout(location = 0) out vec4 o_col;
void main() {
    vec2 half_sz = max(u.rect.zw * 0.5, vec2(0.001));
    vec2 center = u.rect.xy + half_sz;
    float d = sd_round_box(v_px - center, half_sz, u.radii);
    float cov = clamp(0.5 - d, 0.0, 1.0);
    if (u.params0.x > 0.5 && u.params0.x < 1.5) {
        float bw = max(u.params0.y, 0.5);
        float inner = clamp(0.5 - (d + bw), 0.0, 1.0);
        cov = clamp(cov - inner, 0.0, 1.0);
    }
    o_col = v_col * (cov * u.params0.w);
}
""",
    "path": "#version 450\n" + GLSL_UBO_DECL + GLSL_SDF_FUNC + """
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_px;
layout(location = 2) in vec4 v_col;
layout(location = 0) out vec4 o_col;
void main() {
    o_col = v_col * (clip_cov(v_px) * u.params0.w);
}
""",
    "texture": "#version 450\n" + GLSL_UBO_DECL + GLSL_SDF_FUNC + """
layout(set = 0, binding = 1) uniform sampler2D u_tex0;
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_px;
layout(location = 2) in vec4 v_col;
layout(location = 0) out vec4 o_col;
void main() {
    vec4 s = texture(u_tex0, v_uv);
    float mode = u.params0.x;
    vec4 c = s;
    if (mode > 0.5 && mode < 1.5) {
        c = v_col * s.r;
    } else if (mode > 1.5) {
        vec3 rgb = (s.a > 1e-4) ? (s.rgb / s.a) : vec3(0.0);
        vec4 m = vec4(
            dot(u.cmat[0], vec4(rgb, s.a)) + u.cmat_bias.x,
            dot(u.cmat[1], vec4(rgb, s.a)) + u.cmat_bias.y,
            dot(u.cmat[2], vec4(rgb, s.a)) + u.cmat_bias.z,
            dot(u.cmat[3], vec4(rgb, s.a)) + u.cmat_bias.w);
        m = clamp(m, 0.0, 1.0);
        c = vec4(m.rgb * m.a, m.a);
    }
    o_col = c * (clip_cov(v_px) * u.params0.w);
}
""",
    "blur": "#version 450\n" + GLSL_UBO_DECL + """
layout(set = 0, binding = 1) uniform sampler2D u_tex0;
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_px;
layout(location = 2) in vec4 v_col;
layout(location = 0) out vec4 o_col;
void main() {
    vec2 step_uv = u.params1.xy;
    float sigma = max(u.params1.z, 0.5);
    float inv2s2 = 0.5 / (sigma * sigma);
    vec4 acc = texture(u_tex0, v_uv);
    float wsum = 1.0;
    for (int i = 1; i <= 4; ++i) {
        float fi = float(i);
        float w = exp(-(fi * fi) * inv2s2);
        vec2 off = step_uv * fi;
        acc += (texture(u_tex0, v_uv + off) + texture(u_tex0, v_uv - off)) * w;
        wsum += 2.0 * w;
    }
    o_col = (acc / wsum) * u.params0.w;
}
""",
    "blend": "#version 450\n" + GLSL_UBO_DECL + """
layout(set = 0, binding = 1) uniform sampler2D u_tex0;
layout(set = 0, binding = 2) uniform sampler2D u_tex1;
layout(set = 0, binding = 3) uniform sampler2D u_tex2;
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_px;
layout(location = 2) in vec4 v_col;
layout(location = 0) out vec4 o_col;
void main() {
    vec4 src = texture(u_tex0, v_uv);
    vec4 dst = texture(u_tex1, v_uv);
    vec4 msk = texture(u_tex2, v_uv);
    float mode = u.params0.x;
    if (mode < 0.5) {
        o_col = src * (dst.a * u.params0.w);
        return;
    }
    vec4 s = src * u.params0.w;
    if (u.params0.y > 1.5) s *= msk.a;
    vec3 sr = (s.a > 1e-4) ? (s.rgb / s.a) : vec3(0.0);
    vec3 dr = (dst.a > 1e-4) ? (dst.rgb / dst.a) : vec3(0.0);
    vec3 br = sr;
    if (mode < 1.5) br = sr * dr;
    else if (mode < 2.5) br = sr + dr - sr * dr;
    else if (mode < 3.5) br = min(sr, dr);
    else if (mode < 4.5) br = max(sr, dr);
    else br = mix(2.0 * sr * dr, 1.0 - 2.0 * (1.0 - sr) * (1.0 - dr), step(0.5, dr));
    vec3 out_rgb = s.rgb * (1.0 - dst.a) + dst.rgb * (1.0 - s.a) + (s.a * dst.a) * br;
    float out_a = s.a + dst.a - s.a * dst.a;
    o_col = vec4(out_rgb, out_a);
}
""",
    "yuv_video": "#version 450\n" + GLSL_UBO_DECL + GLSL_SDF_FUNC + """
layout(set = 0, binding = 1) uniform sampler2D u_tex0;
layout(set = 0, binding = 2) uniform sampler2D u_tex1;
layout(set = 0, binding = 3) uniform sampler2D u_tex2;
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_px;
layout(location = 2) in vec4 v_col;
layout(location = 0) out vec4 o_col;
void main() {
    float yv = texture(u_tex0, v_uv).r;
    vec4 uv_s = texture(u_tex1, v_uv);
    float uval = uv_s.r - 0.5;
    float vval = ((u.params0.x >= 0.5) ? uv_s.g : texture(u_tex2, v_uv).r) - 0.5;
    float y = (yv - 0.0627451) * 1.1643836;
    float r = clamp(y + 1.5960268 * vval, 0.0, 1.0);
    float g = clamp(y - 0.3917623 * uval - 0.8129676 * vval, 0.0, 1.0);
    float b = clamp(y + 2.0172321 * uval, 0.0, 1.0);
    float a = clip_cov(v_px) * u.params0.w;
    o_col = vec4(r * a, g * a, b * a, a);
}
""",
}

# ---------------------------------------------------------------------------
# Pure-Python Strict SPIR-V 1.0 Assembler (zero external SDK dependency)
# ---------------------------------------------------------------------------
# SPIR-V 1.0 Opcodes
OP_EXT_INST_IMPORT = 11
OP_EXT_INST = 12
OP_MEMORY_MODEL = 14
OP_ENTRY_POINT = 15
OP_EXECUTION_MODE = 16
OP_CAPABILITY = 17
OP_TYPE_VOID = 19
OP_TYPE_BOOL = 20
OP_TYPE_INT = 21
OP_TYPE_FLOAT = 22
OP_TYPE_VECTOR = 23
OP_TYPE_IMAGE = 25
OP_TYPE_SAMPLED_IMAGE = 27
OP_TYPE_ARRAY = 28
OP_TYPE_STRUCT = 30
OP_TYPE_POINTER = 32
OP_TYPE_FUNCTION = 33
OP_CONSTANT = 43
OP_CONSTANT_COMPOSITE = 44
OP_FUNCTION = 54
OP_FUNCTION_END = 56
OP_VARIABLE = 59
OP_LOAD = 61
OP_STORE = 62
OP_ACCESS_CHAIN = 65
OP_DECORATE = 71
OP_MEMBER_DECORATE = 72
OP_VECTOR_SHUFFLE = 79
OP_COMPOSITE_CONSTRUCT = 80
OP_COMPOSITE_EXTRACT = 81
OP_IMAGE_SAMPLE_IMPLICIT_LOD = 87
OP_FNEGATE = 127
OP_FADD = 129
OP_FSUB = 131
OP_FMUL = 133
OP_FDIV = 136
OP_VECTOR_TIMES_SCALAR = 142
OP_DOT = 148
OP_SELECT = 169
OP_FORD_LESS_THAN = 184
OP_FORD_GREATER_THAN = 186
OP_FORD_GREATER_THAN_EQUAL = 190
OP_LABEL = 248
OP_RETURN = 253

# GLSL.std.450 Extended Instruction IDs
GLSL_FABS = 4
GLSL_EXP = 27
GLSL_FMIN = 37
GLSL_FMAX = 40
GLSL_FCLAMP = 43
GLSL_LENGTH = 66

# Storage Classes
SC_UNIFORM_CONSTANT = 0
SC_INPUT = 1
SC_UNIFORM = 2
SC_OUTPUT = 3

# Decorations
DEC_BLOCK = 2
DEC_ARRAY_STRIDE = 6
DEC_BUILTIN = 11
DEC_LOCATION = 30
DEC_BINDING = 33
DEC_DESCRIPTOR_SET = 34
DEC_OFFSET = 35


def spv_op(opcode: int, *words: int) -> list:
    return [((len(words) + 1) << 16) | opcode] + [w & 0xFFFFFFFF for w in words]


def spv_str(s: str) -> list:
    b = s.encode("utf-8") + b"\x00"
    while len(b) % 4:
        b += b"\x00"
    return [struct.unpack("<I", b[i:i + 4])[0] for i in range(0, len(b), 4)]


def f32_bits(val: float) -> int:
    return struct.unpack("<I", struct.pack("<f", float(val)))[0]


class SpvModule:
    """Minimal strict SPIR-V 1.0 module builder with automatic section ordering & type deduplication."""

    def __init__(self, exec_model: int):
        self.exec_model = exec_model  # 0 = Vertex, 4 = Fragment
        self._next_id = 1
        self.glsl_ext = self.alloc_id()
        self.main_fn = self.alloc_id()
        self.entry_iface = []
        self.decorations = []
        self.types_consts = []
        self.globals = []
        self.body = []
        self._fconsts = {}
        self._iconsts = {}
        self._uconsts = {}
        self._vec_consts = {}

        # Core types (emitted strictly in declaration order)
        self.t_void = self._emit_type(OP_TYPE_VOID)
        self.t_fn_void = self._emit_type(OP_TYPE_FUNCTION, self.t_void)
        self.t_bool = self._emit_type(OP_TYPE_BOOL)
        self.t_bvec2 = self._emit_type(OP_TYPE_VECTOR, self.t_bool, 2)
        self.t_bvec3 = self._emit_type(OP_TYPE_VECTOR, self.t_bool, 3)
        self.t_bvec4 = self._emit_type(OP_TYPE_VECTOR, self.t_bool, 4)
        self.t_i32 = self._emit_type(OP_TYPE_INT, 32, 1)
        self.t_u32 = self._emit_type(OP_TYPE_INT, 32, 0)
        self.t_f32 = self._emit_type(OP_TYPE_FLOAT, 32)
        self.t_vec2 = self._emit_type(OP_TYPE_VECTOR, self.t_f32, 2)
        self.t_vec3 = self._emit_type(OP_TYPE_VECTOR, self.t_f32, 3)
        self.t_vec4 = self._emit_type(OP_TYPE_VECTOR, self.t_f32, 4)

        # Common pointer types
        self.p_in_vec2 = self._emit_type(OP_TYPE_POINTER, SC_INPUT, self.t_vec2)
        self.p_in_vec4 = self._emit_type(OP_TYPE_POINTER, SC_INPUT, self.t_vec4)
        self.p_out_vec2 = self._emit_type(OP_TYPE_POINTER, SC_OUTPUT, self.t_vec2)
        self.p_out_vec4 = self._emit_type(OP_TYPE_POINTER, SC_OUTPUT, self.t_vec4)
        self.p_uni_vec4 = self._emit_type(OP_TYPE_POINTER, SC_UNIFORM, self.t_vec4)

        # AsterGpuUniforms std140 UBO struct (exact 368-byte match to include/aster/gpu.h)
        c2 = self.u32(2)
        c4 = self.u32(4)
        c8 = self.u32(8)
        self.t_arr2_vec4 = self._emit_type(OP_TYPE_ARRAY, self.t_vec4, c2)
        self.t_arr4_vec4 = self._emit_type(OP_TYPE_ARRAY, self.t_vec4, c4)
        self.t_arr8_vec4 = self._emit_type(OP_TYPE_ARRAY, self.t_vec4, c8)
        self.decorations += spv_op(OP_DECORATE, self.t_arr2_vec4, DEC_ARRAY_STRIDE, 16)
        self.decorations += spv_op(OP_DECORATE, self.t_arr4_vec4, DEC_ARRAY_STRIDE, 16)
        self.decorations += spv_op(OP_DECORATE, self.t_arr8_vec4, DEC_ARRAY_STRIDE, 16)

        self.t_ubo_struct = self._emit_type(
            OP_TYPE_STRUCT,
            self.t_vec4,       # 0: viewport (0)
            self.t_vec4,       # 1: rect (16)
            self.t_vec4,       # 2: radii (32)
            self.t_vec4,       # 3: params0 (48)
            self.t_vec4,       # 4: params1 (64)
            self.t_vec4,       # 5: params2 (80)
            self.t_vec4,       # 6: color0 (96)
            self.t_vec4,       # 7: color1 (112)
            self.t_arr4_vec4,  # 8: cmat[4] (128)
            self.t_vec4,       # 9: cmat_bias (192)
            self.t_arr2_vec4,  # 10: stop_pos[2] (208)
            self.t_arr8_vec4,  # 11: stop_col[8] (240)
        )
        self.decorations += spv_op(OP_DECORATE, self.t_ubo_struct, DEC_BLOCK)
        offsets = [0, 16, 32, 48, 64, 80, 96, 112, 128, 192, 208, 240]
        for idx, off in enumerate(offsets):
            self.decorations += spv_op(OP_MEMBER_DECORATE, self.t_ubo_struct, idx, DEC_OFFSET, off)

        self.p_ubo = self._emit_type(OP_TYPE_POINTER, SC_UNIFORM, self.t_ubo_struct)
        self.ubo_var = self.alloc_id()
        self.globals += spv_op(OP_VARIABLE, self.p_ubo, self.ubo_var, SC_UNIFORM)
        self.decorations += spv_op(OP_DECORATE, self.ubo_var, DEC_DESCRIPTOR_SET, 0)
        self.decorations += spv_op(OP_DECORATE, self.ubo_var, DEC_BINDING, 0)

        self.t_img2d = None
        self.t_samp2d = None
        self.p_uc_samp2d = None

    def alloc_id(self) -> int:
        rid = self._next_id
        self._next_id += 1
        return rid

    def _emit_type(self, opcode: int, *args: int) -> int:
        rid = self.alloc_id()
        self.types_consts += spv_op(opcode, rid, *args)
        return rid

    def f32(self, v: float) -> int:
        bits = f32_bits(v)
        if bits not in self._fconsts:
            rid = self.alloc_id()
            self.types_consts += spv_op(OP_CONSTANT, self.t_f32, rid, bits)
            self._fconsts[bits] = rid
        return self._fconsts[bits]

    def i32(self, v: int) -> int:
        if v not in self._iconsts:
            rid = self.alloc_id()
            self.types_consts += spv_op(OP_CONSTANT, self.t_i32, rid, v & 0xFFFFFFFF)
            self._iconsts[v] = rid
        return self._iconsts[v]

    def u32(self, v: int) -> int:
        if v not in self._uconsts:
            rid = self.alloc_id()
            self.types_consts += spv_op(OP_CONSTANT, self.t_u32, rid, v & 0xFFFFFFFF)
            self._uconsts[v] = rid
        return self._uconsts[v]

    def vec2_c(self, x: float, y: float) -> int:
        key = (2, f32_bits(x), f32_bits(y))
        if key not in self._vec_consts:
            cx, cy = self.f32(x), self.f32(y)
            rid = self.alloc_id()
            self.types_consts += spv_op(OP_CONSTANT_COMPOSITE, self.t_vec2, rid, cx, cy)
            self._vec_consts[key] = rid
        return self._vec_consts[key]

    def vec3_c(self, x: float, y: float, z: float) -> int:
        key = (3, f32_bits(x), f32_bits(y), f32_bits(z))
        if key not in self._vec_consts:
            cx, cy, cz = self.f32(x), self.f32(y), self.f32(z)
            rid = self.alloc_id()
            self.types_consts += spv_op(OP_CONSTANT_COMPOSITE, self.t_vec3, rid, cx, cy, cz)
            self._vec_consts[key] = rid
        return self._vec_consts[key]

    def add_input(self, ptr_type: int, loc: int) -> int:
        vid = self.alloc_id()
        self.globals += spv_op(OP_VARIABLE, ptr_type, vid, SC_INPUT)
        self.decorations += spv_op(OP_DECORATE, vid, DEC_LOCATION, loc)
        self.entry_iface.append(vid)
        return vid

    def add_output(self, ptr_type: int, loc: int = None, builtin: int = None) -> int:
        vid = self.alloc_id()
        self.globals += spv_op(OP_VARIABLE, ptr_type, vid, SC_OUTPUT)
        if builtin is not None:
            self.decorations += spv_op(OP_DECORATE, vid, DEC_BUILTIN, builtin)
        else:
            self.decorations += spv_op(OP_DECORATE, vid, DEC_LOCATION, loc)
        self.entry_iface.append(vid)
        return vid

    def add_sampler(self, binding: int) -> int:
        if self.t_img2d is None:
            self.t_img2d = self._emit_type(OP_TYPE_IMAGE, self.t_f32, 1, 0, 0, 0, 1, 0)
            self.t_samp2d = self._emit_type(OP_TYPE_SAMPLED_IMAGE, self.t_img2d)
            self.p_uc_samp2d = self._emit_type(OP_TYPE_POINTER, SC_UNIFORM_CONSTANT, self.t_samp2d)
        vid = self.alloc_id()
        self.globals += spv_op(OP_VARIABLE, self.p_uc_samp2d, vid, SC_UNIFORM_CONSTANT)
        self.decorations += spv_op(OP_DECORATE, vid, DEC_DESCRIPTOR_SET, 0)
        self.decorations += spv_op(OP_DECORATE, vid, DEC_BINDING, binding)
        return vid

    # --- Instruction helpers ---
    def op(self, opcode: int, res_type: int, *args: int) -> int:
        rid = self.alloc_id()
        self.body += spv_op(opcode, res_type, rid, *args)
        return rid

    def load(self, val_type: int, ptr: int) -> int:
        return self.op(OP_LOAD, val_type, ptr)

    def store(self, ptr: int, val: int):
        self.body += spv_op(OP_STORE, ptr, val)

    def ubo_vec4(self, member_idx: int, array_idx: int = None) -> int:
        if array_idx is None:
            ptr = self.op(OP_ACCESS_CHAIN, self.p_uni_vec4, self.ubo_var, self.i32(member_idx))
        else:
            ptr = self.op(OP_ACCESS_CHAIN, self.p_uni_vec4, self.ubo_var, self.i32(member_idx), self.i32(array_idx))
        return self.load(self.t_vec4, ptr)

    def extract(self, vec: int, comp: int) -> int:
        return self.op(OP_COMPOSITE_EXTRACT, self.t_f32, vec, comp)

    def shuffle(self, res_type: int, v1: int, v2: int, *comps: int) -> int:
        return self.op(OP_VECTOR_SHUFFLE, res_type, v1, v2, *comps)

    def construct(self, res_type: int, *vals: int) -> int:
        return self.op(OP_COMPOSITE_CONSTRUCT, res_type, *vals)

    def ext(self, res_type: int, glsl_op: int, *args: int) -> int:
        return self.op(OP_EXT_INST, res_type, self.glsl_ext, glsl_op, *args)

    def sample(self, sampler_var: int, uv: int) -> int:
        sval = self.load(self.t_samp2d, sampler_var)
        return self.op(OP_IMAGE_SAMPLE_IMPLICIT_LOD, self.t_vec4, sval, uv)

    def fadd(self, t: int, a: int, b: int) -> int:
        return self.op(OP_FADD, t, a, b)

    def fsub(self, t: int, a: int, b: int) -> int:
        return self.op(OP_FSUB, t, a, b)

    def fmul(self, t: int, a: int, b: int) -> int:
        return self.op(OP_FMUL, t, a, b)

    def fdiv(self, t: int, a: int, b: int) -> int:
        return self.op(OP_FDIV, t, a, b)

    def vscale(self, vec_type: int, v: int, s: int) -> int:
        return self.op(OP_VECTOR_TIMES_SCALAR, vec_type, v, s)

    def fneg(self, t: int, a: int) -> int:
        return self.op(OP_FNEGATE, t, a)

    def dot(self, a: int, b: int) -> int:
        return self.op(OP_DOT, self.t_f32, a, b)

    def gt(self, a: int, b: int) -> int:
        return self.op(OP_FORD_GREATER_THAN, self.t_bool, a, b)

    def lt(self, a: int, b: int) -> int:
        return self.op(OP_FORD_LESS_THAN, self.t_bool, a, b)

    def ge(self, a: int, b: int) -> int:
        return self.op(OP_FORD_GREATER_THAN_EQUAL, self.t_bool, a, b)

    def sel_f32(self, cond: int, a: int, b: int) -> int:
        return self.op(OP_SELECT, self.t_f32, cond, a, b)

    def sel_vec2(self, cond: int, a: int, b: int) -> int:
        c2 = self.construct(self.t_bvec2, cond, cond)
        return self.op(OP_SELECT, self.t_vec2, c2, a, b)

    def sel_vec3(self, cond: int, a: int, b: int) -> int:
        c3 = self.construct(self.t_bvec3, cond, cond, cond)
        return self.op(OP_SELECT, self.t_vec3, c3, a, b)

    def sel_vec4(self, cond: int, a: int, b: int) -> int:
        c4 = self.construct(self.t_bvec4, cond, cond, cond, cond)
        return self.op(OP_SELECT, self.t_vec4, c4, a, b)

    def clamp01_f32(self, x: int) -> int:
        return self.ext(self.t_f32, GLSL_FCLAMP, x, self.f32(0.0), self.f32(1.0))

    def clamp01_vec3(self, v: int) -> int:
        return self.ext(self.t_vec3, GLSL_FCLAMP, v, self.vec3_c(0.0, 0.0, 0.0), self.vec3_c(1.0, 1.0, 1.0))

    def sd_round_box(self, px: int, rect: int, radii: int) -> int:
        """Exact 4-corner analytical rounded-box SDF matching Metal & GLSL."""
        half_sz = self.vscale(self.t_vec2, self.shuffle(self.t_vec2, rect, rect, 2, 3), self.f32(0.5))
        half_sz = self.ext(self.t_vec2, GLSL_FMAX, half_sz, self.vec2_c(0.001, 0.001))
        center = self.fadd(self.t_vec2, self.shuffle(self.t_vec2, rect, rect, 0, 1), half_sz)
        p = self.fsub(self.t_vec2, px, center)
        px_x = self.extract(p, 0)
        px_y = self.extract(p, 1)
        gt_x = self.gt(px_x, self.f32(0.0))
        gt_y = self.gt(px_y, self.f32(0.0))
        r_r = self.sel_f32(gt_y, self.extract(radii, 2), self.extract(radii, 1))
        r_l = self.sel_f32(gt_y, self.extract(radii, 3), self.extract(radii, 0))
        rad = self.sel_f32(gt_x, r_r, r_l)
        min_hs = self.ext(self.t_f32, GLSL_FMIN, self.extract(half_sz, 0), self.extract(half_sz, 1))
        rad = self.ext(self.t_f32, GLSL_FMIN, rad, min_hs)
        q = self.fadd(self.t_vec2,
                      self.fsub(self.t_vec2, self.ext(self.t_vec2, GLSL_FABS, p), half_sz),
                      self.construct(self.t_vec2, rad, rad))
        max_q = self.ext(self.t_f32, GLSL_FMAX, self.extract(q, 0), self.extract(q, 1))
        in_d = self.ext(self.t_f32, GLSL_FMIN, max_q, self.f32(0.0))
        out_q = self.ext(self.t_vec2, GLSL_FMAX, q, self.vec2_c(0.0, 0.0))
        out_d = self.ext(self.t_f32, GLSL_LENGTH, out_q)
        return self.fsub(self.t_f32, self.fadd(self.t_f32, in_d, out_d), rad)

    def clip_cov(self, px: int, rect: int, radii: int) -> int:
        """Returns 1.0 if rect.z <= 0 or rect.w <= 0, else clamp(0.5 - sd_round_box, 0, 1)."""
        d = self.sd_round_box(px, rect, radii)
        cov = self.clamp01_f32(self.fsub(self.t_f32, self.f32(0.5), d))
        has_w = self.gt(self.extract(rect, 2), self.f32(0.0))
        has_h = self.gt(self.extract(rect, 3), self.f32(0.0))
        c1 = self.sel_f32(has_w, cov, self.f32(1.0))
        return self.sel_f32(has_h, c1, self.f32(1.0))

    def finalize(self) -> list:
        lbl = self.alloc_id()
        words = [0x07230203, 0x00010000, 0x00080001, self._next_id, 0]
        words += spv_op(OP_CAPABILITY, 1)  # Shader
        words += spv_op(OP_EXT_INST_IMPORT, self.glsl_ext, *spv_str("GLSL.std.450"))
        words += spv_op(OP_MEMORY_MODEL, 0, 1)  # Logical, GLSL450
        words += spv_op(OP_ENTRY_POINT, self.exec_model, self.main_fn, *spv_str("main"), *self.entry_iface)
        if self.exec_model == 4:
            words += spv_op(OP_EXECUTION_MODE, self.main_fn, 7)  # OriginUpperLeft
        words += self.decorations
        words += self.types_consts
        words += self.globals
        words += spv_op(OP_FUNCTION, self.t_void, self.main_fn, 0, self.t_fn_void)
        words += spv_op(OP_LABEL, lbl)
        words += self.body
        words += spv_op(OP_RETURN)
        words += spv_op(OP_FUNCTION_END)
        return words


def build_vert_spv() -> list:
    m = SpvModule(0)
    a_pos = m.add_input(m.p_in_vec2, 0)
    a_uv = m.add_input(m.p_in_vec2, 1)
    a_col = m.add_input(m.p_in_vec4, 2)
    gl_pos = m.add_output(m.p_out_vec4, builtin=0)
    v_uv = m.add_output(m.p_out_vec2, loc=0)
    v_px = m.add_output(m.p_out_vec2, loc=1)
    v_col = m.add_output(m.p_out_vec4, loc=2)

    pos = m.load(m.t_vec2, a_pos)
    uv = m.load(m.t_vec2, a_uv)
    col = m.load(m.t_vec4, a_col)
    vp = m.ubo_vec4(0)
    p1 = m.ubo_vec4(4)
    p2 = m.ubo_vec4(5)
    c1 = m.ubo_vec4(7)

    x = m.extract(pos, 0)
    y = m.extract(pos, 1)
    inv_w = m.extract(vp, 2)
    inv_h = m.extract(vp, 3)

    # Orthographic path (Vulkan clip Y is top=-1, bottom=+1)
    nx = m.fsub(m.t_f32, m.fmul(m.t_f32, m.fmul(m.t_f32, x, inv_w), m.f32(2.0)), m.f32(1.0))
    ny = m.fsub(m.t_f32, m.fmul(m.t_f32, m.fmul(m.t_f32, y, inv_h), m.f32(2.0)), m.f32(1.0))
    ortho_pos = m.construct(m.t_vec4, nx, ny, m.f32(0.0), m.f32(1.0))

    # Homogeneous 2.5D perspective path (when u.color1.w > 0.5)
    px = m.fadd(m.t_f32, m.fadd(m.t_f32, m.fmul(m.t_f32, m.extract(p1, 0), x), m.fmul(m.t_f32, m.extract(p1, 1), y)), m.extract(p1, 2))
    py = m.fadd(m.t_f32, m.fadd(m.t_f32, m.fmul(m.t_f32, m.extract(p1, 3), x), m.fmul(m.t_f32, m.extract(p2, 0), y)), m.extract(p2, 1))
    pw = m.fadd(m.t_f32, m.fadd(m.t_f32, m.fmul(m.t_f32, m.extract(p2, 2), x), m.fmul(m.t_f32, m.extract(p2, 3), y)), m.extract(c1, 0))
    cx = m.fsub(m.t_f32, m.fmul(m.t_f32, m.fmul(m.t_f32, px, inv_w), m.f32(2.0)), pw)
    cy = m.fsub(m.t_f32, m.fmul(m.t_f32, m.fmul(m.t_f32, py, inv_h), m.f32(2.0)), pw)
    persp_pos = m.construct(m.t_vec4, cx, cy, m.f32(0.0), pw)
    safe_pw = m.ext(m.t_f32, GLSL_FMAX, pw, m.f32(1e-5))
    persp_px = m.construct(m.t_vec2, m.fdiv(m.t_f32, px, safe_pw), m.fdiv(m.t_f32, py, safe_pw))

    is_persp = m.gt(m.extract(c1, 3), m.f32(0.5))
    m.store(gl_pos, m.sel_vec4(is_persp, persp_pos, ortho_pos))
    m.store(v_px, m.sel_vec2(is_persp, persp_px, pos))
    m.store(v_uv, uv)
    m.store(v_col, col)
    return m.finalize()


def build_frag_solid_sdf_spv() -> list:
    m = SpvModule(4)
    _v_uv = m.add_input(m.p_in_vec2, 0)
    v_px = m.add_input(m.p_in_vec2, 1)
    v_col = m.add_input(m.p_in_vec4, 2)
    o_col = m.add_output(m.p_out_vec4, loc=0)

    px = m.load(m.t_vec2, v_px)
    col = m.load(m.t_vec4, v_col)
    rect = m.ubo_vec4(1)
    radii = m.ubo_vec4(2)
    p0 = m.ubo_vec4(3)

    d = m.sd_round_box(px, rect, radii)
    cov_fill = m.clamp01_f32(m.fsub(m.t_f32, m.f32(0.5), d))
    bw = m.ext(m.t_f32, GLSL_FMAX, m.extract(p0, 1), m.f32(0.5))
    cov_inner = m.clamp01_f32(m.fsub(m.t_f32, m.f32(0.5), m.fadd(m.t_f32, d, bw)))
    cov_stroke = m.clamp01_f32(m.fsub(m.t_f32, cov_fill, cov_inner))

    mode = m.extract(p0, 0)
    c_gt = m.gt(mode, m.f32(0.5))
    c_lt = m.lt(mode, m.f32(1.5))
    cov_s1 = m.sel_f32(c_gt, cov_stroke, cov_fill)
    cov = m.sel_f32(c_lt, cov_s1, cov_fill)
    alpha = m.fmul(m.t_f32, cov, m.extract(p0, 3))
    m.store(o_col, m.vscale(m.t_vec4, col, alpha))
    return m.finalize()


def build_frag_path_spv() -> list:
    m = SpvModule(4)
    _v_uv = m.add_input(m.p_in_vec2, 0)
    v_px = m.add_input(m.p_in_vec2, 1)
    v_col = m.add_input(m.p_in_vec4, 2)
    o_col = m.add_output(m.p_out_vec4, loc=0)

    px = m.load(m.t_vec2, v_px)
    col = m.load(m.t_vec4, v_col)
    rect = m.ubo_vec4(1)
    radii = m.ubo_vec4(2)
    p0 = m.ubo_vec4(3)

    cov = m.clip_cov(px, rect, radii)
    alpha = m.fmul(m.t_f32, cov, m.extract(p0, 3))
    m.store(o_col, m.vscale(m.t_vec4, col, alpha))
    return m.finalize()


def build_frag_texture_spv() -> list:
    m = SpvModule(4)
    t0 = m.add_sampler(1)
    v_uv = m.add_input(m.p_in_vec2, 0)
    v_px = m.add_input(m.p_in_vec2, 1)
    v_col = m.add_input(m.p_in_vec4, 2)
    o_col = m.add_output(m.p_out_vec4, loc=0)

    uv = m.load(m.t_vec2, v_uv)
    px = m.load(m.t_vec2, v_px)
    col = m.load(m.t_vec4, v_col)
    rect = m.ubo_vec4(1)
    radii = m.ubo_vec4(2)
    p0 = m.ubo_vec4(3)
    cm0 = m.ubo_vec4(8, 0)
    cm1 = m.ubo_vec4(8, 1)
    cm2 = m.ubo_vec4(8, 2)
    cm3 = m.ubo_vec4(8, 3)
    cbias = m.ubo_vec4(9)

    s = m.sample(t0, uv)
    # R8 glyph / alpha mask tint: v_col * s.r
    glyph_c = m.vscale(m.t_vec4, col, m.extract(s, 0))

    # ColorMatrix mode (mode > 1.5): unpremul -> cmat * rgba + bias -> premul
    sa = m.extract(s, 3)
    inv_sa = m.fdiv(m.t_f32, m.f32(1.0), m.ext(m.t_f32, GLSL_FMAX, sa, m.f32(1e-4)))
    s_rgb = m.shuffle(m.t_vec3, s, s, 0, 1, 2)
    unp = m.sel_vec3(m.gt(sa, m.f32(1e-4)), m.vscale(m.t_vec3, s_rgb, inv_sa), m.vec3_c(0.0, 0.0, 0.0))
    unp4 = m.construct(m.t_vec4, m.extract(unp, 0), m.extract(unp, 1), m.extract(unp, 2), sa)
    mr = m.clamp01_f32(m.fadd(m.t_f32, m.dot(cm0, unp4), m.extract(cbias, 0)))
    mg = m.clamp01_f32(m.fadd(m.t_f32, m.dot(cm1, unp4), m.extract(cbias, 1)))
    mb = m.clamp01_f32(m.fadd(m.t_f32, m.dot(cm2, unp4), m.extract(cbias, 2)))
    ma = m.clamp01_f32(m.fadd(m.t_f32, m.dot(cm3, unp4), m.extract(cbias, 3)))
    cmat_c = m.construct(m.t_vec4, m.fmul(m.t_f32, mr, ma), m.fmul(m.t_f32, mg, ma), m.fmul(m.t_f32, mb, ma), ma)

    mode = m.extract(p0, 0)
    c_mid = m.sel_vec4(m.gt(mode, m.f32(0.5)), glyph_c, s)
    c_final = m.sel_vec4(m.gt(mode, m.f32(1.5)), cmat_c, c_mid)

    cov = m.clip_cov(px, rect, radii)
    alpha = m.fmul(m.t_f32, cov, m.extract(p0, 3))
    m.store(o_col, m.vscale(m.t_vec4, c_final, alpha))
    return m.finalize()


def build_frag_blur_spv() -> list:
    m = SpvModule(4)
    t0 = m.add_sampler(1)
    v_uv = m.add_input(m.p_in_vec2, 0)
    _v_px = m.add_input(m.p_in_vec2, 1)
    _v_col = m.add_input(m.p_in_vec4, 2)
    o_col = m.add_output(m.p_out_vec4, loc=0)

    uv = m.load(m.t_vec2, v_uv)
    p0 = m.ubo_vec4(3)
    p1 = m.ubo_vec4(4)
    step_uv = m.shuffle(m.t_vec2, p1, p1, 0, 1)
    sigma = m.ext(m.t_f32, GLSL_FMAX, m.extract(p1, 2), m.f32(0.5))
    inv2s2 = m.fdiv(m.t_f32, m.f32(-0.5), m.fmul(m.t_f32, sigma, sigma))

    acc = m.sample(t0, uv)
    wsum = m.f32(1.0)
    for k in range(1, 5):
        fk = m.f32(float(k))
        w = m.ext(m.t_f32, GLSL_EXP, m.fmul(m.t_f32, m.f32(float(k * k)), inv2s2))
        off = m.vscale(m.t_vec2, step_uv, fk)
        sp = m.sample(t0, m.fadd(m.t_vec2, uv, off))
        sm = m.sample(t0, m.fsub(m.t_vec2, uv, off))
        acc = m.fadd(m.t_vec4, acc, m.vscale(m.t_vec4, m.fadd(m.t_vec4, sp, sm), w))
        wsum = m.fadd(m.t_f32, wsum, m.fmul(m.t_f32, m.f32(2.0), w))

    norm = m.vscale(m.t_vec4, acc, m.fdiv(m.t_f32, m.extract(p0, 3), wsum))
    m.store(o_col, norm)
    return m.finalize()


def build_frag_blend_spv() -> list:
    m = SpvModule(4)
    t0 = m.add_sampler(1)
    t1 = m.add_sampler(2)
    t2 = m.add_sampler(3)
    v_uv = m.add_input(m.p_in_vec2, 0)
    _v_px = m.add_input(m.p_in_vec2, 1)
    _v_col = m.add_input(m.p_in_vec4, 2)
    o_col = m.add_output(m.p_out_vec4, loc=0)

    uv = m.load(m.t_vec2, v_uv)
    p0 = m.ubo_vec4(3)
    src_raw = m.sample(t0, uv)
    dst = m.sample(t1, uv)
    msk = m.sample(t2, uv)

    mode = m.extract(p0, 0)
    opacity = m.extract(p0, 3)

    # Mode 0: mask composite src * (dst.a * opacity)
    mask_res = m.vscale(m.t_vec4, src_raw, m.fmul(m.t_f32, m.extract(dst, 3), opacity))

    # Optional tex2 mask (when params0.y > 1.5)
    s_op = m.vscale(m.t_vec4, src_raw, opacity)
    s = m.sel_vec4(m.gt(m.extract(p0, 1), m.f32(1.5)), m.vscale(m.t_vec4, s_op, m.extract(msk, 3)), s_op)

    sa = m.extract(s, 3)
    da = m.extract(dst, 3)
    s_rgb = m.shuffle(m.t_vec3, s, s, 0, 1, 2)
    d_rgb = m.shuffle(m.t_vec3, dst, dst, 0, 1, 2)
    sr = m.sel_vec3(m.gt(sa, m.f32(1e-4)), m.vscale(m.t_vec3, s_rgb, m.fdiv(m.t_f32, m.f32(1.0), m.ext(m.t_f32, GLSL_FMAX, sa, m.f32(1e-4)))), m.vec3_c(0.0, 0.0, 0.0))
    dr = m.sel_vec3(m.gt(da, m.f32(1e-4)), m.vscale(m.t_vec3, d_rgb, m.fdiv(m.t_f32, m.f32(1.0), m.ext(m.t_f32, GLSL_FMAX, da, m.f32(1e-4)))), m.vec3_c(0.0, 0.0, 0.0))

    br_mul = m.fmul(m.t_vec3, sr, dr)
    br_scr = m.fsub(m.t_vec3, m.fadd(m.t_vec3, sr, dr), br_mul)
    br_drk = m.ext(m.t_vec3, GLSL_FMIN, sr, dr)
    br_lgt = m.ext(m.t_vec3, GLSL_FMAX, sr, dr)
    # Select blend function by mode: 1=Multiply, 2=Screen, 3=Darken, 4+=Lighten/SrcOver
    br = m.sel_vec3(m.lt(mode, m.f32(1.5)), br_mul,
         m.sel_vec3(m.lt(mode, m.f32(2.5)), br_scr,
         m.sel_vec3(m.lt(mode, m.f32(3.5)), br_drk,
         m.sel_vec3(m.lt(mode, m.f32(4.5)), br_lgt, sr))))

    one_m_da = m.fsub(m.t_f32, m.f32(1.0), da)
    one_m_sa = m.fsub(m.t_f32, m.f32(1.0), sa)
    out_rgb = m.fadd(
        m.t_vec3,
        m.fadd(m.t_vec3, m.vscale(m.t_vec3, s_rgb, one_m_da), m.vscale(m.t_vec3, d_rgb, one_m_sa)),
        m.vscale(m.t_vec3, br, m.fmul(m.t_f32, sa, da)),
    )
    out_a = m.fsub(m.t_f32, m.fadd(m.t_f32, sa, da), m.fmul(m.t_f32, sa, da))
    blend_res = m.construct(m.t_vec4, m.extract(out_rgb, 0), m.extract(out_rgb, 1), m.extract(out_rgb, 2), out_a)

    m.store(o_col, m.sel_vec4(m.lt(mode, m.f32(0.5)), mask_res, blend_res))
    return m.finalize()


def build_frag_yuv_video_spv() -> list:
    m = SpvModule(4)
    t0 = m.add_sampler(1)  # Y
    t1 = m.add_sampler(2)  # U (YUV420P) or UV (NV12)
    t2 = m.add_sampler(3)  # V (YUV420P)
    v_uv = m.add_input(m.p_in_vec2, 0)
    v_px = m.add_input(m.p_in_vec2, 1)
    _v_col = m.add_input(m.p_in_vec4, 2)
    o_col = m.add_output(m.p_out_vec4, loc=0)

    uv = m.load(m.t_vec2, v_uv)
    px = m.load(m.t_vec2, v_px)
    rect = m.ubo_vec4(1)
    radii = m.ubo_vec4(2)
    p0 = m.ubo_vec4(3)

    yv = m.extract(m.sample(t0, uv), 0)
    uv_s = m.sample(t1, uv)
    v_s = m.sample(t2, uv)
    uval = m.fsub(m.t_f32, m.extract(uv_s, 0), m.f32(0.5))
    v_raw = m.sel_f32(m.ge(m.extract(p0, 0), m.f32(0.5)), m.extract(uv_s, 1), m.extract(v_s, 0))
    vval = m.fsub(m.t_f32, v_raw, m.f32(0.5))

    y = m.fmul(m.t_f32, m.fsub(m.t_f32, yv, m.f32(0.0627451)), m.f32(1.1643836))
    r = m.clamp01_f32(m.fadd(m.t_f32, y, m.fmul(m.t_f32, m.f32(1.5960268), vval)))
    g = m.clamp01_f32(m.fsub(m.t_f32, m.fsub(m.t_f32, y, m.fmul(m.t_f32, m.f32(0.3917623), uval)),
                             m.fmul(m.t_f32, m.f32(0.8129676), vval)))
    b = m.clamp01_f32(m.fadd(m.t_f32, y, m.fmul(m.t_f32, m.f32(2.0172321), uval)))

    a = m.fmul(m.t_f32, m.clip_cov(px, rect, radii), m.extract(p0, 3))
    m.store(o_col, m.construct(m.t_vec4, m.fmul(m.t_f32, r, a), m.fmul(m.t_f32, g, a), m.fmul(m.t_f32, b, a), a))
    return m.finalize()


def validate_spv(name: str, words: list):
    """Structural SPIR-V 1.0 validator (header, instruction stream walk, ID bounds, entry point)."""
    assert len(words) >= 5, f"{name}: too short"
    assert words[0] == 0x07230203, f"{name}: bad magic 0x{words[0]:08x}"
    assert words[1] == 0x00010000, f"{name}: bad version 0x{words[1]:08x}"
    bound = words[3]
    assert bound > 1 and words[4] == 0, f"{name}: invalid bound/schema"
    i = 5
    has_cap = False
    has_ep = False
    has_fn = False
    has_ret = False
    has_end = False
    while i < len(words):
        wc = words[i] >> 16
        op = words[i] & 0xFFFF
        assert wc >= 1 and i + wc <= len(words), f"{name}: bad word count {wc} at word {i}"
        if op == OP_CAPABILITY:
            has_cap = True
        elif op == OP_ENTRY_POINT:
            has_ep = True
            assert words[i + 2] < bound, f"{name}: entry point ID >= bound"
        elif op == OP_FUNCTION:
            has_fn = True
        elif op == OP_RETURN:
            has_ret = True
        elif op == OP_FUNCTION_END:
            has_end = True
        i += wc
    assert i == len(words), f"{name}: trailing words"
    assert has_cap and has_ep and has_fn and has_ret and has_end, f"{name}: missing required SPIR-V sections"


def compile_glsl_if_available(stage: str, glsl_src: str):
    glslc = shutil.which("glslc")
    glslang = shutil.which("glslangValidator")
    if not glslc and not glslang:
        return None
    ext = "vert" if stage == "vert" else "frag"
    with tempfile.TemporaryDirectory() as td:
        src_p = Path(td) / f"s.{ext}"
        spv_p = Path(td) / "s.spv"
        src_p.write_text(glsl_src, encoding="utf-8")
        cmd = [glslc, "--target-env=vulkan1.0", str(src_p), "-o", str(spv_p)] if glslc else \
              [glslang, "-V", "--target-env", "vulkan1.0", str(src_p), "-o", str(spv_p)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError(f"GLSL compile failed for {stage}: {r.stderr}")
        raw = spv_p.read_bytes()
        return list(struct.unpack(f"<{len(raw)//4}I", raw))


def fmt_array(name: str, words: list) -> str:
    lines = [f"static const uint32_t {name}[] = {{"]
    for i in range(0, len(words), 8):
        chunk = ", ".join(f"0x{x:08x}u" for x in words[i:i + 8])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)


def main():
    modules = [
        ("kAsterVkVertSpv",          "vert",      build_vert_spv),
        ("kAsterVkFragSolidSdfSpv",  "solid_sdf", build_frag_solid_sdf_spv),
        ("kAsterVkFragPathSpv",      "path",      build_frag_path_spv),
        ("kAsterVkFragTextureSpv",   "texture",   build_frag_texture_spv),
        ("kAsterVkFragBlurSpv",      "blur",      build_frag_blur_spv),
        ("kAsterVkFragBlendSpv",     "blend",     build_frag_blend_spv),
        ("kAsterVkFragYuvVideoSpv",  "yuv_video", build_frag_yuv_video_spv),
    ]
    out = [
        "/* Aster | A S T E R | Generated Vulkan SPIR-V 1.0 Shader Modules (7 Stages) | 2026-12-14",
        " * Complete SPIR-V 1.0 binaries for Vertex + 6 Fragment shaders (SOLID_SDF, PATH, TEXTURE, BLUR, BLEND, YUV_VIDEO).",
        " * Regenerate via gen_spirv.py (uses glslc/glslangValidator if installed, or built-in SPIR-V 1.0 assembler).",
        " * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */",
        "#ifndef ASTER_GPU_VULKAN_SHADERS_H",
        "#define ASTER_GPU_VULKAN_SHADERS_H",
        "#include <stdint.h>",
        "#include <stddef.h>",
        "",
    ]
    summary = []
    for cname, key, builder in modules:
        words = compile_glsl_if_available(key, GLSL_SOURCES[key])
        mode = "glslc" if words is not None else "py-spv1.0"
        if words is None:
            words = builder()
        validate_spv(cname, words)
        out.append(fmt_array(cname, words))
        out.append("")
        summary.append(f"{key}={len(words)*4}B({mode})")

    out.append("#endif /* ASTER_GPU_VULKAN_SHADERS_H */")
    out.append("")
    HEADER.write_text("\n".join(out), encoding="utf-8")
    print(f"Wrote {HEADER}: " + ", ".join(summary))


if __name__ == "__main__":
    main()
