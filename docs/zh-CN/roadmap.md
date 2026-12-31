# 开发蓝图与已交付里程碑

[English](../roadmap.md) | 简体中文

> **定位说明**：本文记录 **Aster 运行时内核层** 的 **历史已交付重要里程碑（含实现规格与实测验证结果）** 以及 **后续演进路线**。具体芯片驱动与操作系统移植归属下游宿主/卫星仓库，Aster 内核专注提供厂商无关的 C11 契约与核心加速能力。

---

## 已交付里程碑（历史成果、实现规格与验证结果）

### 总览矩阵

| 里程碑 | 实现范围与核心头文件 / 产物 | 核心验证结果 |
| --- | --- | --- |
| **M1 · 核心运行时、硬内存预算与现代 Web 基座** | 零 OS 纯 C11 内核（`aster.h`）、HTML5/DOM/Shadow DOM/XML、CSS Grid/Flex/Table/WAAPI、适配版 QuickJS ES2022+、Cairo/ThorVG 双 CPU 后端、FreeType/HarfBuzz/ICU BiDi、Canvas 2D、SVG、`NET_ENABLE`（HTTP/1.1、WS、Mbed TLS、SQLite 磁盘缓存、IndexedDB）、`Meditation` | 同平台冷启动快 **12×–15×**（`24.9–25.3 ms` vs WebKit `310.1 ms` / Blink `387.3 ms`）、峰值 RSS 低 **26×–37×**（`21.8–26.7 MiB` vs Blink `694 MiB`）；CSS 遮罩 WPT **168/168（100%）**、WAAPI WPT **193/198**、Shadow Parts **146/180** + **7/7** 零差像素参考；6 可控应用 **48/48**；100 真实公网站 × 4 配置共 **400 站次 0 崩溃 / 0 挂死** |
| **M2 · Layer Compositor、`--aster-*` 策略对齐与 `acc2d.h` v1** | 四类原生层（`SolidColorLayer` 0 B VRAM、`ContentLayer`、`DirectTextureLayer`、`ScrollWindowLayer`）、Layout.1/2/3 增量修补、非继承 `--aster-*` 策略 CSS、`acc2d.h` v1（扩展混合模式/色彩矩阵/A8 遮罩/2.5D 透视/硬件 JPEG&PNG 解码/硬件光标/异步批处理/多矩形脏区提交） | Cairo 与 ThorVG 双后端逐像素一致；ThorVG 与 Canvas2D 整数 `fillRect` 接入 `acc2d` 快路径；8 阶段 `ASTER_ACC2D_PROF` 探针全链路覆盖；RK3506 毛玻璃 / 2.5D 透视 / Hero FLIP 专项优化验证通过 |
| **M3 · 标准化嵌入式桥接（`aster.emb`）、零 RMW `AsterRing` 与 `AsterSyncOps`** | `emb.h`、`ring.h`、`aster.h`（`AsterSyncOps`）、15 类标准外设域 + `custom(ns)`、按域编译裁剪（`<aster/emb_config.h>`）、`aster-emb.d.ts`、32 位零 RMW SPSC 环形缓冲（`Overwrite`/`DropNew`/`Backpressure`、`I24Le`）、宿主自有不透明锁（`MUTEX`/`FAST`/`RW`） | 宿主 Release 与 Debug ASan/UBSan（`aster_sync`、`aster_emb_core`、`aster_emb_ring`、`aster_emb_script`）全通过，`EMB_ENABLE=OFF` 零符号；双核 MCU 实机验证：**ESP32-S3**（零 `s32c1i` PSRAM RMW）与 **BK7258**（零 `ldrex/strex/ldaex/stlex` PSRAM RMW，内部 SRAM 自旋锁段 + 双核音频 AEC/NS 环形管线） |
| **M4 · 二进制加速体系收敛（`.astp` / `.astbc` / SLOT / `.astf` / PBT）** | 统一二进制头与 SHA-256 失败闭合校验：`.astp`、`.astbc`（`ASBC`）、Kernel SLOT ABI v1（`.astb`）、`.astf`（`ASTF_FLAG_HAS_SHA256`）与 PBT（`CSSB`/`JSB`/`PBTB` + **五架构 PIC `NATV`**：`arm64`/`arm32`/`x86_64`/`riscv64`/`riscv32`），统一 `tools/aster_accel.py` 工具链 | 嵌入式 Linux `.astbc`（`191 KiB` React 应用）：JS 冷加载 **`328.4 ms → 43.1 ms`（提速 7.6×）**、整页加载 **`-76.8%`**、首帧堆峰值 **`-352 KiB`**；`aster_pbt_wire` / `aster_pbt_natv` / `aster_accel_toolchain` 全通过；前端工具链与脚手架独立发布于 npm（`shezw/aster-tools`） |
| **M5 · 釉白/天目 Native UI 与模块化 7 模块媒体 ABI v1** | Porcelain 釉白 & Tenmoku 天目暗黑主题、原生 2D SV+Hue 取色器/日历/月份网格/日期时间/iOS 3D 滚轮时间选择器、竖屏 Bottom Sheet / 横屏 Right Drawer、语义化 `aster.ui.toast`、不透明弹层局部重绘快路径；`media.h` 7 大独立模块、`USE_{AUDIO,VIDEO}_SOLUTION`（`NONE`/`TINY`/`MID`/`FULL`）、零分配整数 `AsterAudioMixer`（`audio_mixer.h`） | `aster_media_e2e`（7 模块协同、原生 `<audio/video controls>` 点击/拖拽/反向同步、抗锯齿圆角打洞、全屏顶层与播完复播）与 `aster_audio_mixer`（4 组：PCM 混音、饱和截断、IMA-ADPCM 精度、Ring+SRC）在 `-Wall -Wextra -Wpedantic -Werror` 下全通过 |
| **M6 · 标准 CMake 分发、宿主 IME/剪贴板与空间焦点导航** | 可重定位 `install()` / `find_package(Aster)` 导出 `Aster::*` 目标（`cmake/AsterConfig.cmake.in`、`runtime/install.cmake`）、5 档预置裁剪 Profile（`-DASTER_PROFILE=CUSTOM\|MCU_MINIMAL\|EMBEDDED_LITE\|EMBEDDED_UI\|DESKTOP_FULL`）、`AsterImeState`（10 类用途）与 `clipboard_read_text`（64 KiB 上限）、2D 空间/十字键/旋钮焦点导航（`ASTER_NAV_SPATIAL`、`ASTER_INPUT_CAP_ROTARY`） | 双后端 `aster_ime_clipboard_{cairo,thorvg}` 与 `aster_spatial_focus_{cairo,thorvg}` 全通过；独立树外 CMake 配置/编译/测试验证通过 |
| **M7 · 可裁剪 Remote Inspector、双窗口本地自托管 DevTools 与引擎深化** | 编译期开关 `ASTER_INSPECTOR_ENABLE`（默认 `OFF`）、12 协议域 JSON-RPC 2.0 内核（`inspector.h` + `Inspector.aiSnapshot`）、64 帧结构化 `ASTER_ACC2D_PROF` 环、宿主堆预算隔离、内置 Web DevTools（`GET /`、WS/NDJSON/UDS/stdio）、**纯 Aster 自托管双窗口本地 SDL DevTools**（`--devtools`/`F12`，零传图）、`tools/aster_inspect.py`；CSS `RuleMap` + 祖先 Bloom 缓存、CSS Transforms L2（`rotate`/`scale`）、FOUC 抑制、`Intl.Segmenter`、**8.9 KiB** 内嵌 Noto Sans ASCII 回退字体、`AsterFontStream`、内建 DNS Profile（`SYSTEM`/`GLOBAL`/`APAC`）+ 系统 CA 自动加载 + 代理继承 | `aster_inspector_disabled` 审计确认 `OFF` 态零编译零符号；`aster_inspector_unit_test` 与 `tests/remote_inspector.py` 覆盖 TCP/WS/UDS/stdio 及 Cairo/ThorVG 双后端全通过；`ASTER_NOMEM` 时交互式 DevTools 保活以支持现场 OOM 排查；消除重型站点多秒级样式刷新卡顿 |
| **M8 · 动态帧率分级（DFPS）与统一帧节拍器** | 9 档离散帧率（`0, 1, 5, 10, 30, 60, 90, 120, MAX`，默认 `60`，编译上限 `ASTER_MAX_FPS` 默认 `120`），统一锁定 CSS 动效、平滑滚动、UI 动效、`ResizeObserver` 与 JS `rAF`；`ASTER_FIXED_JS_FRAMES` 固定锁、`AsterFpsObserver`、`AsterFrameMetrics`、`globalThis.aster.fps`、环境变量（`ASTER_FPS`）与 CLI（`--fps` / `--fixed-js-fps` / `--deny-script-fps`） | 双后端 `aster_dfps_{cairo,thorvg}` 覆盖档位钳位、变更回调、rAF 跟随/锁定、`0 FPS` 停帧保活（输入与定时器持续响应）、视图动效门控、遥测指标与环境变量解析全通过 |
| **M9 · 厂商无关 `ASTER_GPU` 硬件后端（Wave 1+2）与离树表面即时回收** | 纯 C11 `include/aster/gpu.h` RHI（`ASTER_GPU_METAL`/`GLES`/`GL`/`VULKAN`/`CUSTOM`）、6 类统一着色器（`SOLID_SDF`/`PATH`/`TEXTURE` + `2048×1024` R8 字形图集/`BLUR`/`BLEND`/`YUV_VIDEO`）、7 模块 Vulkan 1.1+ SPIR-V 1.0 生成器、解析式圆角阴影、复杂嵌套裁剪、2.5D 透视、零 Pixman Canvas 2D 合成与零回读 `CAMetalLayer`/表面直呈；离树 DOM/合成层表面即时驱逐与 QuickJS `orphan_pressure`/私有字段事件回收 | `aster_gpu_backend` 覆盖 Mock RHI 契约、实机 GPU 测试 A–M（SDF、纹理、双通道毛玻璃模糊与 `DEST_OUT` 打洞、CSS `mix-blend-mode`、2.5D 透视、复杂裁剪、解析阴影、CSS 滤镜、12 帧环形缓冲压测、R8 字形图集、YUV420P/NV12 视频、Canvas 2D 合成）与 Vulkan 7 模块 SPIR-V 结构校验（已在 Metal、OpenGL 3.3 Core 与 ARMHF 实测通过） |
| **M10（v0.2.0）· 预算分层、协作式回合调度、表单与桌面/GPU 稳定性** | `aster.h` ABI v0.2.0（`AsterConfig` 经典滚动条字段、`ASTER_STANDARD_MEMORY_LIMIT`、`AsterBudgetTier`/`aster_budget_tier`、`AsterBuildInfo`/`aster_build_info`、可选 `aster_pump_turn` + `AsterTurnBudget`/`AsterTurnReport`）；`ASTER_DESKTOP_ENABLE` 与 `MCU_OPTIMIZE` 互斥及反向裁剪（`ASTER_PBT_JIT_ENABLE`、`ASTER_HTTP_BROTLI`、默认 `OFF` 的 `ASTER_DESKTOP_JSC_EVAL`）；ES2025 JSON 模块、`blob:` URL、`crypto.randomUUID()` 与受限 `crypto.subtle.digest()`、`requestIdleCallback`、`contenteditable`、`appearance: none` 复选/单选框、数字/滑块/焦点/光标完善、CSS Color 4 数学与 `filter` 动画、根视口/容器 `ScrollWindowLayer`、局部微重绘、SVG 裁剪 DAG 回收、Metal 生命周期与遮罩背景模糊加固、Meditation Inspector `Runtime.quit` 响应修复 | 覆盖 `aster_pump_turn`、`aster_budget_profile`、`aster_profile_pruning_audit`、滚动条、表单控件、SVG 裁剪回收与 GPU/Meditation 稳定性的定向单测、回归与裁剪审计；更广泛的公网站点兼容仍在持续推进 |
| **M11（v0.3.0）· WebRTC 1.0、内置可移植引擎、外部实时流与实时音频 HAL** | 可裁剪 WebRTC 1.0 JS 控制平面与 `include/aster/rtc.h`（`AsterRtcEngine`、`ASTER_RTC_ENABLE`）；内置可移植 C11 WebRTC 协议栈（`src/rtc/*`：ICE、STUN、Mbed TLS 4.1.2 DTLS 1.2 + Extended Master Secret、PSA 密钥缓存 DTLS-SRTP、支持 RFC 4960 §5.2.3 同时 INIT 的 SCTP/DCEP、`libopus 1.5.2` 定点/浮点 FEC+PLC 音频、128 ms 低延迟采集环）；`AsterMediaLiveStreamDesc`（`aster-stream://`）外部实时流桥接；`AsterUdpTransport`（`net.h`、`platform/posix/udp.c`）；`AsterWebSocketConfig.headers` + 16 块/tick 排空；`ASTER_AUDIO_IN_CAP_AEC` 全双工、全局 `audioOut.flush()`、原生 C `media.audio{In,Out}.{read,write}B64`；`tools/namespace_tls.py` ESP-IDF Mbed TLS 4.1.2 符号隔离 | 宿主 CTest（`aster_rtc_*`、`aster_realtime_protocols_e2e`、`aster_media_e2e`、`aster_websocket_*`、`aster_profile_pruning_audit`）与 ESP32-S3 实板全双工本地 AEC + 云端 WebRTC / WebSocket 实时语音端到端实测通过 |
| **M12 · 自研纯 C11 图形、字体排版与脚本引擎底座全线切换（`Roman` + `XFont` + `XJS`）** | 全套 5 档 `ASTER_PROFILE`（`CUSTOM`、`MCU_MINIMAL`、`EMBEDDED_LITE`、`EMBEDDED_UI`、`DESKTOP_FULL`）默认切换至纯 C11 BSD-3-Clause **Roman**（`ASTER_BACKEND_ROMAN=ON`）、**XFont**（`f6872165`，流式 SFNT/TTC/CFF/WOFF1/WOFF2、Unicode 18.0.0、OpenType `GDEF`/`GSUB`/`GPOS` 与 `XFONT_LITE`）及 **XJS**（`d70c3d28`，默认 `ASTER_JS_ENGINE=XJS`、`.xjb` ROM 字节码、预算分配器与时钟隔离，保留 `-DASTER_JS_ENGINE=QUICKJS` 可选对照基线）；彻底移除 FreeType 与 HarfBuzz | 默认 Release 全量 492 项 CTest 追平并优于 QuickJS 基线（`477/492` vs `476/492`，**0 XJS 新增回归**）、`MCU_MINIMAL`（20/20 项核心/裁剪/脚本/OOM 测试）、Debug ASan+UBSan（12/12 项脚本/DOM/模块/OOM 零泄漏零未定义行为）、`XJS` `make check`（`1284/1284` 语义、`293/293` 模块、`148/148` 正则）及 `Spica`（`spica_core_suite`）与 ARMv7 `linux-fbdev` 交叉编译全部通过 |

