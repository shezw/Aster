# Dynamic FPS (DFPS) & Unified Frame Pacer (`aster.h`)

English | [简体中文](../../zh-CN/api/embedded/dynamic-fps.md)

Header: `include/aster/aster.h` · JS surface: `globalThis.aster.fps`

Aster provides a unified, phase-locked frame pacer and live activity telemetry, **without embedding a hardcoded frame-rate policy**. The host OS/platform or application decides when to scale up, step down, or pause rendering to balance fluidity against power consumption on embedded devices.

## 1. Discrete FPS Tiers (`AsterFpsTier`)

| Tier | Resolved Hz | Frame Interval | Behavior |
| --- | ---: | ---: | --- |
| `ASTER_FPS_0` | `0` | `UINT64_MAX` | Pauses periodic animations, smooth scroll, and follow-mode `rAF`; input events, timers, and explicit renders still wake immediately. |
| `ASTER_FPS_1` | `1` | `1000 ms` | Ultra-low-power periodic refresh (clocks, gauges, sensor readouts). |
| `ASTER_FPS_5` | `5` | `200 ms` | Low-frequency ambient motion. |
| `ASTER_FPS_10` | `10` | `100 ms` | Power-saving transitions / slow fades. |
| `ASTER_FPS_30` | `30` | `33.33 ms` | Balanced embedded HMI cadence. |
| `ASTER_FPS_60` | `60` | `16.67 ms` | Default tier. |
| `ASTER_FPS_90` | `90` | `11.11 ms` | High-refresh tier (clamped to `ASTER_MAX_FPS`). |
| `ASTER_FPS_120` | `120` | `8.33 ms` | High-refresh tier (clamped to `ASTER_MAX_FPS`). |
| `ASTER_FPS_MAX` | `ASTER_MAX_FPS` | `1e9 / ASTER_MAX_FPS` | Compile-time ceiling (defaults to `120`). |

## 2. Compile-Time Configuration

| CMake / Preprocessor Option | Default | Effect |
| --- | --- | --- |
| `ASTER_MAX_FPS` | `120` | Ceiling Hz (`1..1000`) for `ASTER_FPS_MAX`; any higher tier clamps automatically. |
| `ASTER_FIXED_JS_FRAMES` | `0` | `0` = JS `requestAnimationFrame` follows active dynamic FPS; setting `1\|5\|10\|30\|60\|90\|120\|MAX` hard-locks JS rAF at compile time (`aster_set_js_fps_fixed` returns `ASTER_DENIED`). |

## 3. Host / System C API

- **Startup (`AsterConfig`)**: `fps_tier` (default `ASTER_FPS_60`), `fixed_js_frames` + `fixed_js_fps`, `allow_script_fps_control` (default `true`; set `false` for OS-only control).
- **Runtime Control & Query**:
  - `aster_set_fps_tier(a, tier)` / `aster_get_fps_tier(a)` / `aster_get_fps(a)` / `aster_get_frame_interval_ns(a)`
  - `aster_get_js_fps(a)` / `aster_get_js_frame_interval_ns(a)` / `aster_is_js_fps_fixed(a)` / `aster_set_js_fps_fixed(a, fixed, tier)`
  - `aster_fps_max()` / `aster_fps_tier_valid(tier)` / `aster_fps_resolve(tier)` / `aster_fps_interval_ns(tier)` / `aster_fps_parse_tier(text, &tier)`
- **Observer & Telemetry (for External Governors)**:
  - `aster_set_fps_observer(a, cb, ctx)` — Invoked synchronously on both host and script tier changes (ideal for syncing panel refresh rate, TE divider, or touch polling).
  - `aster_frame_metrics(a)` — Returns `AsterFrameMetrics` (`flags` bitmask of `AsterFrameActivityFlags`: `INPUT`, `SCROLL`, `CSS_MOTION`, `RAF`, `UI_MOTION`, `DIRTY`, `VISIBLE`, plus `last_pump_ns`, `last_render_ns`, `last_present_ns`, `last_dirty_pixels`, `frame_count`).
  - `aster_frame_report_present(a, present_ns)` — Host reports actual scanout/present latency.

## 4. Environment Variables & CLI Flags

- **POSIX Environment** (`aster_posix_apply_environment`):
  - `ASTER_FPS=0|1|5|10|30|60|90|120|max`
  - `ASTER_FIXED_JS_FRAMES=follow|off|0|1|5|10|30|60|90|120|max`
  - `ASTER_ALLOW_SCRIPT_FPS=0|1`
- **Host CLI** (`aster_view_demo`, `aster_document`):
  - `--fps <tier>`, `--fixed-js-fps <tier>`, `--deny-script-fps`

## 5. JavaScript API (`globalThis.aster.fps`)

```js
aster.fps.get();       // Current effective FPS in Hz (e.g. 60)
aster.fps.getTier();   // Current tier: 0|1|5|10|30|60|90|120|"max"
aster.fps.set(30);     // true on success; false if host denied script control; throws RangeError if invalid
aster.fps.getJsFps();  // Active rAF Hz (follows get() unless fixed)
aster.fps.isJsFixed(); // Whether JS rAF is locked to a fixed cadence
aster.fps.max;         // Read-only compile-time ceiling (ASTER_MAX_FPS)
aster.fps.MAX;         // "max"
aster.fps.tiers;       // Frozen array of valid tiers
```

## Related Documentation

- [Core & Platform C API (`aster.h`)](core-platform.md)
- [CMake Build Profiles](cmake-profiles.md)
