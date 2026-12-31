<!--
    Aster
    docs/api/web3d.md    2026-12-31
     ______     __  __     ______     ______     __     __
    /\  ___\   /\ \_\ \   /\  ___\   /\___  \   /\ \  _ \ \
    \ \___  \  \ \  __ \  \ \  __\   \/_/  /__  \ \ \/ ".\ \
     \/\_____\  \ \_\ \_\  \ \_____\   /\_____\  \ \__/".~\_\
      \/_____/   \/_/\/_/   \/_____/   \/_____/   \/_/   \/_/.com
    @link    : https://shezw.com
    @author  : shezw
    @email   : hello@shezw.com
-->

# Web 3D API & Architecture (`xuper3d` / WebGL 1&2 / WebGPU / CSS 3D)

English | [简体中文](../zh-CN/api/web3d.md)

Aster provides hardware-accelerated Web 3D through the pure-C11 `xuper3d` engine: **WebGL 1.0**, **WebGL 2.0 + 25 extensions**, **WebGPU 1.0 (rendering & GPGPU compute)**, and **CSS Transforms Module Level 2 (full CSS 3D & 4×4 `DOMMatrix` geometry interfaces)**. All JavaScript bindings run directly on **XJS**, every allocation routes through the per-instance `aster_allocate` budget, and the entire 3D subsystem is compile-pruned by default (`ENABLE_3D=OFF`) with no CPU software 3D rasterization fallback.

## Compile-Time Pruning & Runtime Capability Probing

All 3D CMake switches default to **`OFF`** across `CMakeLists.txt` and all 5 `runtime/profiles.cmake` presets (`CUSTOM`, `MCU_MINIMAL`, `EMBEDDED_LITE`, `EMBEDDED_UI`, `DESKTOP_FULL`). When `OFF`, `xuper3d`, `src/3d/`, `src/script/webgl_*.c`, and `src/script/webgpu.c` are excluded from compilation with zero 3D symbols or binary size overhead.

| CMake Option | Default | Scope |
| --- | --- | --- |
| `ENABLE_3D` | `OFF` | Umbrella toggle enabling `WEBGL_ENABLE`, `WEBGPU_ENABLE`, `CSS3D_ENABLE`, and `xuper3d` |
| `WEBGL_ENABLE` | `OFF` | Enables `webgl` / `experimental-webgl` / `webgl2` contexts, 25 extensions, and `toDataURL` / `toBlob` / `createImageBitmap` |
| `WEBGPU_ENABLE` | `OFF` | Enables `navigator.gpu`, `canvas.getContext('webgpu')`, and WGSL render/compute pipelines |
| `CSS3D_ENABLE` | `OFF` | Enables full CSS 3D transforms, `preserve-3d`, `backface-visibility`, 3D ray picking, and 4×4 `DOMMatrix` |
| `ASTER_XUPER3D_ROOT` | Auto-discovered | Optional local override path to `xuper3d` (auto-discovered or fetched via `dependencies.json`) |

The public C header `include/aster/web3d.h` exposes compile-time and runtime capability queries:

```c
#include "aster/web3d.h"

uint32_t caps = aster_3d_compiled_caps();
/* ASTER_3D_CAP_WEBGL1 | ASTER_3D_CAP_WEBGL2 | ASTER_3D_CAP_WEBGPU | ASTER_3D_CAP_CSS3D */

bool hw_ok = aster_3d_hardware_available(aster_instance);
```

When no hardware 3D device is present:
- `aster_3d_hardware_available(instance)` returns `false`;
- `canvas.getContext('webgl' | 'experimental-webgl' | 'webgl2')` returns `null`;
- `await navigator.gpu.requestAdapter()` resolves to `null` rather than silently falling back to CPU software 3D rasterization.

## Native GPU Backends & Zero-Copy Page Compositing

```mermaid
flowchart LR
    XJS["XJS Runtime / WebGL 1&2 + WebGPU + CSS 3D"] --> Canvas3D["AsterDomCanvas3D"]
    Canvas3D --> Xuper3D["xuper3d (Pure C11)"]
    Xuper3D --> Metal["macOS / iOS: Metal + IOSurface"]
    Xuper3D --> Vulkan["Linux / Android: Vulkan 1.1+ + DMA-BUF"]
    Xuper3D --> GLES["Embedded Linux: EGL + GLES 3.0+ + DMA-BUF"]
    Xuper3D --> GLCore["Desktop: OpenGL 3.3/4.1 Core"]
    Metal --> Compositor["AsterView Compositor (ASTER_GPU / ASTER_ROMAN)"]
    Vulkan --> Compositor
    GLES --> Compositor
    GLCore --> Compositor
```

- **Canvas Context Mutual Exclusion**: On a single `<canvas>`, `'2d'`, `'webgl'`/`'experimental-webgl'`, `'webgl2'`, and `'webgpu'` follow HTML specification mutual-exclusion rules: repeated requests for the active context type return the same instance, while requests for another type return `null` without disturbing the active context.
- **Unified Compositing**:
  - `ASTER_GPU`: Imports shared GPU textures directly via `IOSurface` (macOS) or `DMA-BUF` (Linux) for zero-copy hardware page compositing;
  - `ASTER_ROMAN`: Handles Y-flip, premultiplied-alpha conversion (`premultipliedAlpha` / `alpha: false`), and CSS box/clip/filter/3D projection compositing;
  - `preserveDrawingBuffer: false` (default) clears the drawing buffer after presentation per specification, while `preserveDrawingBuffer: true` retains contents across frames.

## WebGL 1.0, WebGL 2.0 & Extension Matrix

