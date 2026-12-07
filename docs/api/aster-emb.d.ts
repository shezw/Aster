// Aster | A S T E R | Generated TypeScript definitions for aster.emb
// Source of truth: tools/emb_catalog.py
// Rule: SDK standard events, error codes, ring policies, sample formats, and BLE
// properties MUST use these TypeScript enums (and matching runtime frozen enums on
// `aster.emb.*`). Only `custom(namespace)` services accept open string events/methods.

export enum EmbErrorCode {
  Ok = "OK",
  InvalidArg = "INVALID_ARG",
  Unsupported = "UNSUPPORTED",
  Denied = "DENIED",
  NotFound = "NOT_FOUND",
  Busy = "BUSY",
  Timeout = "TIMEOUT",
  IoError = "IO_ERROR",
  PinConflict = "PIN_CONFLICT",
  Disconnected = "DISCONNECTED",
  Cancelled = "CANCELLED",
  OutOfMemory = "OUT_OF_MEMORY",
  Closed = "CLOSED",
  Limit = "LIMIT",
  Internal = "INTERNAL",
}

export enum RingOverflowPolicy {
  Overwrite = "overwrite",
  DropNew = "drop_new",
  Backpressure = "backpressure",
}

export enum RingSampleFormat {
  RawU8 = "raw_u8",
  I16Le = "i16_le",
  I24Le = "i24_le",
  I32Le = "i32_le",
  F32Le = "f32_le",
}

export enum BleProperty {
  Read = "read",
  Write = "write",
  WriteNoRsp = "writeNoRsp",
  Notify = "notify",
  Indicate = "indicate",
}

export enum BleEvent {
  AdvFound = "advFound",
  Connected = "connected",
  Disconnected = "disconnected",
  MtuChanged = "mtuChanged",
  WriteReq = "writeReq",
  ReadReq = "readReq",
  SubscribeChanged = "subscribeChanged",
  Notify = "notify",
}

export enum BtEvent {
  Found = "found",
  Connected = "connected",
  Disconnected = "disconnected",
}

export enum WlanEvent {
  Connected = "connected",
  Disconnected = "disconnected",
  GotIp = "gotIp",
  ApStaJoined = "apStaJoined",
  ApStaLeft = "apStaLeft",
}

export enum UartEvent {
  Data = "data",
  Error = "error",
}

export enum I2cEvent {
  Error = "error",
}

export enum SpiEvent {
  Error = "error",
}

export enum GpioEvent {
  Edge = "edge",
}

export enum InputEvent {
  Button = "button",
  Touch = "touch",
}

export enum PowerEvent {
  Changed = "changed",
}

export enum ImuEvent {
  Error = "error",
}

export class AsterEmbError extends Error {
  readonly code: EmbErrorCode;
  readonly nativeCode: number;
}

export interface RingOptions {
  frameBytes?: number;
  capacityFrames?: number;
  watermarkFrames?: number;
  maxBytes?: number;
  overflow?: RingOverflowPolicy;
  sampleFormat?: RingSampleFormat;
  onWatermark?: (stats: RingStats) => void;
  [key: string]: unknown;
}

export interface RingStats {
  writtenFrames: number;
  readFrames: number;
  droppedFrames: number;
  overrunCount: number;
  backpressureCount: number;
  highWatermarkFrames: number;
  bufferedFrames: number;
  capacityFrames: number;
  frameBytes: number;
  capacityBytes: number;
}

export interface RingDrainResult {
  framesRead: number;
  droppedDelta: number;
  overrunDelta: number;
  totalDropped: number;
  totalOverruns: number;
  totalBackpressure: number;
}

export interface AsterRingHandle {
  readonly id: number;
  readonly frameBytes: number;
  readonly capacityFrames: number;
  readonly capacityBytes: number;
  readonly sampleFormat: RingSampleFormat;
  readonly overflow: RingOverflowPolicy;
  drainInto(target: Uint8Array | Int16Array | Int32Array | Float32Array): RingDrainResult;
  stats(): RingStats;
  reset(): void;
  close(): void;
}

export interface EmbCallOptions { signal?: AbortSignal; }
export interface EmbProviderInfo {
  name: string;
  domain: string;
  namespace?: string;
  isDefault: boolean;
  registrationId: number;
}

