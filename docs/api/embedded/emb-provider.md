# Embedded Bridge (`emb.h`) & `AsterRing` (`ring.h`) — C11 Provider API

English | [简体中文](../../zh-CN/api/embedded/emb-provider.md)

Headers: `include/aster/emb.h`, `include/aster/ring.h`, `include/aster/emb_mock.h` · CMake target: `aster` (`EMB_ENABLE=ON`)

Aster owns provider registration, budgeted `AsterEmbValue` marshaling, request cancellation, event subscriptions, `AsterRing` allocation, and QuickJS projection (with zero OS, radio-stack, or network dependencies). Firmware/host drivers supply only the `AsterEmbProviderOps` callbacks they support.

## Provider Contract Rules

1. **Thread model**: Every `aster_emb_*` call runs on Aster's **owner thread** (RTOS tasks / ISRs post completions or events to a host queue and invoke `AsterPlatform.wake()`). Only `aster_ring_write()` is single-producer lock-free safe directly from DMA / ISR / RTOS driver threads.
2. **Sync-only fast path vs. async**:
   - Provide `ops.call_sync` for immediate register/GPIO/ADC/KV operations; if `ops.call_async == NULL`, Aster marks the handle sync-only (`aster_emb_is_sync_only()`) and serves `aster_emb_call_sync_borrowed()` without allocating an async request slot.
   - Provide `ops.call_async` (+ `ops.cancel`) for nonblocking I/O, completing on the owner thread via `aster_emb_complete()`. Returning `ASTER_UNSUPPORTED` from `call_async` falls back cleanly to `call_sync`.
3. **Budget & lifecycle safety**: Enable with `AsterConfig.policy.emb = true`. All cloned `AsterEmbValue` payloads, queued events, and `AsterRing` buffers charge `AsterConfig.memory_limit`. Calling `aster_emb_unregister()` or destroying the `Aster` instance automatically cancels pending requests, closes handles/rings (calling `ring_close`), and invokes `ops.destroy`.
4. **Ring shutdown order**: Drivers **must** stop all ISR/DMA `aster_ring_write()` calls before returning from `ops.ring_close`.

## Core `aster.emb` C Entry Points (`emb.h`)

| Function | Purpose |
| --- | --- |
| `aster_emb_compiled` / `aster_emb_domain_compiled` | Query compile-time enablement for `EMB_ENABLE` and each `AsterEmbDomain`. |
| `aster_emb_limits_init` / `aster_emb_configure` | Configure bounded limits (`max_providers`, `max_handles`, `max_pending_requests`, `max_subscriptions`, `max_rings`, `max_ring_bytes`, `max_event_queue`). |
| `aster_emb_register` / `aster_emb_register_custom` | Register a standard-domain or `CUSTOM` namespace provider; returns `reg_id`. |
| `aster_emb_unregister` | Cancels in-flight requests, closes handles/rings, invokes `ops.destroy`. |
| `aster_emb_open` / `open_domain` / `open_custom` / `close` | Open and close handles from C hosts or tests. |
| `aster_emb_call_sync` / `call_sync_borrowed` / `call` | Execute sync fast path or async request; `aster_emb_complete()` / `aster_emb_cancel()` settle async calls. |
| `aster_emb_publish_state` / `aster_emb_get_state` | Replace and read the provider's coalesced state snapshot. |
| `aster_emb_subscribe` / `unsubscribe` / `emit` / `emit_sub` | Dispatch discrete events to matching subscribers (`"*"` or exact event name). |
| `aster_emb_ring_open` / `ring_get` / `ring_close` | Allocate budgeted `AsterRing` channels and notify `ops.ring_open` / `ops.ring_close`. |
| `aster_emb_stats` | Inspect active handles/requests/rings and total/failed/cancelled/dropped counters. |
| `aster_emb_mock_install` / `aster_emb_mock_register` | Install desktop/CI mock providers (`include/aster/emb_mock.h`, `aster_emb_mock` target). |

## `AsterRing` Lock-Free SPSC API (`ring.h`)

Built entirely on 32-bit `_Atomic uint32_t` indices (MCU-friendly on Xtensa LX7 & Cortex-M33), power-of-two frame capacity (zero division wrap), and tear-free `ASTER_RING_OVERWRITE` sequence tracking:

| Function | Thread | Behavior |
| --- | --- | --- |
| `aster_ring_config_init` / `aster_ring_create` | Owner | Initialize defaults and allocate budgeted ring (`frame_bytes`, `capacity_frames`, `watermark_frames`, `max_bytes`, `overflow_policy`, `sample_format`, optional `wake`). |
| `aster_ring_write(ring, frames, count)` | Producer (ISR/DMA/Task) | Writes whole frames; `OVERWRITE` never stalls, `DROP_NEW` preserves old frames, `BACKPRESSURE` returns actual accepted count and increments `backpressure_count`. |
| `aster_ring_read(ring, out, max_frames, &res)` | Consumer (Owner) | Copies raw whole frames (at most two contiguous `memcpy` calls) with zero torn frames. |
| `aster_ring_drain_i16` / `drain_i32` / `drain_f32` | Consumer (Owner) | Typed scalar drains; `drain_i32()` unpacks 3-byte `ASTER_RING_FMT_I24_LE` sign-extended into `int32_t` (25% RAM savings in ring). |
| `aster_ring_available` / `stats` / `reset` / `destroy` | Snapshot / Owner | Inspect `AsterRingStats` (`written/read/dropped/overrun/backpressure/high_watermark`), reset, or free after stopping producer. |

## Minimal C11 Custom Provider Example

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

For per-domain compile trimming (`<aster/emb_config.h>`), see [CMake Build Profiles](cmake-profiles.md); for JS/TS usage, see [Embedded Bridge JS API](../web/emb-js.md).
