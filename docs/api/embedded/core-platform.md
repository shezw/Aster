# Core & Platform C11 API (`aster.h`)

English | [简体中文](../../zh-CN/api/embedded/core-platform.md)

Header: `include/aster/aster.h` · CMake target: `aster`

All runtime calls must run on the instance's **owner thread**. No POSIX, SDL, or RTOS headers cross this boundary.

## `AsterPlatform` Callback Contract

| Callback / Field | Required | Purpose & Lifetime |
| --- | :-: | --- |
| `allocate` / `deallocate` | Yes | Backing heap allocator for the entire runtime and all linked third-party libraries. |
| `now_ns` | Yes | Monotonic nanosecond clock (also the timestamp domain of `AsterInput`). |
| `file_open` / `file_read_at` / `file_close` | Yes | Random-access file I/O for directories and `.astp` archives. Short reads are allowed; report actual bytes via `*read`. |
| `wake` | Rec. | Thread-safe host wakeup signal when cross-thread/ISR work is queued. |
| `file_map` | Opt. | Zero-copy read-only pointer for ROM/XIP files; stays valid until `file_close`. |
| `file_mmap_ro` / `file_munmap` | Opt. | Read-only file mapping for demand-paged binary bundles (PBT); leave `NULL` on platforms without OS `mmap`. |
| `wall_time_ms` / `timezone_offset_minutes` | Opt. | Real wall clock & local UTC offset (minutes west of UTC) for `Date` and TLS certificate validity. |
| `random_bytes` | Opt.\* | CSPRNG output. **Required** for TLS handshakes, Expat XML hash salt, `crypto.getRandomValues()`, and `crypto.randomUUID()`. |
| `clipboard_write_text` / `clipboard_read_text` | Opt. | Plain-text UTF-8 clipboard write and bounded read hooks (core caps paste reads at 64 KiB; return `ASTER_LIMIT` with `*length` set to required bytes if capacity is too small). |
| `device_pixel_ratio`, `screen`, `identity`, `platform_name` | Opt. | Display density, `window.screen`, User-Agent (`os`, `architecture`, `form_factor`, `device_family`), `navigator.platform`. |
| `parallel_workers` / `parallel_for` | Opt. | Synchronous fork-join helper across host CPU cores (caller = worker 0); `NULL` runs single-threaded. |
| `sync` (`AsterSyncOps`) | Opt.\* | Platform-owned synchronization primitives (`create`/`destroy`/`lock`/`unlock`, optional `try_lock`, `read_lock`/`read_unlock`). **Required** when `parallel_workers > 1`. |

## Platform Synchronization (`AsterSyncOps`)

Aster never embeds lock state inside `struct Aster` (which often resides in external PSRAM without cross-core exclusive monitors). Multi-core hosts own lock storage via opaque `void *` handles:

| `AsterLockKind` | Semantics | Fallback when Unsupported |
| --- | --- | --- |
| `ASTER_LOCK_MUTEX` | Non-recursive blocking mutex; may be held across `allocate()`/`deallocate()`; never used in ISRs. | Required when `parallel_workers > 1`. |
| `ASTER_LOCK_FAST` | Short non-blocking critical section (no allocation or callbacks while held; e.g. `os_unfair_lock`, internal-SRAM spinlock). | `create()` returns `NULL` -> Aster automatically falls back to `ASTER_LOCK_MUTEX`. |
| `ASTER_LOCK_RW` | Reader-writer lock (`lock`/`unlock` = exclusive writer, `read_lock`/`read_unlock` = shared reader). | `create()` returns `NULL` -> falls back to `ASTER_LOCK_MUTEX`; `read_lock`/`read_unlock == NULL` -> uses exclusive `lock`/`unlock`. |

- **Fail-closed guard**: If `parallel_workers > 1` with `parallel_for != NULL`, but `sync` (`create`/`destroy`/`lock`/`unlock`) is incomplete or core lock creation fails, Aster clamps effective `parallel_workers` to `1` instead of running lockless.
- **Single-threaded hosts** (`parallel_workers <= 1`) leave `sync` zero-initialized with zero lock overhead.

## `AsterConfig` & `AsterPolicy`

> **v0.2.0 ABI & Recompilation Notice:** `AsterConfig` added `scrollbar_mode` and `classic_scrollbar_width` at the end of the struct in v0.2.0. Always initialize `AsterConfig` with `aster_config_init(&cfg)` and **recompile** all C/C++ callers against the updated `include/aster/aster.h` when upgrading from v0.1.0.

