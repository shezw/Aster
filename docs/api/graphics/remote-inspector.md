# Remote Inspector & Built-in DevTools (`inspector.h`)

English | [简体中文](../../zh-CN/api/graphics/remote-inspector.md)

Header: `include/aster/inspector.h` · CMake switch: `ASTER_INSPECTOR_ENABLE` *(default `OFF`)* · CLI client: `tools/aster_inspect.py`

Built on top of Aster's **Meditation** virtual display and unified event loop, Remote Inspector provides lightweight, zero-third-party-dependency visual debugging and AI-ready performance profiling for headless devices, embedded Linux boards, and desktop development:

- **Native Aster-Hosted Local DevTools Window (Desktop SDL, Zero Screencast)**: In desktop builds (`ASTER_HEADLESS_ONLY=OFF`), pass `--devtools` or press **`F12` / `Cmd+Opt+I` / `Ctrl+Shift+I`** to open a second SDL window (`Aster DevTools`) rendered by Aster itself—**no PNG screencasts, no external browser, no system WebView**. It talks to `AsterInspector` via an in-process QuickJS bridge and draws live box-model highlights, layer borders, damage overlays, and Pick Element directly on the target window.
- **Zero-Install Remote Web DevTools (Headless / Embedded Meditation)**: In `--meditation --inspector tcp://...` mode, open `http://<device-ip>:9229/` in any browser for live dirty-frame screencast streaming, full remote input forwarding (mouse/touch/wheel/keyboard/IME), Elements/Styles/Sources/Application/Layers/Network/Performance/Memory/Console panels, and AI Diagnostics.
- **Zero Overhead When Disabled**: Pure C11 core; when `ASTER_INSPECTOR_ENABLE=OFF`, zero inspector sources, embedded UI bytes, or `aster_inspector_*` / `aster_prof_*` symbols are compiled or linked (enforced automatically by `ctest -R aster_inspector_disabled`).

## 1. Build Switch & Budget Isolation

```sh
# Headless Meditation build with Remote Inspector (no SDL or NET_ENABLE required)
cmake -S . -B build-inspector -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DASTER_HEADLESS_ONLY=ON -DASTER_INSPECTOR_ENABLE=ON
cmake --build build-inspector --target aster_view_demo
```

- **Strict Budget Isolation**: Inspector protocol buffers, node maps, and the 64-frame profiler ring allocate on the **host heap**, never inside the inspected instance's `8 MiB / 16 MiB` `AsterConfig.memory_limit` (reported transparently as `external.inspectorOverheadBytes` in `Memory.getBudget`). Interactive desktop DevTools sessions remain alive on `ASTER_NOMEM` for live OOM inspection.

## 2. Launch Modes & Transports

```sh
# 1. Native dual-window local DevTools (desktop SDL, zero screencast, no port needed)
./build/runtime/aster_view_demo --app ./examples/transform-lab --viewport 800x480 --devtools

# 2. Remote / headless Meditation TCP (serves GET / Web UI, GET /json discovery, RFC 6455 WS & NDJSON on one port)
./build-inspector/runtime/aster --app examples/view-flow --meditation --viewport 800x480 --inspector tcp://127.0.0.1:9229

# 3. Auto-assigned ephemeral port (prints inspector= and devtools= URLs to stderr)
./build-inspector/runtime/aster --app examples/view-flow --meditation --inspector tcp://127.0.0.1:0

# 4. Unix Domain Socket or stdio pipe (ideal for CI and AI agents)
./build-inspector/runtime/aster --app examples/view-flow --meditation --inspector unix:///tmp/aster-inspector.sock
./build-inspector/runtime/aster --app examples/view-flow --meditation --inspector stdio
```

Add `--inspector-pause` to halt before the first frame until a client sends `Runtime.resume`.

## 3. JSON-RPC 2.0 Protocol Domains

| Domain | Key Methods / Events | Purpose |
| --- | --- | --- |
| `Inspector` | `hello`, `subscribe`/`unsubscribe`, **`aiSnapshot`** | Capability handshake, live event streams, and **single-call composite AI diagnostic bundle** (session, page, memory/VRAM, layers, network summary, P50/P95 frames, automatic bottleneck hints). |
| `DOM` | `getDocument`, `querySelector`/`All`, `getBoxModel`, `hitTest`, `setAttribute`, `setText`, `get/setOuterHTML`, `setInnerHTML`, `removeNode` | Bounded DOM tree snapshot, native C11 selector queries (zero JS round-trip), live attribute/HTML editing. |
| `CSS` | `getComputedStyle`, `setInlineStyle`/`CssText`, `getStyleSheets`, `setStyleSheetText` | Cascade styles, `--aster-*` hints, live inline & stylesheet editing. |
| `Layers` | `getTree` | Compositor layer tree (`Base`/`Content`/`Solid`/`Direct`/`ScrollWindow`), cache hit rates, damage reasons. |
| `Network` | `getLog`, `clear`, `getPolicy`, `requestFinished` | Local resource, HTTP(S), `fetch`/`XHR` waterfall & live in-flight status. |
| `Resources` | `listFiles`, `readFile` | Sources Page tree (directory / `.astp` files, DOM assets, read-only source & image preview). |
| `Memory` | `getBudget`, `trim` | Instance 8/16 MiB heap, Acc2D VRAM breakdown, compositor sub-caches, QuickJS heap, external display & inspector overhead. |
| `Profiler` | `enable`, `disable`, `reset`, `getFrames` | Unified 64-frame `ASTER_ACC2D_PROF` structured ring recorder with dynamic toggle & optional JS hotpath deltas. |
| `Page` | `getInfo`, `resize`, `reload`, `navigate`, `capture`, `start/stopScreencast` | Metadata, live viewport/SDL resize, navigation, PNG capture, dirty-frame screencast streaming. |
| `Runtime` | `evaluate`, `resume`, `quit` | Side-effect-safe expression preview (`JS_PrintValueRT`), resume startup pause, clean exit. |
| `Input` | `dispatch` | Remote mouse, touch, wheel, keyboard (with modifiers/repeat), text, IME composition, and focus injection. |
| `Overlay` | `setHighlight`, `setConfig`, `setPickMode`, `nodePicked` | Zero-screencast native box-model/layer/damage overlay and live Pick Element in desktop local mode. |
| `HotReload` | `putFile`, `deleteFile`, `clear`, `status`, chunked upload | Host-heap file-level hot-reload overlay (`aster_overlay_*` in `aster.h`) above directory or `.astp` storage, optional directory persistence via `AsterInspectorTransport.write_file`/`delete_file`, and WebSocket watcher CLI `tools/aster-hotreload.mjs`. |

## 4. Zero-Dependency Developer & AI CLI (`tools/aster_inspect.py`)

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

## 5. Custom Embedded / MCU Transports (`inspector.h`)

`include/aster/inspector.h` and `libaster_inspector.a` have zero POSIX or socket dependencies. Custom Linux or MCU hosts (UART, USB-CDC, RTT) implement `AsterInspectorTransport.send_message`, pass complete inbound JSON messages to `aster_inspector_on_message()` on the owner thread, and call `aster_inspector_on_frame()` after presenting each frame.

## Related Documentation

- [Meditation Capture & Console API](meditation-capture.md)
- [2D Hardware Acceleration ABI (`acc2d.h`)](acc2d-abi.md)
