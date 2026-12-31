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

# Web 3D 完整接口与架构（xuper3d / WebGL 1&2 / WebGPU / CSS 3D）

Aster 通过纯 C11 原生硬件 3D 引擎 `xuper3d` 提供完整的 Web 3D 能力：覆盖 **WebGL 1.0**、**WebGL 2.0 + 25 项扩展**、**WebGPU 1.0（渲染与 GPGPU 计算）** 以及 **CSS Transforms Module Level 2（完整 CSS 3D 与 4×4 `DOMMatrix` 几何接口）**。所有脚本绑定均直接构建于 **XJS** 引擎之上，全部内存纳入实例 `aster_allocate` 预算管控，且编译期默认完全裁剪关闭（`ENABLE_3D=OFF`），无任何软件 3D 光栅化回退。

## 编译裁剪策略与运行时能力探测

所有 3D 相关编译开关在根 `CMakeLists.txt` 与 `runtime/profiles.cmake` 的全部 5 套预设（`MCU_MINIMAL`、`EMBEDDED_DISPLAY`、`EMBEDDED_FULL`、`EMBEDDED_LINUX`、`DESKTOP_FULL`）中**默认均为 `OFF`**。未显式开启时，`xuper3d` 与 `src/3d/`、`src/script/webgl_*.c`、`src/script/webgpu.c` 均不参与编译，`libaster.a` 保持零 3D 符号与零体积膨胀。

| CMake 选项 | 默认值 | 作用范围 |
| --- | --- | --- |
| `ENABLE_3D` | `OFF` | 一键总开关：为 `ON` 时默认开启 `WEBGL_ENABLE`、`WEBGPU_ENABLE`、`CSS3D_ENABLE` 并编译接入 `xuper3d` |
| `WEBGL_ENABLE` | `OFF` | 开启 `webgl` / `experimental-webgl` / `webgl2` 上下文、25 项扩展及 `toDataURL` / `toBlob` / `createImageBitmap` |
| `WEBGPU_ENABLE` | `OFF` | 开启 `navigator.gpu`、`canvas.getContext('webgpu')`、WGSL 渲染与计算管线 |
| `CSS3D_ENABLE` | `OFF` | 开启完整 CSS 3D 变换、`preserve-3d`、`backface-visibility`、3D 射线拾取与完整 4×4 `DOMMatrix` |
| `ASTER_XUPER3D_ROOT` | 自动探测 | 指定 `xuper3d` 源码目录（默认自动探测同级或工作区 `libs/xuper3d`） |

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
    XJS["XJS Runtime<br/>WebGL 1/2 + WebGPU + CSS 3D"] --> Canvas3D["AsterDomCanvas3D<br/>上下文互斥 & 脏帧同步"]
    Canvas3D --> Xuper3D["xuper3d (Pure C11)<br/>Shader Compiler + GLES3 Engine + RHI"]
    Xuper3D --> Metal["macOS / iOS: Metal + IOSurface"]
    Xuper3D --> Vulkan["Linux / Android: Vulkan 1.1+ + DMA-BUF"]
    Xuper3D --> GLES["Embedded Linux: EGL + GLES 3.0+ + DMA-BUF"]
    Xuper3D --> GLCore["Desktop: OpenGL 3.3/4.1 Core"]
    Metal --> Compositor["AsterView Compositor<br/>ASTER_GPU 零拷贝纹理导入 / ASTER_ROMAN 合成"]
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
  - `texImage2D` / `texSubImage2D` / `texImage3D` / `texSubImage3D` 支持 `ArrayBufferView`、`DataView`、PBO 字节偏移、`ImageData`、已解码 `HTMLImageElement`（PNG/JPEG/WebP/SVG）、2D `<canvas>`、3D `<canvas>`（WebGL/WebGPU）、`HTMLVideoElement` 当前帧与 `ImageBitmap`，完整遵守 `UNPACK_FLIP_Y_WEBGL`、`UNPACK_PREMULTIPLY_ALPHA_WEBGL`、`UNPACK_ALIGNMENT` 及 WebGL 2 像素解包子矩形参数；
  - `HTMLCanvasElement.prototype.toDataURL(type, quality)`（PNG 与 JPEG）、异步 `toBlob(cb, type, quality)` 以及全局 `createImageBitmap(source[, sx, sy, sw, sh][, options])` 对 2D、WebGL1、WebGL2 与 WebGPU 画布统一生效。

