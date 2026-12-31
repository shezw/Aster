<!--
    Aster
    docs/zh-CN/api/web3d.md    2026-12-31
     ______     __  __     ______     ______     __     __
    /\  ___\   /\ \_\ \   /\  ___\   /\___  \   /\ \  _ \ \
    \ \___  \  \ \  __ \  \ \  __\   \/_/  /__  \ \ \/ ".\ \
     \/\_____\  \ \_\ \_\  \ \_____\   /\_____\  \ \__/".~\_\
      \/_____/   \/_/\/_/   \/_____/   \/_____/   \/_/   \/_/.com
    @link    : https://shezw.com
    @author  : shezw
    @email   : hello@shezw.com
-->

# Web 3D 完整接口与架构（xuper3d / WebGL 1&2 / WebGPU / CSS 3D）

[English](../../api/web3d.md) | 简体中文

Aster 通过纯 C11 原生硬件 3D 引擎 `xuper3d` 提供完整的 Web 3D 能力：覆盖 **WebGL 1.0**、**WebGL 2.0 + 25 项扩展**、**WebGPU 1.0（渲染与 GPGPU 计算）** 以及 **CSS Transforms Module Level 2（完整 CSS 3D 与 4×4 `DOMMatrix` 几何接口）**。所有脚本绑定均直接构建于 **XJS** 引擎之上，全部内存纳入实例 `aster_allocate` 预算管控，且编译期默认完全裁剪关闭（`ENABLE_3D=OFF`），无任何软件 3D 光栅化回退。

## 编译裁剪策略与运行时能力探测

所有 3D 相关编译开关在根 `CMakeLists.txt` 与 `runtime/profiles.cmake` 的全部 5 套预设（`CUSTOM`、`MCU_MINIMAL`、`EMBEDDED_LITE`、`EMBEDDED_UI`、`DESKTOP_FULL`）中**默认均为 `OFF`**。未显式开启时，`xuper3d` 与 `src/3d/`、`src/script/webgl_*.c`、`src/script/webgpu.c` 均不参与编译，`libaster.a` 保持零 3D 符号与零体积膨胀。

| CMake 选项 | 默认值 | 作用范围 |
| --- | --- | --- |
| `ENABLE_3D` | `OFF` | 一键总开关：为 `ON` 时默认开启 `WEBGL_ENABLE`、`WEBGPU_ENABLE`、`CSS3D_ENABLE` 并编译接入 `xuper3d` |
| `WEBGL_ENABLE` | `OFF` | 开启 `webgl` / `experimental-webgl` / `webgl2` 上下文、25 项扩展及 `toDataURL` / `toBlob` / `createImageBitmap` |
| `WEBGPU_ENABLE` | `OFF` | 开启 `navigator.gpu`、`canvas.getContext('webgpu')`、WGSL 渲染与计算管线 |
| `CSS3D_ENABLE` | `OFF` | 开启完整 CSS 3D 变换、`preserve-3d`、`backface-visibility`、3D 射线拾取与完整 4×4 `DOMMatrix` |
| `ASTER_XUPER3D_ROOT` | 自动探测 | 指定 `xuper3d` 源码目录（默认自动探测本地或按 `dependencies.json` 拉取） |

公开 C 头文件 `include/aster/web3d.h` 提供编译期与运行期硬件能力查询：

```c
#include "aster/web3d.h"

uint32_t caps = aster_3d_compiled_caps();
/* ASTER_3D_CAP_WEBGL1 | ASTER_3D_CAP_WEBGL2 | ASTER_3D_CAP_WEBGPU | ASTER_3D_CAP_CSS3D */

bool hw_ok = aster_3d_hardware_available(aster_instance);
```

无硬件 3D 设备或仅允许软件渲染器时：
- `aster_3d_hardware_available(instance)` 返回 `false`；
- `canvas.getContext('webgl' | 'experimental-webgl' | 'webgl2')` 返回 `null`；
- `await navigator.gpu.requestAdapter()` 解析为 `null`，绝不静默退化到 CPU 软件 3D 光栅。

## 原生 GPU 后端与页面零拷贝合成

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

- **Canvas 上下文类型互斥**：同一 `<canvas>` 元素在 `'2d'`、`'webgl'`/`'experimental-webgl'`、`'webgl2'` 与 `'webgpu'` 之间严格遵循 HTML 规范互斥语义：重复请求同一类型返回同一上下文实例；请求不同类型返回 `null` 且不破坏已有上下文。
- **双合成路径一致**：
  - `ASTER_GPU`：通过 `IOSurface`（macOS）或 `DMA-BUF`（Linux）直接导入 GPU 共享表面纹理进行硬件页面合成；
  - `ASTER_ROMAN`：自动处理 Y 轴翻转、预乘 Alpha 转换（`premultipliedAlpha` / `alpha: false`）与 CSS 盒布局/圆角/滤镜/3D 投影合成；
  - `preserveDrawingBuffer: false`（默认）在页面合成呈现后自动按规范清空绘图缓冲，`preserveDrawingBuffer: true` 跨帧保留内容。

## WebGL 1.0、WebGL 2.0 与扩展矩阵

