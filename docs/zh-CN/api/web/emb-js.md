# 嵌入式能力桥接（`aster.emb` 与 `AsterRing`）—— JS / TS 速查

[English](../../../api/web/emb-js.md) | 简体中文 · TypeScript 声明：[`aster-emb.d.ts`](../../../api/aster-emb.d.ts)

开启 `-DEMB_ENABLE=ON` 且 `AsterPolicy.emb = true` 时挂载于 `globalThis.aster?.emb`（与 `NET_ENABLE` 相互独立）。

## 核心规范与架构边界

1. **四条 L0 原语**：
   - **Invoke**：`await handle.method(args, { signal })`（支持 `AbortSignal` 取消的异步 `Promise`）或 `handle.callSync(method, args)` / 域内 `*Sync` 方法（零 Promise 同步快路径）。
   - **State**：`handle.snapshot()` 读取最新合并覆盖快照，零积压。
   - **Event**：`const off = handle.on(DomainEvent.X, cb, filter)` 订阅离散事件并返回取消订阅函数。
   - **Ring**：`const ring = handle.openRing(source, opts)` 打开受预算管控的无锁 SPSC `AsterRing`，用于高频传感采样或无损字节流。
2. **强枚举规范（TS 与运行时一致）**：所有标准事件名、错误码、Ring 溢出策略、采样格式与 BLE 特征属性均在 [`aster-emb.d.ts`](../../../api/aster-emb.d.ts) 中定义为字符串 `enum`，并在运行时 `aster.emb` 上挂载同名冻结枚举对象（`ErrorCode`、`RingOverflow`、`RingFormat`、`BleProperty`、`BleEvent`、`BtEvent`、`WlanEvent`、`UartEvent`、`I2cEvent`、`SpiEvent`、`GpioEvent`、`InputEvent`、`PowerEvent`、`ImuEvent`）。用户自定义 `custom("ns")` 命名空间保持开放字符串。
3. **媒体边界**：音频采集/播放、视频编解码与摄像头管线归属独立多媒体通道，不进入 `aster.emb` 标准域；硬件联调探针可临时挂载为 `aster.emb.custom("mic_probe")` 或 `adc`。
4. **错误模型**：失败时抛出或拒绝 `aster.emb.Error`（`AsterEmbError`），携带 `.code`（`aster.emb.ErrorCode.*`）与 `.nativeCode`：`OK`、`INVALID_ARG`、`UNSUPPORTED`、`DENIED`、`NOT_FOUND`、`BUSY`、`TIMEOUT`、`IO_ERROR`、`PIN_CONFLICT`、`DISCONNECTED`、`CANCELLED`、`OUT_OF_MEMORY`、`CLOSED`、`LIMIT`、`INTERNAL`。

## 15 个标准域 + 一等 `custom(ns)`

单实例外设直接通过 `aster.emb.<domain>` 懒打开；多实例外设（如 `uart2`）通过 `aster.emb.open(name)` 打开；产品专属能力通过 `aster.emb.custom(namespace)` 零改核接入。可通过 `aster.emb.domains()`、`aster.emb.list()`、`aster.emb.stats()` 探测已编译域、已注册 Provider 与统计计数。

