# 厂商无关 GPU 后端 ABI（`gpu.h`）

[English](../../../api/graphics/gpu-backend.md) | 简体中文

头文件：`include/aster/gpu.h` · ABI 版本：`ASTER_GPU_ABI_VERSION`（`1`）· CMake 开关：`ASTER_BACKEND_GPU`、`ASTER_GPU_{METAL,GL,GLES,VULKAN}`

`ASTER_GPU` 是统一 `AsterGraphics` 场景图下的厂商无关 GPU 2D 渲染、合成、字形、视频与 Canvas 2D 后端。**`include/aster/gpu.h` 保持纯 C11 边界，零 Metal / OpenGL / EGL / Vulkan 头文件泄漏**——标准平台实现位于 `src/graphics/platform/{metal,gl,vulkan}/`，宿主也可通过 `ASTER_GPU_CUSTOM` 注入自定义 `AsterGpuDevice` 虚表。

## 1. 支持的 GPU 平台后端（`AsterGpuBackendKind`）

| 类型 | 平台 / 图形 API | 编译开关 | 实现要点 |
| --- | --- | --- | --- |
| `ASTER_GPU_AUTO` | 自动探测 | `ASTER_BACKEND_GPU` | 按当前平台最优顺序自动探测已编入且可用的 GPU 后端。 |
| `ASTER_GPU_METAL` | Apple Metal（macOS / iOS） | `ASTER_GPU_METAL` | 三缓冲 2 MiB 顶点/Uniform 环形缓冲、进程级 `MTLDevice`/`MTLLibrary`/PSO 缓存、异步 `end_frame()`，SDL 宿主支持零回读 `CAMetalLayer` 直呈。 |
| `ASTER_GPU_GLES` | OpenGL ES 3.0 + EGL | `ASTER_GPU_GLES` | 面向嵌入式 Linux（DRM/GBM/Wayland、Mali/Adreno/Vivante/VideoCore）与 Android，动态符号加载（`dlopen`）。 |
| `ASTER_GPU_GL` | 桌面 OpenGL 3.3+ Core | `ASTER_GPU_GL` | GL 状态缓存、占位纹理绑定与共享 GLSL 管线（`gpu_gl_common.c`）。 |
| `ASTER_GPU_VULKAN` | Vulkan 1.1+ | `ASTER_GPU_VULKAN` | 动态加载 `libvulkan` + 内置完整 7 模块 SPIR-V 1.0 着色器（1 个顶点着色器 + 6 个独立片元着色器，由 `gen_spirv.py` 生成）。 |
| `ASTER_GPU_CUSTOM` | 宿主自定义 RHI | `ASTER_BACKEND_GPU` | 通过 `AsterGpuDevice` 虚表与 `aster_view_set_gpu_device()` 对接私有或专用 GPU。 |

运行期可用 `aster_gpu_backend_compiled(kind)` 查询编译状态，桌面宿主传入 `--backend gpu` 即可启用。

## 2. 统一着色器管线与 Wave 1 + 2 加速能力

四大原生 GPU 后端共享完全一致的 20 字节 `AsterGpuVertex` 布局与 16 字节 float4 对齐的 `AsterGpuUniforms` 常量块（跨 Metal MSL、GLSL ES 3.00、GLSL 330 Core 与 Vulkan SPIR-V 1.0 逐字节对齐）：

| 着色器阶段（`AsterGpuShaderKind`） | 加速能力 |
| --- | --- |
| `ASTER_GPU_SHADER_SOLID_SDF` | 解析式圆角矩形、边框、实色/线性/径向渐变（最多 `ASTER_GPU_MAX_STOPS = 8` 色标），以及基于 Evan Wallace `erf` 的解析式圆角 `box-shadow`（`ASTER_NODE_SHADOW`）。 |
| `ASTER_GPU_SHADER_PATH` | CPU 细分任意矢量路径（`src/graphics/gpu_tess.c`）+ 纯色/渐变填充。 |
| `ASTER_GPU_SHADER_TEXTURE` | 纹理四边形、域级 **`2048×1024` R8 GPU 字形图集**（`ASTER_NODE_GLYPHS`，支持多色逐顶点着色合批）、色彩矩阵滤镜与解析圆角裁剪。 |
| `ASTER_GPU_SHADER_BLUR` | 双通道可分离 1D 高斯模糊（水平/垂直），服务于步长缩放 `backdrop-filter` 与元素级 CSS `filter`。 |
| `ASTER_GPU_SHADER_BLEND` | 完整 CSS `mix-blend-mode`（`MULTIPLY`/`SCREEN`/`OVERLAY`/`DARKEN`/`LIGHTEN`）、通用复杂/嵌套/并交 `AsterClip` 遮罩，以及齐次 2.5D 透视投影。 |
| `ASTER_GPU_SHADER_YUV_VIDEO` | 原生 GPU 视频表面节点（`AsterGpuVideoSurface` / `ASTER_NODE_VIDEO`），支持 `YUV420P`/`NV12`/外部零拷贝纹理的 BT.601/BT.709 色彩空间转换与解析圆角。 |