- **WebGL 1.0 (OpenGL ES 2.0 semantics)**: Buffers (with `ARRAY_BUFFER` vs `ELEMENT_ARRAY_BUFFER` target enforcement and index bounds checking), GLSL ES 1.00 shaders, textures, framebuffers, renderbuffers, blend/depth/stencil/scissor state, and attribute/uniform reflection.
- **WebGL 2.0 (OpenGL ES 3.0 semantics)**: GLSL ES 3.00 (`#version 300 es`), VAOs (including multi-slot `mat2`/`mat3`/`mat4` attributes and instancing divisors), UBOs (`std140`), 3D textures and 2D texture arrays, immutable texture storage (`texStorage2D`/`texStorage3D`), sampler objects, MRT (`drawBuffers`, `clearBufferfv`/`iv`/`uiv`/`fi`), `blitFramebuffer`, float/half-float/integer attachments, Transform Feedback, occlusion & timer queries (`WebGLQuery`), sync fences (`WebGLSync`), and PBO pixel transfers.
- **Capability-Gated Extensions (25 + 5 compressed formats)**:
  - WebGL 1: `ANGLE_instanced_arrays`, `OES_vertex_array_object`, `OES_element_index_uint`, `OES_texture_float`, `OES_texture_half_float`, `OES_texture_half_float_linear`, `OES_standard_derivatives`, `OES_fbo_render_mipmap`, `EXT_frag_depth`, `EXT_shader_texture_lod`, `WEBGL_color_buffer_float`, `EXT_blend_minmax`, `EXT_sRGB`, `EXT_disjoint_timer_query`, `WEBGL_depth_texture`, `WEBGL_draw_buffers`;
  - WebGL 1 & 2: `OES_texture_float_linear`, `EXT_color_buffer_float`, `EXT_color_buffer_half_float`, `EXT_float_blend`, `EXT_texture_filter_anisotropic`, `EXT_disjoint_timer_query_webgl2`, `WEBGL_lose_context`, `WEBGL_debug_renderer_info`, `WEBGL_debug_shaders`;
  - Compressed textures (gated by `X3dDeviceCaps`): `WEBGL_compressed_texture_s3tc`, `WEBGL_compressed_texture_s3tc_srgb`, `EXT_texture_compression_bptc`, `WEBGL_compressed_texture_etc`, `WEBGL_compressed_texture_astc`.
- **DOM Media Texture Sources & Canvas Export**:
  - `texImage2D` / `texSubImage2D` / `texImage3D` / `texSubImage3D` accept `ArrayBufferView`, `DataView`, PBO byte offsets, `ImageData`, decoded `HTMLImageElement` (PNG/JPEG/WebP/SVG), 2D `<canvas>`, 3D `<canvas>` (WebGL/WebGPU), `HTMLVideoElement` frames, and `ImageBitmap`;
  - `HTMLCanvasElement.prototype.toDataURL(type, quality)`, `toBlob(cb, type, quality)`, and `createImageBitmap(source[, sx, sy, sw, sh][, options])` work uniformly across 2D, WebGL1, WebGL2, and WebGPU canvases.

## WebGPU 1.0

- **Entry & Context**: `navigator.gpu` (`GPU`), `requestAdapter()`, `adapter.requestDevice()`, `getPreferredCanvasFormat()`, and `canvas.getContext('webgpu')` (`configure` / `unconfigure` / `getCurrentTexture`).
- **Resources & Pipelines**: `createBuffer` (`mappedAtCreation`, `mapAsync(GPUMapMode.READ | WRITE)`, `getMappedRange`, `unmap`), `createTexture` / `createView`, `createSampler`, `createShaderModule` (WGSL 1.0 + `getCompilationInfo()`), `createBindGroupLayout` / `createBindGroup`, `createRenderPipeline` / `createComputePipeline`.
- **Command Encoding & Error Scopes**: `createCommandEncoder`, `beginRenderPass`, `beginComputePass`, `copyBufferToBuffer`, `copyBufferToTexture`, `copyTextureToBuffer`, `copyTextureToTexture`, `queue.submit`, `queue.writeBuffer`, `queue.writeTexture`, `queue.onSubmittedWorkDone()`, and `device.pushErrorScope` / `popErrorScope`.

## CSS Transforms Level 2 (Full CSS 3D) & 4×4 Geometry Interfaces

- **CSS 3D Properties & Functions**: `matrix3d(...)`, `translate3d(x, y, z)`, `translateZ(z)`, `scale3d(sx, sy, sz)`, `scaleZ(sz)`, `rotate3d(x, y, z, angle)`, `rotateX/Y/Z(angle)`, `perspective(d)`, `perspective`, `perspective-origin`, `transform-style: flat | preserve-3d`, `backface-visibility: visible | hidden`, quaternion SLERP interpolation, `preserve-3d` polygon depth sorting, and 3D ray-plane intersection in `document.elementFromPoint` / pointer hit testing.
- **W3C Geometry Interfaces 1**: `DOMMatrixReadOnly` / `DOMMatrix` (full `m11..m44` and Gauss-Jordan 4×4 inversion), `DOMPointReadOnly` / `DOMPoint` (4D `matrixTransform`), and `DOMQuad`.

## Building & Examples

```sh
cmake -S . -B build-3d-on -DCMAKE_BUILD_TYPE=Release -DENABLE_3D=ON
cmake --build build-3d-on -j8
```

- `examples/threejs-showcase/`: Unmodified Three.js `r176` (ES Module) with WebGL 2.0 PBR materials, PCF shadow maps, `InstancedMesh`, and `#version 300 es` custom shaders.
- `examples/webgpu-compute/`: WebGPU WGSL `@compute` particle simulation with `mapAsync` readback verification and 3D rendering.
- `examples/css3d-showcase/`: Interactive `preserve-3d` + `backface-visibility: hidden` cube, 3D card carousel, and 3D ray hit-testing verification.
