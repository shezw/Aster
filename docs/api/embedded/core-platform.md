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
| `random_bytes` | Opt.\* | CSPRNG output. **Required** for TLS handshakes, Expat XML hash salt, and `crypto.getRandomValues()`. |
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

```c
AsterConfig cfg;
aster_config_init(&cfg);                 /* Defaults: 8 MiB limit, 256 KiB resource limit, 16 ms frame interval */
cfg.platform = my_platform;              /* Must outlive the Aster instance */
cfg.memory_limit = 16u * 1024u * 1024u;  /* Hard heap cap */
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
```

## Core Lifecycle, Event Loop & Resource Streaming

| Function | Signature / Behavior |
| --- | --- |
| `aster_create` / `aster_close` / `aster_destroy` | Create instance; `aster_close()` may be called inside callbacks, `aster_destroy()` must run outside callbacks. |
| `aster_memory_stats` | Returns `AsterMemoryStats` (`limit_bytes`, `reserved_bytes`, `live_bytes`, `peak_bytes`, `live_blocks`, `allocation_calls`, `allocation_failures`). |
| `aster_allocate` / `aster_reallocate` / `aster_free` | Instance-budgeted heap helpers (must free serialized strings returned by Aster with `aster_free`). |
| `aster_timer_start` / `aster_timer_cancel` | Monotonic one-shot (`interval_ns == 0`) or repeating host callbacks. |
| `aster_pump` / `aster_pump_for` | Runs up to `max_tasks` (and optional `task_batch_ns` budget), drains microtasks and frame callbacks, and writes `next_delay_ns` (`UINT64_MAX` = idle). |
| `aster_mount` | Mounts a local directory or `.astp`/`.zip` package once per instance. |
| `aster_set_fps_tier` / `aster_frame_metrics` / `aster_set_fps_observer` | Dynamic FPS tier control, activity/stage timing telemetry, and synchronous change callbacks. See [Dynamic FPS API](dynamic-fps.md). |
| `aster_resource_open` / `read` / `seek` / `size` / `close` / `aster_resource_load_stats` | Random-access resource reader (`seek` works on native files and ZIP `STORE` entries) and live in-flight resource counters (`active`/`started`/`completed`). |
| `aster_user_agent` / `aster_status_string` | Stable UA string (≤ 255 B; defaults to `Aster/<ver>` or `AsterConfig.user_agent_override`) and human-readable `AsterStatus` names. |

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
