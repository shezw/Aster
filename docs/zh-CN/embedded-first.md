# 嵌入式优先设计

[English](../embedded-first.md) | 简体中文

Aster 面向每一兆内存、每一毫秒启动耗时与每一条外设链路都必须算清账的产品场景。与其把平台依赖藏在 POSIX 或桌面工具包背后，Aster 通过极简、确定性的 C11 契约，让同一份内核无缝运行于裸机/RTOS 固件与嵌入式 Linux 宿主之上。

## 1. 零操作系统假设的平台契约（`AsterPlatform`）

`include/aster/aster.h` 不引入任何 POSIX、Win32、SDL 或 RTOS 头文件。宿主只需填写一张简洁的回调表即可完成接入：

- **必需原语**：`allocate` / `deallocate`、单调时钟 `now_ns`、以及随机读文件回调（`file_open`、`file_read_at`、`file_close`）。
- **可选能力**：`wake`（跨线程/中断唤醒）、`file_map`（Flash/XIP 只读零拷贝视图）、`file_mmap_ro` / `file_munmap`（按需分页 PBT 二进制包映射）、`wall_time_ms` + `timezone_offset_minutes`、`random_bytes`（供 TLS、XML 哈希盐与 `crypto.getRandomValues`）、`clipboard_write_text` / `clipboard_read_text`、`screen` / `device_pixel_ratio`，以及 `parallel_for` + `sync`（`AsterSyncOps` 平台托管锁，支持 `MUTEX`/`FAST`/`RW` 能力自动降级与缺锁 Fail-Closed 钳回单线程）。
- **显式安全策略（`AsterPolicy`）**：按实例独立控制 `local_files`、`network`、`remote_resources`、`remote_to_local` 与 `emb` 权限边界。

## 2. 细粒度编译期裁剪

所有主要子系统以及各个 `aster.emb` 外设域都可在 CMake 配置期彻底裁除，未启用代码不会进入最终固件：

- **Core / Document / View 三层按需组合**：可只编 `aster`（核心+资源+`aster.emb`+网络），可叠加 `aster_html` + `aster_script`（无屏 DOM/JS 运行时），或完整装配 `aster_view` + `aster_graphics`（完整 GUI）。
- **网络栈（默认 `NET_ENABLE=OFF`）**：按需开启 `HTTP_ENABLE`、`WEBSOCKET_ENABLE` 与 `TLS_ENABLE`（Mbed TLS 实例级内存/熵/显式 CA 信任，绝不读取系统证书库）。
- **文档与编解码**：独立开关 `XML_ENABLE`、`SVG_ENABLE`、`BACKDROP_FILTER_ENABLE`、`WOFF2_ENABLE`、`ASTER_HTTP_BROTLI`、`WEBP_ENABLE`、`ASTER_PBT_JIT_ENABLE`、`ASTER_INDEXED_DB`、`ASTER_SYSTEM_INTL`、`ASTER_POSIX_STORAGE`。
- **预置裁剪 Profile 与 `find_package(Aster)`**：通过 `-DASTER_PROFILE=MCU_MINIMAL|EMBEDDED_LITE|EMBEDDED_UI|DESKTOP_FULL` 一键选档（支持单项覆盖），按需调整 `USE_AUDIO_SOLUTION`/`USE_VIDEO_SOLUTION`（`NONE`/`TINY`/`MID`/`FULL`）与 `ASTER_INSPECTOR_ENABLE=OFF|ON`，并支持标准 `cmake --install` 与 `find_package(Aster)`。运行期可通过 `aster_build_info()` 与 `aster_budget_tier()` 查询生效的构建开关与内存档位。
- **单/双图形后端与无窗口模式**：自由选择 Cairo/Pixman、ThorVG 或双开（`ASTER_BACKEND_CAIRO`、`ASTER_BACKEND_THORVG`），`ASTER_HEADLESS_ONLY=ON` 彻底剥离 SDL 依赖。
- **原生 C11 绑定优先与内置 JS 首次访问懒加载**：坚持“尽可能不用内置 JS，除非确有必要”原则（全库仅保留 `15` 份内置脚本）：DOM、XML、SVG、几何与矩阵、观察器、`URLSearchParams`、表单控件、Canvas 2D 与 `aster.emb` Schema 投影全部以纯 C11 原生实现；`aster_script_create()` 冷启动仅求值 `web.js` + `window.js`，其余 13 份异步流/Promise/`Proxy` 状态机内置脚本（`fetch`、`ReadableStream`、`AbortController`、`CSSStyleSheet`、`WAAPI`、`FontFaceSet`、`IndexedDB`、`WebRTC`、`Intl`）全部按首次属性访问懒加载，单实例冷启动节省约 500+ KiB 常驻堆内存。

完整编译选项见 [CMake 裁剪配置 API](api/embedded/cmake-profiles.md)。

## 3. 标准化嵌入式能力桥接（`aster.emb` 与 `AsterRing`）

嵌入式 Web 应用需要安全、低开销的硬件访问，而不是脆弱的手写 JSON 桥接。**`aster.emb`**（`include/aster/emb.h`）与 **`AsterRing`**（`include/aster/ring.h`）提供单一 Schema 驱动、计入内存预算的 C11 Provider 桥接，并自动投影至 JavaScript / TypeScript：