## WebGPU 1.0

- **入口与上下文**：`navigator.gpu`（`GPU`）、`requestAdapter()`、`adapter.requestDevice()`、`getPreferredCanvasFormat()`，以及 `canvas.getContext('webgpu')`（`configure` / `unconfigure` / `getCurrentTexture`）。
- **资源与管线**：`createBuffer`（含 `mappedAtCreation`、`mapAsync(GPUMapMode.READ | WRITE)`、`getMappedRange`、`unmap`）、`createTexture` / `createView`、`createSampler`、`createShaderModule`（WGSL 1.0 + `getCompilationInfo()`）、`createBindGroupLayout` / `createBindGroup` / `createPipelineLayout`、`createRenderPipeline` / `createRenderPipelineAsync`、`createComputePipeline` / `createComputePipelineAsync`。
- **命令编码与错误作用域**：`createCommandEncoder`、`beginRenderPass`、`beginComputePass`、`copyBufferToBuffer`、`copyBufferToTexture`、`copyTextureToBuffer`、`copyTextureToTexture`、`queue.submit`、`queue.writeBuffer`、`queue.writeTexture`、`queue.onSubmittedWorkDone()`，以及 `device.pushErrorScope` / `popErrorScope`（`'validation'` | `'out-of-memory'` | `'internal'`）。

## CSS Transforms Level 2（完整 CSS 3D）与 4×4 几何接口

- **CSS 3D 属性与函数**：
  - 变换函数：`matrix3d(...)`、`translate3d(x, y, z)`、`translateZ(z)`、`scale3d(sx, sy, sz)`、`scaleZ(sz)`、`rotate3d(x, y, z, angle)`、`rotateX(angle)`、`rotateY(angle)`、`rotateZ(angle)`、`perspective(d)`；
  - 容器与面剔除属性：`perspective`、`perspective-origin`、`transform-style: flat | preserve-3d`、`backface-visibility: visible | hidden`、`transform-origin`（含第 3 个 `<length>` Z 分量）；
  - 动画与过渡：遵循 CSS Transforms L2 4×4 矩阵分解（平移 + 缩放 + 偏切 + 四元数球面线性插值 SLERP + 透视向量）；
  - 合成与命中测试：对 `preserve-3d` 渲染上下文收集共面三维四边形、执行屏幕空间绕序背面剔除与画家/多边形深度排序，并在 `document.elementFromPoint` / 指针事件派发中执行精确的三维射线-平面求交测试。
- **完整 W3C Geometry Interfaces 1**：`DOMMatrixReadOnly` / `DOMMatrix`（完整 `m11..m44`、`is2D`、`isIdentity`、3D 变换累乘与高斯-约旦 4×4 求逆）、`DOMPointReadOnly` / `DOMPoint`（4D `matrixTransform`）与 `DOMQuad`。

## 构建、示例与验证门禁

### 开启完整 Web 3D 构建（100% XJS）

```sh
cmake -S . -B build-3d-on \
  -DCMAKE_BUILD_TYPE=Release \
  -DENABLE_3D=ON \
  -DASTER_JS_ENGINE=XJS \
  -DASTER_XJS_ROOT=../language-cx/projects/xjs

cmake --build build-3d-on -j8
```

### 示例应用

- `examples/threejs-showcase/`：原生未修改版 Three.js `r176`（ES Module），涵盖 WebGL 2.0 PBR 金属/粗糙度材质、1024×1024 PCF 阴影贴图、2D Canvas 程序纹理与法线贴图、`InstancedMesh` 12 柱环形阵列、半透明混合玻璃体及自定义 `#version 300 es` `RawShaderMaterial` 能量光环。
- `examples/webgpu-compute/`：WebGPU WGSL `@compute @workgroup_size(64)` 粒子物理仿真 + `mapAsync` 精确数值回读校验 + 3D 晶体与粒子渲染管线。
- `examples/css3d-showcase/`：`perspective: 800px` + `transform-style: preserve-3d` + `backface-visibility: hidden` 六面交互立方体、环形卡片旋转木马、4×4 `DOMMatrix` 行列式校验及三维射线 `elementFromPoint` 验证。

