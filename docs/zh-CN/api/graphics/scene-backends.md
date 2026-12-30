# 统一保留场景与图形后端（`graphics.h`）

[English](../../../api/graphics/scene-backends.md) | 简体中文

头文件：`include/aster/graphics.h` · CMake 目标：`aster_graphics`

Aster 对外提供统一的 C11 2D 保留场景图，底层可选 **Roman**（`ASTER_ROMAN`）、**Cairo/Pixman**（`ASTER_CAIRO`）、**ThorVG**（`ASTER_THORVG`）或厂商无关 **GPU 后端**（`ASTER_GPU` — Metal / OpenGL ES 3.0 / OpenGL 3.3 / Vulkan 1.1+）。CPU 后端绘制到宿主提供的预乘 `0xAARRGGBB` 像素缓冲（`AsterDrawTarget`），而 `ASTER_GPU` 同时支持零回读原生表面直呈与 CPU 回读。

## Roman、GPU 与历史对照后端选型参考

| 维度 | `ASTER_ROMAN` *（默认软件后端）* | `ASTER_GPU`（Metal / GLES / GL / Vulkan） | `ASTER_CAIRO` / `ASTER_THORVG` *（可选对照）* |
| --- | --- | --- | --- |
| **优势** | 纯 C11、BSD-3-Clause、零外部依赖、实例完全隔离（无全局 vendor 锁）、128×64 分块合成、NEON/SSE2 行核加速与解析/覆盖率圆角阴影。 | 硬件加速解析圆角/阴影、双通道高斯模糊/`backdrop-filter`、CSS `mix-blend-mode`、2.5D 透视、`2048×1024` R8 字形图集、YUV/NV12 视频、零 Pixman Canvas 2D 与零回读上屏。 | 默认关闭（`OFF`），保留源码树适配仅用于历史像素与性能回归对照。 |
| **编译开关** | `-DASTER_BACKEND_ROMAN=ON` *（全 Profile 默认）* | `-DASTER_BACKEND_GPU=ON`（及 `ASTER_GPU_{METAL,GL,GLES,VULKAN}`） | `-DASTER_BACKEND_CAIRO=ON` / `-DASTER_BACKEND_THORVG=ON` |
| **运行时查询** | `aster_backend_compiled(ASTER_ROMAN)` | `aster_backend_compiled(ASTER_GPU)` + `aster_gpu_backend_compiled(kind)` | `aster_backend_compiled(ASTER_CAIRO)` / `aster_backend_compiled(ASTER_THORVG)` |
| **切换方式** | `AsterViewConfig` 默认自动选中，或在 `aster_graphics_create()` / `--backend roman` 指定。 | 在 `aster_graphics_create()` / `--backend gpu` 指定。 | 在 `aster_graphics_create()` / `--backend cairo\|thorvg` 指定。 |

GPU 专属接口详见 [厂商无关 GPU 后端 ABI（`gpu.h`）](gpu-backend.md)；如需运行 `Playground/Cairo/` 与 `Playground/ThorVG/` 历史对照基准，可显式开启 `-DASTER_BACKEND_CAIRO=ON -DASTER_BACKEND_THORVG=ON`。

## Roman 软件绘制（`ASTER_ROMAN`）