- **四条 L0 原语**：**Invoke**（支持 `AbortSignal` 的异步 `Promise` + 零 Promise 同步快路径 `callSync` / `*Sync`）、**State**（合并覆盖 `snapshot()`）、**Event**（按标准枚举订阅 `on()`）与 **Ring**（`openRing()`）。
- **15 个标准域 + 一等 `custom(ns)`**：覆盖 `ble`（GAP + 动态 GATT）、`bt`、`wlan`、`uart`、`i2c`、`spi`、`gpio`、`pwm`、`adc`、`kv`、`storage`、`display`、`input`、`power`、`imu`，以及零改核接入产品专属能力的 `custom(ns)`；音视频与摄像头管线保持在独立多媒体层边界外。
- **单一 Schema 强枚举与按域裁剪**：由 `tools/emb_catalog.py` 统一生成 [`docs/api/aster-emb.d.ts`](../api/aster-emb.d.ts) 与 `<aster/emb_config.h>`；支持 `-DEMB_<DOMAIN>_ENABLE=ON|OFF` 按域裁剪，`-DEMB_ENABLE=OFF` 时零符号编译。
- **无锁 32 位 `AsterRing` SPSC 通道**：采用零 RMW 单写者加载/存储 `_Atomic uint32_t` 计数（即使外置 PSRAM 缺乏跨核独占监视器亦可安全运行）、2 的幂容量、抗撕裂 `Overwrite` / `DropNew` / `Backpressure` 策略、3 字节紧凑 `I24Le`（省 25% RAM）以及零 GC `drainInto(TypedArray)` 批量消费。

## 4. 模块化媒体 ABI v1、动态帧率 DFPS 与嵌入式交互

- **模块化媒体 ABI v1（`media.h`、`audio_mixer.h`）**：7 大独立可注册 C11 模块（`AudioOut`、`AudioIn`、支持抗锯齿圆角打洞的 `VideoOut`、按优先级路由的 `Decoder`、`Camera`、`TTS`、`ASR`）及面向 MCU 的零分配/零浮点定率整数混音器 `AsterAudioMixer`（`MID`/`FULL` 档约 2.5 KiB SRAM）。
- **动态帧率分级（DFPS）**：9 档宿主/OS/应用可控离散帧率（`0, 1, 5, 10, 30, 60, 90, 120, MAX`），统一相位锁定 CSS 动效、平滑滚动、UI 覆盖层、`ResizeObserver` 与 JS `rAF`（支持 JS 帧率固定锁与 `AsterFrameMetrics` 活动度遥测）。
- **空间焦点、宿主 IME 与外部字体流**：支持十字键/旋钮 2D 空间焦点导航（`ASTER_NAV_SPATIAL`、`ASTER_INPUT_CAP_ROTARY`）、结构化 `AsterImeState`（10 类软键盘意图）、OS 无关 `AsterFontStream` + `register_host_fonts` 及内嵌 8.9 KiB Noto Sans ASCII 回退字体。
- **`MCU_OPTIMIZE` 反向裁剪模式**：开启 `-DMCU_OPTIMIZE=ON`（与 `ASTER_DESKTOP_ENABLE=ON` 互斥）后，除切至全程 FreeType 文字排版与低内存共享字体流缓存外，还会自动反向关闭重型默认项（`ASTER_DESKTOP_ENABLE`、`ASTER_BACKEND_GPU`、`WOFF2_ENABLE`、`ASTER_HTTP_BROTLI`、`WEBP_ENABLE`、`ASTER_PBT_JIT_ENABLE`、`ASTER_SYSTEM_INTL`、`ASTER_POSIX_STORAGE` 均默认 `OFF`）。

## 5. Meditation 无屏模式、控制台与 Remote Inspector

调试嵌入式 UI 无需依赖桌面窗口环境：
- **`Meditation`**（`platform/meditation`）在进程内存缓冲中模拟显示器，布局、合成、输入回放、定时器和脏区提交路径与真实显示宿主完全一致。
- **可裁剪 Remote Inspector 与内置 DevTools（`-DASTER_INSPECTOR_ENABLE=ON`）**：通过 TCP/WS/UDS/stdio 检查 DOM/CSS/Layers/Network/Sources/Application/Memory/Performance（内置 Web DevTools `GET /` 与 `tools/aster_inspect.py`），或在桌面开启纯 Aster 自托管双窗口本地 DevTools（`--devtools` / `F12`，零传图且严格隔离被测实例堆预算）。
- **终端控制台（`-DENABLE_CMD_CONSOLE=ON` + `--console`）**：在终端或管道中直接对运行中的页面执行 JS，检查 DOM/样式并通过 `aster.capture({ path: 'frame.png' })` 导出 PNG。
- **确定性输入与局部帧追踪**：支持 `AIN1` 可移植输入录制回放（`--record` / `--replay`）与局部像素区域追踪（`--frame-trace`、`--frame-trace-region`），便于无桌面 CI 自动化回归。

## 相关 API 速查

- [核心与平台契约 API](api/embedded/core-platform.md) · [动态帧率 DFPS API](api/embedded/dynamic-fps.md) · [CMake 裁剪配置](api/embedded/cmake-profiles.md)
- [`aster.emb` 与 `AsterRing` C API](api/embedded/emb-provider.md) · [模块化媒体 ABI v1](api/embedded/media-abi.md) · [`aster.emb` JS / TS API](api/web/emb-js.md)
- [Meditation 无屏截图与控制台 API](api/graphics/meditation-capture.md) · [Remote Inspector 与 DevTools](api/graphics/remote-inspector.md)