### 自动化验收门禁

```sh
# 1. CSS 3D 变换、253 项 WPT DOMMatrix 子用例、preserve-3d 深度排序与 3D 命中测试
./build-3d-on/runtime/aster_css3d_transform_test

# 2. 92 项 HTML + XJS WebGL 1/2、扩展、DOM 媒体纹理、WebGPU 计算/渲染与零泄漏一致性套件
./build-3d-on/runtime/aster_web3d_conformance_test

# 3. Meditation 无头双后端（roman + gpu）三大 Showcase 渲染与像素门禁
python3 tests/web3d_showcase_gate.py \
  --aster-view-demo ./build-3d-on/runtime/aster_view_demo \
  --output-dir ./build-3d-on/showcase-out

# 4. ENABLE_3D=OFF / MCU_MINIMAL 零符号裁剪门禁 + Linux 容器 EGL/GLES3 & GL Core 跨后端一致性门禁
python3 tests/web3d_pruning_and_linux_gate.py --off-build-dir ./build-xjs

# 5. 无窗口文档宿主零图形符号审计
python3 tests/audit_document.py

# 6. tests/webgl 主流 WebGL 验证子组（CTest webgl 标签：6 套主流工程 × roman/gpu 双后端）
ctest --test-dir build-3d-on -L webgl --output-on-failure -j4
python3 tests/webgl/run_webgl_suite.py \
  --aster-view-demo ./build-3d-on/runtime/aster_view_demo \
  --backend both \
  --output-dir ./build-3d-on/webgl-suite-out
```

### `tests/webgl/` 主流验证项目子组

详见 `tests/webgl/README.md`，子组覆盖 6 类主流生产级 WebGL 1.0 / 2.0 工程负载：
1. `01-khronos-webgl2-conformance/`：对标 Khronos WebGL 1.0.4 / 2.0.1 Conformance 的 10 大分类、95 项一致性断言与十宫格诊断视图。
2. `02-threejs-physical-skinning/`：原生未修改 Three.js `r176` `MeshPhysicalMaterial`（Clearcoat / Sheen / 法线贴图 / PMREM 环境反射）、`SkinnedMesh` 四骨骼蒙皮、`MorphTarget` 变形、PCF 软阴影与离屏 `WebGLRenderTarget` 后处理。
3. `03-gltf2-pbr-ibl/`：标准 glTF 2.0 JSON + 二进制 Buffer/Accessor 加载器、GPU 预积分 Hammersley Split-Sum BRDF LUT、6 级 Mipmap 立方体贴图 `textureLod` IBL，以及 `OPAQUE` / `MASK` / `BLEND` 三种材质模式。
4. `04-shadertoy-sdf-raymarch/`：Shadertoy 风格 `#version 300 es` CSG SDF 光线步进、24 步软阴影、5 采样 AO、双次菲涅尔反射、`dFdx`/`dFdy` 导数抗锯齿及 2D + `32×32×32` 3D 体积噪声采样。
5. `05-deferred-mrt-ssao-bloom/`：`EXT_color_buffer_float` 4 附件 `RGBA16F` G-Buffer MRT + 硬件深度纹理、16 采样 `std140` UBO SSAO 与双边滤波、16 动态点光源延迟着色、半分辨率高斯 HDR Bloom 与 ACES 色调映射。
6. `06-gpu-picking-instanced-viz/`：对标 Deck.gl / Cesium 的 `8,192`（`128×64`）六棱柱单次硬件实例化、整型顶点属性 `vertexAttribIPointer`、`std140` UBO 科学色带、2D `<canvas>` HUD 纹理，以及离屏 24 位 RGBA 对象 ID 帧缓冲 GPU 精确拾取。
