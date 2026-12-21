# 核心与平台契约 C11 API（`aster.h`）

[English](../../../api/embedded/core-platform.md) | 简体中文

头文件：`include/aster/aster.h` · CMake 目标：`aster`

所有运行时调用均须在实例的**所属线程（owner thread）**执行；该头文件中不包含任何 POSIX、SDL 或 RTOS 平台类型。

## `AsterPlatform` 回调契约

| 回调 / 字段 | 必需 | 用途与生命周期 |
| --- | :-: | --- |
| `allocate` / `deallocate` | 是 | 运行时及全部第三方库共用的底层堆分配器。 |
| `now_ns` | 是 | 单调纳秒时钟（亦作为 `AsterInput` 的时间戳域）。 |
| `file_open` / `file_read_at` / `file_close` | 是 | 目录与 `.astp` 包的随机读文件 I/O；允许短读，需通过 `*read` 返回实际字节数。 |
| `wake` | 推荐 | 跨线程或中断上下文向宿主队列投递工作后的线程安全唤醒回调。 |
| `file_map` | 可选 | ROM/XIP 只读零拷贝视图指针，需保持有效至 `file_close`。 |
| `file_mmap_ro` / `file_munmap` | 可选 | 按需分页二进制包（PBT）的只读文件映射钩子；无 OS `mmap` 的平台置 `NULL`。 |
| `wall_time_ms` / `timezone_offset_minutes` | 可选 | 墙钟毫秒与本地 UTC 偏移（西为正，单位分钟），供 `Date` 与 TLS 证书校期使用。 |
| `random_bytes` | 可选\* | 密码学安全随机字节源。**TLS 握手、XML 哈希盐、`crypto.getRandomValues()` 与 `crypto.randomUUID()` 必需**。 |
| `clipboard_write_text` / `clipboard_read_text` | 可选 | 纯文本 UTF-8 剪贴板写入与有界读取钩子（内核限制粘贴读取上限 64 KiB；缓冲区不足时填 `*length` 并返回 `ASTER_LIMIT`）。 |
| `device_pixel_ratio`、`screen`、`identity`、`platform_name` | 可选 | 显示倍率、`window.screen`、User-Agent（`os`/`architecture`/`form_factor`/`device_family`）与 `navigator.platform`。 |
| `parallel_workers` / `parallel_for` | 可选 | 宿主多核同步分叉合并调度（调用线程为 worker 0）；置 `NULL` 则单线程执行。 |
| `sync`（`AsterSyncOps`） | 可选\* | 平台托管的同步原语（`create`/`destroy`/`lock`/`unlock`，可选 `try_lock`、`read_lock`/`read_unlock`）。**`parallel_workers > 1` 时必需**。 |

## 平台同步契约（`AsterSyncOps`）

Aster 绝不将锁状态内嵌在 `struct Aster` 中（MCU 场景下其常位于缺乏跨核全局独占监视器的外置 PSRAM），所有锁体内存与放置策略完全由平台通过不透明 `void *` 句柄掌控：

| `AsterLockKind` | 语义约定 | 平台不支持时的自动降级 |
| --- | --- | --- |
| `ASTER_LOCK_MUTEX` | 非递归阻塞互斥锁；允许跨 `allocate()`/`deallocate()` 持有；绝不在中断中使用。 | `parallel_workers > 1` 时必需。 |
| `ASTER_LOCK_FAST` | 微秒级短临界区锁（持有期间不分配内存、不调回调；如 `os_unfair_lock`、内部 SRAM 自旋锁）。 | `create()` 返回 `NULL` 时自动降级为 `ASTER_LOCK_MUTEX`。 |
| `ASTER_LOCK_RW` | 读写锁（`lock`/`unlock` 为独占写锁，`read_lock`/`read_unlock` 为共享读锁）。 | `create()` 返回 `NULL` 时降级为 `ASTER_LOCK_MUTEX`；省略 `read_lock`/`read_unlock` 时退化为独占 `lock`/`unlock`。 |

- **Fail-Closed 保护**：当配置了 `parallel_workers > 1` 与 `parallel_for`，但 `sync`（`create`/`destroy`/`lock`/`unlock`）缺失或锁创建失败时，Aster 自动将有效并发度钳回 `1`，不会无锁裸跑。
- **单线程宿主**（`parallel_workers <= 1`）无需填写 `sync`，零锁开销。

## `AsterConfig` 与 `AsterPolicy`

> **v0.2.0 ABI 与重编译说明：** `AsterConfig` 在末尾新增了 `scrollbar_mode` 与 `classic_scrollbar_width` 字段。从 v0.1.0 升级时，务必使用 `aster_config_init(&cfg)` 初始化结构体，并使用更新后的 `include/aster/aster.h` **重新编译**所有 C/C++ 调用方。