[Roman](https://github.com/shezw/roman) 是 Aster 默认的纯 C11 2D 软件渲染引擎，面向带行距预乘 ARGB32 画布提供圆角几何、路径光栅化、渐变/图案采样与分块合成。

| 任务 | 配置或接口 |
| --- | --- |
| 编译 | 全套 5 档 `ASTER_PROFILE` 默认均设 `ASTER_BACKEND_ROMAN=ON`；由 `runtime/dependencies.json` 自动拉取源码，也可通过 `-DASTER_ROMAN_ROOT=/path/to/roman` 指定含 `Roman.cmake` 的本地目录。 |
| 零遗留依赖 | 默认构建关闭 `ASTER_BACKEND_CAIRO` 与 `ASTER_BACKEND_THORVG`，不下载也不链接 Cairo、Pixman、ThorVG、FreeType 或 HarfBuzz。 |
| 查询与选择 | 用 `aster_backend_compiled(ASTER_ROMAN)` 或 `aster_build_info().features & ASTER_FEATURE_ROMAN` 查询；编入时 `aster_view_config_init()` 默认选中 `ASTER_ROMAN`，也可传给 `aster_graphics_create()` 或命令行 `--backend roman`。 |
| 内存与并发隔离 | 零全局互斥锁——多个独立 `Aster *` 实例可在不同线程并发渲染；普通隔离混合层使用 `128 × 64` 像素分块，透视与背景滤镜均在实例预算内申请受限快照。 |
| SIMD 与约束 | 内置小端 AArch64 NEON 与 x86 SSE2 行核及可移植标量 C11 回退；非等比描边或不支持的复杂嵌套裁剪返回 `ASTER_UNSUPPORTED`。 |

## 保留场景原语速查（`graphics.h`）

| 分组 | 核心函数 | 说明 |
| --- | --- | --- |
| **场景与目标** | `aster_graphics_create`、`aster_graphics_create_offscreen`、`aster_graphics_target`、`aster_graphics_render`、`aster_graphics_render_region`、`aster_graphics_render_over`、`aster_graphics_reset` | 离屏场景共享后端与预算；句柄不可跨场景使用（像素经 `AsterBitmap` 共享）。 |
| **路径与画刷** | `aster_path_create`、`aster_path_set`、`aster_path_round_rect`、`AsterBrush`（`SOLID`/`LINEAR`/`RADIAL` 支持焦圆与 spread）、`AsterStrokeDash` | 虚线表上限 4,096 项；色标与虚线在调用时深拷贝。 |
| **图像与阴影** | `aster_image_create/update`、`aster_image_from_bitmap`、`aster_image_load`（PNG/JPEG+EXIF）、`aster_image_round_rect_shadow` | 圆角阴影遮罩支持 `0..1024 px` 模糊半径与 spread。 |
| **场景树** | `aster_draw_group`、`aster_draw_path`、`aster_draw_image`、`aster_draw_append`、`aster_draw_transform`、`aster_draw_opacity`、`aster_draw_style` | 树深上限 256；仿射矩阵与 CSS 顺序一致（`x'=a*x+c*y+e; y'=b*x+d*y+f`）。 |
| **区域裁剪** | `aster_draw_clip`、`aster_clip_path`、`aster_clip_combine`（`UNION`/`INTERSECTION`）、`aster_clip_transform`、`aster_draw_clip_region` | 不可变裁剪 DAG，上限 65,536 节点 / 64 层。 |

## 显示密度（HiDPI / DPR）

- 通过 `AsterPlatform.device_pixel_ratio` 或 `AsterViewConfig.device_pixel_ratio` 设定初始像素倍率。
- 显示器切换或分辨率变化时调用 `aster_view_set_display(view, logical_w, logical_h, dpr)` 原子更新逻辑视口与缩放倍率（实际像素目标尺寸为 `round(logical * dpr)`）。

## 最小直接绘图场景示例

```c
AsterGraphics *gfx = NULL;
aster_graphics_create(aster, ASTER_ROMAN, &gfx);
aster_graphics_target(gfx, (AsterDrawTarget){ pixels, 800, 480, 800 });

AsterPath *card = NULL;
aster_path_create(gfx, &card);
aster_path_round_rect(card, 40.f, 40.f, 240.f, 120.f, 16.f);

AsterPathStyle style = {
    .fill = { .kind = ASTER_BRUSH_SOLID, .color = { 14, 165, 233, 255 } },
    .rule = ASTER_FILL_NONZERO,
};
AsterDrawNode *node = NULL;
aster_draw_path(gfx, card, &style, &node);
aster_draw_append(aster_graphics_root(gfx), node);

aster_graphics_render(gfx, (AsterColor){ 15, 23, 42, 255 });
aster_graphics_destroy(gfx);
```
