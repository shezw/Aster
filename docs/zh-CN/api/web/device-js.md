# Device Access v3 —— JavaScript 速查

[English](../../../api/web/device-js.md) | 简体中文

开启 `-DDEVICE_ENABLE=ON` 且 `AsterPolicy.devices = true` 时，设备接口挂载在 `globalThis.aster?.device`，可通过 `aster.device.apiVersion === 3` 确认版本。

## 核心约定与能力探测

1. **调用前先探测**：仅同时编入固件且由宿主 C 驱动注册的方法才会出现在设备对象上，统一用 `typeof dev.write === 'function'` 探测。
2. **异步与同步双轨**：每个方法可独立支持异步版（返回带 `.cancel()` 的 `Promise`）与/或同步版（`Sync` 后缀，如 `writeSync(...)`，失败同步抛 `DeviceError`）。
3. **超时与二进制**：尾参可选 `{ timeout }` 单位为**毫秒**（`0` 用宿主默认 5,000 ms）；二进制输入接受 `ArrayBuffer` 或 TypedArray（遵守 `byteOffset`/`byteLength`），读取返回 `Uint8Array`。
4. **状态快照 vs 事件流**：
   - `dev.info`（`name`、`kind`、`registrationId`、`syncMethods`、`asyncMethods`、`fields`、`values`）为冻结静态元数据。
   - `dev.state`（`revision`、`timestamp`、`fields`、`values`）为最新原子状态快照；订阅 `'statechange'` 获取合并后的最新状态。
   - 硬件数据流（UART 字节、GPIO 边沿、CAN 帧、BLE 通知）通过专属事件订阅，返回取消订阅函数。

## 14 类内建外设方法与事件速查表

| `kind` | 方法（异步 + 可选 `...Sync`） | 专属事件（均含 `'statechange'`） |
| --- | --- | --- |
| `gpio` | `configure(pin, flags)`、`read(pin)`、`write(pin, level)` | `change` |
| `uart` | `configure(baudRate, format)`、`read(capacity)`、`write(bytes)`、`drain()`、`flush(directions)`、`setSignals(mask, levels)` | `data`、`error` |
| `ble` | `scan()`、`connect(addr, { addressType, timeout })`、`disconnect()`、`discoverServices(cap)`、`discoverCharacteristics(svc, cap)`、`readCharacteristic(h, { capacity, timeout })`、`writeCharacteristic(h, bytes)`、`setNotify(h, enabled)`、`pair()` | `advertisement`、`notification`、`disconnect` |
| `wlan` | `scan()`、`setCredentials(cred)`、`connect(ssid)`、`disconnect()`、`startAP(ssid, ch)`、`stopAP()` | `network` |
| `i2c` | `configure(freq)`、`scan(cap)`、`read(addr, cap)`、`write(addr, bytes)`、`transfer(addr, bytes, cap)`、`recover()` | — |
| `spi` | `configure(freq, mode)`、`read(cs, cap)`、`write(cs, bytes)`、`transfer(cs, bytes)` | — |
| `pwm` | `configure(ch, freq)`、`setDuty(ch, permille)`、`setFrequency(ch, freq)`、`start(ch)`、`stop(ch)` | — |
| `adc` | `configure(ch, bits)`、`read(ch)`、`startSampling(ch, rate)`、`stopSampling(ch)` | `sample` |
| `dac` | `configure(ch, bits)`、`write(ch, code)` | — |
| `can` | `configure(nomRate, dataRate)`、`start()`、`write(id, flags, bytes)`、`read(cap)`、`stop()`、`recover()` | `frame`、`error` |
| `block` | `readBlocks(first, cap)`、`writeBlocks(first, bytes)`、`erase(first, count)`、`sync()` | `media` |
| `kv` | `get(key, cap)`、`set(key, bytes)`、`remove(key)`、`commit()` | — |
| `sensor` | `configure(ch, rate)`、`read(ch, cap)`、`startSampling(ch, rate)`、`stopSampling(ch)`、`calibrate(ch)` | `sample`、`alarm` |
| `power` | `read(ch)`、`setChargeMode(mode)`、`setOutput(ch, enabled)`、`sleep(ms)` | `alarm` |

## 代码示例

### 探测并异步收发 UART（支持取消）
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
    const written = await req; // 完成前可调用 req.cancel()
    console.log('TX bytes:', written);
  }
  stopRx();
} finally {
  uart.close();
}
```

### 订阅 WLAN 状态快照
```js
const wlan = aster.device.open('wlan.main');
const stop = wlan.subscribe('statechange', state => {
  console.log('SSID:', state.values.ssid, 'RSSI:', state.values.rssi);
});
// 清理：stop(); wlan.close();
```

实现 C 驱动侧接入请看 [Device Provider v3 C API](../embedded/device-provider.md)。