```c
AsterConfig cfg;
aster_config_init(&cfg);                 /* 默认：8 MiB 预算、60 FPS、覆盖式滚动条、全部策略为 true */
cfg.platform = my_platform;              /* 回调与上下文须覆盖整个实例生命周期 */
cfg.memory_limit = ASTER_STANDARD_MEMORY_LIMIT; /* 16 MiB（或 ASTER_DEFAULT_MEMORY_LIMIT 8 MiB / SIZE_MAX） */
cfg.reserved_bytes = 512u * 1024u;       /* 扣除静态区与栈预留 */
cfg.policy = (AsterPolicy){
    .local_files = true,
    .network = false,
    .remote_resources = false,
    .remote_to_local = false,
    .emb = true,
};
cfg.fps_tier = ASTER_FPS_60;             /* 离散 DFPS 档位（0..120 或 ASTER_FPS_MAX） */
cfg.allow_script_fps_control = true;     /* 设为 false 表示仅允许宿主/OS 控频 */
cfg.disable_page_text_selection = true;  /* 适合触摸屏 HMI 禁用误拖选 */
cfg.user_agent_override = NULL;          /* 可选可打印 ASCII UA 覆盖（<= 255 B） */
cfg.scrollbar_mode = ASTER_SCROLLBAR_OVERLAY; /* 或 ASTER_SCROLLBAR_CLASSIC（可选开启） */
cfg.classic_scrollbar_width = 0;         /* 0 表示经典模式默认 15 CSS px；显式范围 1..64 */
```

- `aster_create()` 会校验 `scrollbar_mode`（`ASTER_SCROLLBAR_OVERLAY` 或 `ASTER_SCROLLBAR_CLASSIC`）及 `classic_scrollbar_width <= 64`，非法值返回 `ASTER_INVALID`。

## 内存预算档位与构建内省

Aster 提供显式内存档位常量，以及运行期与编译期能力查询接口：

- `ASTER_DEFAULT_MEMORY_LIMIT`（`8 MiB`）——受限 MCU / 嵌入式基线。
- `ASTER_STANDARD_MEMORY_LIMIT`（`16 MiB`）——标准嵌入式档位。
- `> 16 MiB` 或 `SIZE_MAX`——桌面档位。

```c
AsterBudgetTier tier = aster_budget_tier(aster);
/* ASTER_BUDGET_TIER_CONSTRAINED (<= 8 MiB)
 * ASTER_BUDGET_TIER_STANDARD    (> 8 MiB && <= 16 MiB)
 * ASTER_BUDGET_TIER_DESKTOP     (> 16 MiB 或 SIZE_MAX) */

AsterBuildInfo info = aster_build_info();
/* info.profile: "MCU_MINIMAL" | "EMBEDDED_LITE" | "EMBEDDED_UI" | "DESKTOP_FULL" | "CUSTOM"
 * info.features: AsterBuildFeatureFlags 位掩码（ASTER_FEATURE_DESKTOP、_MCU_OPTIMIZE、
 *                _CAIRO、_THORVG、_GPU、_SVG、_XML、_NET、_HTTP、_WEBSOCKET、_TLS、
 *                _WOFF2、_WEBP、_BACKDROP、_SYSTEM_INTL、_INDEXED_DB、_EMB、
 *                _INSPECTOR、_CMD_CONSOLE、_PBT_JIT、_HEADLESS_ONLY、_IFRAME）
 * info.audio_tier、info.video_tier、info.max_fps */
```

各子系统（例如 ES 模块图容量上限与文本图像缓存）按实例所属档位自动缩放，所有分配仍受实例分配器统一约束。

## 经典滚动条（可选开启）

默认模式（`ASTER_SCROLLBAR_OVERLAY`）对根视口与元素滚动容器均使用不占布局宽度的覆盖式滚动条。

- 设置 `cfg.scrollbar_mode = ASTER_SCROLLBAR_CLASSIC` 后，**元素滚动容器**（`overflow: scroll`，或内容实际溢出时的 `overflow: auto` / `overflow: overlay`）会预留槽宽（`classic_scrollbar_width == 0` 时为 `15` CSS px，显式范围 `1..64` CSS px）。
- 槽宽预留会相应收缩 `clientWidth` / `clientHeight`，并绘制经典滑槽与可拖动滑块。
- **根视口边界**：两种模式下文档根视口均保持覆盖式滚动，确保窗口 `innerWidth` / `innerHeight` 与视口媒体查询行为一致。
- **POSIX 环境变量覆盖**：`aster_posix_apply_environment(&cfg)` 读取 `ASTER_SCROLLBAR_MODE=overlay|classic` 与 `ASTER_CLASSIC_SCROLLBAR_WIDTH=1..64`（非法值忽略）。

## 核心生命周期、事件循环与资源读取