- **零 Pixman 原生 GPU Canvas 2D 合成**：完整支持全部 13 种 Porter-Duff / 混合模式、遮罩、亚像素裁剪与不透明底图语义。
- **外部零拷贝纹理导入**：`AsterGpuExternalKind` 支持 `IOSurfaceRef`、Linux `DMA-BUF fd`、`EGLImageKHR`、`MTLTexture`、`GLuint` 与 `VkImage`。
- **v0.2.0 稳定性与绘制加固**：加固 Metal 命令编码器与资源生命周期，限制离屏/视口边缘合成范围与 `backdrop-filter` 负载，补齐遮罩层内 GPU `backdrop-filter` 加速，安全处理退化路径，提升高分屏渐变/平铺清晰度，并统一 CPU 与 GPU 后端的圆角矩形覆盖语义。

## 3. 零回读直接呈现与 GPU 视频表面示例

```c
#include <aster/gpu.h>

/* 1. 创建 GPU 后端 AsterView（或 AsterGraphics） */
AsterViewConfig vcfg;
aster_view_config_init(&vcfg);
vcfg.backend = ASTER_GPU;
vcfg.width = 800; vcfg.height = 480;
aster_view_create(doc, &vcfg, &view);

/* 2. 可选：绑定原生呈现表面（如 CAMetalLayer* 或 EGLSurface）实现零 CPU 回读 */
aster_view_set_gpu_surface(view, native_surface, 800, 480);

/* 渲染并由 GPU 直接上屏 */
AsterPixelRect dirty = {0};
if (aster_view_render_changes(view, target, false, &dirty) == ASTER_OK && dirty.width > 0) {
    aster_view_gpu_present(view);
    aster_view_presented(view);
}

/* 3. 可选：挂接零 CPU 转换 YUV420P / NV12 GPU 视频节点 */
AsterGpuVideoSurface *video = NULL;
aster_gpu_video_create(gfx, 1280, 720, ASTER_GPU_VIDEO_NV12, false, &video);
aster_gpu_video_update_nv12(video, y_ptr, y_stride, uv_ptr, uv_stride);
const float radii[4] = { 12.f, 12.f, 12.f, 12.f };
AsterDrawNode *vnode = NULL;
aster_draw_video(gfx, video, (AsterRect){ 0, 0, 640, 360 }, radii, &vnode);
```

## 4. CMake 配置与回归测试

- `-DASTER_BACKEND_GPU=ON|OFF`：总开关（桌面与嵌入式 Linux 默认 `ON`，`ESP_PLATFORM`、`MCU_OPTIMIZE` 或 `Generic` 目标自动 `OFF`；`EMBEDDED_UI`/`DESKTOP_FULL` Profile 开启，`MCU_MINIMAL`/`EMBEDDED_LITE` 关闭）。
- 按 API 细粒度开关：`-DASTER_GPU_METAL=ON|OFF`、`-DASTER_GPU_GL=ON|OFF`、`-DASTER_GPU_GLES=ON|OFF`、`-DASTER_GPU_VULKAN=ON|OFF`。
- 回归验证：`ctest -R aster_gpu_backend`（涵盖 Mock RHI 契约、实机 GPU 测试 A–M：SDF/渐变、纹理上传、双通道毛玻璃模糊与 `DEST_OUT` 圆角视频打洞、`mix-blend-mode`、2.5D 透视、复杂嵌套裁剪、解析阴影、元素滤镜、12 帧环形缓冲压测、R8 字形图集、YUV420P/NV12 视频表面、Canvas 2D 原生合成，以及 Vulkan 7 模块 SPIR-V 结构校验）。

## 相关文档

- [统一保留场景与图形后端（`graphics.h`）](scene-backends.md)
- [2D 硬件加速 ABI（`acc2d.h`）](acc2d-abi.md)
- [CMake 裁剪配置](../embedded/cmake-profiles.md)