```c
AsterConfig cfg;
aster_config_init(&cfg);                 /* Defaults: 8 MiB limit, 60 FPS, overlay scrollbars, all policies true */
cfg.platform = my_platform;              /* Must outlive the Aster instance */
cfg.memory_limit = ASTER_STANDARD_MEMORY_LIMIT; /* 16 MiB (or ASTER_DEFAULT_MEMORY_LIMIT 8 MiB, or SIZE_MAX) */
cfg.reserved_bytes = 512u * 1024u;       /* Static/stack headroom deducted from limit */
cfg.policy = (AsterPolicy){
    .local_files = true,
    .network = false,
    .remote_resources = false,
    .remote_to_local = false,
    .emb = true,
};
cfg.fps_tier = ASTER_FPS_60;             /* Discrete DFPS tier (0..120 or ASTER_FPS_MAX) */
cfg.allow_script_fps_control = true;     /* Set false for OS-only FPS governance */
cfg.disable_page_text_selection = true;  /* Ideal for touchscreen HMIs */
cfg.user_agent_override = NULL;          /* Optional printable ASCII UA override (<= 255 B) */
cfg.scrollbar_mode = ASTER_SCROLLBAR_OVERLAY; /* Or ASTER_SCROLLBAR_CLASSIC (opt-in) */
cfg.classic_scrollbar_width = 0;         /* 0 -> 15 CSS px when classic; explicit 1..64 */
```

- `aster_create()` validates `scrollbar_mode` (`ASTER_SCROLLBAR_OVERLAY` or `ASTER_SCROLLBAR_CLASSIC`) and `classic_scrollbar_width <= 64`; invalid values return `ASTER_INVALID`.

## Memory Budget Tiers & Build Introspection

Aster defines explicit memory tier constants and runtime/compile-time introspection:

- `ASTER_DEFAULT_MEMORY_LIMIT` (`8 MiB`) — Constrained MCU/embedded baseline.
- `ASTER_STANDARD_MEMORY_LIMIT` (`16 MiB`) — Standard embedded tier.
- `> 16 MiB` or `SIZE_MAX` — Desktop tier.

```c
AsterBudgetTier tier = aster_budget_tier(aster);
/* ASTER_BUDGET_TIER_CONSTRAINED (<= 8 MiB)
 * ASTER_BUDGET_TIER_STANDARD    (> 8 MiB && <= 16 MiB)
 * ASTER_BUDGET_TIER_DESKTOP     (> 16 MiB or SIZE_MAX) */

AsterBuildInfo info = aster_build_info();
/* info.profile: "MCU_MINIMAL" | "EMBEDDED_LITE" | "EMBEDDED_UI" | "DESKTOP_FULL" | "CUSTOM"
 * info.features: AsterBuildFeatureFlags bitmask (ASTER_FEATURE_DESKTOP, _MCU_OPTIMIZE,
 *                _CAIRO, _THORVG, _GPU, _SVG, _XML, _NET, _HTTP, _WEBSOCKET, _TLS,
 *                _WOFF2, _WEBP, _BACKDROP, _SYSTEM_INTL, _INDEXED_DB, _EMB,
 *                _INSPECTOR, _CMD_CONSOLE, _PBT_JIT, _HEADLESS_ONLY, _IFRAME)
 * info.audio_tier, info.video_tier, info.max_fps */
```

Subsystems (such as ES module-graph limits and text-image caches) scale within the active tier while remaining accounted inside the instance allocator.

## Classic Scrollbars (Opt-In)

By default (`ASTER_SCROLLBAR_OVERLAY`), Aster renders zero-layout overlay scrollbars on both the viewport and scrollable elements.

- Setting `cfg.scrollbar_mode = ASTER_SCROLLBAR_CLASSIC` reserves layout gutter width (`15` CSS px when `classic_scrollbar_width == 0`, or explicit `1..64` CSS px) on **element scroll containers** (`overflow: scroll`, or `overflow: auto` / `overflow: overlay` when content actually overflows).
- Gutter reservation shrinks `clientWidth` / `clientHeight` and paints a classic track and draggable thumb.
- **Root viewport boundary**: the document viewport remains overlay-scrolled in both modes so window `innerWidth` / `innerHeight` and viewport media queries stay consistent.
- **POSIX environment overrides**: `aster_posix_apply_environment(&cfg)` reads `ASTER_SCROLLBAR_MODE=overlay|classic` and `ASTER_CLASSIC_SCROLLBAR_WIDTH=1..64` (invalid values are ignored).

## Core Lifecycle, Event Loop & Resource Streaming

