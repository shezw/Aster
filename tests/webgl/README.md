<!--
    Aster
    tests/webgl/README.md    2026-12-31
     ______     __  __     ______     ______     __     __
    /\  ___\   /\ \_\ \   /\  ___\   /\___  \   /\ \  _ \ \
    \ \___  \  \ \  __ \  \ \  __\   \/_/  /__  \ \ \/ ".\ \
     \/\_____\  \ \_\ \_\  \ \_____\   /\_____\  \ \__/".~\_\
      \/_____/   \/_/\/_/   \/_____/   \/_____/   \/_/   \/_/.com
    @link    : https://shezw.com
    @author  : shezw
    @email   : hello@shezw.com
-->

# Aster `tests/webgl` 主流 WebGL 验证子组

`tests/webgl/` 是 Aster 面向真实主流 3D Web 引擎与图形工作负载建立的 WebGL 1.0 / WebGL 2.0 专项验证子组，全部直接运行在 **Aster + XJS + `xuper3d`** 原生硬件后端之上，并接入 CTest `webgl` 标签组。

## 验证项目矩阵

| 目录 | 主流对标场景 | 核心验证能力 |
| --- | --- | --- |
| `01-khronos-webgl2-conformance/` | Khronos WebGL 1.0.4 / 2.0.1 Conformance | 10 大分类一致性矩阵：上下文属性与互斥、VAO/实例化/越界保护、GLSL ES 3.00 预处理器与内置函数、2D/3D/2DArray/CubeMap/sRGB/浮点纹理、PBO 与像素存储、FBO/MRT/4×MSAA、Transform Feedback/遮挡查询/Fence Sync、硬件阴影比较与模板裁剪、DOM 媒体纹理与 `toDataURL`、扩展对象身份与上下文丢失恢复 |
| `02-threejs-physical-skinning/` | Three.js `r176` 生产级进阶管线 | 原生未修改 Three.js `r176` `MeshPhysicalMaterial`（清漆 Clearcoat / 光泽 Sheen / 法线贴图 / 环境反射）、`SkinnedMesh` 四骨骼蒙皮变形、`MorphTarget` 顶点混合、`InstancedMesh`、PCF 阴影与离屏 `WebGLRenderTarget` 后处理合成 |
| `03-gltf2-pbr-ibl/` | Khronos glTF 2.0 Sample Viewer | 标准 glTF 2.0 JSON + 二进制 Buffer/Accessor 解析器、GPU 预积分 Split-Sum BRDF LUT、多级 Mipmap 环境立方体贴图 `textureLod` IBL、金属/粗糙度 PBR、`alphaMode: MASK`（`discard`）与 `BLEND` 透明混合及自发光通道 |
| `04-shadertoy-sdf-raymarch/` | Shadertoy 复杂片元编译器基准 | `#version 300 es` CSG 有向距离场光线步进、24 步软阴影半影、5 采样环境光遮蔽、双次菲涅尔反射、`dFdx`/`dFdy` 解析抗锯齿棋盘格及 2D + 3D 体积噪声纹理联合采样 |
| `05-deferred-mrt-ssao-bloom/` | 现代 WebGL 2.0 延迟渲染与屏幕空间后处理 | `EXT_color_buffer_float` 多附件 `RGBA16F` G-Buffer MRT + 硬件深度纹理、16 采样半球核 `std140` UBO SSAO 与双边滤波、16 动态点光源延迟着色、分离高斯泛光（Bloom）与 ACES Filmic 色调映射 |
| `06-gpu-picking-instanced-viz/` | Deck.gl / Mapbox / Cesium 大规模三维数据可视化 | `8,192`（`128×64`）六棱柱单次硬件实例化渲染、`std140` UBO 相机与科学色带、2D `<canvas>` 动态图例叠加，以及离屏 24 位 RGBA 对象 ID 帧缓冲 GPU 精确拾取（`gl.readPixels` 逐实例反向校验） |

## 运行方式

### 1. 通过 CTest 运行 `webgl` 子组

```sh
ctest --test-dir build-3d-on -L webgl --output-on-failure -j6
```

### 2. 通过套件运行器批量验证并导出双后端（`roman` + `gpu`）截图报告

```sh
python3 tests/webgl/run_webgl_suite.py \
  --aster-view-demo ./build-3d-on/runtime/aster_view_demo \
  --backend both \
  --output-dir ./build-3d-on/webgl-suite-out
```

### 3. 交互式窗口预览单个项目

```sh
./build-3d-on/runtime/aster_view_demo --app tests/webgl/05-deferred-mrt-ssao-bloom --backend gpu
```
