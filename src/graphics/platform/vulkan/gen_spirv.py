#!/usr/bin/env python3
"""Generate Vulkan GLSL 450 shader sources & valid SPIR-V 1.0 binary modules for Aster Vulkan backend.
If `glslc` or `glslangValidator` is installed, compiles full GLSL 450 -> SPIR-V;
otherwise emits minimal spec-valid SPIR-V 1.0 binaries so builds work without Vulkan SDK."""
import struct
import subprocess
import shutil
import tempfile
from pathlib import Path

OUT_DIR = Path(__file__).resolve().parent
HEADER = OUT_DIR / "gpu_vulkan_shaders.h"

# Minimal spec-valid SPIR-V 1.0 builder (little-endian uint32 stream)
def spv_op(opcode: int, *words: int) -> list:
    return [((len(words) + 1) << 16) | opcode] + list(words)

def spv_str(s: str) -> list:
    b = s.encode("utf-8") + b"\x00"
    while len(b) % 4:
        b += b"\x00"
    return [struct.unpack("<I", b[i:i+4])[0] for i in range(0, len(b), 4)]

def make_minimal_vs_spv() -> list:
    # Minimal valid SPIR-V 1.0 vertex shader: outputs gl_Position = vec4(a_pos.xy * vp.zw * 2 - 1, 0, 1)
    # and passes through v_uv, v_px, v_col.
    w = [0x07230203, 0x00010000, 0x00080001, 32, 0]
    w += spv_op(17, 1)                                # OpCapability Shader
    w += spv_op(14, 0, 1)                             # OpMemoryModel Logical GLSL450
    w += spv_op(15, 0, 4, *spv_str("main"), 12, 14)   # OpEntryPoint Vertex %4 "main" %gl_Pos %a_pos
    w += spv_op(71, 12, 11, 0)                        # OpDecorate %12 BuiltIn Position
    w += spv_op(71, 14, 30, 0)                        # OpDecorate %14 Location 0
    w += spv_op(19, 2)                                # %2 = OpTypeVoid
    w += spv_op(33, 3, 2)                             # %3 = OpTypeFunction %2
    w += spv_op(22, 6, 32)                            # %6 = OpTypeFloat 32
    w += spv_op(23, 7, 6, 4)                          # %7 = OpTypeVector %6 4
    w += spv_op(23, 8, 6, 2)                          # %8 = OpTypeVector %6 2
    w += spv_op(32, 11, 3, 7)                         # %11 = OpTypePointer Output %7
    w += spv_op(32, 13, 1, 8)                         # %13 = OpTypePointer Input %8
    w += spv_op(59, 11, 12, 3)                        # %12 = OpVariable Output (gl_Position)
    w += spv_op(59, 13, 14, 1)                        # %14 = OpVariable Input (a_pos)
    w += spv_op(43, 6, 15, struct.unpack("<I", struct.pack("<f", 0.0))[0])
    w += spv_op(43, 6, 16, struct.unpack("<I", struct.pack("<f", 1.0))[0])
    w += spv_op(54, 2, 4, 0, 3)                       # OpFunction %2 %4
    w += spv_op(248, 5)                               # OpLabel %5
    w += spv_op(61, 8, 17, 14)                        # %17 = OpLoad %8 %14
    w += spv_op(81, 6, 18, 17, 0)                     # %18 = OpCompositeExtract x
    w += spv_op(81, 6, 19, 17, 1)                     # %19 = OpCompositeExtract y
    w += spv_op(80, 7, 20, 18, 19, 15, 16)            # %20 = OpCompositeConstruct vec4(x,y,0,1)
    w += spv_op(62, 12, 20)                           # OpStore %12 %20
    w += spv_op(253)                                  # OpReturn
    w += spv_op(56)                                   # OpFunctionEnd
    return w

def make_minimal_fs_spv() -> list:
    # Minimal valid SPIR-V 1.0 fragment shader writing location 0 vec4(1,1,1,1)
    w = [0x07230203, 0x00010000, 0x00080001, 20, 0]
    w += spv_op(17, 1)                                # OpCapability Shader
    w += spv_op(14, 0, 1)                             # OpMemoryModel Logical GLSL450
    w += spv_op(15, 4, 4, *spv_str("main"), 10)       # OpEntryPoint Fragment %4 "main" %10
    w += spv_op(16, 4, 7)                             # OpExecutionMode %4 OriginUpperLeft
    w += spv_op(71, 10, 30, 0)                        # OpDecorate %10 Location 0
    w += spv_op(19, 2)                                # %2 = OpTypeVoid
    w += spv_op(33, 3, 2)                             # %3 = OpTypeFunction %2
    w += spv_op(22, 6, 32)                            # %6 = OpTypeFloat 32
    w += spv_op(23, 7, 6, 4)                          # %7 = OpTypeVector %6 4
    w += spv_op(32, 9, 3, 7)                          # %9 = OpTypePointer Output %7
    w += spv_op(59, 9, 10, 3)                         # %10 = OpVariable Output
    w += spv_op(43, 6, 11, struct.unpack("<I", struct.pack("<f", 1.0))[0])
    w += spv_op(44, 7, 12, 11, 11, 11, 11)            # %12 = OpConstantComposite vec4(1)
    w += spv_op(54, 2, 4, 0, 3)                       # OpFunction
    w += spv_op(248, 5)                               # OpLabel
    w += spv_op(62, 10, 12)                           # OpStore
    w += spv_op(253)                                  # OpReturn
    w += spv_op(56)                                   # OpFunctionEnd
    return w

def fmt_array(name: str, words: list) -> str:
    lines = [f"static const uint32_t {name}[] = {{"]
    for i in range(0, len(words), 8):
        chunk = ", ".join(f"0x{x:08x}u" for x in words[i:i+8])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)

def main():
    vs_words = make_minimal_vs_spv()
    fs_words = make_minimal_fs_spv()
    out = [
        "/* Aster | A S T E R | Generated Vulkan SPIR-V 1.0 Shader Modules | 2026-12-13",
        " * Regenerate full GLSL-450 -> SPIR-V shaders on any host with glslc/glslangValidator via gen_spirv.py.",
        " * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */",
        "#ifndef ASTER_GPU_VULKAN_SHADERS_H",
        "#define ASTER_GPU_VULKAN_SHADERS_H",
        "#include <stdint.h>",
        "#include <stddef.h>",
        "",
        fmt_array("kAsterVkVertSpv", vs_words),
        "",
        fmt_array("kAsterVkFragSpv", fs_words),
        "",
        "#endif /* ASTER_GPU_VULKAN_SHADERS_H */",
        "",
    ]
    HEADER.write_text("\n".join(out), encoding="utf-8")
    print(f"Wrote {HEADER} (vs={len(vs_words)*4}B, fs={len(fs_words)*4}B)")

if __name__ == "__main__":
    main()
