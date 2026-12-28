# 统一保留场景与图形后端（`graphics.h`）

[English](../../../api/graphics/scene-backends.md) | 简体中文

头文件：`include/aster/graphics.h` · CMake 目标：`aster_graphics`

Aster 对外提供统一的 C11 2D 保留场景图，底层可选 **Roman**（`ASTER_ROMAN`）、**Cairo/Pixman**（`ASTER_CAIRO`）、**ThorVG**（`ASTER_THORVG`）或厂商无关 **GPU 后端**（`ASTER_GPU` — Metal / OpenGL ES 3.0 / OpenGL 3.3 / Vulkan 1.1+）。CPU 后端绘制到宿主提供的预乘 `0xAARRGGBB` 像素缓冲（`AsterDrawTarget`），而 `ASTER_GPU` 同时支持零回读原生表面直呈与 CPU 回读。

## Cairo、ThorVG 与 GPU 选型参考

| 维度 | `ASTER_CAIRO`（Cairo + Pixman） | `ASTER_THORVG`（ThorVG CPU） | `ASTER_GPU`（Metal / GLES / GL / Vulkan） |
| --- | --- | --- | --- |
| **优势** | Pixman SIMD 像素合成成熟、裁剪/遮罩一致性高、矩形填充快，已接入 `acc2d.h` 卸载。 | 体积紧凑、跨帧保留矢量几何复用效率高，已接入 `acc2d.h` 卸载，MIT 许可证。 | 硬件加速解析圆角/阴影、双通道高斯模糊/`backdrop-filter`、CSS `mix-blend-mode`、2.5D 透视、`2048×1024` R8 字形图集、YUV/NV12 视频、零 Pixman Canvas 2D 与零回读上屏。 |
| **编译开关** | `-DASTER_BACKEND_CAIRO=ON` | `-DASTER_BACKEND_THORVG=ON` | `-DASTER_BACKEND_GPU=ON`（及 `ASTER_GPU_{METAL,GL,GLES,VULKAN}`） |
| **运行时查询** | `aster_backend_compiled(ASTER_CAIRO)` | `aster_backend_compiled(ASTER_THORVG)` | `aster_backend_compiled(ASTER_GPU)` + `aster_gpu_backend_compiled(kind)` |
| **切换方式** | 在 `aster_graphics_create()` / `aster_view_create()` 时选定（不支持单场景热切换）。 | 同左。 | 同左（桌面宿主传 `--backend gpu`）。 |

GPU 专属接口详见 [厂商无关 GPU 后端 ABI（`gpu.h`）](gpu-backend.md)；CPU 双后端可在 `Playground/Cairo/` 与 `Playground/ThorVG/` 同场景对比实测。

## Roman 软件绘制

[Roman](https://github.com/shezw/roman) 是可选的 CX 软件后端，适合带行距的预乘 ARGB32 画布、圆角裁剪与分块合成。默认关闭。

| 任务 | 配置或接口 |
| --- | --- |
| 编译 | 设 `ASTER_BACKEND_ROMAN=ON`，`ASTER_ROMAN_ROOT` 指向含 `Roman.cmake` 的源码根目录。指定宿主编译器 `ROMAN_CXC` 和包含 `cx_runtime.h` 的 `ROMAN_RUNTIME` 目录。 |
| 单后端 | 关闭 `ASTER_BACKEND_CAIRO`、`ASTER_BACKEND_THORVG`、`ASTER_BACKEND_GPU` 和 `ASTER_BUILD_PLAYGROUNDS`。该配置无需链接 Cairo 或 Pixman。混合构建可保留这些依赖。 |
| 查询与选择 | 用 `aster_backend_compiled(ASTER_ROMAN)` 或 `aster_build_info().features & ASTER_FEATURE_ROMAN` 查询。创建场景或视图时选择 `ASTER_ROMAN`，演示程序使用 `--backend roman`。 |
| 开销 | 普通隔离层使用 128 × 64 像素块。透视需要局部源图，背景滤镜需要取样快照。含背景滤镜的局部重绘可能另用整帧临时缓冲。 |
| 约束 | 小端 AArch64 可使用 NEON。部分嵌套裁剪和非等比描边会返回 `ASTER_UNSUPPORTED`，调用方应检查结果。 |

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
aster_graphics_create(aster, ASTER_CAIRO, &gfx);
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
