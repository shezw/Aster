# Device Provider v3 — C11 Driver API

English | [简体中文](../../zh-CN/api/embedded/device-provider.md)

Headers: `include/aster/device.h`, `include/aster/device_methods.h` · ABI Major: `ASTER_DEVICE_ABI_MAJOR` (`3`)

Aster manages device registration, typed dispatch, bounded request queues, atomic state snapshots, and JS projection. Your firmware/host driver implements only the hardware callbacks you support.

## Provider Contract Rules

1. **Owner-thread boundary**: All `aster_device_*` calls run on Aster's owner thread. ISR or vendor SDK threads push completion/RX records to a host queue and call `AsterPlatform.wake()`.
2. **Initialize ABI headers**: Always start structs with `ASTER_DEVICE_OPS_INIT` and `ASTER_DEVICE_DESCRIPTOR_INIT`.
3. **Only populate supported hooks**: `open` and `close` are required. Provide `cancel` if you expose any async hook; provide `watch` + `unwatch` together if you emit dedicated hardware events. Missing hooks never appear on the JS device object.
4. **Ownership & Lifetime**: `aster_device_register_driver()` copies name, metadata, initial state, and ops table. `context` ownership transfers **only on `ASTER_OK`** and is freed via optional `ops.destroy`.
5. **Zero-allocation atomic snapshots**: Configure `state_capacity` and `state_bytes` on registration; `aster_device_publish(aster, reg_id, fields)` atomically swaps double-buffered arenas without allocating. Stale `registration_id` tokens cannot overwrite a re-registered device of the same name.
6. **Backpressure**: `aster_device_emit()` copies into reserved subscription slots and returns `ASTER_LIMIT` when full (no unbounded queues, no silent overwrites).

## Core C Entry Points

| Function | Purpose |
| --- | --- |
| `aster_device_configure(aster, &limits)` | Set bounded limits for devices, handles, requests, subscriptions, event slots, payload bytes, default timeout. |
| `aster_device_register_driver(aster, &desc, &reg_id)` | Register a driver instance; returns generation token `reg_id` for `publish()`. |
| `aster_device_unregister(aster, name)` | Cancels pending requests/subscriptions, closes handles, calls `ops.destroy`. |
| `aster_device_complete(aster, req_id, status, val, buf, len)` | Complete an accepted async request on the owner thread. |
| `aster_device_emit(aster, sub_id, val, buf, len)` | Push a dedicated hardware event (e.g., `ASTER_UART_DATA`, `ASTER_CAN_FRAME`). |
| `aster_device_publish(aster, reg_id, fields)` | Atomically replace the device's dynamic state snapshot (`statechange`). |
| `aster_device_event_encode` / `decode` / `replay` | Portable `ADE1` binary event recording & deterministic replay. |

## Minimal UART Provider Example

```c
#include <aster/device.h>

static AsterStatus uart_open(void *ctx, Aster *a, void **h) { (void)a; *h = ctx; return ASTER_OK; }
static void uart_close(void *ctx, void *h) { (void)ctx; (void)h; }
static void uart_cancel(void *ctx, void *h, uint64_t req_id) { (void)ctx; (void)h; (void)req_id; }

static AsterStatus uart_write_async(void *ctx, void *h, uint64_t req_id,
                                    const void *bytes, size_t len, uint64_t timeout_ns) {
    (void)h; (void)timeout_ns;
    /* Start nonblocking hardware TX; later on owner thread call:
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

For the 14 peripheral classes (`ops.extra.<kind>`) and per-method CMake flags, see `include/aster/device_methods.h` and [CMake Build Profiles](cmake-profiles.md).