---

### 各里程碑实现规格与验证明细

#### M1 · 核心运行时、硬内存预算与现代 Web 基座
- **实现规格**：
  - 零 OS 依赖的 C11 平台契约（`AsterPlatform`）、单所属线程事件循环（`aster_pump` / `aster_pump_for`）、实例硬堆上限（`AsterConfig.memory_limit` 默认 `8 MiB`，支持 `reserved_bytes` 扣减静态/栈占用），所有第三方库动态分配统一路由至 Aster 实例分配器。
  - 自研 HTML5 分词/建树、DOM、Shadow DOM（`attachShadow`、声明式影子树、`ElementInternals`、`CustomStateSet`、Popover API）、Custom Elements、可选 Expat XML DOM、CSS 级联（`@layer`、`@container`、`@media`、`@supports`、CSS Nesting、Selectors L4、OKLab/OKLCH、`filter`/`backdrop-filter`、`box-shadow`、`conic-gradient`、Text Decoration L3/4、Transitions & WAAPI）、Block/Inline/Flex/Grid/Table/Float/`position: sticky` 布局、Canvas 2D（含 `Path2D`、`toDataURL`/`toBlob`）、内联/外部 SVG、适配版 QuickJS（ES2022+、ESM + `importmap`、WHATWG Streams）、共享 FreeType/HarfBuzz/ICU BiDi/libunibreak、PNG/JPEG（EXIF）/WebP、可选 `NET_ENABLE`（HTTP/1.1 `llhttp`、WebSocket、Mbed TLS、SQLite HTTP 磁盘缓存、`localStorage`/`IndexedDB`），以及无屏 `Meditation` 与 `--console`。
