# Remote Inspector 与内置 DevTools（`inspector.h`）

[English](../../../api/graphics/remote-inspector.md) | 简体中文

头文件：`include/aster/inspector.h` · CMake 开关：`ASTER_INSPECTOR_ENABLE` *（默认 `OFF`）* · CLI 客户端：`tools/aster_inspect.py`

Remote Inspector 建立在 Aster 的 **Meditation** 无屏显示与统一运行模型之上，面向无屏设备、远端嵌入式 Linux 板卡、开发者可视化排查与 AI 辅助性能调优：

- **桌面双窗口零传图本地 DevTools（纯 Aster 自托管）**：桌面构建（`ASTER_HEADLESS_ONLY=OFF`）传 `--devtools` 或在窗口按 **`F12` / `Cmd+Opt+I` / `Ctrl+Shift+I`**，直接弹出由 Aster 自身渲染的第二个独立 SDL 窗口 `Aster DevTools`——**不抓图、不推流、不依赖外部浏览器或系统 WebView**，通过进程内 QuickJS 桥接直连 `AsterInspector`，并将盒模型高亮、图层边框、脏区叠画与 Pick Element 直接绘制/拦截在真实主窗口上。
- **远程 / 无屏 Meditation Web DevTools**：嵌入式无屏设备或 `--meditation --inspector tcp://...` 模式下，浏览器打开 `http://<设备IP>:9229/` 零安装直连，支持脏帧实时 Screencast、完整远端输入透传（Mouse/Touch/滚轮/键盘修饰键/IME）、Elements/Styles/Sources/Application/Layers/Network/Performance/Memory/Console 面板与 AI 诊断。
- **关闭态零开销可完全裁剪**：核心协议纯 C11；`ASTER_INSPECTOR_ENABLE=OFF` 时不编译任何协议源码、内嵌 Web UI 资源或 `aster_inspector_*` / `aster_prof_*` 符号（由 `ctest -R aster_inspector_disabled` 自动审计）。

## 1. 编译开关与内存预算隔离

```sh
# 开启 Remote Inspector（无屏 Meditation 构建，不依赖 SDL 或 NET_ENABLE）
cmake -S . -B build-inspector -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DASTER_HEADLESS_ONLY=ON -DASTER_INSPECTOR_ENABLE=ON
cmake --build build-inspector --target aster_view_demo
```

- **严格预算隔离**：Inspector 协议缓冲、节点映射表与 64 帧性能环全部使用**宿主堆**，绝不占用被测实例的 `8 MiB / 16 MiB` `AsterConfig.memory_limit`，并通过 `Memory.getBudget` 的 `external.inspectorOverheadBytes` 透明披露。交互式桌面会话在触发 `ASTER_NOMEM` 时保持 DevTools 存活，便于现场排查 OOM。

## 2. 启动模式与传输端点

```sh
# 1. 桌面双窗口本地 DevTools（纯 Aster 第二 SDL 窗口，零传图，无需端口）
./build/runtime/aster_view_demo --app ./examples/transform-lab --viewport 800x480 --devtools

# 2. 无屏 / 远程 Meditation TCP（同端口同时服务 GET / Web UI、GET /json 发现、RFC 6455 WS 与 NDJSON）
./build-inspector/runtime/aster --app examples/view-flow --meditation --viewport 800x480 --inspector tcp://127.0.0.1:9229

# 3. 端口 0 自动分配（在 stderr 打印 inspector= 与 devtools= 地址）
./build-inspector/runtime/aster --app examples/view-flow --meditation --inspector tcp://127.0.0.1:0

# 4. Unix Domain Socket 或 stdio 管道（适合 CI 自动化与 AI Agent）
./build-inspector/runtime/aster --app examples/view-flow --meditation --inspector unix:///tmp/aster-inspector.sock
./build-inspector/runtime/aster --app examples/view-flow --meditation --inspector stdio
```

附加 `--inspector-pause` 可在首帧执行前暂停，等待远端发送 `Runtime.resume` 后继续。

## 3. JSON-RPC 2.0 协议域速查