| 域 | 快捷入口 | CMake 开关 | 标准方法 | 标准事件枚举 / Ring |
| --- | --- | --- | --- | --- |
| `ble` | `aster.emb.ble` | `EMB_BLE_ENABLE` | `gattServe`、`setCharValue`、`adv`、`stopAdv`、`scan`、`stopScan`、`connect`、`disconnect`、`discover`、`read`、`write`、`notify`、`subscribe`、`setMtu`、`status` | `BleEvent`（`AdvFound`、`Connected`、`Disconnected`、`MtuChanged`、`WriteReq`、`ReadReq`、`SubscribeChanged`、`Notify`） |
| `bt` | `aster.emb.bt` | `EMB_BT_ENABLE` | `discoverable`、`scan`、`stopScan`、`pair`、`connect`、`disconnect`、`status` | `BtEvent`（`Found`、`Connected`、`Disconnected`） |
| `wlan` | `aster.emb.wlan` | `EMB_WLAN_ENABLE` | `scan`、`connect`、`disconnect`、`startAP`、`stopAP`、`status` | `WlanEvent`（`Connected`、`Disconnected`、`GotIp`、`ApStaJoined`、`ApStaLeft`） |
| `uart` | `aster.emb.uart` | `EMB_UART_ENABLE` | `configure`、`write`、`read`、`flush`、`status` | `UartEvent`（`Data`、`Error`）/ `rx` Ring（`Backpressure`） |
| `i2c` | `aster.emb.i2c` | `EMB_I2C_ENABLE` | `scan`、`readReg`、`writeReg`、`transfer` | `I2cEvent`（`Error`） |
| `spi` | `aster.emb.spi` | `EMB_SPI_ENABLE` | `configure`、`transfer` | `SpiEvent`（`Error`） |
| `gpio` | `aster.emb.gpio` | `EMB_GPIO_ENABLE` | `configure`、`read`、`write`、`readSync`、`writeSync`、`watch`、`unwatch` | `GpioEvent`（`Edge`） |
| `pwm` | `aster.emb.pwm` | `EMB_PWM_ENABLE` | `set`、`stop`、`status` | — |
| `adc` | `aster.emb.adc` | `EMB_ADC_ENABLE` | `configure`、`read`、`readSync` | `samples` Ring |
| `kv` | `aster.emb.kv` | `EMB_KV_ENABLE` | `get`、`set`、`remove`、`keys`、`clear` | — |
| `storage` | `aster.emb.storage` | `EMB_STORAGE_ENABLE` | `read`、`write`、`stat`、`remove`、`list`、`info` | — |
| `display` | `aster.emb.display` | `EMB_DISPLAY_ENABLE` | `setBacklight`、`setPower`、`info` | — |
| `input` | `aster.emb.input` | `EMB_INPUT_ENABLE` | `state`、`info` | `InputEvent`（`Button`、`Touch`） |
| `power` | `aster.emb.power` | `EMB_POWER_ENABLE` | `info`、`sleep`、`reboot` | `PowerEvent`（`Changed`） |
| `imu` | `aster.emb.imu` | `EMB_IMU_ENABLE` | `configure`、`read`、`status` | `ImuEvent`（`Error`）/ `samples` Ring（`Overwrite`） |
| `custom` | `aster.emb.custom(ns)` | `EMB_CUSTOM_ENABLE` | `call(method, args)`、`callSync(method, args)` | 开放字符串事件 + 可选 Ring |

## `AsterRing` 配置参数与零 GC 消费

| JS 参数 | 取值与约束 |
| --- | --- |
| `frameBytes` | 单帧原子字节数（`>= 1`：`I16Le` 为 2 倍数，`I24Le` 为 3 倍数，`I32Le`/`F32Le` 为 4 倍数）。 |
| `capacityFrames` | 期望帧容量，自动向上规整至 2 的幂（`>= 2`）。 |
| `watermarkFrames` | 水位唤醒阈值（`0` 为纯拉取对齐 `requestAnimationFrame`）；可配合 `onWatermark(stats)`。 |
| `overflow` | `RingOverflow.Overwrite`（波形/传感）· `RingOverflow.DropNew`（保旧帧）· `RingOverflow.Backpressure`（UART 无损反压）。 |
| `sampleFormat` | `RingFormat.RawU8` · `I16Le` · `I24Le`（3 字节紧凑存储，省 25% RAM，`drainInto(Int32Array)` 时在 C 侧符号扩展）· `I32Le` · `F32Le`。 |
| `maxBytes` | 环载荷字节硬上限（`0` 仍严格受 `AsterConfig.memory_limit` 约束）。 |

## 代码示例

### 动态 BLE GATT 服务、多实例取消与产品自定义服务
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

// 多实例按名打开 + AbortSignal 取消
const u2 = aster.emb.open('uart2');
const ac = new AbortController();
setTimeout(() => ac.abort(), 500);
try {
  await u2.read({ maxBytes: 64 }, { signal: ac.signal });
} catch (e) {
  if (e.code === ErrorCode.Cancelled) console.log('读取已取消');
}
u2.close();

// 产品专属自定义服务（无需改动 Aster 内核）
const board = aster.emb.custom('p1s');
const batt = await board.call('readBattery');
board.close();
stopBle();
```

### 零 GC `AsterRing` 实时波形消费（24-bit 紧凑采样）
```ts
const { RingOverflow, RingFormat } = aster.emb;
const probe = aster.emb.custom('mic_probe');
const ring = probe.openRing('pcm', {
  frameBytes: 3,               // 24-bit 紧凑存储（较 i32 省 25% RAM）
  capacityFrames: 4096,
  watermarkFrames: 256,
  overflow: RingOverflow.Overwrite,
  sampleFormat: RingFormat.I24Le,
});

const samples = new Int32Array(512); // 启动时分配一次，后续每帧零 GC
function tick() {
  const { framesRead, droppedDelta, totalDropped } = ring.drainInto(samples);
  if (framesRead > 0) drawWaveform(samples, framesRead, totalDropped);
  requestAnimationFrame(tick);
}
requestAnimationFrame(tick);
```

实现 C11 板级驱动 Provider 请看 [嵌入式能力桥接与 `AsterRing` C API](../embedded/emb-provider.md)。