| Function | Signature / Behavior |
| --- | --- |
| `aster_create` / `aster_close` / `aster_destroy` | Create instance; `aster_close()` may be called inside callbacks, `aster_destroy()` must run outside callbacks. |
| `aster_memory_stats` / `aster_budget_tier` | Returns `AsterMemoryStats` (`limit_bytes`, `reserved_bytes`, `live_bytes`, `peak_bytes`, `live_blocks`, `allocation_calls`, `allocation_failures`) and active `AsterBudgetTier`. |
| `aster_build_info` | Returns compile-time `AsterBuildInfo` (`profile`, `features` bitmask, `audio_tier`, `video_tier`, `max_fps`). |
| `aster_allocate` / `aster_reallocate` / `aster_free` | Instance-budgeted heap helpers (must free serialized strings returned by Aster with `aster_free`). |
| `aster_timer_start` / `aster_timer_cancel` | Monotonic one-shot (`interval_ns == 0`) or repeating host callbacks. |
| `aster_pump` / `aster_pump_for` | Runs up to `max_tasks` (and optional `task_batch_ns` budget), drains microtasks and frame callbacks, and writes `next_delay_ns` (`UINT64_MAX` = idle). Legacy semantics are preserved. |
| `aster_pump_turn` / `aster_turn_budget_init` / `aster_turn_state_string` | Opt-in bounded cooperative turn API: enforces per-turn task, microtask, and soft time budgets with input prioritization and structured `AsterTurnReport`. |
| `aster_mount` | Mounts a local directory or `.astp`/`.zip` package once per instance. |
| `aster_set_fps_tier` / `aster_frame_metrics` / `aster_set_fps_observer` | Dynamic FPS tier control, activity/stage timing telemetry, and synchronous change callbacks. See [Dynamic FPS API](dynamic-fps.md). |
| `aster_resource_open` / `read` / `seek` / `size` / `close` / `aster_resource_load_stats` | Random-access resource reader (`seek` works on native files and ZIP `STORE` entries) and live in-flight resource counters (`active`/`started`/`completed`). |
| `aster_user_agent` / `aster_status_string` | Stable UA string (≤ 255 B; defaults to `Aster/<ver>` or `AsterConfig.user_agent_override`) and human-readable `AsterStatus` names. |

## Opt-In Per-Turn Script Budget (`aster_pump_turn`)

Heavy interactive pages can generate microtask storms or long timer chains. Hosts can opt into `aster_pump_turn()` to bound each pump turn and keep input and rendering responsive without altering `aster_pump()` or `aster_pump_for()`.

```c
AsterTurnBudget budget;
aster_turn_budget_init(&budget); /* max_tasks=64, max_microtasks=0, time_budget_ns=0, prioritize_input=true */
budget.time_budget_ns = 4000000ull; /* 4 ms soft turn budget */
budget.max_microtasks = 128;        /* optional microtask cap per turn (0 = unlimited) */

AsterTurnReport report = {0};
AsterTurnState state = aster_pump_turn(aster, &budget, &report);
if (state == ASTER_TURN_YIELDED) {
    /* Remaining work stays queued in FIFO order; inspect report.pending:
     * ASTER_TURN_PENDING_MICROTASKS | _TASKS | _RENDER | _INPUT | _IDLE */
}
```

- **States (`AsterTurnState`)**: `ASTER_TURN_COMPLETE`, `ASTER_TURN_YIELDED`, `ASTER_TURN_LIMIT` (hard script execution limit tripped), `ASTER_TURN_CLOSED`, `ASTER_TURN_BUSY`, `ASTER_TURN_ERROR`.
- **Report (`AsterTurnReport`)**: `state`, `status`, `pending`, `tasks_run`, `microtasks_run`, `inputs_run`, `elapsed_ns`, `max_input_latency_ns`, `next_delay_ns`, `had_script_exception`.
- **Invariants**:
  - `budget->max_tasks` must be `>= 1` (`0` or `NULL` returns `ASTER_TURN_ERROR` with `ASTER_INVALID`).
  - A soft turn budget **never interrupts** a currently executing synchronous JS call frame; it yields cleanly between tasks or microtask jobs. Hard runaway protection remains `AsterScriptConfig.execution_limit_ns`.
  - When `prioritize_input` is `true`, queued input events run before yielding or further lower-priority tasks, and at least one unit of work completes per turn.
  - Yielding never drops queued work (`ASTER_TURN_YIELDED` sets `report.status == ASTER_OK` and `report.next_delay_ns == 0`).

## Minimal Host Loop Example

```c
Aster *aster = NULL;
if (aster_create(&cfg, &aster) != ASTER_OK) return 1;
if (aster_mount(aster, "/opt/app/panel.astp") != ASTER_OK) return 1;

while (running) {
    drain_host_queues(aster);            /* Translate ISR/IPC messages on owner thread */
    uint64_t next_delay_ns = UINT64_MAX;
    aster_pump_for(aster, 32, 8000000ull, &next_delay_ns);
    render_if_needed();                  /* See Document, Script, View & Input API */
    host_wait_until(next_delay_ns);      /* Woken early by AsterPlatform.wake() */
}

aster_close(aster);
aster_destroy(aster);
```