| 函数 | 签名 / 行为 |
| --- | --- |
| `aster_create` / `aster_close` / `aster_destroy` | 创建、关闭与销毁；`aster_close()` 可在回调中调用，`aster_destroy()` 须在回调外执行。 |
| `aster_memory_stats` / `aster_budget_tier` | 返回 `AsterMemoryStats`（`limit_bytes`、`reserved_bytes`、`live_bytes`、`peak_bytes`、`live_blocks`、`allocation_calls`、`allocation_failures`）与当前 `AsterBudgetTier`。 |
| `aster_build_info` | 返回编译期 `AsterBuildInfo`（`profile`、`features` 位掩码、`audio_tier`、`video_tier`、`max_fps`）。 |
| `aster_allocate` / `aster_reallocate` / `aster_free` | 计入实例预算的堆操作（Aster 返回的序列化字符串须用 `aster_free` 释放）。 |
| `aster_timer_start` / `aster_timer_cancel` | 单次（`interval_ns == 0`）或周期单调定时器。 |
| `aster_pump` / `aster_pump_for` | 最多运行 `max_tasks` 个任务（及可选 `task_batch_ns` 时间片），清空微任务与动画帧，并通过 `next_delay_ns` 返回下次唤醒等待（`UINT64_MAX` 表示空闲）。原有语义保持不变。 |
| `aster_pump_turn` / `aster_turn_budget_init` / `aster_turn_state_string` | 可选有界协作式回合调度：限制单回合任务数、微任务数与软时间预算，优先响应输入并返回结构化 `AsterTurnReport`。 |
| `aster_mount` | 挂载本地目录或 `.astp`/`.zip` 应用包（每实例一次）。 |
| `aster_set_fps_tier` / `aster_frame_metrics` / `aster_set_fps_observer` | 动态帧率控制、活动度与分阶段耗时遥测及同步切档回调，详见 [动态帧率 DFPS API](dynamic-fps.md)。 |
| `aster_resource_open` / `read` / `seek` / `size` / `close` / `aster_resource_load_stats` | 随机读取资源（原生文件与 ZIP `STORE` 条目支持 `seek`）及实时在途资源统计（`active`/`started`/`completed`）。 |
| `aster_user_agent` / `aster_status_string` | 获取稳定的 UA 字符串（≤ 255 B；默认 `Aster/<ver>`，可通过 `AsterConfig.user_agent_override` 覆盖）及可读状态名。 |

## 可选单回合脚本预算（`aster_pump_turn`）

重脚本页面容易出现微任务风暴或长定时器链。宿主可按需切换至 `aster_pump_turn()`，在不改变 `aster_pump()` / `aster_pump_for()` 默认行为的前提下，约束单回合耗时并优先保障输入与渲染响应。

```c
AsterTurnBudget budget;
aster_turn_budget_init(&budget); /* max_tasks=64, max_microtasks=0, time_budget_ns=0, prioritize_input=true */
budget.time_budget_ns = 4000000ull; /* 4 ms 软时间预算 */
budget.max_microtasks = 128;        /* 可选单回合微任务上限（0 = 不限） */

AsterTurnReport report = {0};
AsterTurnState state = aster_pump_turn(aster, &budget, &report);
if (state == ASTER_TURN_YIELDED) {
    /* 剩余工作按 FIFO 保留在队列中；可通过 report.pending 检查待处理类型：
     * ASTER_TURN_PENDING_MICROTASKS | _TASKS | _RENDER | _INPUT | _IDLE */
}
```

- **返回状态（`AsterTurnState`）**：`ASTER_TURN_COMPLETE`、`ASTER_TURN_YIELDED`、`ASTER_TURN_LIMIT`（触发硬脚本执行上限）、`ASTER_TURN_CLOSED`、`ASTER_TURN_BUSY`、`ASTER_TURN_ERROR`。
- **回合报告（`AsterTurnReport`）**：`state`、`status`、`pending`、`tasks_run`、`microtasks_run`、`inputs_run`、`elapsed_ns`、`max_input_latency_ns`、`next_delay_ns`、`had_script_exception`。
- **关键约束**：
  - `budget->max_tasks` 须 `>= 1`（传 `0` 或 `NULL` 返回 `ASTER_TURN_ERROR` 与 `ASTER_INVALID`）。
  - 软时间预算**不会中断**正在执行的同步 JS 调用帧，只在任务或微任务边界主动让出；防死循环硬中断仍由 `AsterScriptConfig.execution_limit_ns` 控制。
  - `prioritize_input == true` 时，队列中的输入事件优先于让出及低优先级任务执行，且每回合至少推进一个工作单元。
  - 主动让出不会丢弃队列工作（`ASTER_TURN_YIELDED` 时 `report.status == ASTER_OK` 且 `report.next_delay_ns == 0`）。

## 最小宿主主循环示例

```c
Aster *aster = NULL;
if (aster_create(&cfg, &aster) != ASTER_OK) return 1;
if (aster_mount(aster, "/opt/app/panel.astp") != ASTER_OK) return 1;

while (running) {
    drain_host_queues(aster);            /* 在所属线程消费中断/跨线程队列 */
    uint64_t next_delay_ns = UINT64_MAX;
    aster_pump_for(aster, 32, 8000000ull, &next_delay_ns);
    render_if_needed();                  /* 见 文档 / 脚本 / 视图与输入 API */
    host_wait_until(next_delay_ns);      /* 可被 AsterPlatform.wake() 提前唤醒 */
}

aster_close(aster);
aster_destroy(aster);
```