- **验证结果**：
  - **跨引擎冷热启动与内存基准**（`800×480`，20 / 200 行交互列表，`0 ms` 本地延迟）：macOS 冷启动 **`24.9–25.3 ms`**（较 WebKit `310.1 ms` 快 **12×**、较 Blink `387.3 ms` 快 **15×**）；热启动 macOS **`16.9 ms`** / Linux **`8.3–8.5 ms`**（**`0`** 次 HTTP 回源）；峰值 RSS **`21.8–26.7 MiB`**（较 Blink `694.1–695.0 MiB` 低 **26×–37×**）；10× 列表规模热启动扩展比仅 **`1.24×–1.60×`**。
  - **标准测试与可控应用**：CSS 遮罩 WPT **`168/168`（100%）**（macOS/Linux × Cairo/ThorVG 四配置全过）；Web Animations WPT **`193/198`**（追平 Blink，超过 WebKit `192/198`）；Shadow Parts WPT **`146/180`** + **`7/7`** 像素参考零差异；6 个可控应用 **`48/48`**（目录与 `.astp` 88 对状态画面逐像素一致，2,400 次代表操作首次有效反馈 P95 `≤ 100 ms`）。
  - **100 个真实公网站稳定性验收**（`80` Dev + `20` 严格盲测 × `4` 配置 = **`400` 站次**）：全程 **`0` 崩溃 / `0` 挂死**；Dev 可达非单色渲染 **`98.6%`**（`72/73`）；非受阻多步骤交互全通 **`84.5%`**（`60/71`，Linux Cairo 稳态复验达 **`88.6%`**）；未调优盲测全通 **`58.8%`**（`10/17`）。

#### M2 · Layer Compositor、`--aster-*` 策略对齐与 2D 硬件加速（`acc2d.h`）
- **实现规格**：
  - 内核 `ViewLayerList` 提供四类原生层（0 字节显存 `SolidColorLayer`、`ContentLayer`、`DirectTextureLayer`、`ScrollWindowLayer`），配合持久化 ViewTree 增量修补（Layout.1 隐式重排边界、Layout.2 约束键子树缓存、Layout.3 原地 DrawTree 修补与局部特效脏区）。
  - 严格非继承（`declared_only`）的 `--aster-*` 策略 CSS（`--aster-xscroll/yscroll`、`--aster-container`、`--aster-element`、`--aster-layer`、`--aster-isolation`、`--aster-cache-budget`、`--aster-overscan`、`--aster-prefetch`、`--aster-scroll-policy`、`--aster-surface`）。
  - `include/aster/acc2d.h` v1：反转表面所有权（`alloc_surface`）、显式 `CLEAN`/`CPU_DIRTY`/`HW_DIRTY` Cache 域、Immediate / Queue+Fence / Command-List 三种执行模式、扩展混合模式（`PLUS_LIGHTER`/`SCREEN`/`MULTIPLY`）、`color_matrix()`、`mask_blit()`（A8 遮罩圆角毛玻璃）、`persp_blit()`（2.5D 透视四边形与 Hero FLIP）、`decode_image()`（JPEG/PNG 硬件解码卸载）、`set_cursor()`（硬件光标平面与双矩形 save-under 回退）、多矩形脏区提交（最多 8 个脏区），以及 ThorVG 与 Canvas 2D 整数 `fillRect` 的 `acc2d` 接入。
