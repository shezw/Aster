# 2D 硬件加速 C11 ABI（`acc2d.h`）

[English](../../../api/graphics/acc2d-abi.md) | 简体中文

头文件：`include/aster/acc2d.h` · ABI 版本：`ASTER_ACC2D_ABI_VERSION`（`1`）

`acc2d.h` 是 Aster 厂商无关的 C11 2D 硬件卸载契约，覆盖 **Cairo** 与 **ThorVG** 双后端（以及支持 `MEM_IMPORT_VADDR` 时的 Canvas 2D 实色矩形填充），可将矩形填充、拷贝、预乘 Alpha 混合、缩放/旋转、A8 遮罩填充、高斯模糊与显示翻页卸载到任意 2D 硬件引擎（RGA、G2D、GE、MI_GFX、PPA、DMA2D、NeoChrom、VGLite、D/AVE 2D 或轻量 GPU 2D Blitter）。

## 五条核心契约约束

1. **表面分配权倒置（`alloc_surface`）**：长生命周期热点表面（RenderTarget、解码 `AsterImage`、合成器 `layer_cache`）由驱动在合适的物理/DMA 池（CMA、`dma_heap`、DMA-BUF、MMA、SRAM/PSRAM）分配，仅向内核暴露不透明 `hw_handle` + CPU 可映射 `vaddr` + `stride_bytes` + `size_bytes`。**严禁驱动内部隐藏 `memcpy` 伪装加速**，不支持直接返回 `ASTER_UNSUPPORTED`。
2. **显式 CPU ↔ HW Cache 域状态机**：内核逐表面维护 `CLEAN` / `CPU_DIRTY` / `HW_DIRTY`，仅在硬件读前调 `sync_for_hw()`（Clean DCache）、CPU 读前调 `wait()` + `sync_for_cpu()`（Invalidate DCache）。
3. **预乘与直通 Alpha 强隔离**：Aster/Cairo 内部固定为预乘 ARGB8888（`0xAARRGGBB`）。仅支持直通 Alpha 的引擎必须置 `ASTER_2D_CAP_BLEND_PREMUL_SRCOVER = 0`，避免半透明边缘出现 $A^2$ 发黑。
4. **物理分离引擎显式建模**：缩放/旋转与混合物理分离的硬件通过 `CAP_SCALE_WITH_BLEND`、`CAP_ROTATE_WITH_BLEND`、`CAP_SCALE_WITH_MIRROR` 如实声明组合能力。
5. **运行时无缝回退**：所有操作回调均可选（`NULL` 即不支持），且任意边缘场景（非对齐矩形、超界尺寸、不支持的变换）返回 `ASTER_UNSUPPORTED` 时，Aster 当场同步 Cache 并回退 Cairo/ThorVG 补画。

## 三种执行与同步模式

| 模式 | 需实现的钩子 | 适用引擎 |
| --- | --- | --- |
| **1. 立即同步** | `begin_batch = NULL`、`submit_batch = NULL`、`wait = NULL` | 裸寄存器 DMA2D / 单次同步 ioctl 驱动；通过 `min_*_area_px` 过滤微小矩形。 |
| **2. 硬件队列 + Fence** | 实现 `wait`（`begin_batch`/`submit_batch` 可选） | 异步队列型 2D 引擎（`MI_GFX`、异步 RGA、G2D 批任务）。 |
| **3. Command-List 批提交** | `begin_batch` + `submit_batch` + `wait` 全实现 | 命令流/显示列表引擎（CMDQ、NeoChrom、D/AVE 2D、VGLite、GPU Blitter）。 |

## 关键能力表字段（`Aster2DCaps`）

- **内存能力**：`ASTER_2D_MEM_ALLOC_SURFACE`、`MEM_IMPORT_VADDR` *（仅限 IOMMU 零拷贝）*、`MEM_CACHE_COHERENT`、`MEM_EXTERNAL_TARGET`、`MEM_SYNC_RECT`。
- **扩展视觉特效（v1 尾部可选钩子）**：`ASTER_2D_CAP_BLEND_MODES_EXT`（`PLUS_LIGHTER` / `SCREEN` / `MULTIPLY` 混合模式）、`ASTER_2D_CAP_COLOR_MATRIX`（`color_matrix()` 4×5 RGBA 颜色矩阵）、`ASTER_2D_CAP_MASK_BLIT`（`mask_blit()` A8 遮罩调制拷贝，用于圆角毛玻璃）、`ASTER_2D_CAP_PERSPECTIVE`（`persp_blit()` 2.5D 透视四边形拷贝）；卸载统计见 `Aster2DStats.{hw_mask_blits,hw_color_matrices,hw_persp_blits}`。
- **硬件图像解码、光标契约与多矩形提交**：`ASTER_2D_CAP_DECODE_JPEG` / `ASTER_2D_CAP_DECODE_PNG`（`decode_image()` 零拷贝解码到驱动分配的 `Aster2DSurface`，不支持子格式时返回 `ASTER_UNSUPPORTED` 自动回退 CPU 解码）、`ASTER_2D_CAP_HW_CURSOR`（`set_cursor()` / `aster_graphics_set_cursor()` / `aster_view_set_cursor()` 适配硬件光标层，单平面显示则回退至刷屏前双脏区 save-under 软绘），以及多矩形脏区提交（`aster_graphics_present()` / `aster_view_present_acc2d()`）；统计见 `Aster2DStats.{hw_image_decodes,hw_batches,hw_waits}`。
- **对齐与尺寸约束**：`addr_align_bytes`、`stride_align_bytes`、`size_align_bytes`、`rect_{x,y,w,h}_align`、`min_{width,height}`、`max_{src,dst}_{width,height}`、`min/max_scale_q16`。
- **软硬调度阈值**：`min_fill_area_px`、`min_blit_area_px`、`min_blend_area_px`（避免极小矩形的 syscall/cache 开销倒挂 CPU NEON）。

## 挂载与诊断示例

```c
#include <aster/acc2d.h>

Aster2DAccelerator acc = {
    .abi_version = ASTER_ACC2D_ABI_VERSION,
    .struct_size = sizeof(Aster2DAccelerator),
    .context = driver_ctx,
    .query_caps = drv_query_caps,
    .alloc_surface = drv_alloc_surface,
    .free_surface = drv_free_surface,
    .sync_for_hw = drv_sync_for_hw,
    .sync_for_cpu = drv_sync_for_cpu,
    .blit = drv_blit,
    .present = drv_present,
};

aster_view_set_accelerator(view, &acc);
aster_view_set_target_surface(view, &display_surface);

/* CPU 读回像素或软件拷屏前同步： */
aster_view_sync_target_cpu(view);

/* 核对硬件卸载命中与软件回退统计： */
Aster2DStats st = aster_view_acc2d_stats(view);
```

运行时设置 `ASTER_ACC2D_PROF=1` 可输出逐帧 `[PROF:layer_comp]` / `[PROF:scroll_win]` / `[PROF:aster_cache]` 耗时日志。
