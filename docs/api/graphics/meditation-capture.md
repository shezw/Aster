# Meditation Virtual Display, Capture & Console API

English | [简体中文](../../zh-CN/api/graphics/meditation-capture.md)

**Meditation** (`platform/meditation`) simulates a display inside an in-memory pixel buffer while executing the exact same layout, compositor, timer, input replay, and damage pipeline as a physical screen—with zero SDL or window-system dependency.

## 1. Headless Interactive Console & PNG Capture

Build with `-DASTER_HEADLESS_ONLY=ON -DENABLE_CMD_CONSOLE=ON`:

```sh
cmake -S . -B build-meditation -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DASTER_HEADLESS_ONLY=ON -DENABLE_CMD_CONSOLE=ON
cmake --build build-meditation --target aster_view_demo

./build-meditation/runtime/aster --console --viewport 800x480
./build-meditation/runtime/aster --console --app path/to/app --backend cairo
```

### Console Commands & Piping
```js
document.body.innerHTML = '<h1>Hello Aster</h1>'
aster.capture({ path: 'frame.png' })
```

| Command / Option | Behavior |
| --- | --- |
| `aster.capture({ path })` | Host-only console directive (page scripts never gain file-write access). Exports the rendered viewport as RGBA PNG after committing the frame. |
| `.multi` / `.end` / `.cancel` | Multi-line JS input block (up to 64 KiB per command). |
| `.exit` or `Ctrl+D` | Clean exit. Pipe commands via stdin for CI automation (stdout = expression results, stderr = `console.log`). |
| `--ca <roots.pem>` + `--deny-remote-local` | Enable trusted HTTPS/WSS browsing from the console (requires `-DNET_ENABLE=ON -DHTTP_ENABLE=ON -DTLS_ENABLE=ON`). |

## 2. Non-Interactive Replay & Frame Tracing

| CLI Flag | Purpose |
| --- | --- |
| `--meditation --app <dir\|.astp> --frames N --dump out.argb` | Render `N` frames headlessly and dump raw premultiplied ARGB pixels. |
| `--record events.ainp` / `--replay events.ainp` | Record or deterministically replay portable `AIN1` input streams. |
| `--replay-click-targets '.btn' '#submit'` | Resolve CSS selectors dynamically on the live viewport and inject matched click coordinates during timed replay. |
| `--frame-trace trace.bin` | Record every committed frame (`F`) and input event (`I`) with timestamps. |
| `--frame-trace-region x,y,w,h` | Restrict pixel readback/storage in `trace.bin` to a physical sub-rectangle (full-viewport layout/damage stays intact). |
| `--user-agent <str>` / `--desktop-ua` | Set a custom ASCII `User-Agent` override (≤ 255 bytes) or apply the host's built-in desktop-compatible User-Agent string. |
| `--scrollbar-mode overlay\|classic` / `--classic-scrollbar-width <1..64>` | Override scrollbar mode and classic gutter width in CSS px (same semantics as `ASTER_SCROLLBAR_MODE` / `ASTER_CLASSIC_SCROLLBAR_WIDTH`). |
| `--turn-budget-ms <ms>` / `--turn-max-microtasks <n>` / `--no-turn-budget` / `--latency-report` | Configure `aster_pump_turn()` budgets in headless or interactive runs and print exit latency stats. (`--meditation` / `--frames` keep legacy `aster_pump_for()` unless `--turn-budget-ms` or `--turn-max-microtasks` is passed.) |

- **Meditation Inspector Responsiveness**: When running `--meditation --inspector ...`, the host continues polling inspector commands during blocking `<script>` network fetches so `Runtime.quit` and remote inspection stay responsive instead of waiting for fetch timeout.

## 3. C11 Embedding API (`platform/meditation`)

`platform/meditation` is pure C11 with zero window/OS file dependencies:

- `aster_meditation_resize(&target, w, h)` — Allocates a `w × h × 4` byte backing buffer (retaining the old buffer until the new allocation succeeds), usable directly with `aster_view_render_changes()`.
- `aster_meditation_png(&target, write_cb, ctx)` — Streams row-by-row premultiplied-to-straight RGBA conversion compressed with Aster's bundled `miniz` DEFLATE (working memory is one pixel row + compressor, independent of height).
- `aster_meditation_close(&target)` — Frees the virtual display buffer cleanly.