- **验证结果**：
  - Cairo 与 ThorVG 双后端像素一致回归（`aster_view_aster_hints_*`）、RK3506 毛玻璃 / 2.5D 透视 / Hero FLIP 专项优化验证，以及 `ASTER_ACC2D_PROF` 8 阶段实时性能计数覆盖。

#### M3 · 标准化嵌入式桥接（`aster.emb`）、零 RMW `AsterRing` 与平台同步契约（`AsterSyncOps`）
- **实现规格**：
  - `include/aster/emb.h` 与 `ring.h`：4 类 L0 原语（异步 Promise + 零 Promise `callSync` 同步快路径、合并 `snapshot()` 状态、强类型 `on()` 事件、无锁 SPSC `AsterRing`），覆盖 15 类标准外设域（`ble`、`bt`、`wlan`、`uart`、`i2c`、`spi`、`gpio`、`pwm`、`adc`、`kv`、`storage`、`display`、`input`、`power`、`imu`）+ 一等 `custom(ns)` 扩展，支持按域 CMake 裁剪（`<aster/emb_config.h>`）与单一 Schema TypeScript 声明（[`docs/api/aster-emb.d.ts`](../api/aster-emb.d.ts)）。
  - 零 RMW 32 位 `AsterRing`（单写者 load/store `_Atomic uint32_t` 索引、2 的幂容量、无撕裂 `Overwrite`/`DropNew`/`Backpressure` 策略、3 字节紧致 `I24Le` 节省 25% 内存、零 GC `drainInto`）。
  - 平台委托同步契约 `AsterSyncOps`（`MUTEX`/`FAST`/`RW` 宿主自有不透明锁句柄，支持 `FAST`/`RW → MUTEX` 自动降级与缺锁时失败闭合钳位 `parallel_workers=1`；绝不在 `struct Aster` / 外部 PSRAM 内嵌锁状态）。
- **验证结果**：
  - 宿主 Release 与 Debug ASan/UBSan（`aster_sync`、`aster_emb_core`、`aster_emb_ring`、`aster_emb_script`）全通过，`EMB_ENABLE=OFF` 时零符号编入。
  - 双核 MCU 实机验证：**ESP32-S3**（Xtensa LX7，确认 `0` 条 PSRAM `s32c1i` RMW 指令）与 **BK7258**（Cortex-M33，确认 `0` 条 PSRAM `ldrex/strex/ldaex/stlex` RMW 指令，内部 SRAM 自旋锁段 + Core0/Core1 音频 AEC/NS 与 `AsterRing` + `emb-workbench` dBFS 遥测）。

#### M4 · 二进制加速体系收敛（`.astp` / `.astbc` / SLOT / `.astf` / PBT）
- **实现规格**：
  - 收敛统一二进制头与 SHA-256 失败闭合校验（`src/core/pbt_wire.c`）：`.astp`（字体/加速产物 `STORE` + 文本 `DEFLATE`）、`.astbc`（`ASBC` QuickJS ROM 字节码）、Kernel **SLOT ABI v1**（`.astb` 静态 DOM 蓝图 + 16 字节紧致批量提交指令 + 零封装动作掩码）、`.astf`（带 `ASTF_FLAG_HAS_SHA256` 校验的静态位图字体），以及 **PBT**（`CSSB` 预展开级联表 + `JSB` 字节码 + 4 KB 对齐零重定位 PIC `NATV` 发射器，完整覆盖 **`arm64`、`arm32`、`x86_64`、`riscv64`、`riscv32` 五大架构**并支持 LP64/ILP32 双向交叉编译）；统一离线工具链入口 `tools/aster_accel.py`、`aster-compile-css`、`aster-compile-pbt`、`aster-compile-font`。
  - 配套前端优化插件与项目脚手架独立发布于 npm（`shezw/aster-tools`：`@asteros/kernel-abi`、`@asteros/compiler-core`、`@asteros/optimizer`、`@asteros/plugin-vue`、`@asteros/plugin-react`、`create-aster-app`）。
- **验证结果**：
  - 嵌入式 Linux `.astbc` 实测（`191 KiB` React 应用，`LINES` 档）：JS 冷加载 **`328.4 ms → 43.1 ms`（提速 7.6×）**，整页加载 **`363.0 ms → 84.1 ms`（-76.8%）**，首帧堆峰值 **`-352 KiB`**。
  - 核心 CTest `aster_pbt_wire`、`aster_pbt_natv`、`aster_accel_toolchain` 覆盖二进制线缆校验、五架构原生发射与离线打包全通过。

#### M5 · 釉白/天目 Native UI 与模块化 7 模块媒体 ABI v1
- **实现规格**：
  - **Native UI（`src/view/ui_theme.h`）**：Porcelain 釉白与 Tenmoku 天目暗黑主题、由 `AsterFormFactor`（`--form-factor`）驱动的 `(pointer: coarse|fine)` / `(hover: none|hover)` 媒体查询、整框可点专用原生选择器（2D SV+Hue 取色器、7 列日历、4×3 月份网格、日期时间选择器、支持 1:1 跟手拖拽/惯性甩动/磁吸回弹的 iOS 3D 滚轮时间选择器）、竖屏 Bottom Sheet / 横屏 Right Drawer 自适应停靠、语义化 `aster.ui.toast`（`info`/`success`/`warning`/`error` 及可关闭按钮）、原生 `<audio controls>` / `<video controls>` 控件（含全屏顶层与缓冲动画），以及不透明弹层局部重绘快路径。
  - **模块化媒体 ABI v1（`include/aster/media.h`、`audio_mixer.h`）**：7 大可独立注册 C11 Provider 模块（`AudioOut`、`AudioIn`、支持抗锯齿圆角 `DEST_OUT` 打洞的 `VideoOut`、多实例按优先级路由的 `Decoder`、`Camera`、`TTS`、`ASR`）、零拷贝 `AsterMediaByteSource` 流式打开钩子（`XIP` / `AsterRing` / HTTP Range）、编译期档位裁剪（`USE_AUDIO_SOLUTION` / `USE_VIDEO_SOLUTION` = `NONE`/`TINY`/`MID`/`FULL`，限定音轨上限 `0/1/4/16` 与视频表面上限 `0/1/4/8`），以及零堆分配/零浮点定率整数混音器 `AsterAudioMixer`（PCM S16LE + 4-bit IMA-ADPCM + `AsterRing` 线性重采样，MCU 约 2.5 KiB SRAM）。
