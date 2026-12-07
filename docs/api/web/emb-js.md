# Embedded Bridge (`aster.emb` & `AsterRing`) — JavaScript / TypeScript Quick Reference

English | [简体中文](../../zh-CN/api/web/emb-js.md) · TypeScript Definitions: [`aster-emb.d.ts`](../aster-emb.d.ts)

Available on `globalThis.aster?.emb` when compiled with `-DEMB_ENABLE=ON` and permitted by `AsterPolicy.emb = true` (independent of `NET_ENABLE`).

## Core Rules & Architecture Boundaries

1. **Four L0 Primitives**:
   - **Invoke**: `await handle.method(args, { signal })` (async `Promise` with `AbortSignal`) or `handle.callSync(method, args)` / domain `*Sync` helpers (zero-promise sync-only fast path).
   - **State**: `handle.snapshot()` returns the latest coalesced state snapshot with zero backlog.
   - **Event**: `const off = handle.on(DomainEvent.X, cb, filter)` subscribes to discrete events and returns an unsubscribe callback.
   - **Ring**: `const ring = handle.openRing(source, opts)` opens a budgeted lock-free SPSC `AsterRing` for high-rate sampling or lossless byte streams.
2. **Typed Runtime Enums (TS + Runtime Parity)**: Every standard event name, error code, ring policy, sample format, and BLE characteristic property is exposed both as a TypeScript string `enum` in [`aster-emb.d.ts`](../aster-emb.d.ts) and as a frozen runtime object on `aster.emb` (`ErrorCode`, `RingOverflow`, `RingFormat`, `BleProperty`, `BleEvent`, `BtEvent`, `WlanEvent`, `UartEvent`, `I2cEvent`, `SpiEvent`, `GpioEvent`, `InputEvent`, `PowerEvent`, `ImuEvent`). User `custom("ns")` namespaces remain open strings.
3. **Media Boundary**: Audio capture/playback, video codecs, and camera pipelines belong to the dedicated Media layer rather than `aster.emb` standard domains; hardware bring-up probes can attach temporarily via `aster.emb.custom("mic_probe")` or `adc`.
4. **Error Model**: Failed calls reject or throw `aster.emb.Error` (`AsterEmbError`) with `.code` (`aster.emb.ErrorCode.*`) and `.nativeCode`: `OK`, `INVALID_ARG`, `UNSUPPORTED`, `DENIED`, `NOT_FOUND`, `BUSY`, `TIMEOUT`, `IO_ERROR`, `PIN_CONFLICT`, `DISCONNECTED`, `CANCELLED`, `OUT_OF_MEMORY`, `CLOSED`, `LIMIT`, `INTERNAL`.

## 15 Standard Domains + First-Class `custom(ns)`

Single-instance peripherals lazily open via `aster.emb.<domain>`; multi-instance devices (e.g., `uart2`) use `aster.emb.open(name)`; product-specific firmware services use `aster.emb.custom(namespace)`. Inspect compiled domains and registered providers via `aster.emb.domains()`, `aster.emb.list()`, and `aster.emb.stats()`.

| Domain | Shortcut | CMake Toggle | Standard Methods | Typed Event Enum / Ring |
| --- | --- | --- | --- | --- |
| `ble` | `aster.emb.ble` | `EMB_BLE_ENABLE` | `gattServe`, `setCharValue`, `adv`, `stopAdv`, `scan`, `stopScan`, `connect`, `disconnect`, `discover`, `read`, `write`, `notify`, `subscribe`, `setMtu`, `status` | `BleEvent` (`AdvFound`, `Connected`, `Disconnected`, `MtuChanged`, `WriteReq`, `ReadReq`, `SubscribeChanged`, `Notify`) |
| `bt` | `aster.emb.bt` | `EMB_BT_ENABLE` | `discoverable`, `scan`, `stopScan`, `pair`, `connect`, `disconnect`, `status` | `BtEvent` (`Found`, `Connected`, `Disconnected`) |
| `wlan` | `aster.emb.wlan` | `EMB_WLAN_ENABLE` | `scan`, `connect`, `disconnect`, `startAP`, `stopAP`, `status` | `WlanEvent` (`Connected`, `Disconnected`, `GotIp`, `ApStaJoined`, `ApStaLeft`) |
| `uart` | `aster.emb.uart` | `EMB_UART_ENABLE` | `configure`, `write`, `read`, `flush`, `status` | `UartEvent` (`Data`, `Error`) / `rx` Ring (`Backpressure`) |
| `i2c` | `aster.emb.i2c` | `EMB_I2C_ENABLE` | `scan`, `readReg`, `writeReg`, `transfer` | `I2cEvent` (`Error`) |
| `spi` | `aster.emb.spi` | `EMB_SPI_ENABLE` | `configure`, `transfer` | `SpiEvent` (`Error`) |
| `gpio` | `aster.emb.gpio` | `EMB_GPIO_ENABLE` | `configure`, `read`, `write`, `readSync`, `writeSync`, `watch`, `unwatch` | `GpioEvent` (`Edge`) |
| `pwm` | `aster.emb.pwm` | `EMB_PWM_ENABLE` | `set`, `stop`, `status` | — |
| `adc` | `aster.emb.adc` | `EMB_ADC_ENABLE` | `configure`, `read`, `readSync` | `samples` Ring |
| `kv` | `aster.emb.kv` | `EMB_KV_ENABLE` | `get`, `set`, `remove`, `keys`, `clear` | — |
| `storage` | `aster.emb.storage` | `EMB_STORAGE_ENABLE` | `read`, `write`, `stat`, `remove`, `list`, `info` | — |
| `display` | `aster.emb.display` | `EMB_DISPLAY_ENABLE` | `setBacklight`, `setPower`, `info` | — |
| `input` | `aster.emb.input` | `EMB_INPUT_ENABLE` | `state`, `info` | `InputEvent` (`Button`, `Touch`) |
| `power` | `aster.emb.power` | `EMB_POWER_ENABLE` | `info`, `sleep`, `reboot` | `PowerEvent` (`Changed`) |
| `imu` | `aster.emb.imu` | `EMB_IMU_ENABLE` | `configure`, `read`, `status` | `ImuEvent` (`Error`) / `samples` Ring (`Overwrite`) |
| `custom` | `aster.emb.custom(ns)` | `EMB_CUSTOM_ENABLE` | `call(method, args)`, `callSync(method, args)` | Open string events + optional Ring |