/* --- Structured BLE GAP/GATT Payload Types --- */
export interface BleGattCharDef {
  uuid: string;
  properties: BleProperty[];
  value?: Uint8Array;
}
export interface BleGattServiceDef {
  uuid: string;
  characteristics: BleGattCharDef[];
}
export interface BleGattServeOptions {
  services: BleGattServiceDef[];
}
export interface BleGattServeResult {
  ok: boolean;
  serviceCount: number;
  charCount: number;
}
export interface BleCharRef {
  connHandle?: number;
  serviceUuid?: string;
  charUuid?: string;
}
export interface BleSetCharValueOptions {
  serviceUuid?: string;
  charUuid: string;
  data: Uint8Array;
}
export interface BleAdvOptions {
  name?: string;
  serviceUuids?: string[];
  manufacturerData?: Uint8Array;
  connectable?: boolean;
  intervalMs?: number;
}
export interface BleAdvResult {
  advertising: boolean;
  name: string;
}
export interface BleScanOptions {
  serviceUuids?: string[];
  namePrefix?: string;
  active?: boolean;
  timeoutMs?: number;
}
export interface BleAdvDevice {
  address: string;
  addrType?: number;
  name: string;
  rssi: number;
  serviceUuids?: string[];
}
export interface BleConnectOptions {
  address: string;
  addrType?: number;
  timeoutMs?: number;
}
export interface BleConnectionInfo {
  connected: boolean;
  connHandle?: number;
  address?: string;
  role?: 'peripheral' | 'central';
  mtu: number;
}
export interface BleDisconnectResult {
  connected: boolean;
  address?: string;
}
export interface BleDisconnectEvent {
  connected: boolean;
  connHandle?: number;
  reason?: number;
  address?: string;
}
export interface BleDiscoveredChar {
  uuid: string;
  handle?: number;
  properties?: BleProperty[];
}
export interface BleDiscoveredService {
  uuid: string;
  characteristics: BleDiscoveredChar[];
}
export interface BleWriteOptions extends BleCharRef {
  data: Uint8Array;
  withoutResponse?: boolean;
}
export interface BleNotifyOptions extends BleCharRef {
  data: Uint8Array;
  indicate?: boolean;
}
export interface BleSubscribeOptions extends BleCharRef {
  enable: boolean;
  indicate?: boolean;
}
export interface BleWriteReqEvent {
  connHandle?: number;
  serviceUuid?: string;
  charUuid?: string;
  data: Uint8Array;
  needsResponse?: boolean;
}
export interface BleReadReqEvent {
  connHandle?: number;
  serviceUuid?: string;
  charUuid?: string;
}
export interface BleSubscribeChangedEvent {
  connHandle?: number;
  serviceUuid?: string;
  charUuid?: string;
  notify: boolean;
  indicate?: boolean;
}
export interface BleNotifyEvent {
  connHandle?: number;
  serviceUuid?: string;
  charUuid?: string;
  data: Uint8Array;
}
export interface BleStatus {
  synced?: boolean;
  advertising: boolean;
  connected: boolean;
  mtu?: number;
  address?: string;
  name?: string;
  serviceCount?: number;
}

/* --- Classic BT & WLAN Types --- */
export interface BtDevice { address: string; name?: string; rssi?: number; }
export interface BtStatus { connected: boolean; discoverable?: boolean; address?: string; }
export interface WlanApInfo { ssid: string; rssi: number; channel?: number; }
export type WlanScanResult = WlanApInfo[] | { count: number; topSsid: string; topRssi: number };
export interface WlanStatus {
  initialized?: boolean;
  connected: boolean;
  apActive?: boolean;
  ssid?: string;
  ip?: string;
  rssi?: number;
}

/** Base handle shared by all standard domains (events constrained to domain enum). */
export interface EmbBaseHandle {
  readonly provider: EmbProviderInfo;
  call<T = unknown>(method: string, args?: Record<string, unknown>, opts?: EmbCallOptions): Promise<T>;
  callSync<T = unknown>(method: string, args?: Record<string, unknown>): T;
  openRing(sourceOrOpts?: string | RingOptions, opts?: RingOptions): AsterRingHandle;
  snapshot<T = unknown>(): T;
  close(): void;
}

