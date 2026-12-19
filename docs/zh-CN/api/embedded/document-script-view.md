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
- `AsterScriptConfig`：`log` 回调、`stack_limit`（`0` = 256 KiB；桌面预算档在实测原生线程栈余量充足时自动扩至最高 8 MiB 并按安全余量钳位）、`execution_limit_ns`（`0` = 1 秒单轮时限保护）、`lookup_classic`（`.astbc` ROM 字节码钩子）、`local_storage`、`open_indexed_db`。桌面预算档同时按比例提升 QuickJS 初始 GC 阈值（不限预算最高 16 MiB）并启用惰性预解析（`CONFIG_LAZY_COMPILE`），8/16 MiB 嵌入式档位行为保持不变。
- `aster_script_limits(script)` — 查询生效的 `AsterScriptLimits`（`stack_limit`、`gc_threshold`、`native_stack_available`、`stack_clamped`）。
- `aster_script_hotpath_enable/reset/snapshot` — 采集 `AsterHotpathStats`（DOM 变更次数/耗时、事件派发、包装对象数量、QuickJS 堆统计）。
- **无障碍语义树（`accessibility.h`）**：基于实时 DOM/CSS/布局状态导出有界语义树快照（`aster_a11y_*`），供宿主辅助功能桥接与自动化核验使用。

### 视图、字体流、宿主 IME、空间焦点与增量绘制（`view.h`、`text.h`）
- `AsterViewConfig`：`backend`（`ASTER_CAIRO` / `ASTER_THORVG`）、`width`/`height`、`fonts`/`font_count`、`register_host_fonts`/`host_fonts_context`（可选 OS/ROM 字体流注册回调，按 `config->fonts` 之后、内嵌 8.9 KiB Noto Sans ASCII 回退字体之前调用）、`glyph_cache_bytes`、`compositor_cache_bytes`（`ASTER_VIEW_CACHE_AUTO` 或 `0` 关闭）、`device_pixel_ratio`、`font_cache_tier`、`transparent_background`、`ime_changed`/`ime_context`、`navigation_mode`（`ASTER_NAV_DEFAULT` / `ASTER_NAV_SPATIAL`）、`wait_dialog`。
- **OS 无关外部字体流（`text.h`、`view.h`）**：通过 `aster_view_add_font_stream()`（或 `aster_text_add_font_stream()`）接入 `AsterFontStream`（`read`、`close`、`size`、`face_index`），让系统字体、Flash/ROM XIP 或 mmap 字体经共享 LRU 缓存按页读取而不占用实例堆预算；`aster_text_add_builtin_font()` 注册内嵌 8.9 KiB Noto Sans Regular ASCII 回退字体。
- `aster_view_share_presentation(member, source)` — 将主视图的图形、文字与硬件加速域共享给辅助 `Aster` 实例（例如多标签页或浮层视图）；须在 `aster_view_create()` 前调用，且 `source` 生命周期必须覆盖所有共享成员。
- `aster_view_set_display(view, w, h, dpr)` — 原子更新逻辑视口尺寸与 HiDPI 像素倍率。
- `aster_view_render_blocked(view)` — 存在未就绪的渲染阻塞样式表时返回 `true`，供宿主抑制首屏 FOUC 闪烁。
- `aster_view_render_changes(view, target, lost, &dirty_union)` — 在持久预乘 `0xAARRGGBB` 目标上仅重绘变化区域；表面重建后传 `lost = true`。
- `aster_view_present_regions(view, &rects)` — 获取最多 `ASTER_VIEW_MAX_PRESENT_REGIONS`（8 个）待提交局部矩形区域。
- `aster_view_presented(view)` — **宿主完成显示提交后必须调用**，用于清空已提交脏区。
- **宿主 IME 契约**：`aster_view_ime_state(view, &state)` 与 `aster_view_set_ime_callback(view, cb, ctx)` 提供去重后的 `AsterImeState`（`active`、`composing`、10 类 `AsterImePurpose` 软键盘意图：`TEXT`/`SEARCH`/`URL`/`EMAIL`/`TEL`/`NUMERIC`/`DECIMAL`/`PASSWORD`/`MULTILINE` 以及 `caret`/`control` CSS 像素矩形）；`aster_view_caret_rect(view, &rect)` 直接查询光标框。
- **2D 空间与旋钮焦点导航**：`aster_view_set_navigation_mode(view, ASTER_NAV_SPATIAL)` 与 `aster_view_focus_move(view, dir, &moved)`（`UP`/`DOWN`/`LEFT`/`RIGHT`/`NEXT`/`PREV`）原生支持十字键、遥控器与旋钮导航，自动激活 `:focus-visible` 并滚动入视口。
- `aster_view_compositor_stats(view)` — 查询合成层显存占用、命中/重绘与修复像素统计。
- 滚动条布局模式按实例通过 `AsterConfig.scrollbar_mode` 配置（默认 `ASTER_SCROLLBAR_OVERLAY`，或设为 `ASTER_SCROLLBAR_CLASSIC` 为元素滚动容器预留槽宽；见 [核心与平台契约 API](core-platform.md)）。