- **验证结果**：
  - `aster_media_e2e` 覆盖 7 大模块协同、原生 `<audio/video controls>` 点击/拖拽/进度同步、抗锯齿圆角打洞与播完重播全通过。
  - `aster_audio_mixer` 4 组测试（PCM 混音、16 位饱和、IMA-ADPCM 解码精度、无锁环 + 重采样）在 `-Wall -Wextra -Wpedantic -Werror` 下全通过。

#### M6 · 标准 CMake 分发、宿主 IME/剪贴板与空间焦点导航
- **实现规格**：
  - 标准 CMake `install()` 与可重定位 `find_package(Aster)`（`cmake/AsterConfig.cmake.in`、`runtime/install.cmake`），导出规范 `Aster::*` 目标（`Aster::core`、`Aster::posix`、`Aster::html`、`Aster::css`、`Aster::script`、`Aster::graphics`、`Aster::text`、`Aster::view`、`Aster::posix_net`、`Aster::posix_storage`、`Aster::runtime`），由 `ASTER_ENABLE_INSTALL` 控制。
  - 五档预验证裁剪 Profile（`-DASTER_PROFILE=CUSTOM|MCU_MINIMAL|EMBEDDED_LITE|EMBEDDED_UI|DESKTOP_FULL`，`runtime/profiles.cmake`），命令行显式 `-D<OPT>=ON|OFF` 始终优先覆盖 Profile 默认值。
  - 宿主 IME 与剪贴板契约：`AsterImeState`（10 类 `AsterImePurpose` 软键盘意图、激活/组合态、光标与控件矩形）、去重 `AsterImeCallback`（`aster_view_ime_state` / `aster_view_set_ime_callback`），以及 `AsterPlatform.clipboard_read_text`（内核上限 64 KiB）与 `clipboard_write_text`。
  - 嵌入式友好的 2D 空间 / 十字键 / 旋钮焦点导航：`ASTER_NAV_SPATIAL`、`aster_view_focus_move()`（`UP`/`DOWN`/`LEFT`/`RIGHT`/`NEXT`/`PREV`）、Linux evdev `ASTER_INPUT_CAP_ROTARY` 支持，自动触发 `:focus-visible` 并滚动入视口。
- **验证结果**：
  - 双后端 `aster_ime_clipboard_{cairo,thorvg}` 与 `aster_spatial_focus_{cairo,thorvg}` 在 `-Wall -Wextra -Wpedantic -Werror` 下全通过。

#### M7 · 可裁剪 Remote Inspector、双窗口自托管本地 DevTools 与引擎深化
- **实现规格**：
  - **Remote Inspector 与内置 DevTools（`include/aster/inspector.h`，`ASTER_INSPECTOR_ENABLE` 默认 `OFF`）**：传输无关的纯 C11 JSON-RPC 2.0 内核，覆盖 12 个域（含 `Inspector.aiSnapshot` 单次 AI 复合诊断包、`DOM`、`CSS` 级联与样式表实时编辑、`Layers`、`Network` 实时在途瀑布、`Resources`/Sources 页面源码树、`Application`、与被测 8/16 MiB 实例堆完全隔离的 `Memory`、`Profiler` 64 帧结构化 `ASTER_ACC2D_PROF` 环、`Page` 推流/重载/导航、`Runtime`、`Input`、`Overlay`）；内置零依赖 Chrome 风格 Web DevTools（同端口服务 `GET /`、`GET /json`、RFC 6455 WS 与 NDJSON，支持 TCP/UDS/stdio）；**纯 Aster 自托管双窗口本地 SDL DevTools**（`--devtools` / `F12` / `Cmd+Opt+I`，零 PNG 传图、进程内 QuickJS 直连与主窗口原生盒模型/图层/脏区叠画）；零依赖 CLI 客户端 `tools/aster_inspect.py`；`ASTER_NOMEM` 时保活交互式 DevTools 会话以便现场排查 OOM。
  - **引擎、字体与网络深化**：精确 CSS `RuleMap` 索引 + 祖先 Bloom 缓存 + 细粒度失效、CSS Transforms Level 2 独立属性 `rotate`/`scale`、inline-size 容器高度变化免全量失效、首屏渲染阻塞样式表 FOUC 抑制（`aster_view_render_blocked`）、`Intl.Segmenter`、内嵌 **8.9 KiB**（9,136 字节、106 字形）Noto Sans Regular ASCII 回退字体（`aster_text_add_builtin_font`）、OS 无关 `AsterFontStream` 与 `AsterViewConfig.register_host_fonts` 钩子（及 POSIX 可选系统字体注册）、原生顶部加载进度条与 `aster_resource_load_stats`、桌面交互模式系统 CA 自动加载与代理自动继承（回环绕过），以及内建 DNS Profile（`ASTER_DNS_PROFILE=SYSTEM|GLOBAL|APAC`）与故障切换。
- **验证结果**：
  - `aster_inspector_disabled` 自动审计确认关闭态下 `src/inspector/*` 不参与编译，产物零 `aster_inspector_*` / `aster_prof_*` 符号（传 `--inspector` 返回退出码 `2`）。
  - `aster_inspector_unit_test` 与 `tests/remote_inspector.py` 端到端测试在 TCP、RFC 6455 WebSocket、Unix Domain Socket、stdio 及 Cairo/ThorVG 双后端下全部通过。

#### M8 · 动态帧率分级（DFPS）与统一帧节拍器
- **实现规格**：
  - 9 档离散帧率（`ASTER_FPS_0`、`1`、`5`、`10`、`30`、`60`、`90`、`120`、`ASTER_FPS_MAX`，默认 `60`，编译上限 `ASTER_MAX_FPS` 默认 `120`），策略由宿主/OS 或应用层掌控，内核统一相位锁定 CSS 动效、平滑滚动、UI 覆盖层动效、`ResizeObserver` 与 JS `requestAnimationFrame`。
  - 支持编译期/启动期/运行期锁定 JS rAF 帧率（`ASTER_FIXED_JS_FRAMES`）、OS 锁权开关（`allow_script_fps_control`）、`AsterFpsObserver` 同步回调、`AsterFrameMetrics` 活动度与分阶段耗时遥测、C 支撑的 `globalThis.aster.fps` 接口、POSIX 环境变量（`ASTER_FPS`、`ASTER_FIXED_JS_FRAMES`、`ASTER_ALLOW_SCRIPT_FPS`）与 CLI 参数（`--fps`、`--fixed-js-fps`、`--deny-script-fps`）；`0 FPS` 暂停周期性动效唤醒但保持输入与定时器即时响应。