/** Open handle for user-defined `custom(namespace)` services (arbitrary methods & events). */
export interface EmbCustomHandle extends EmbBaseHandle {
  on(event: string, listener: (payload: unknown, eventName: string) => void, filter?: Record<string, unknown>): () => boolean;
}

export type EmbHandle = EmbCustomHandle;

/** Bluetooth Low Energy GAP + dynamic multi-service GATT (Peripheral & Central) */
export interface EmbBleHandle extends EmbBaseHandle {
  on(event: BleEvent.AdvFound, listener: (payload: BleAdvDevice, eventName: BleEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BleEvent.Connected, listener: (payload: BleConnectionInfo, eventName: BleEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BleEvent.Disconnected, listener: (payload: BleDisconnectEvent, eventName: BleEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BleEvent.MtuChanged, listener: (payload: { connHandle?: number; mtu: number }, eventName: BleEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BleEvent.WriteReq, listener: (payload: BleWriteReqEvent, eventName: BleEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BleEvent.ReadReq, listener: (payload: BleReadReqEvent, eventName: BleEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BleEvent.SubscribeChanged, listener: (payload: BleSubscribeChangedEvent, eventName: BleEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BleEvent.Notify, listener: (payload: BleNotifyEvent, eventName: BleEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BleEvent, listener: (payload: unknown, eventName: BleEvent) => void, filter?: Record<string, unknown>): () => boolean;
  gattServe(spec: BleGattServeOptions, opts?: EmbCallOptions): Promise<BleGattServeResult>;
  setCharValue(args: BleSetCharValueOptions, opts?: EmbCallOptions): Promise<boolean>;
  adv(nameOrOpts?: string | BleAdvOptions, opts?: EmbCallOptions): Promise<BleAdvResult>;
  stopAdv(opts?: EmbCallOptions): Promise<boolean>;
  scan(args?: BleScanOptions, opts?: EmbCallOptions): Promise<BleAdvDevice[]>;
  stopScan(opts?: EmbCallOptions): Promise<boolean>;
  connect(addressOrOpts: string | BleConnectOptions, opts?: EmbCallOptions): Promise<BleConnectionInfo>;
  disconnect(args?: { connHandle?: number }, opts?: EmbCallOptions): Promise<BleDisconnectResult>;
  discover(args?: { connHandle?: number; serviceUuid?: string }, opts?: EmbCallOptions): Promise<BleDiscoveredService[]>;
  read(args?: BleCharRef, opts?: EmbCallOptions): Promise<Uint8Array>;
  write(args: BleWriteOptions, opts?: EmbCallOptions): Promise<{ written: number }>;
  notify(args: BleNotifyOptions, opts?: EmbCallOptions): Promise<number>;
  subscribe(args: BleSubscribeOptions, opts?: EmbCallOptions): Promise<boolean>;
  setMtu(mtuOrOpts: number | { connHandle?: number; mtu: number }, opts?: EmbCallOptions): Promise<{ mtu: number }>;
  status(opts?: EmbCallOptions): Promise<BleStatus>;
}

/** Classic Bluetooth discovery & connection management */
export interface EmbBtHandle extends EmbBaseHandle {
  on(event: BtEvent.Found, listener: (payload: BtDevice, eventName: BtEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BtEvent.Connected, listener: (payload: BtStatus, eventName: BtEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BtEvent.Disconnected, listener: (payload: BtStatus, eventName: BtEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: BtEvent, listener: (payload: unknown, eventName: BtEvent) => void, filter?: Record<string, unknown>): () => boolean;
  discoverable(args?: { enabled?: boolean; name?: string }, opts?: EmbCallOptions): Promise<boolean>;
  scan(args?: { timeoutMs?: number }, opts?: EmbCallOptions): Promise<BtDevice[]>;
  stopScan(opts?: EmbCallOptions): Promise<boolean>;
  pair(addressOrOpts: string | { address: string; pin?: string }, opts?: EmbCallOptions): Promise<boolean>;
  connect(addressOrOpts: string | { address: string }, opts?: EmbCallOptions): Promise<BtStatus>;
  disconnect(opts?: EmbCallOptions): Promise<boolean>;
  status(opts?: EmbCallOptions): Promise<BtStatus>;
}

/** Wi-Fi STA / SoftAP provisioning & link status */
export interface EmbWlanHandle extends EmbBaseHandle {
  on(event: WlanEvent.Connected, listener: (payload: { connected: boolean; ssid?: string }, eventName: WlanEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: WlanEvent.Disconnected, listener: (payload: { connected: boolean; reason?: number }, eventName: WlanEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: WlanEvent.GotIp, listener: (payload: { connected: boolean; ssid?: string; ip: string }, eventName: WlanEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: WlanEvent.ApStaJoined, listener: (payload: { apActive: boolean; mac?: string }, eventName: WlanEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: WlanEvent.ApStaLeft, listener: (payload: { apActive: boolean; mac?: string }, eventName: WlanEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: WlanEvent, listener: (payload: unknown, eventName: WlanEvent) => void, filter?: Record<string, unknown>): () => boolean;
  scan(args?: { channel?: number; passive?: boolean }, opts?: EmbCallOptions): Promise<WlanScanResult>;
  connect(args: { ssid: string; password?: string; timeoutMs?: number }, opts?: EmbCallOptions): Promise<WlanStatus>;
  disconnect(opts?: EmbCallOptions): Promise<WlanStatus>;
  startAP(args: { ssid: string; password?: string; channel?: number }, opts?: EmbCallOptions): Promise<{ apActive: boolean; ssid: string }>;
  stopAP(opts?: EmbCallOptions): Promise<boolean>;
  status(opts?: EmbCallOptions): Promise<WlanStatus>;
}

/** Asynchronous serial bus with optional backpressure RX ring */
export interface EmbUartHandle extends EmbBaseHandle {
  on(event: UartEvent.Data, listener: (payload: { data: Uint8Array }, eventName: UartEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: UartEvent.Error, listener: (payload: { code: string; message?: string }, eventName: UartEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: UartEvent, listener: (payload: unknown, eventName: UartEvent) => void, filter?: Record<string, unknown>): () => boolean;
  configure(args: { baud: number; dataBits?: number; stopBits?: number; parity?: 'none' | 'even' | 'odd' }, opts?: EmbCallOptions): Promise<{ baud: number; txPin?: number }>;
  write(dataOrOpts: Uint8Array | string | { data: Uint8Array | string }, opts?: EmbCallOptions): Promise<{ written: number; ringAccepted?: number }>;
  read(args?: { maxBytes?: number; timeoutMs?: number }, opts?: EmbCallOptions): Promise<Uint8Array>;
  flush(opts?: EmbCallOptions): Promise<boolean>;
  status(opts?: EmbCallOptions): Promise<{ installed?: boolean; baud: number; ringActive?: boolean }>;
}

/** I2C master bus scan & register transfers */
export interface EmbI2cHandle extends EmbBaseHandle {
  on(event: I2cEvent.Error, listener: (payload: { code: string; addr?: number }, eventName: I2cEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: I2cEvent, listener: (payload: unknown, eventName: I2cEvent) => void, filter?: Record<string, unknown>): () => boolean;
  scan(opts?: EmbCallOptions): Promise<number[]>;
  readReg(args: { addr: number; reg: number; len?: number }, opts?: EmbCallOptions): Promise<Uint8Array>;
  writeReg(args: { addr: number; reg: number; data: Uint8Array }, opts?: EmbCallOptions): Promise<number>;
  transfer(args: { addr: number; tx?: Uint8Array; rxLen?: number }, opts?: EmbCallOptions): Promise<Uint8Array>;
}

/** SPI master full-duplex transfers */
export interface EmbSpiHandle extends EmbBaseHandle {
  on(event: SpiEvent.Error, listener: (payload: { code: string }, eventName: SpiEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: SpiEvent, listener: (payload: unknown, eventName: SpiEvent) => void, filter?: Record<string, unknown>): () => boolean;
  configure(args: { baud?: number; mode?: number; bitOrder?: 'msb' | 'lsb' }, opts?: EmbCallOptions): Promise<{ baud: number; mode: number }>;
  transfer(txOrOpts: Uint8Array | { tx: Uint8Array }, opts?: EmbCallOptions): Promise<Uint8Array>;
}

/** Digital GPIO pin control & edge notifications */
export interface EmbGpioHandle extends EmbBaseHandle {
  on(event: GpioEvent.Edge, listener: (payload: { pin: number; level: number }, eventName: GpioEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: GpioEvent, listener: (payload: unknown, eventName: GpioEvent) => void, filter?: Record<string, unknown>): () => boolean;
  configure(args: { pin: number; mode?: 'input' | 'output'; pull?: 'none' | 'up' | 'down' }, opts?: EmbCallOptions): Promise<boolean>;
  read(pinOrOpts: number | { pin: number }, opts?: EmbCallOptions): Promise<number>;
  write(pinOrOpts: number | { pin: number; level: number | boolean }, level?: number | boolean, opts?: EmbCallOptions): Promise<number>;
  readSync(pinOrOpts: number | { pin: number }): number;
  writeSync(pinOrOpts: number | { pin: number; level: number | boolean }, level?: number | boolean): number;
  watch(pinOrOpts: number | { pin: number; edge?: 'rising' | 'falling' | 'both' }, opts?: EmbCallOptions): Promise<boolean>;
  unwatch(pinOrOpts: number | { pin: number }, opts?: EmbCallOptions): Promise<boolean>;
}

/** Hardware PWM frequency & duty-cycle channels */
export interface EmbPwmHandle extends EmbBaseHandle {
  set(args: { channel?: number; freqHz: number; duty: number }, opts?: EmbCallOptions): Promise<boolean>;
  stop(channelOrOpts?: number | { channel?: number }, opts?: EmbCallOptions): Promise<boolean>;
  status(opts?: EmbCallOptions): Promise<Record<string, unknown>>;
}

/** Analog-to-digital single-shot reads & sample ring */
export interface EmbAdcHandle extends EmbBaseHandle {
  read(channelOrOpts?: number | { channel?: number }, opts?: EmbCallOptions): Promise<number>;
  readSync(channelOrOpts?: number | { channel?: number }): number;
  configure(args: { channel?: number; sampleRateHz?: number; attenuation?: number }, opts?: EmbCallOptions): Promise<Record<string, unknown>>;
}

/** Persistent non-volatile key-value store (NVS / EasyFlash) */
export interface EmbKvHandle extends EmbBaseHandle {
  get(keyOrOpts: string | { key: string }, opts?: EmbCallOptions): Promise<string | number | boolean | Uint8Array | null>;
  set(keyOrOpts: string | { key: string; value: string | number | boolean | Uint8Array }, value?: string | number | boolean | Uint8Array, opts?: EmbCallOptions): Promise<boolean>;
  remove(keyOrOpts: string | { key: string }, opts?: EmbCallOptions): Promise<boolean>;
  keys(prefixOrOpts?: string | { prefix?: string }, opts?: EmbCallOptions): Promise<string[]>;
  clear(opts?: EmbCallOptions): Promise<boolean>;
}

/** Block/FS file storage (SD NAND / Flash FS) */
export interface EmbStorageHandle extends EmbBaseHandle {
  read(pathOrOpts: string | { path: string }, opts?: EmbCallOptions): Promise<Uint8Array>;
  write(pathOrOpts: string | { path: string; data: Uint8Array }, data?: Uint8Array, opts?: EmbCallOptions): Promise<{ written: number }>;
  stat(pathOrOpts: string | { path: string }, opts?: EmbCallOptions): Promise<{ size: number; isDir?: boolean }>;
  remove(pathOrOpts: string | { path: string }, opts?: EmbCallOptions): Promise<boolean>;
  list(dirOrOpts?: string | { dir?: string }, opts?: EmbCallOptions): Promise<string[]>;
  info(opts?: EmbCallOptions): Promise<{ mounted: boolean; totalBytes?: number; freeBytes?: number }>;
}

/** Panel backlight, power & geometry info */
export interface EmbDisplayHandle extends EmbBaseHandle {
  setBacklight(percentOrOpts: number | { percent: number }, opts?: EmbCallOptions): Promise<{ percent: number }>;
  setPower(onOrOpts: boolean | { on: boolean }, opts?: EmbCallOptions): Promise<boolean>;
  info(opts?: EmbCallOptions): Promise<{ board?: string; width: number; height: number; backlight: number }>;
}

/** Hardware buttons, switches & auxiliary input status */
export interface EmbInputHandle extends EmbBaseHandle {
  on(event: InputEvent.Button, listener: (payload: { id: string | number; pressed: boolean; count?: number }, eventName: InputEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: InputEvent.Touch, listener: (payload: { x: number; y: number; pressed: boolean }, eventName: InputEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: InputEvent, listener: (payload: unknown, eventName: InputEvent) => void, filter?: Record<string, unknown>): () => boolean;
  state(opts?: EmbCallOptions): Promise<Record<string, unknown>>;
  info(opts?: EmbCallOptions): Promise<Record<string, unknown>>;
}

/** Power rails, sleep & reboot control */
export interface EmbPowerHandle extends EmbBaseHandle {
  on(event: PowerEvent.Changed, listener: (payload: { supplyMv?: number; charging?: boolean; soc?: number }, eventName: PowerEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: PowerEvent, listener: (payload: unknown, eventName: PowerEvent) => void, filter?: Record<string, unknown>): () => boolean;
  info(opts?: EmbCallOptions): Promise<{ board?: string; uptimeMs?: number; supplyMv?: number; freeInternalBytes?: number; freePsramBytes?: number; minInternalBytes?: number }>;
  sleep(args?: { mode?: 'light' | 'deep'; durationMs?: number }, opts?: EmbCallOptions): Promise<boolean>;
  reboot(opts?: EmbCallOptions): Promise<void>;
}

/** High-rate multi-axis IMU sensor over overwrite AsterRing */
export interface EmbImuHandle extends EmbBaseHandle {
  on(event: ImuEvent.Error, listener: (payload: { code: string }, eventName: ImuEvent) => void, filter?: Record<string, unknown>): () => boolean;
  on(event: ImuEvent, listener: (payload: unknown, eventName: ImuEvent) => void, filter?: Record<string, unknown>): () => boolean;
  configure(args: { sampleRateHz?: number; accelRangeG?: number; gyroRangeDps?: number }, opts?: EmbCallOptions): Promise<{ sampleRateHz: number }>;
  read(opts?: EmbCallOptions): Promise<{ ax: number; ay: number; az: number; gx?: number; gy?: number; gz?: number }>;
  status(opts?: EmbCallOptions): Promise<{ sampleRateHz: number; capturing?: boolean }>;
}

export interface AsterEmbNamespace {
  readonly Error: typeof AsterEmbError;
  readonly ErrorCode: typeof EmbErrorCode;
  readonly RingOverflow: typeof RingOverflowPolicy;
  readonly RingFormat: typeof RingSampleFormat;
  readonly BleProperty: typeof BleProperty;
  readonly BleEvent: typeof BleEvent;
  readonly BtEvent: typeof BtEvent;
  readonly WlanEvent: typeof WlanEvent;
  readonly UartEvent: typeof UartEvent;
  readonly I2cEvent: typeof I2cEvent;
  readonly SpiEvent: typeof SpiEvent;
  readonly GpioEvent: typeof GpioEvent;
  readonly InputEvent: typeof InputEvent;
  readonly PowerEvent: typeof PowerEvent;
  readonly ImuEvent: typeof ImuEvent;
  domains(): string[];
  list(): EmbProviderInfo[];
  stats(): Record<string, number>;
  open(name: string): EmbCustomHandle;
  custom(namespaceName: string): EmbCustomHandle;
  openRing(target: string | EmbBaseHandle, opts?: RingOptions): AsterRingHandle;
  readonly ble: EmbBleHandle;
  readonly bt: EmbBtHandle;
  readonly wlan: EmbWlanHandle;
  readonly uart: EmbUartHandle;
  readonly i2c: EmbI2cHandle;
  readonly spi: EmbSpiHandle;
  readonly gpio: EmbGpioHandle;
  readonly pwm: EmbPwmHandle;
  readonly adc: EmbAdcHandle;
  readonly kv: EmbKvHandle;
  readonly storage: EmbStorageHandle;
  readonly display: EmbDisplayHandle;
  readonly input: EmbInputHandle;
  readonly power: EmbPowerHandle;
  readonly imu: EmbImuHandle;
}

declare global {
  const aster: { emb: AsterEmbNamespace };
}
