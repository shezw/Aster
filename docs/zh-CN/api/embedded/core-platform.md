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
| `random_bytes` | 可选\* | 密码学安全随机字节源。**TLS 握手、XML 哈希盐与 `crypto.getRandomValues()` 必需**。 |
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

```c
AsterConfig cfg;
aster_config_init(&cfg);                 /* 默认：8 MiB 预算、256 KiB 单资源上限、16 ms 帧间隔 */
cfg.platform = my_platform;              /* 回调与上下文须覆盖整个实例生命周期 */
cfg.memory_limit = 16u * 1024u * 1024u;  /* 堆硬上限 */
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
```

## 核心生命周期、事件循环与资源读取

| 函数 | 签名 / 行为 |
| --- | --- |
| `aster_create` / `aster_close` / `aster_destroy` | 创建、关闭与销毁；`aster_close()` 可在回调中调用，`aster_destroy()` 须在回调外执行。 |
| `aster_memory_stats` | 返回 `AsterMemoryStats`（`limit_bytes`、`reserved_bytes`、`live_bytes`、`peak_bytes`、`live_blocks`、`allocation_calls`、`allocation_failures`）。 |
| `aster_allocate` / `aster_reallocate` / `aster_free` | 计入实例预算的堆操作（Aster 返回的序列化字符串须用 `aster_free` 释放）。 |
| `aster_timer_start` / `aster_timer_cancel` | 单次（`interval_ns == 0`）或周期单调定时器。 |
| `aster_pump` / `aster_pump_for` | 最多运行 `max_tasks` 个任务（及可选 `task_batch_ns` 时间片），清空微任务与动画帧，并通过 `next_delay_ns` 返回下次唤醒等待（`UINT64_MAX` 表示空闲）。 |
| `aster_mount` | 挂载本地目录或 `.astp`/`.zip` 应用包（每实例一次）。 |
| `aster_set_fps_tier` / `aster_frame_metrics` / `aster_set_fps_observer` | 动态帧率控制、活动度与分阶段耗时遥测及同步切档回调，详见 [动态帧率 DFPS API](dynamic-fps.md)。 |
| `aster_resource_open` / `read` / `seek` / `size` / `close` / `aster_resource_load_stats` | 随机读取资源（原生文件与 ZIP `STORE` 条目支持 `seek`）及实时在途资源统计（`active`/`started`/`completed`）。 |
| `aster_user_agent` / `aster_status_string` | 获取稳定的 UA 字符串（≤ 255 B；默认 `Aster/<ver>`，可通过 `AsterConfig.user_agent_override` 覆盖）及可读状态名。 |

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
