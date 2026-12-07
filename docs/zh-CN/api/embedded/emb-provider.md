# 嵌入式能力桥接（`emb.h`）与 `AsterRing`（`ring.h`）—— C11 Provider API

[English](../../../api/embedded/emb-provider.md) | 简体中文

头文件：`include/aster/emb.h`、`include/aster/ring.h`、`include/aster/emb_mock.h` · CMake 目标：`aster`（`EMB_ENABLE=ON`）

Aster 统一管理 Provider 注册、计入内存预算的 `AsterEmbValue` 值编组、异步请求取消、事件订阅、`AsterRing` 分配与 QuickJS 绑定（零 OS、无线协议栈与网络依赖）。固件/宿主驱动只需实现自己支持的 `AsterEmbProviderOps` 回调。

## Provider 契约规则

1. **线程模型**：所有 `aster_emb_*` 调用必须在 Aster **所属线程（owner thread）**执行（RTOS 任务或中断上下文通过队列投递到所属线程并调用 `AsterPlatform.wake()`）。仅 `aster_ring_write()` 允许单生产者从 DMA / ISR / RTOS 驱动线程无锁直写。
2. **同步快路径与异步双轨**：
   - 寄存器/GPIO/ADC/KV 等即时操作提供 `ops.call_sync`；当 `ops.call_async == NULL` 时，内核识别为纯同步句柄（`aster_emb_is_sync_only()`），通过 `aster_emb_call_sync_borrowed()` 直通执行、不分配异步请求槽。
   - 非阻塞 I/O 提供 `ops.call_async`（配合 `ops.cancel`），完成后在所属线程调用 `aster_emb_complete()`；若 `call_async` 返回 `ASTER_UNSUPPORTED`，核心自动回退到 `call_sync`。
3. **预算与生命周期安全**：通过 `AsterConfig.policy.emb = true` 启用服务；所有深拷贝的 `AsterEmbValue`、事件载荷与 `AsterRing` 缓冲均计入 `AsterConfig.memory_limit`。调用 `aster_emb_unregister()` 或销毁实例时，自动取消在途请求、关闭句柄与 Ring（触发 `ring_close`）并调用 `ops.destroy`。
4. **Ring 关闭顺序**：驱动在 `ops.ring_close` 返回前**必须**完全停止所有 ISR/DMA 侧的 `aster_ring_write()` 写入。

## 核心 `aster.emb` C 入口（`emb.h`）

| 函数 | 作用 |
| --- | --- |
| `aster_emb_compiled` / `aster_emb_domain_compiled` | 查询 `EMB_ENABLE` 及各 `AsterEmbDomain` 的编译期开关状态。 |
| `aster_emb_limits_init` / `aster_emb_configure` | 配置有界上限（`max_providers`、`max_handles`、`max_pending_requests`、`max_subscriptions`、`max_rings`、`max_ring_bytes`、`max_event_queue`）。 |
| `aster_emb_register` / `aster_emb_register_custom` | 注册标准域或 `CUSTOM` 命名空间 Provider，返回 `reg_id`。 |
| `aster_emb_unregister` | 取消在途请求、关闭关联句柄与 Ring，并触发 `ops.destroy`。 |
| `aster_emb_open` / `open_domain` / `open_custom` / `close` | 从 C 宿主或测试侧打开/关闭句柄。 |
| `aster_emb_call_sync` / `call_sync_borrowed` / `call` | 执行同步快路径或异步请求；异步调用由 `aster_emb_complete()` / `aster_emb_cancel()` 结算。 |
| `aster_emb_publish_state` / `aster_emb_get_state` | 更新并读取合并覆盖的状态快照。 |
| `aster_emb_subscribe` / `unsubscribe` / `emit` / `emit_sub` | 向匹配订阅者（`"*"` 或精确事件名）分发离散事件。 |
| `aster_emb_ring_open` / `ring_get` / `ring_close` | 在预算内分配 `AsterRing` 并触发驱动 `ops.ring_open` / `ops.ring_close`。 |
| `aster_emb_stats` | 读取活跃句柄/请求/Ring 及调用、失败、取消、丢弃计数。 |
| `aster_emb_mock_install` / `aster_emb_mock_register` | 安装桌面/CI 模拟 Provider（`include/aster/emb_mock.h`，`aster_emb_mock` 目标）。 |

## `AsterRing` 无锁 SPSC 接口（`ring.h`）

内部全部使用 32 位 `_Atomic uint32_t` 索引（原生适配 Xtensa LX7 与 Cortex-M33）、2 的幂帧容量（零除法回绕）以及抗撕裂 `ASTER_RING_OVERWRITE` 序号校验：

| 函数 | 线程归属 | 行为说明 |
| --- | --- | --- |
| `aster_ring_config_init` / `aster_ring_create` | Owner | 初始化默认配置并在预算内创建环（`frame_bytes`、`capacity_frames`、`watermark_frames`、`max_bytes`、`overflow_policy`、`sample_format`、可选 `wake`）。 |
| `aster_ring_write(ring, frames, count)` | Producer（ISR/DMA/Task） | 写入整帧；`OVERWRITE` 永不阻塞，`DROP_NEW` 保留旧帧，`BACKPRESSURE` 返回实际写入帧数并累计 `backpressure_count`。 |
| `aster_ring_read(ring, out, max_frames, &res)` | Consumer（Owner） | 原始整帧拷出（最多 2 次连续 `memcpy`），绝不读出撕裂帧。 |
| `aster_ring_drain_i16` / `drain_i32` / `drain_f32` | Consumer（Owner） | 类型化标量拷出；`drain_i32()` 将 3 字节 `ASTER_RING_FMT_I24_LE` 符号扩展为 `int32_t`（环内省 25% RAM）。 |
| `aster_ring_available` / `stats` / `reset` / `destroy` | 快照 / Owner | 查询 `AsterRingStats`（`written/read/dropped/overrun/backpressure/high_watermark`）、清空或停写后销毁。 |

## 最小 C11 自定义 Provider 示例

```c
#include <aster/emb.h>

static AsterStatus p1s_call_sync(void *ctx, AsterEmbHandle *h, const char *method,
                                 const AsterEmbValue *args,
                                 AsterEmbValue *out_res, AsterEmbError *out_err) {
    (void)ctx; (void)h; (void)args;
    if (strcmp(method, "readBattery") == 0) {
        *out_res = aster_emb_val_i64(87);
        return ASTER_OK;
    }
    aster_emb_error_set(out_err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown method");
    return ASTER_UNSUPPORTED;
}

AsterStatus register_p1s_provider(Aster *aster, void *board_ctx, uint64_t *reg_id) {
    AsterEmbProvider p = {
        .name = "p1s",
        .domain = ASTER_EMB_DOMAIN_CUSTOM,
        .custom_namespace = "p1s",
        .is_default = false,
        .ops = {
            .call_sync = p1s_call_sync,
            .destroy = board_destroy_ctx,
        },
        .context = board_ctx,
    };
    return aster_emb_register(aster, &p, reg_id);
}
```

按域裁剪编译选项（`<aster/emb_config.h>`）见 [CMake 裁剪配置](cmake-profiles.md)；JS/TS 侧用法见 [嵌入式能力桥接 JS API](../web/emb-js.md)。
