# Aster | A S T E R | Single-source-of-truth schema for aster.emb | 2026-12-06
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Canonical domain, method, typed event enum, and ring schema for Aster Embedded Bridge.

SDK Design Rules:
- Audio/video/camera pipelines belong to the Media layer, NOT aster.emb standard domains.
  Raw microphone or analog test hardware attaches via custom("...") or adc when needed.
- Every SDK standard event name, error code, ring policy, sample format, and BLE property
  is exposed as a TypeScript string `enum` AND a frozen runtime enum object on `aster.emb`.
  User `custom("ns")` namespaces remain open (`string`).
"""

ERROR_CODES = [
    ("Ok", "OK"),
    ("InvalidArg", "INVALID_ARG"),
    ("Unsupported", "UNSUPPORTED"),
    ("Denied", "DENIED"),
    ("NotFound", "NOT_FOUND"),
    ("Busy", "BUSY"),
    ("Timeout", "TIMEOUT"),
    ("IoError", "IO_ERROR"),
    ("PinConflict", "PIN_CONFLICT"),
    ("Disconnected", "DISCONNECTED"),
    ("Cancelled", "CANCELLED"),
    ("OutOfMemory", "OUT_OF_MEMORY"),
    ("Closed", "CLOSED"),
    ("Limit", "LIMIT"),
    ("Internal", "INTERNAL"),
]

RING_OVERFLOW = [
    ("Overwrite", "overwrite"),
    ("DropNew", "drop_new"),
    ("Backpressure", "backpressure"),
]

RING_FORMATS = [
    ("RawU8", "raw_u8"),
    ("I16Le", "i16_le"),
    ("I24Le", "i24_le"),
    ("I32Le", "i32_le"),
    ("F32Le", "f32_le"),
]

BLE_PROPERTIES = [
    ("Read", "read"),
    ("Write", "write"),
    ("WriteNoRsp", "writeNoRsp"),
    ("Notify", "notify"),
    ("Indicate", "indicate"),
]

DOMAINS = [
    {
        "name": "ble",
        "default_on": True,
        "summary": "Bluetooth Low Energy GAP + dynamic multi-service GATT (Peripheral & Central)",
        "methods": [
            {"name": "gattServe", "ts_args": "spec: BleGattServeOptions, opts?: EmbCallOptions", "ts_ret": "BleGattServeResult"},
            {"name": "setCharValue", "ts_args": "args: BleSetCharValueOptions, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "adv", "shorthand": "name", "ts_args": "nameOrOpts?: string | BleAdvOptions, opts?: EmbCallOptions", "ts_ret": "BleAdvResult"},
            {"name": "stopAdv", "ts_args": "opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "scan", "ts_args": "args?: BleScanOptions, opts?: EmbCallOptions", "ts_ret": "BleAdvDevice[]"},
            {"name": "stopScan", "ts_args": "opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "connect", "shorthand": "address", "ts_args": "addressOrOpts: string | BleConnectOptions, opts?: EmbCallOptions", "ts_ret": "BleConnectionInfo"},
            {"name": "disconnect", "ts_args": "args?: { connHandle?: number }, opts?: EmbCallOptions", "ts_ret": "BleDisconnectResult"},
            {"name": "discover", "ts_args": "args?: { connHandle?: number; serviceUuid?: string }, opts?: EmbCallOptions", "ts_ret": "BleDiscoveredService[]"},
            {"name": "read", "ts_args": "args?: BleCharRef, opts?: EmbCallOptions", "ts_ret": "Uint8Array"},
            {"name": "write", "ts_args": "args: BleWriteOptions, opts?: EmbCallOptions", "ts_ret": "{ written: number }"},
            {"name": "notify", "ts_args": "args: BleNotifyOptions, opts?: EmbCallOptions", "ts_ret": "number"},
            {"name": "subscribe", "ts_args": "args: BleSubscribeOptions, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "setMtu", "shorthand": "mtu", "ts_args": "mtuOrOpts: number | { connHandle?: number; mtu: number }, opts?: EmbCallOptions", "ts_ret": "{ mtu: number }"},
            {"name": "status", "ts_args": "opts?: EmbCallOptions", "ts_ret": "BleStatus"},
        ],
        "events": [
            {"key": "AdvFound", "name": "advFound", "payload": "BleAdvDevice"},
            {"key": "Connected", "name": "connected", "payload": "BleConnectionInfo"},
            {"key": "Disconnected", "name": "disconnected", "payload": "BleDisconnectEvent"},
            {"key": "MtuChanged", "name": "mtuChanged", "payload": "{ connHandle?: number; mtu: number }"},
            {"key": "WriteReq", "name": "writeReq", "payload": "BleWriteReqEvent"},
            {"key": "ReadReq", "name": "readReq", "payload": "BleReadReqEvent"},
            {"key": "SubscribeChanged", "name": "subscribeChanged", "payload": "BleSubscribeChangedEvent"},
            {"key": "Notify", "name": "notify", "payload": "BleNotifyEvent"},
        ],
        "rings": [],
    },
    {
        "name": "bt",
        "default_on": True,
        "summary": "Classic Bluetooth discovery & connection management",
        "methods": [
            {"name": "discoverable", "ts_args": "args?: { enabled?: boolean; name?: string }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "scan", "ts_args": "args?: { timeoutMs?: number }, opts?: EmbCallOptions", "ts_ret": "BtDevice[]"},
            {"name": "stopScan", "ts_args": "opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "pair", "shorthand": "address", "ts_args": "addressOrOpts: string | { address: string; pin?: string }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "connect", "shorthand": "address", "ts_args": "addressOrOpts: string | { address: string }, opts?: EmbCallOptions", "ts_ret": "BtStatus"},
            {"name": "disconnect", "ts_args": "opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "status", "ts_args": "opts?: EmbCallOptions", "ts_ret": "BtStatus"},
        ],
        "events": [
            {"key": "Found", "name": "found", "payload": "BtDevice"},
            {"key": "Connected", "name": "connected", "payload": "BtStatus"},
            {"key": "Disconnected", "name": "disconnected", "payload": "BtStatus"},
        ],
        "rings": [],
    },
    {
        "name": "wlan",
        "default_on": True,
        "summary": "Wi-Fi STA / SoftAP provisioning & link status",
        "methods": [
            {"name": "scan", "ts_args": "args?: { channel?: number; passive?: boolean }, opts?: EmbCallOptions", "ts_ret": "WlanScanResult"},
            {"name": "connect", "ts_args": "args: { ssid: string; password?: string; timeoutMs?: number }, opts?: EmbCallOptions", "ts_ret": "WlanStatus"},
            {"name": "disconnect", "ts_args": "opts?: EmbCallOptions", "ts_ret": "WlanStatus"},
            {"name": "startAP", "ts_args": "args: { ssid: string; password?: string; channel?: number }, opts?: EmbCallOptions", "ts_ret": "{ apActive: boolean; ssid: string }"},
            {"name": "stopAP", "ts_args": "opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "status", "ts_args": "opts?: EmbCallOptions", "ts_ret": "WlanStatus"},
        ],
        "events": [
            {"key": "Connected", "name": "connected", "payload": "{ connected: boolean; ssid?: string }"},
            {"key": "Disconnected", "name": "disconnected", "payload": "{ connected: boolean; reason?: number }"},
            {"key": "GotIp", "name": "gotIp", "payload": "{ connected: boolean; ssid?: string; ip: string }"},
            {"key": "ApStaJoined", "name": "apStaJoined", "payload": "{ apActive: boolean; mac?: string }"},
            {"key": "ApStaLeft", "name": "apStaLeft", "payload": "{ apActive: boolean; mac?: string }"},
        ],
        "rings": [],
    },
    {
        "name": "uart",
        "default_on": True,
        "summary": "Asynchronous serial bus with optional backpressure RX ring",
        "methods": [
            {"name": "configure", "ts_args": "args: { baud: number; dataBits?: number; stopBits?: number; parity?: 'none' | 'even' | 'odd' }, opts?: EmbCallOptions", "ts_ret": "{ baud: number; txPin?: number }"},
            {"name": "write", "shorthand": "data", "ts_args": "dataOrOpts: Uint8Array | string | { data: Uint8Array | string }, opts?: EmbCallOptions", "ts_ret": "{ written: number; ringAccepted?: number }"},
            {"name": "read", "ts_args": "args?: { maxBytes?: number; timeoutMs?: number }, opts?: EmbCallOptions", "ts_ret": "Uint8Array"},
            {"name": "flush", "ts_args": "opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "status", "ts_args": "opts?: EmbCallOptions", "ts_ret": "{ installed?: boolean; baud: number; ringActive?: boolean }"},
        ],
        "events": [
            {"key": "Data", "name": "data", "payload": "{ data: Uint8Array }"},
            {"key": "Error", "name": "error", "payload": "{ code: string; message?: string }"},
        ],
        "rings": ["rx"],
    },
    {
        "name": "i2c",
        "default_on": True,
        "summary": "I2C master bus scan & register transfers",
        "methods": [
            {"name": "scan", "ts_args": "opts?: EmbCallOptions", "ts_ret": "number[]"},
            {"name": "readReg", "ts_args": "args: { addr: number; reg: number; len?: number }, opts?: EmbCallOptions", "ts_ret": "Uint8Array"},
            {"name": "writeReg", "ts_args": "args: { addr: number; reg: number; data: Uint8Array }, opts?: EmbCallOptions", "ts_ret": "number"},
            {"name": "transfer", "ts_args": "args: { addr: number; tx?: Uint8Array; rxLen?: number }, opts?: EmbCallOptions", "ts_ret": "Uint8Array"},
        ],
        "events": [
            {"key": "Error", "name": "error", "payload": "{ code: string; addr?: number }"},
        ],
        "rings": [],
    },
    {
        "name": "spi",
        "default_on": True,
        "summary": "SPI master full-duplex transfers",
        "methods": [
            {"name": "configure", "ts_args": "args: { baud?: number; mode?: number; bitOrder?: 'msb' | 'lsb' }, opts?: EmbCallOptions", "ts_ret": "{ baud: number; mode: number }"},
            {"name": "transfer", "shorthand": "tx", "ts_args": "txOrOpts: Uint8Array | { tx: Uint8Array }, opts?: EmbCallOptions", "ts_ret": "Uint8Array"},
        ],
        "events": [
            {"key": "Error", "name": "error", "payload": "{ code: string }"},
        ],
        "rings": [],
    },
    {
        "name": "gpio",
        "default_on": True,
        "summary": "Digital GPIO pin control & edge notifications",
        "methods": [
            {"name": "configure", "ts_args": "args: { pin: number; mode?: 'input' | 'output'; pull?: 'none' | 'up' | 'down' }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "read", "shorthand": "pin", "ts_args": "pinOrOpts: number | { pin: number }, opts?: EmbCallOptions", "ts_ret": "number"},
            {"name": "write", "pair": ("pin", "level"), "ts_args": "pinOrOpts: number | { pin: number; level: number | boolean }, level?: number | boolean, opts?: EmbCallOptions", "ts_ret": "number"},
            {"name": "readSync", "sync": True, "shorthand": "pin", "ts_args": "pinOrOpts: number | { pin: number }", "ts_ret": "number"},
            {"name": "writeSync", "sync": True, "pair": ("pin", "level"), "ts_args": "pinOrOpts: number | { pin: number; level: number | boolean }, level?: number | boolean", "ts_ret": "number"},
            {"name": "watch", "shorthand": "pin", "ts_args": "pinOrOpts: number | { pin: number; edge?: 'rising' | 'falling' | 'both' }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "unwatch", "shorthand": "pin", "ts_args": "pinOrOpts: number | { pin: number }, opts?: EmbCallOptions", "ts_ret": "boolean"},
        ],
        "events": [
            {"key": "Edge", "name": "edge", "payload": "{ pin: number; level: number }"},
        ],
        "rings": [],
    },
    {
        "name": "pwm",
        "default_on": True,
        "summary": "Hardware PWM frequency & duty-cycle channels",
        "methods": [
            {"name": "set", "ts_args": "args: { channel?: number; freqHz: number; duty: number }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "stop", "shorthand": "channel", "ts_args": "channelOrOpts?: number | { channel?: number }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "status", "ts_args": "opts?: EmbCallOptions", "ts_ret": "Record<string, unknown>"},
        ],
        "events": [],
        "rings": [],
    },
    {
        "name": "adc",
        "default_on": True,
        "summary": "Analog-to-digital single-shot reads & sample ring",
        "methods": [
            {"name": "read", "shorthand": "channel", "ts_args": "channelOrOpts?: number | { channel?: number }, opts?: EmbCallOptions", "ts_ret": "number"},
            {"name": "readSync", "sync": True, "shorthand": "channel", "ts_args": "channelOrOpts?: number | { channel?: number }", "ts_ret": "number"},
            {"name": "configure", "ts_args": "args: { channel?: number; sampleRateHz?: number; attenuation?: number }, opts?: EmbCallOptions", "ts_ret": "Record<string, unknown>"},
        ],
        "events": [],
        "rings": ["samples"],
    },
    {
        "name": "kv",
        "default_on": True,
        "summary": "Persistent non-volatile key-value store (NVS / EasyFlash)",
        "methods": [
            {"name": "get", "shorthand": "key", "ts_args": "keyOrOpts: string | { key: string }, opts?: EmbCallOptions", "ts_ret": "string | number | boolean | Uint8Array | null"},
            {"name": "set", "pair": ("key", "value"), "ts_args": "keyOrOpts: string | { key: string; value: string | number | boolean | Uint8Array }, value?: string | number | boolean | Uint8Array, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "remove", "shorthand": "key", "ts_args": "keyOrOpts: string | { key: string }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "keys", "shorthand": "prefix", "ts_args": "prefixOrOpts?: string | { prefix?: string }, opts?: EmbCallOptions", "ts_ret": "string[]"},
            {"name": "clear", "ts_args": "opts?: EmbCallOptions", "ts_ret": "boolean"},
        ],
        "events": [],
        "rings": [],
    },
    {
        "name": "storage",
        "default_on": True,
        "summary": "Block/FS file storage (SD NAND / Flash FS)",
        "methods": [
            {"name": "read", "shorthand": "path", "ts_args": "pathOrOpts: string | { path: string }, opts?: EmbCallOptions", "ts_ret": "Uint8Array"},
            {"name": "write", "pair": ("path", "data"), "ts_args": "pathOrOpts: string | { path: string; data: Uint8Array }, data?: Uint8Array, opts?: EmbCallOptions", "ts_ret": "{ written: number }"},
            {"name": "stat", "shorthand": "path", "ts_args": "pathOrOpts: string | { path: string }, opts?: EmbCallOptions", "ts_ret": "{ size: number; isDir?: boolean }"},
            {"name": "remove", "shorthand": "path", "ts_args": "pathOrOpts: string | { path: string }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "list", "shorthand": "dir", "ts_args": "dirOrOpts?: string | { dir?: string }, opts?: EmbCallOptions", "ts_ret": "string[]"},
            {"name": "info", "ts_args": "opts?: EmbCallOptions", "ts_ret": "{ mounted: boolean; totalBytes?: number; freeBytes?: number }"},
        ],
        "events": [],
        "rings": [],
    },
    {
        "name": "display",
        "default_on": True,
        "summary": "Panel backlight, power & geometry info",
        "methods": [
            {"name": "setBacklight", "shorthand": "percent", "ts_args": "percentOrOpts: number | { percent: number }, opts?: EmbCallOptions", "ts_ret": "{ percent: number }"},
            {"name": "setPower", "shorthand": "on", "ts_args": "onOrOpts: boolean | { on: boolean }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "info", "ts_args": "opts?: EmbCallOptions", "ts_ret": "{ board?: string; width: number; height: number; backlight: number }"},
        ],
        "events": [],
        "rings": [],
    },
    {
        "name": "input",
        "default_on": True,
        "summary": "Hardware buttons, switches & auxiliary input status",
        "methods": [
            {"name": "state", "ts_args": "opts?: EmbCallOptions", "ts_ret": "Record<string, unknown>"},
            {"name": "info", "ts_args": "opts?: EmbCallOptions", "ts_ret": "Record<string, unknown>"},
        ],
        "events": [
            {"key": "Button", "name": "button", "payload": "{ id: string | number; pressed: boolean; count?: number }"},
            {"key": "Touch", "name": "touch", "payload": "{ x: number; y: number; pressed: boolean }"},
        ],
        "rings": [],
    },
    {
        "name": "power",
        "default_on": True,
        "summary": "Power rails, sleep & reboot control",
        "methods": [
            {"name": "info", "ts_args": "opts?: EmbCallOptions", "ts_ret": "{ board?: string; uptimeMs?: number; supplyMv?: number; freeInternalBytes?: number; freePsramBytes?: number; minInternalBytes?: number }"},
            {"name": "sleep", "ts_args": "args?: { mode?: 'light' | 'deep'; durationMs?: number }, opts?: EmbCallOptions", "ts_ret": "boolean"},
            {"name": "reboot", "ts_args": "opts?: EmbCallOptions", "ts_ret": "void"},
        ],
        "events": [
            {"key": "Changed", "name": "changed", "payload": "{ supplyMv?: number; charging?: boolean; soc?: number }"},
        ],
        "rings": [],
    },
    {
        "name": "imu",
        "default_on": True,
        "summary": "High-rate multi-axis IMU sensor over overwrite AsterRing",
        "methods": [
            {"name": "configure", "ts_args": "args: { sampleRateHz?: number; accelRangeG?: number; gyroRangeDps?: number }, opts?: EmbCallOptions", "ts_ret": "{ sampleRateHz: number }"},
            {"name": "read", "ts_args": "opts?: EmbCallOptions", "ts_ret": "{ ax: number; ay: number; az: number; gx?: number; gy?: number; gz?: number }"},
            {"name": "status", "ts_args": "opts?: EmbCallOptions", "ts_ret": "{ sampleRateHz: number; capturing?: boolean }"},
        ],
        "events": [
            {"key": "Error", "name": "error", "payload": "{ code: string }"},
        ],
        "rings": ["samples"],
    },
    {
        "name": "custom",
        "default_on": True,
        "summary": "First-class board/product custom namespace services (open string methods & events)",
        "methods": [],
        "events": [],
        "rings": [],
    },
]