| 域 | 核心方法 / 事件 | 用途 |
| --- | --- | --- |
| `Inspector` | `hello`、`subscribe`/`unsubscribe`、**`aiSnapshot`** | 能力握手、实时事件订阅，以及**面向 AI 调优的单次复合诊断包**（汇总会话、页面、内存/VRAM、图层、网络摘要、P50/P95 帧统计与自动瓶颈提示）。 |
| `DOM` | `getDocument`、`querySelector`/`All`、`getBoxModel`、`hitTest`、`setAttribute`、`setText`、`get/setOuterHTML`、`setInnerHTML`、`removeNode` | 有界 DOM 树快照、原生 C11 选择器查询（零 JS 往返）与实时属性/HTML 热改。 |
| `CSS` | `getComputedStyle`、`setInlineStyle`/`CssText`、`getStyleSheets`、`setStyleSheetText` | 级联样式、`--aster-*` 提示及内联/样式表实时编辑。 |
| `Layers` | `getTree` | 合成器分层树（`Base`/`Content`/`Solid`/`Direct`/`ScrollWindow`）、命中率与脏区原因。 |
| `Network` | `getLog`、`clear`、`getPolicy`、`requestFinished` | 本地资源、HTTP(S)、`fetch`/`XHR` 瀑布与实时在途请求状态。 |
| `Resources` | `listFiles`、`readFile` | Sources 页面资源树（目录/`.astp` 文件、DOM 资产与只读源码/图片预览）。 |
| `Memory` | `getBudget`、`trim` | 实例 8/16 MiB 堆、Acc2D VRAM 分用途统计、合成器子缓存、QuickJS 堆、外部显示缓冲与 Inspector 自身外置开销。 |
| `Profiler` | `enable`、`disable`、`reset`、`getFrames` | 统一 64 帧 `ASTER_ACC2D_PROF` 结构化环，支持动态启停与可选 JS Hotpath 增量。 |
| `Page` | `getInfo`、`resize`、`reload`、`navigate`、`capture`、`start/stopScreencast` | 页面信息、视口/窗口同步缩放、重载/导航、PNG 截屏与按脏帧推流。 |
| `Runtime` | `evaluate`、`resume`、`quit` | 无副作用安全求值预览（`JS_PrintValueRT`）、解除启动暂停与优雅退出。 |
| `Input` | `dispatch` | 远端注入完整鼠标/触控/滚轮/键盘（修饰键与 repeat）/文本/IME 组合与焦点事件。 |
| `Overlay` | `setHighlight`、`setConfig`、`setPickMode`、`nodePicked` | 桌面本地模式直接在真实主窗口绘制盒模型/图层/脏区叠画与 Pick 点选（零传图）。 |
| `HotReload` | `putFile`、`deleteFile`、`clear`、`status`、分片上传 | 宿主堆文件级热更新覆写层（`aster.h` 中的 `aster_overlay_*`），叠加在目录或 `.astp` 存储之上；可选通过 `AsterInspectorTransport.write_file`/`delete_file` 落盘目录，并配套 `tools/aster-hotreload.mjs` 监听同步 CLI。 |

## 4. 零依赖开发者与 AI CLI（`tools/aster_inspect.py`）

```sh
python3 tools/aster_inspect.py --endpoint tcp://127.0.0.1:9229 summary
python3 tools/aster_inspect.py --endpoint tcp://127.0.0.1:9229 dom --depth 4
python3 tools/aster_inspect.py --endpoint tcp://127.0.0.1:9229 set-style '#card' --aster-layer force
python3 tools/aster_inspect.py --endpoint tcp://127.0.0.1:9229 layers
python3 tools/aster_inspect.py --endpoint tcp://127.0.0.1:9229 memory
python3 tools/aster_inspect.py --endpoint tcp://127.0.0.1:9229 prof --watch
python3 tools/aster_inspect.py --endpoint tcp://127.0.0.1:9229 capture /tmp/screen.png
python3 tools/aster_inspect.py --endpoint tcp://127.0.0.1:9229 ai-bundle
```

## 5. 自定义嵌入式 / MCU 传输接入（`inspector.h`）

`include/aster/inspector.h` 与 `libaster_inspector.a` 不依赖 POSIX 或 socket。自定义嵌入式 Linux 或 MCU 宿主（UART / USB-CDC / RTT）只需实现 `AsterInspectorTransport.send_message`，在所属线程将收到的完整 JSON 报文交给 `aster_inspector_on_message()`，每帧呈现后调用 `aster_inspector_on_frame()` 即可。

## 相关文档

- [Meditation 无屏截图与控制台](meditation-capture.md)
- [2D 硬件加速 ABI（`acc2d.h`）](acc2d-abi.md)