- **验证结果**：
  - 双后端 `aster_dfps_{cairo,thorvg}` 完整验证档位解析/钳位、观察者回调、rAF 跟随与固定锁、`0 FPS` 停帧、视图动效门控、帧指标遥测及环境变量解析全通过。

#### M9 · 厂商无关 `ASTER_GPU` 硬件后端（Wave 1 + Wave 2）与离树表面即时回收
- **实现规格**：
  - **纯 C11 GPU RHI（`include/aster/gpu.h`，`ASTER_GPU_ABI_VERSION = 1`）**：公开头文件零 Metal / OpenGL / EGL / Vulkan 依赖泄漏；`src/graphics/platform/{metal,gl,vulkan}/` 实现 **Apple Metal**（三缓冲 2 MiB 环形缓冲、进程级 `MTLDevice`/`MTLLibrary`/PSO 缓存、异步 `end_frame()` 与 SDL 宿主零回读 `CAMetalLayer` 直呈）、**OpenGL ES 3.0 + EGL**、**桌面 OpenGL 3.3 Core**（状态缓存与占位纹理绑定）、**Vulkan 1.1+**（动态加载 + 内置 7 模块 SPIR-V 1.0 着色器：1 个顶点 + 6 个片元），以及自定义 RHI（`ASTER_GPU_CUSTOM`）与宿主 `--backend gpu` 入口。
  - **Wave 1 + Wave 2 GPU 全管线加速**：6 类着色器跨四大平台共享统一 20 字节 `AsterGpuVertex` 与 16 字节对齐 `AsterGpuUniforms`（`SOLID_SDF`、基于 `gpu_tess.c` 的 `PATH`、`TEXTURE`、`BLUR`、`BLEND`、`YUV_VIDEO`），完整支持解析式圆角 `box-shadow`（Evan Wallace `erf`、`ASTER_NODE_SHADOW`）、可分离高斯模糊 `backdrop-filter` 与元素级 CSS `filter`、完整 CSS `mix-blend-mode`（`MULTIPLY`/`SCREEN`/`OVERLAY`/`DARKEN`/`LIGHTEN`）、齐次 2.5D 透视投影、通用复杂/嵌套/并交 `AsterClip` 遮罩、域级 `2048×1024` R8 GPU 字形图集（`ASTER_NODE_GLYPHS`，多色逐顶点合批）、原生 GPU 视频表面（`AsterGpuVideoSurface` / `ASTER_NODE_VIDEO`，支持 `YUV420P`/`NV12`/外部 `IOSurface`/`DMA-BUF`/`EGLImage` 与解析圆角）以及零 Pixman 原生 GPU Canvas 2D 合成（全部 13 种 Porter-Duff/混合模式、遮罩与亚像素裁剪）。
  - **离树 DOM/合成层表面与 JS 内存即时回收**：`view_detach` 与场景清理时立即驱逐离树子树占用的合成层与硬件/CMA 表面；修复 QuickJS `orphan_pressure` 孤儿子树 GC 触发与 checkpoint 阈值抬升问题、将初始 GC 阈值封顶为 `memory_limit/32`（上限 2 MiB），并将 `MessageEvent`/`CloseEvent` 底层由 `WeakMap` 改为私有类字段以通过引用计数即时回收事件负载。
- **验证结果**：
  - `aster_gpu_backend` 覆盖 Mock RHI 合批契约、实机 GPU 测试 A–M（SDF/渐变、纹理上传、双通道毛玻璃模糊与 `DEST_OUT` 视频打洞、`mix-blend-mode`、2.5D 透视、复杂嵌套裁剪、解析阴影、元素 CSS 滤镜、12 帧环形缓冲压测、R8 字形图集、YUV420P/NV12 视频表面、原生 Canvas 2D 合成）与 Vulkan 1.0 7 模块 SPIR-V 结构/唯一性校验——已在 Metal、OpenGL 3.3 Core 与 ARMHF 上验证通过。

#### M10（v0.2.0）· 预算分层、协作式回合调度、表单与桌面/GPU 稳定性
- **实现规格**：
  - **核心 C11 ABI 与分层（`include/aster/aster.h`、`runtime/profiles.cmake`）**：`AsterConfig` 新增 `scrollbar_mode` 与 `classic_scrollbar_width`（从 v0.1.0 升级的调用方须用新头文件重新编译）；新增 `ASTER_STANDARD_MEMORY_LIMIT`（`16 MiB`）、`AsterBudgetTier` / `aster_budget_tier()`、`AsterBuildInfo` / `AsterBuildFeatureFlags` / `aster_build_info()`、`ASTER_DESKTOP_ENABLE`（与 `MCU_OPTIMIZE=ON` 互斥）、`MCU_OPTIMIZE` 对重型默认项的反向裁剪（`ASTER_BACKEND_GPU`、`WOFF2_ENABLE`、`ASTER_HTTP_BROTLI`、`WEBP_ENABLE`、`ASTER_PBT_JIT_ENABLE`、`ASTER_SYSTEM_INTL`、`ASTER_POSIX_STORAGE`），以及可选的 macOS `JavaScriptCore` 评估入口（`ASTER_DESKTOP_JSC_EVAL`，默认 `OFF`；QuickJS 保持默认运行时引擎）。
  - **协作式回合预算与宿主控制（`aster_pump_turn`、`host/`）**：新增按需启用的单回合任务数、微任务数与软时间预算接口及输入优先机制（`AsterTurnBudget`、`AsterTurnState`、`AsterTurnPendingFlags`、`AsterTurnReport`、`aster_turn_budget_init`、`aster_turn_state_string`），补齐宿主 CLI 参数（`--user-agent`、`--desktop-ua`、`--scrollbar-mode`、`--classic-scrollbar-width`、`--turn-budget-ms`、`--turn-max-microtasks`、`--no-turn-budget`、`--latency-report`）与 POSIX 环境变量（`ASTER_SCROLLBAR_MODE`、`ASTER_CLASSIC_SCROLLBAR_WIDTH`）；`aster_view_demo` 交互桌面模式默认启用 4 ms 软回合预算；`--meditation --inspector` 在阻塞 `<script>` 拉取期间持续轮询 Inspector 以保证 `Runtime.quit` 及时响应。
  - **Web、表单、绘制、SVG 与稳定性**：新增 ES2025 JSON 模块、`URL.createObjectURL()`/`revokeObjectURL()`、`crypto.randomUUID()` 与受限 `crypto.subtle.digest()`（安全上下文且 `NET_ENABLE=ON && TLS_ENABLE=ON` 下的 `SHA-256`/`384`/`512`）、`requestIdleCallback()`、无节流 `MessagePort`/`BroadcastChannel`、`Animation.startTime`/`commitStyles()`、`contenteditable`/IME 编辑、`dblclick`/`auxclick`/`contextmenu`、Shadow DOM/顶层修复、元素滚动容器可选经典滚动条、复选/单选框 `appearance: none`、数字/滑块/`:user-invalid`/光标/焦点轮廓完善、CSS Color 4 数学与 `filter` 动画插值、`table-layout: fixed`、`overflow: overlay`、HTML `clip-path`/`clip`、`<video poster>`、RFC 9111 `Pragma`/`Vary` 缓存、`ASTER_HTTP_BROTLI`、单主机 HTTP/1.1 连接上限、根视口与容器 `ScrollWindowLayer` 及滚动安全增量修补、局部微重绘、紧凑多脏区、SVG 裁剪 DAG 回收与动态修改稳定性、Metal 命令编码器/资源生命周期与遮罩层背景模糊加固、自定义元素/媒体/断连观察者内存泄漏修复，以及关闭视图的 O(1) 动效清理。
