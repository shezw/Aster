# 文档、脚本、视图与输入 C11 API

[English](../../../api/embedded/document-script-view.md) | 简体中文

头文件：`include/aster/document.h`、`script.h`、`view.h`、`input.h` · CMake 目标：`aster_html`、`aster_script`、`aster_view`

## 标准启动装配顺序

1. `aster_create()` → 安装可选网络与设备 Provider → `aster_mount()`
2. `aster_document_create(aster, &doc)`
3. `aster_script_create(doc, &script_cfg, &script)`
4. `aster_view_create(doc, &view_cfg, &view)` *（可选挂接 `aster_view_set_accelerator()`）*
5. `aster_document_load(doc, NULL, &html_opts)` *（默认 `"index.html"`）* 或 `aster_document_load_async()`
6. 运行 pump + 增量绘制循环 → 退出：`aster_close()` → `aster_destroy()` *（自动级联销毁视图、脚本与文档）*

## 核心入口速查

### 文档与脚本（`document.h`、`script.h`）
- `aster_document_load(doc, "index.html", &opts)` — 流式加载挂载应用内的 HTML；若遇到异步外部脚本/CSS 暂停，返回 `ASTER_OK`，通过 `aster_pump()` 推进并用 `aster_document_loading()` 查询完成状态。
- `aster_document_set_navigation_handler` / `aster_document_set_navigation_host` — 拦截同窗口或新目标导航请求。
- `AsterScriptConfig`：`log` 回调、`stack_limit`（`0` = 256 KiB）、`execution_limit_ns`（`0` = 1 秒单轮时限保护）、`lookup_classic`（`.astbc` ROM 字节码钩子）、`local_storage`、`open_indexed_db`。
- `aster_script_hotpath_enable/reset/snapshot` — 采集 `AsterHotpathStats`（DOM 变更次数/耗时、事件派发、包装对象数量、QuickJS 堆统计）。

### 视图与增量绘制（`view.h`）
- `AsterViewConfig`：`backend`（`ASTER_CAIRO` / `ASTER_THORVG`）、`width`/`height`、`fonts`/`font_count`、`glyph_cache_bytes`、`compositor_cache_bytes`（`ASTER_VIEW_CACHE_AUTO` 或 `0` 关闭）、`device_pixel_ratio`、`font_cache_tier`、`transparent_background`（为 `true` 时根画布清为 `(0,0,0,0)`，用于透明叠加浮层）、`wait_dialog`。
- `aster_view_share_presentation(member, source)` — 将主视图的图形、文字与硬件加速域共享给辅助 `Aster` 实例（例如多标签页或浮层视图）；须在 `aster_view_create()` 前调用，且 `source` 生命周期必须覆盖所有共享成员。
- `aster_view_set_display(view, w, h, dpr)` — 原子更新逻辑视口尺寸与 HiDPI 像素倍率。
- `aster_view_render_changes(view, target, lost, &dirty_union)` — 在持久预乘 `0xAARRGGBB` 目标上仅重绘变化区域；表面重建后传 `lost = true`。
- `aster_view_present_regions(view, &rects)` — 获取最多 `ASTER_VIEW_MAX_PRESENT_REGIONS`（8 个）待提交局部矩形区域。
- `aster_view_presented(view)` — **宿主完成显示提交后必须调用**，用于清空已提交脏区。
- `aster_view_caret_rect(view, &rect)` — 获取焦点编辑框光标的视口 CSS 坐标，用于定位宿主 IME 候选框。
- `aster_view_compositor_stats(view)` — 查询合成层显存占用、命中/重绘与修复像素统计。

### 输入与标准 Linux evdev 输入源（`input.h`）
- `aster_input_post(aster, &ev)` / `aster_input_post_coalesced(aster, &ev)` — 投递鼠标/多指触摸、滚轮、按键、`TEXT_INPUT`、`COMPOSITION_START/UPDATE/END`、焦点、尺寸与可见性事件（队列上限 512 条；后者自动合并连续移动事件）。
- `aster_input_encode` / `aster_input_decode` — 可移植 `AIN1` 二进制录制与回放格式。
- `aster_input_source_open/fds/poll/rescan/close` — 内建 Linux `evdev` 鼠标与触摸设备自动发现源。

## 最小增量绘制循环示例

```c
AsterViewConfig vcfg;
aster_view_config_init(&vcfg);
vcfg.backend = ASTER_CAIRO;
vcfg.width = 800; vcfg.height = 480;
vcfg.fonts = board_fonts; vcfg.font_count = board_font_count;

AsterView *view = NULL;
aster_view_create(doc, &vcfg, &view);
aster_document_load(doc, NULL, &(AsterHTMLOptions){ .scripting = true });

/* 在所属线程主循环中 */
AsterPixelRect dirty = {0};
if (aster_view_render_changes(view, target, surface_lost, &dirty) == ASTER_OK &&
    dirty.width > 0 && dirty.height > 0) {
    const AsterPixelRect *regions = NULL;
    size_t count = aster_view_present_regions(view, &regions);
    host_blit_regions_to_display(target, regions, count);
    aster_view_presented(view);
}
```