## `AsterRing` Options & Zero-GC Drain

| Option | Values / Constraints |
| --- | --- |
| `frameBytes` | Bytes per atomic frame (`>= 1`; multiple of 2 for `I16Le`, 3 for `I24Le`, 4 for `I32Le`/`F32Le`). |
| `capacityFrames` | Desired frame count; rounded up to power of two (`>= 2`). |
| `watermarkFrames` | Optional wake threshold (`0` = pure pull synced with `requestAnimationFrame`); pair with `onWatermark(stats)`. |
| `overflow` | `RingOverflow.Overwrite` (waveforms/IMU) · `RingOverflow.DropNew` · `RingOverflow.Backpressure` (lossless UART). |
| `sampleFormat` | `RingFormat.RawU8` · `I16Le` · `I24Le` (3-byte packed, sign-extended into `Int32Array` on drain) · `I32Le` · `F32Le`. |
| `maxBytes` | Hard payload cap (`0` still obeys `AsterConfig.memory_limit`). |

## Examples

### Dynamic BLE GATT Service, Multi-Instance Cancellation & Custom Service
```ts
const { ble, BleEvent, BleProperty, ErrorCode } = aster.emb;

await ble.gattServe({
  services: [{
    uuid: 'FFE0',
    characteristics: [
      { uuid: 'FFE1', properties: [BleProperty.Read, BleProperty.Write, BleProperty.WriteNoRsp] },
      { uuid: 'FFE2', properties: [BleProperty.Notify] },
    ],
  }],
});

const stopBle = ble.on(BleEvent.WriteReq, async (ev) => {
  if (ev.charUuid === 'FFE1') {
    await ble.notify({ charUuid: 'FFE2', data: new Uint8Array([0x06, ev.data.length]) });
  }
});
await ble.adv('Aster-Node');

// Named instance + AbortSignal cancellation
const u2 = aster.emb.open('uart2');
const ac = new AbortController();
setTimeout(() => ac.abort(), 500);
try {
  await u2.read({ maxBytes: 64 }, { signal: ac.signal });
} catch (e) {
  if (e.code === ErrorCode.Cancelled) console.log('Read aborted');
}
u2.close();

// Product-specific custom service (no core changes required)
const board = aster.emb.custom('p1s');
const batt = await board.call('readBattery');
board.close();
stopBle();
```

### Zero-GC `AsterRing` Waveform Consumer (`24-bit` Packed PCM / IMU)
```ts
const { RingOverflow, RingFormat } = aster.emb;
const probe = aster.emb.custom('mic_probe');
const ring = probe.openRing('pcm', {
  frameBytes: 3,               // Compact 24-bit storage (25% less RAM than i32)
  capacityFrames: 4096,
  watermarkFrames: 256,
  overflow: RingOverflow.Overwrite,
  sampleFormat: RingFormat.I24Le,
});

const samples = new Int32Array(512); // Allocated once; zero GC per animation frame
function tick() {
  const { framesRead, droppedDelta, totalDropped } = ring.drainInto(samples);
  if (framesRead > 0) drawWaveform(samples, framesRead, totalDropped);
  requestAnimationFrame(tick);
}
requestAnimationFrame(tick);
```

Implementing the C11 firmware provider side? See [Embedded Bridge & `AsterRing` C API](../embedded/emb-provider.md).