- **验证范围**：
  - 已在 v0.2.0 代码树内通过定向单元测试、布局/表单、SVG、GPU、预算画像与 Profile 裁剪审计套件；公网全站兼容仍属持续演进，不宣称全站点或全量测试已无缺口。

#### M11（v0.3.0）· WebRTC 1.0、内置可移植引擎、外部实时流与实时音频 HAL
- **实现规格**：
  - **可裁剪 WebRTC 1.0 控制平面与内置 C11 引擎（`include/aster/rtc.h`、`runtime/rtc.cmake`、`src/rtc/*`）**：由 `ASTER_RTC_ENABLE` 控制编译（`CUSTOM`/`MCU_MINIMAL`/`EMBEDDED_LITE` 默认 `OFF`，`EMBEDDED_UI`/`DESKTOP_FULL` 默认 `ON`），在 `AsterRtcEngine` 之上暴露 `RTCPeerConnection`、`RTCDataChannel`、`RTCRtpSender`、`RTCRtpReceiver`、`RTCRtpTransceiver`、`RTCSessionDescription`、`RTCIceCandidate` 与 `RTCStatsReport`。同时满足 `NET_ENABLE=ON && TLS_ENABLE=ON` 时自动编译内置可移植 C11 WebRTC 引擎（`ASTER_RTC_BUILTIN_ENABLE=1`）：ICE + STUN、Mbed TLS 4.1.2 DTLS 1.2（含 Extended Master Secret）、带 PSA 密钥缓存的 DTLS-SRTP、RFC 4960/8832 SCTP/DCEP 数据通道（含 §5.2.3 同时 INIT 处理与 `close()` 释放 peer 槽位）、随 `ASTER_RTC_OPUS_ENABLE=ON` 拉取的 BSD-3-Clause `libopus 1.5.2`（支持带内 FEC/PLC，在 `MCU_OPTIMIZE`/`ESP_PLATFORM`/交叉编译下自动切换定点模式）以及 128 ms 低延迟采集环。
  - **外部实时流注册表与低延迟音频 HAL（`include/aster/media.h`）**：新增 `AsterMediaLiveStreamDesc`（`aster-stream://<stream_id>`），支持原生 C SDK、本地摄像头预览或外部流接收器在不开启 WebRTC 时也能直接驱动 `<video>`/`<audio>`；新增 `ASTER_AUDIO_IN_CAP_AEC` 全双工能力标志、全局 `audioOut.flush()`，以及原生 C `media.audioOut.writeB64()` / `media.audioIn.readB64()`（内置 16 kHz → 24 kHz 上采样、Base64 查找表与峰值电平表）。
  - **非阻塞 UDP、实时 WebSocket 与 ESP-IDF TLS 符号隔离（`include/aster/net.h`、`include/aster/websocket.h`、`tools/namespace_tls.py`）**：新增 `AsterUdpTransport`（`aster_udp_configure()` / `aster_udp_get()`）及 POSIX UDP 参考实现（`platform/posix/udp.c`）、WebSocket 自定义握手请求头（`AsterWebSocketConfig.headers`）、每 tick 最多排空 16 块缓冲帧，以及 `ESP_PLATFORM` 下自动添加 `aster_tls4_` 符号前缀以隔离 Aster 私有 Mbed TLS 4.1.2 与 ESP-IDF 内置 Mbed TLS 3.x。
- **验证范围**：
  - 已通过宿主 CTest（核心、WebRTC 控制平面、内置 UDP/DTLS/SRTP/SCTP/Opus 环回、实时协议端到端、媒体、WebSocket 与 Profile 裁剪审计）以及 ESP32-S3 实板端到端验证（全双工本地 AEC + 云端 WebRTC 与 WebSocket 实时语音协议）。

#### M12 · 自研纯 C11 图形、字体排版与脚本引擎底座全线切换（`Roman` + `XFont` + `XJS`）
- **实现规格**：
  - **Cairo/ThorVG + Pixman → 纯 C11 `Roman`（`runtime/graphics.cmake`、`src/graphics/backend_roman.c`、`src/graphics/roman_shadow.c`）**：全套 5 档 `ASTER_PROFILE` 默认开启 `ASTER_BACKEND_ROMAN=ON`，并将 `ASTER_BACKEND_CAIRO` 与 `ASTER_BACKEND_THORVG` 统一默认设为 `OFF`（仅保留作显式开启的历史对照基线）；以纯 C11 Roman 覆盖率实现（`roman_shadow.c`）替代原 `ft_grays_raster` 圆角阴影，并解除跨实例全局 vendor 互斥锁，实现多 `Aster *` 实例无锁并发渲染隔离。
  - **FreeType + HarfBuzz → 纯 C11 `XFont`（`runtime/text.cmake`、`src/text/*`、`tools/compile_font.c`）**：彻底移除 FreeType（FTL/GPLv2）与 C++ HarfBuzz，全量切换至纯 C11 BSD-3-Clause `XFont`（`XFONT_NO_STDLIB_ALLOC=1` 全程走 Aster 预算分配器）：支持按需流式随机读取 SFNT/TTC/TrueType `glyf`/CFF/CFF2/WOFF1/WOFF2、Unicode 18.0.0 字符属性与 NFC 组合、OpenType `GDEF`/`GSUB`/`GPOS` 复杂脚本整形（阿语/印地语/CJK/拉丁/字距/连字/标记定位，`MCU_OPTIMIZE=ON` 下自动启用 `XFONT_LITE` 裁剪整形器）、基于 Roman 的 A8/BGRA（`COLRv0`/`CBDT`）字形光栅化，以及 `.astf` 静态位图字体编译。
  - **QuickJS → 纯 C11 `XJS`（`runtime/document.cmake`、`runtime/builtins.cmake`）**：全套 Profile 与下游卫星工程默认开启 `ASTER_JS_ENGINE=XJS`，实现宿主 `.xjb` 字节码预编译器与目标运行时自包含纯 C11 源码直编（`XJS_ASTER_EMBED=1`，经 `aster_document_dependency_audit` 验证零 libc 堆/时钟符号绕过），同时保留 `-DASTER_JS_ENGINE=QUICKJS` 作为显式对照基线，并清理已由原生 C 接管的死内置脚本目标（`attributes.js`、`cssom.js`）。
