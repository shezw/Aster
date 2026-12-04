# Device Provider v3 —— C11 驱动接入 API

[English](../../../api/embedded/device-provider.md) | 简体中文

头文件：`include/aster/device.h`、`include/aster/device_methods.h` · ABI 主版本：`ASTER_DEVICE_ABI_MAJOR`（`3`）

Aster 负责设备注册表、类型化派发、有界请求队列、原子状态快照与 JS 自动投影；固件/宿主驱动只需实现产品真实支持的硬件回调。

## Provider 契约规则

1. **单所属线程边界**：所有 `aster_device_*` 调用必须在 Aster 所属线程执行；ISR 或厂商驱动线程通过宿主队列转交完成/接收记录并触发 `AsterPlatform.wake()`。
2. **初始化 ABI 头部**：结构体必须用 `ASTER_DEVICE_OPS_INIT` 与 `ASTER_DEVICE_DESCRIPTOR_INIT` 初始化。
3. **按能力填表**：`open`/`close` 必填；若实现任意异步回调则必填 `cancel`；若发射专属硬件事件则成对填写 `watch`/`unwatch`。未填写的回调不会暴露给 JS。
4. **所有权与生命周期**：`aster_device_register_driver()` 深拷贝名称、元数据、初始状态与操作表。`context` 所有权**仅在返回 `ASTER_OK` 时转移**，并由可选 `ops.destroy` 释放。
5. **零分配原子状态发布**：注册时预留 `state_capacity` 与 `state_bytes`，运行期调用 `aster_device_publish(aster, reg_id, fields)` 在双缓冲区间原子切换，零堆分配；旧 `registration_id` 无法覆盖同名重注册的新设备。
6. **显式背压**：`aster_device_emit()` 写入预留槽位，满槽返回 `ASTER_LIMIT`（不静默丢弃、不无界扩容）。

## 核心 C 接口速查

| 函数 | 用途 |
| --- | --- |
| `aster_device_configure(aster, &limits)` | 设置设备数、句柄数、并发请求、订阅数、事件槽位、单次载荷上限与默认超时。 |
| `aster_device_register_driver(aster, &desc, &reg_id)` | 注册驱动实例并返回用于 `publish()` 的代次令牌 `reg_id`。 |
| `aster_device_unregister(aster, name)` | 取消挂起请求与订阅、关闭会话并调用 `ops.destroy`。 |
| `aster_device_complete(aster, req_id, status, val, buf, len)` | 在所属线程提交异步请求完成结果。 |
| `aster_device_emit(aster, sub_id, val, buf, len)` | 投递专属硬件事件（如 `ASTER_UART_DATA`、`ASTER_CAN_FRAME`）。 |
| `aster_device_publish(aster, reg_id, fields)` | 原子替换整份动态状态快照（触发合并后的 `statechange`）。 |
| `aster_device_event_encode` / `decode` / `replay` | 可移植 `ADE1` 二进制事件编码与确定性回放。 |

## 最小 UART 驱动注册示例

```c
#include <aster/device.h>

static AsterStatus uart_open(void *ctx, Aster *a, void **h) { (void)a; *h = ctx; return ASTER_OK; }
static void uart_close(void *ctx, void *h) { (void)ctx; (void)h; }
static void uart_cancel(void *ctx, void *h, uint64_t req_id) { (void)ctx; (void)h; (void)req_id; }

static AsterStatus uart_write_async(void *ctx, void *h, uint64_t req_id,
                                    const void *bytes, size_t len, uint64_t timeout_ns) {
    (void)h; (void)timeout_ns;
    /* 启动非阻塞硬件发送；完成后在所属线程调用：
     * aster_device_complete(aster, req_id, ASTER_OK, (uint32_t)len, NULL, 0); */
    return board_uart_tx_start(ctx, req_id, bytes, len);
}

AsterStatus register_sensor_uart(Aster *aster, void *board_ctx, uint64_t *reg_id) {
    AsterDeviceOps ops = ASTER_DEVICE_OPS_INIT;
    ops.open = uart_open;
    ops.close = uart_close;
    ops.cancel = uart_cancel;
    ops.uart_write = uart_write_async;

    static const char id_str[] = "board.uart.0";
    AsterDeviceField info[] = {
        { ASTER_DEVICE_ID, ASTER_DEVICE_STRING, 2, "id", sizeof(id_str) - 1, id_str },
    };

    AsterDeviceDescriptor desc = ASTER_DEVICE_DESCRIPTOR_INIT;
    desc.name = "uart.sensor";
    desc.name_len = 11;
    desc.kind = ASTER_DEVICE_UART;
    desc.ops = &ops;
    desc.context = board_ctx;
    desc.information = ASTER_DEVICE_FIELDS(info);
    return aster_device_register_driver(aster, &desc, reg_id);
}
```

其余 14 类外设的扩展表（`ops.extra.<kind>`）与编译裁剪选项详见 `include/aster/device_methods.h` 与 [CMake 裁剪配置](cmake-profiles.md)。
