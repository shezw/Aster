# Device Access v3 — JavaScript Quick Reference

English | [简体中文](../../zh-CN/api/web/device-js.md)

Available on `globalThis.aster?.device` when compiled with `-DDEVICE_ENABLE=ON` and permitted by `AsterPolicy.devices`. Check `aster.device.apiVersion === 3`.

## Core Rules & Capability Probing

1. **Always probe before calling**: Only methods compiled into the build AND registered by the host C driver exist on a device handle. `typeof dev.write === 'function'` is the canonical check.
2. **Async vs. Sync**: Every method supports an async form returning a cancellable `Promise` (with `.cancel()`) and/or a `Sync` suffix (e.g., `writeSync(...)`) that throws `DeviceError` on failure.
3. **Timeouts & Buffers**: Optional trailing `{ timeout }` is in **milliseconds** (`0` = host default, 5,000 ms). Binary inputs accept `ArrayBuffer` or typed views (`Uint8Array`, respecting `byteOffset`/`byteLength`); binary reads return `Uint8Array`.
4. **State vs. Events**:
   - `dev.info` (`name`, `kind`, `registrationId`, `syncMethods`, `asyncMethods`, `fields`, `values`) is frozen static metadata.
   - `dev.state` (`revision`, `timestamp`, `fields`, `values`) holds the latest atomic snapshot; subscribe to `'statechange'` for coalesced updates.
   - Hardware streams (UART bytes, GPIO edges, CAN frames, BLE notifications) use dedicated event subscriptions and return an unsubscribe function.

## Peripheral Method & Event Matrix (14 Built-in Classes)

| `kind` | Methods (Async + optional `...Sync`) | Dedicated Events (+ `'statechange'`) |
| --- | --- | --- |
| `gpio` | `configure(pin, flags)`, `read(pin)`, `write(pin, level)` | `change` |
| `uart` | `configure(baudRate, format)`, `read(capacity)`, `write(bytes)`, `drain()`, `flush(directions)`, `setSignals(mask, levels)` | `data`, `error` |
| `ble` | `scan()`, `connect(addr, { addressType, timeout })`, `disconnect()`, `discoverServices(cap)`, `discoverCharacteristics(svc, cap)`, `readCharacteristic(h, { capacity, timeout })`, `writeCharacteristic(h, bytes)`, `setNotify(h, enabled)`, `pair()` | `advertisement`, `notification`, `disconnect` |
| `wlan` | `scan()`, `setCredentials(cred)`, `connect(ssid)`, `disconnect()`, `startAP(ssid, ch)`, `stopAP()` | `network` |
| `i2c` | `configure(freq)`, `scan(cap)`, `read(addr, cap)`, `write(addr, bytes)`, `transfer(addr, bytes, cap)`, `recover()` | — |
| `spi` | `configure(freq, mode)`, `read(cs, cap)`, `write(cs, bytes)`, `transfer(cs, bytes)` | — |
| `pwm` | `configure(ch, freq)`, `setDuty(ch, permille)`, `setFrequency(ch, freq)`, `start(ch)`, `stop(ch)` | — |
| `adc` | `configure(ch, bits)`, `read(ch)`, `startSampling(ch, rate)`, `stopSampling(ch)` | `sample` |
| `dac` | `configure(ch, bits)`, `write(ch, code)` | — |
| `can` | `configure(nomRate, dataRate)`, `start()`, `write(id, flags, bytes)`, `read(cap)`, `stop()`, `recover()` | `frame`, `error` |
| `block` | `readBlocks(first, cap)`, `writeBlocks(first, bytes)`, `erase(first, count)`, `sync()` | `media` |
| `kv` | `get(key, cap)`, `set(key, bytes)`, `remove(key)`, `commit()` | — |
| `sensor` | `configure(ch, rate)`, `read(ch, cap)`, `startSampling(ch, rate)`, `stopSampling(ch)`, `calibrate(ch)` | `sample`, `alarm` |
| `power` | `read(ch)`, `setChargeMode(mode)`, `setOutput(ch, enabled)`, `sleep(ms)` | `alarm` |

## Examples

### Enumerate, Probe & Write UART with Cancellation
```js
const devApi = globalThis.aster?.device;
if (!devApi || devApi.apiVersion !== 3) throw new Error('Device v3 unavailable');

const uart = devApi.open('uart.sensor');
try {
  const stopRx = uart.subscribe('data', ev => {
    console.log('RX bytes:', ev.data); // Uint8Array
  });

  if (typeof uart.write === 'function') {
    const req = uart.write(new Uint8Array([0x55, 0x01, 0xaa]), { timeout: 200 });
    const written = await req; // call req.cancel() before completion if needed
    console.log('TX bytes:', written);
  }
  stopRx();
} finally {
  uart.close();
}
```

### Subscribe to Coalesced WLAN State Snapshots
```js
const wlan = aster.device.open('wlan.main');
const stop = wlan.subscribe('statechange', state => {
  console.log('SSID:', state.values.ssid, 'RSSI:', state.values.rssi);
});
// Cleanup: stop(); wlan.close();
```

Looking to implement the C driver side? See [Device Provider v3 C API](../embedded/device-provider.md).