### 参考宿主 CLI 参数与默认行为（`aster_view_demo` 与 `aster_document`）

| 参数 | 适用宿主 | 行为 |
| --- | --- | --- |
| `--user-agent <str>` | `aster_view_demo` | 设置 `cfg.user_agent_override`（可打印 ASCII，≤ 255 字节）。 |
| `--desktop-ua` | `aster_view_demo` | 应用宿主内置的桌面兼容 User-Agent 字符串。 |
| `--scrollbar-mode overlay\|classic` | `aster_view_demo`、`aster_document` | 覆盖 `cfg.scrollbar_mode`（及 `ASTER_SCROLLBAR_MODE`）。 |
| `--classic-scrollbar-width <1..64>` | `aster_view_demo`、`aster_document` | 设置经典滚动条槽宽（CSS px，覆盖 `ASTER_CLASSIC_SCROLLBAR_WIDTH`）。 |
| `--turn-budget-ms <ms>` | `aster_view_demo`、`aster_document` | 启用 `aster_pump_turn()` 并设定单回合软时间预算（`0` = 不限）。 |
| `--turn-max-microtasks <n>` | `aster_view_demo`、`aster_document` | 限制每次 `aster_pump_turn()` 执行的微任务上限（`0` = 不限）。 |
| `--no-turn-budget` | `aster_view_demo` | 关闭交互模式默认回合预算，回退至 `aster_pump()`。 |
| `--latency-report` | `aster_view_demo` | 退出时打印回合预算延迟统计（`turns`、`yields`、`inputs`、`max_turn_ms`、`max_input_latency_ms`）。 |

- **交互式桌面默认回合预算**：在交互窗口模式（`!headless && !frames`）与 `--timed-replay` 下，`aster_view_demo` 默认启用 `aster_pump_turn()` 与 `4 ms` 软预算（上限不超过当前帧间隔的一半），传入 `--no-turn-budget` 可关闭。在 `--meditation` 或 `--frames` 模式下，除非显式传入 `--turn-budget-ms` 或 `--turn-max-microtasks`，否则沿用 `aster_pump_for()`。
- **`aster_document` 回合摘要**：传入 `--turn-budget-ms` 或 `--turn-max-microtasks` 时，`aster_document` 切换至 `aster_pump_turn()` 并输出 `{"kind":"turn_summary",...}` JSON 记录。
- **Meditation Inspector 响应性**：运行 `--meditation --inspector ...` 时，宿主在阻塞 `<script>` 网络拉取期间持续轮询 Inspector 命令，`Runtime.quit` 与调试指令会立即响应，不再等待拉取超时。

### 输入与标准 Linux evdev 输入源（`input.h`）
- `aster_input_post(aster, &ev)` / `aster_input_post_coalesced(aster, &ev)` — 投递鼠标/多指触摸、滚轮、按键、`TEXT_INPUT`、`COMPOSITION_START/UPDATE/END`、焦点、尺寸与可见性事件（队列上限 512 条；后者自动合并连续移动事件）。
- `aster_input_encode` / `aster_input_decode` — 可移植 `AIN1` 二进制录制与回放格式。
- `aster_input_source_open/fds/poll/rescan/close` — 内建 Linux `evdev` 鼠标、键盘、多指触摸与旋钮（`ASTER_INPUT_CAP_ROTARY`）设备自动发现源。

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