- **验证范围**：
  - 已在默认 Release（全量 492 项 CTest：`XJS` `477/492` 对比 `QuickJS` `476/492` 实现 `0` 新增回归）、`MCU_MINIMAL`（20/20 项核心/裁剪审计/脚本/OOM 测试，含 `aster_profile_pruning_audit` 与 `aster_view_range_roman`）、Debug ASan + UBSan（12/12 项 JS/DOM/模块/OOM 测试 + 16/16 项字体/图形测试）、`XJS` 独立 `make check WITH_REGEXP=1` 以及下游 `Spica` / ARMv7 `linux-fbdev` 交叉编译上验证通过。

---

## 后续演进路线

### 核心底座全自研收敛与内置绑定原生化（`XJS`、`Roman`、`XFont`）

- **已全线切换（`Cairo/ThorVG + Pixman → Roman`、`FreeType + HarfBuzz → XFont` & `QuickJS → XJS`）**：所有默认构建与裁剪档位现已全线运行于自研纯 C11 BSD-3-Clause 图形引擎（`Roman`）、字体/排版引擎（`XFont`）与脚本引擎（`XJS`），统一收归 Aster 实例硬内存预算管理。
- **下一步纯 C11 深化收敛**：将纯透传类 Web/DOM/CSSOM/`aster.emb` 内置 JS 包装层逐步下沉为原生 C 类表，并将异步流/Promise 状态机类内置脚本由 Realm 启动急切求值改为首次访问懒加载 getter，同时推进原生 XJS 与 PBT `NATV` 发射器融合。

### Short-term（`v0.3.x` · 质量收口与双嵌入场景闭环）

- **内核质量清债与纯 C11 底座深化**：逐项清零 v0.2.0 测试矩阵已知失败（文档生命周期、字体、Canvas pattern、受限内存压测、布局兼容）；为 `ENABLE_IFRAME`、`Roman` SIMD/分块快路径、`XFont` 复杂脚本整形与脚本引擎补齐 ASan/UBSan 及 OOM 长稳压测（按需使用可选 Cairo/ThorVG 基线做像素对照）。
- **主机应用内嵌与轻量无头浏览器闭环**：完成 4 套桌面配置真实实测并接入离线发布门禁（`tests/modern_web/round3_release_gate.py`），持续收口重型 SPA 协作式回合调度；将 `Meditation` + `accessibility.h` 语义树快照 + `Remote Inspector`（`Inspector.aiSnapshot`）沉淀为面向桌面内嵌、AI Agent 与轻量无头渲染的标准宿主范式（含多实例隔离与 OOM/超时自恢复）。
- **真实板级卫星生态与硬件在环闭环**：收口 MCU 实板交互与并发内存硬指标（定高虚拟列表行池、安全重叠像素复用，以及 UI + Wi-Fi/BLE + 音频并发内部 SRAM/DMA 水位）；闭环嵌入式 Linux `ASTER_GPU` 的 **DRM/GBM/Wayland 零拷贝 `DMA-BUF` 直呈**、`media.h` 实板硬件编解码/音频长稳回归及 DFPS 功耗/延迟剖析。

### Mid-term（`v0.4.0` · 安全分发、嵌入式调试与按需扩展）

- **二进制签名与差分热更新**：完善 PBT 规范已预留的 `Ed25519` 签名校验、面向 `.astp` / `.pbt` 的差分增量更新与可回滚机制，并强化开发态热重载/Inspector 与生产态固件的编译期隔离。
- **Remote Inspector 嵌入式传输与遥测扩展**：基于 `include/aster/inspector.h` 补齐 MCU UART/USB-CDC/RTT 传输适配，并在 DevTools 中扩展 DFPS、GPU、Media ABI 与堆/PSRAM 水位实时遥测面板。
- **按需 Web 与宿主对接**：将 `SubtleCrypto` 从 `digest()` 扩展至实际密钥/加解密/签名子集，打通 `accessibility.h` 语义树在宿主辅助功能与自动化场景的消费（多设备发现、配对授权、联动与 `SubView` 隔离归属下游 AsterOS 系统层，不进入内核）。

### Long-term（`v0.5.0` → Beta ABI 冻结与生态扩展）

- **公开 C11 ABI 冻结审查**：在进入 Beta 前系统审计并稳定 `aster.h`、`emb.h`、`ring.h`、`media.h`、`acc2d.h`、`gpu.h`、`inspector.h`、`accessibility.h` 等公开契约。
- **GPU 高级矢量与离屏管线**：按产品需求扩展 `ASTER_GPU` 原生曲线光栅化、`OffscreenCanvas` 与多通道 SVG/CSS 滤镜图。
- **跨框架开放静态化生态**：将 SLOT ABI、`--aster-*`、PBT 与配套前端构建工具（`shezw/aster-tools`）演进为面向主流前端框架及 AI 代码生成工具的开放中间契约。
- **远期保留池（Beta 稳态后再评估）**：CSS 3D（`perspective`、`preserve-3d`）与 3D 图层排序合成、以及受内存预算约束的轻量化 WebGL 子集。

---

## 未决事项（Undecided）

- **Web Workers**：目前尚未形成明确态度（未决）。多核嵌入式 Linux 场景下可选编译开关（`WORKER_ENABLE`）有一定生态与防阻塞价值，但单核/极小内存 MCU 更适合通过 C 层异步 Provider 与 `AsterRing` 承担重计算。

## 暂未规划与明确非目标

- **暂未规划（不永久排除）**：**WebAssembly（Wasm）** 当前没有开发计划。
- **明确非目标（Non-Goals）**：
  - 完整的桌面/移动多标签浏览器壳（浏览器 UI、插件体系、多进程标签隔离）。
  - 历史 Quirks 兼容包袱与旧非 UTF-8 编码嗅探。
  - 将特定操作系统 API 或具体芯片厂商 SDK 硬编码进 Aster 内核。