- **WebGL 1.0（OpenGL ES 2.0 语义）**：完整缓冲区（含 `ARRAY_BUFFER` 与 `ELEMENT_ARRAY_BUFFER` 角色互斥及越界索引保护）、GLSL ES 1.00 着色器、纹理、帧缓冲、渲染缓冲、混合/深度/模板/裁剪状态机、属性与 Uniform 反射。
- **WebGL 2.0（OpenGL ES 3.0 语义）**：GLSL ES 3.00（`#version 300 es`）、VAO（含 `mat2`/`mat3`/`mat4` 多槽位顶点属性与实例化属性除数）、UBO（`std140` 布局绑定）、3D 纹理与 2D 纹理数组、不可变纹理存储（`texStorage2D`/`texStorage3D`）、采样器对象、MRT 多渲染目标（`drawBuffers`、`clearBufferfv`/`iv`/`uiv`/`fi`）、`blitFramebuffer`、浮点/半浮点/整数附件、Transform Feedback、遮挡与计时查询（`WebGLQuery`）、栅栏同步（`WebGLSync`）与 PBO 像素传输。
- **按硬件能力暴露的扩展（共 25+5 项）**：
  - WebGL 1 扩展：`ANGLE_instanced_arrays`、`OES_vertex_array_object`、`OES_element_index_uint`、`OES_texture_float`、`OES_texture_half_float`、`OES_texture_half_float_linear`、`OES_standard_derivatives`、`OES_fbo_render_mipmap`、`EXT_frag_depth`、`EXT_shader_texture_lod`、`WEBGL_color_buffer_float`、`EXT_blend_minmax`、`EXT_sRGB`、`EXT_disjoint_timer_query`、`WEBGL_depth_texture`、`WEBGL_draw_buffers`；
  - WebGL 1 & 2 通用扩展：`OES_texture_float_linear`、`EXT_color_buffer_float`、`EXT_color_buffer_half_float`、`EXT_float_blend`、`EXT_texture_filter_anisotropic`、`EXT_disjoint_timer_query_webgl2`、`WEBGL_lose_context`（含可取消的 `webglcontextlost` / `webglcontextrestored` `WebGLContextEvent`）、`WEBGL_debug_renderer_info`、`WEBGL_debug_shaders`；
  - 硬件压缩纹理扩展（按后端真实 `X3dDeviceCaps` 门控）：`WEBGL_compressed_texture_s3tc`、`WEBGL_compressed_texture_s3tc_srgb`、`EXT_texture_compression_bptc`、`WEBGL_compressed_texture_etc`、`WEBGL_compressed_texture_astc`。
- **DOM 媒体纹理源与画布导出**：
  - `texImage2D` / `texSubImage2D` / `texImage3D` / `texSubImage3D` 支持 `ArrayBufferView`、`DataView`、PBO 字节偏移、`ImageData`、已解码 `HTMLImageElement`（PNG/JPEG/WebP/SVG）、2D `<canvas>`、3D `<canvas>`（WebGL/WebGPU）、`HTMLVideoElement` 当前帧与 `ImageBitmap`；
  - `HTMLCanvasElement.prototype.toDataURL(type, quality)`、异步 `toBlob(cb, type, quality)` 以及全局 `createImageBitmap(source[, sx, sy, sw, sh][, options])` 对 2D、WebGL1、WebGL2 与 WebGPU 画布统一生效。

## WebGPU 1.0

- **入口与上下文**：`navigator.gpu`（`GPU`）、`requestAdapter()`、`adapter.requestDevice()`、`getPreferredCanvasFormat()`，以及 `canvas.getContext('webgpu')`（`configure` / `unconfigure` / `getCurrentTexture`）。
- **资源与管线**：`createBuffer`（含 `mappedAtCreation`、`mapAsync(GPUMapMode.READ | WRITE)`、`getMappedRange`、`unmap`）、`createTexture` / `createView`、`createSampler`、`createShaderModule`（WGSL 1.0 + `getCompilationInfo()`）、`createBindGroupLayout` / `createBindGroup`、`createRenderPipeline` / `createComputePipeline`。
- **命令编码与错误作用域**：`createCommandEncoder`、`beginRenderPass`、`beginComputePass`、`copyBufferToBuffer`、`copyBufferToTexture`、`copyTextureToBuffer`、`copyTextureToTexture`、`queue.submit`、`queue.writeBuffer`、`queue.writeTexture`、`queue.onSubmittedWorkDone()`，以及 `device.pushErrorScope` / `popErrorScope`。

## CSS Transforms Level 2（完整 CSS 3D）与 4×4 几何接口

- **CSS 3D 属性与函数**：`matrix3d(...)`、`translate3d(x, y, z)`、`translateZ(z)`、`scale3d(sx, sy, sz)`、`scaleZ(sz)`、`rotate3d(x, y, z, angle)`、`rotateX/Y/Z(angle)`、`perspective(d)`、`perspective`、`perspective-origin`、`transform-style: flat | preserve-3d`、`backface-visibility: visible | hidden`、四元数 SLERP 插值、深度排序与三维射线 `elementFromPoint` 命中测试。
- **完整 W3C Geometry Interfaces 1**：`DOMMatrixReadOnly` / `DOMMatrix`（完整 `m11..m44` 与 4×4 求逆）、`DOMPointReadOnly` / `DOMPoint`（4D `matrixTransform`）与 `DOMQuad`。

## 构建与示例

```sh
cmake -S . -B build-3d-on -DCMAKE_BUILD_TYPE=Release -DENABLE_3D=ON
cmake --build build-3d-on -j8
```

- `examples/threejs-showcase/`：原生 Three.js `r176`（ES Module）WebGL 2.0 PBR、阴影贴图、`InstancedMesh` 与自定义 `#version 300 es` 着色器。
- `examples/webgpu-compute/`：WebGPU WGSL `@compute` 粒子仿真、`mapAsync` 回读校验与 3D 渲染管线。
- `examples/css3d-showcase/`：`preserve-3d` + `backface-visibility: hidden` 六面交互立方体、环形旋转木马与三维射线命中校验。
