/* Aster | WebGPU 1.0 Render & Compute XJS Builtin | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(function(bridge, navigatorObj) {
  'use strict';

  const global = globalThis;
  const secret = Symbol('webgpu');

  /* Bridge opcodes (synchronized 1:1 with src/script/webgpu.c) */
  const OP_PREFERRED_FORMAT        = 1;
  const OP_QUERY_ADAPTER           = 2;
  const OP_CREATE_DEVICE           = 3;
  const OP_DESTROY_DEVICE          = 4;
  const OP_TAKE_ERROR              = 5;

  const OP_CREATE_BUFFER           = 10;
  const OP_BUF_MAP_PREPARE         = 11;
  const OP_BUF_MAP_COMMIT          = 12;
  const OP_BUF_GET_MAPPED_RANGE    = 13;
  const OP_BUF_UNMAP               = 14;
  const OP_BUF_DESTROY             = 15;
  const OP_BUF_STATE               = 16;

  const OP_CREATE_TEXTURE          = 20;
  const OP_TEX_DESTROY             = 21;
  const OP_CREATE_TEXTURE_VIEW     = 22;
  const OP_CREATE_SAMPLER          = 23;

  const OP_CREATE_SHADER_MODULE    = 30;
  const OP_CREATE_BGL              = 31;
  const OP_CREATE_PIPELINE_LAYOUT  = 32;
  const OP_CREATE_BIND_GROUP       = 33;
  const OP_CREATE_RENDER_PIPELINE  = 34;
  const OP_CREATE_COMPUTE_PIPELINE = 35;
  const OP_PIPELINE_GET_BGL        = 36;

  const OP_CREATE_QUERY_SET        = 40;
  const OP_QUERY_SET_DESTROY       = 41;

  const OP_CREATE_COMMAND_ENCODER  = 50;
  const OP_ENC_BEGIN_RENDER_PASS   = 51;
  const OP_ENC_BEGIN_COMPUTE_PASS  = 52;
  const OP_ENC_COPY_B2B            = 53;
  const OP_ENC_COPY_B2T            = 54;
  const OP_ENC_COPY_T2B            = 55;
  const OP_ENC_COPY_T2T            = 56;
  const OP_ENC_CLEAR_BUFFER        = 57;
  const OP_ENC_RESOLVE_QUERY_SET   = 58;
  const OP_ENC_WRITE_TIMESTAMP     = 59;
  const OP_ENC_DEBUG_GROUP         = 60;
  const OP_ENC_FINISH              = 61;

  const OP_RPASS_SET_PIPELINE      = 70;
  const OP_RPASS_SET_BIND_GROUP    = 71;
  const OP_RPASS_SET_VERTEX_BUFFER = 72;
  const OP_RPASS_SET_INDEX_BUFFER  = 73;
  const OP_RPASS_SET_VIEWPORT      = 74;
  const OP_RPASS_SET_SCISSOR       = 75;
  const OP_RPASS_SET_BLEND_CONST   = 76;
  const OP_RPASS_SET_STENCIL_REF   = 77;
  const OP_RPASS_OCCLUSION_QUERY   = 78;
  const OP_RPASS_DRAW              = 79;
  const OP_RPASS_DRAW_INDEXED      = 80;
  const OP_RPASS_DRAW_INDIRECT     = 81;
  const OP_RPASS_END               = 82;

  const OP_CPASS_SET_PIPELINE      = 90;
  const OP_CPASS_SET_BIND_GROUP    = 91;
  const OP_CPASS_DISPATCH          = 92;
  const OP_CPASS_DISPATCH_INDIRECT = 93;
  const OP_CPASS_END               = 94;

  const OP_QUEUE_SUBMIT            = 100;
  const OP_QUEUE_WRITE_BUFFER      = 101;
  const OP_QUEUE_WRITE_TEXTURE     = 102;
  const OP_QUEUE_COPY_EXT_IMAGE    = 103;
  const OP_QUEUE_WAIT_IDLE         = 104;

  const OP_CANVAS_CONFIGURE        = 110;
  const OP_CANVAS_UNCONFIGURE      = 111;
  const OP_CANVAS_GET_CURRENT_TEX  = 112;

  /* Format & Enum Tables (matching X3dTextureFormat / X3d* in x3d_rhi.h) */
  const FMT_NAMES = [
    '',
    'r8unorm', 'r8snorm', 'r8uint', 'r8sint',
    'r16uint', 'r16sint', 'r16float',
    'rg8unorm', 'rg8snorm', 'rg8uint', 'rg8sint',
    'r32float', 'r32uint', 'r32sint',
    'rg16uint', 'rg16sint', 'rg16float',
    'rgba8unorm', 'rgba8unorm-srgb', 'rgba8snorm', 'rgba8uint', 'rgba8sint',
    'bgra8unorm', 'bgra8unorm-srgb',
    'rgb10a2unorm', 'rgb10a2uint', 'rg11b10ufloat', 'rgb9e5ufloat',
    'rg32float', 'rg32uint', 'rg32sint',
    'rgba16uint', 'rgba16sint', 'rgba16float',
    'rgba32float', 'rgba32uint', 'rgba32sint',
    'depth16unorm', 'depth24plus', 'depth24plus-stencil8',
    'depth32float', 'depth32float-stencil8', 'stencil8',
    'bc1-rgba-unorm', 'bc1-rgba-unorm-srgb', 'bc2-rgba-unorm', 'bc3-rgba-unorm', 'bc7-rgba-unorm',
    'etc2-rgb8unorm', 'etc2-rgb8unorm-srgb', 'etc2-rgba8unorm', 'etc2-rgba8unorm-srgb',
    'astc-4x4-unorm', 'astc-4x4-unorm-srgb'
  ];
  const FMT_MAP = Object.create(null);
  for (let i = 1; i < FMT_NAMES.length; ++i) FMT_MAP[FMT_NAMES[i]] = i;

  const VERT_FMT_MAP = {
    'float32': 0, 'float32x2': 1, 'float32x3': 2, 'float32x4': 3,
    'sint8x2': 4, 'sint8x4': 5, 'uint8x2': 6, 'uint8x4': 7,
    'snorm8x2': 8, 'snorm8x4': 9, 'unorm8x2': 10, 'unorm8x4': 11,
    'sint16x2': 12, 'sint16x4': 13, 'uint16x2': 14, 'uint16x4': 15,
    'snorm16x2': 16, 'snorm16x4': 17, 'unorm16x2': 18, 'unorm16x4': 19,
    'sint32': 20, 'sint32x2': 21, 'sint32x3': 22, 'sint32x4': 23,
    'uint32': 24, 'uint32x2': 25, 'uint32x3': 26, 'uint32x4': 27,
    'float16x2': 28, 'float16x4': 29
  };

  const TOPO_MAP = {
    'point-list': 0, 'line-list': 1, 'line-strip': 2, 'triangle-list': 3, 'triangle-strip': 4
  };
  const CULL_MAP = { 'none': 0, 'front': 1, 'back': 2 };
  const FRONT_FACE_MAP = { 'ccw': 0, 'cw': 1 };
  const CMP_MAP = {
    'never': 0, 'less': 1, 'equal': 2, 'less-equal': 3,
    'greater': 4, 'not-equal': 5, 'greater-equal': 6, 'always': 7
  };
  const STENCIL_OP_MAP = {
    'keep': 0, 'zero': 1, 'replace': 2, 'increment-clamp': 3,
    'decrement-clamp': 4, 'invert': 5, 'increment-wrap': 6, 'decrement-wrap': 7
  };
  const BLEND_FACTOR_MAP = {
    'zero': 0, 'one': 1, 'src': 2, 'one-minus-src': 3,
    'src-alpha': 4, 'one-minus-src-alpha': 5, 'dst': 6, 'one-minus-dst': 7,
    'dst-alpha': 8, 'one-minus-dst-alpha': 9, 'src-alpha-saturated': 10,
    'constant': 11, 'one-minus-constant': 12
  };
  const BLEND_OP_MAP = {
    'add': 0, 'subtract': 1, 'reverse-subtract': 2, 'min': 3, 'max': 4
  };
  const ADDR_MAP = { 'clamp-to-edge': 0, 'repeat': 1, 'mirror-repeat': 2 };
  const FILTER_MAP = { 'nearest': 0, 'linear': 1 };
  const LOAD_OP_MAP = { 'load': 0, 'clear': 1 };
  const STORE_OP_MAP = { 'store': 0, 'discard': 1 };
  const INDEX_FMT_MAP = { 'uint16': 0, 'uint32': 1 };
  const QUERY_TYPE_MAP = { 'occlusion': 0, 'timestamp': 1 };
  const TEX_DIM_MAP = { '1d': 1, '2d': 2, '3d': 3 };
  const VIEW_DIM_MAP = { '1d': 1, '2d': 2, '2d-array': 3, 'cube': 4, 'cube-array': 5, '3d': 6 };
  const ASPECT_MAP = { 'all': 0, 'stencil-only': 1, 'depth-only': 2 };

  /* WebIDL helpers */
  const domStr = v => {
    if (typeof v === 'symbol') throw new TypeError('Cannot convert Symbol to string');
    return String(v);
  };
  const optLabel = desc => (desc && desc.label !== undefined) ? domStr(desc.label) : '';
  const needArgs = (n, req) => {
    if (n < req) throw new TypeError(`Failed to execute: ${req} argument(s) required, but only ${n} present.`);
  };
  const needDict = (v, msg = 'Expected an object dictionary') => {
    if (v === null || typeof v !== 'object') throw new TypeError(msg);
    return v;
  };
  const optDict = v => {
    if (v === undefined || v === null) return {};
    if (typeof v !== 'object') throw new TypeError('Expected an optional dictionary');
    return v;
  };
  const mapEnum = (v, table, defVal, name) => {
    if (v === undefined) return table[defVal];
    const s = domStr(v);
    const code = table[s];
    if (code === undefined) throw new TypeError(`Invalid ${name} enum value '${s}'`);
    return code;
  };
  const mapFormat = v => {
    const s = domStr(v);
    const id = FMT_MAP[s];
    if (!id) throw new TypeError(`Invalid GPUTextureFormat '${s}'`);
    return id;
  };
  const toSize64 = (v, name = 'size') => {
    if (typeof v === 'bigint') v = Number(v);
    else v = +v;
    if (!Number.isFinite(v) || v < 0) throw new TypeError(`Invalid ${name}: must be a non-negative integer`);
    return Math.trunc(v);
  };
  const toU32 = (v, def = 0) => (v === undefined ? def : (toSize64(v) >>> 0));

  function parseExtent3D(v) {
    if (v === null || typeof v !== 'object') throw new TypeError('Invalid GPUExtent3D');
    if (typeof v[Symbol.iterator] === 'function') {
      const arr = [];
      for (const x of v) {
        arr.push(toU32(x));
        if (arr.length > 3) throw new TypeError('GPUExtent3D sequence must have 1..3 elements');
      }
      if (arr.length === 0) throw new TypeError('GPUExtent3D sequence cannot be empty');
      return [arr[0], arr.length > 1 ? arr[1] : 1, arr.length > 2 ? arr[2] : 1];
    }
    if (v.width === undefined) throw new TypeError('GPUExtent3DDict.width is required');
    return [
      toU32(v.width),
      v.height === undefined ? 1 : toU32(v.height),
      v.depthOrArrayLayers === undefined ? 1 : toU32(v.depthOrArrayLayers)
    ];
  }

  function parseOrigin3D(v) {
    if (v === undefined || v === null) return [0, 0, 0];
    if (typeof v !== 'object') throw new TypeError('Invalid GPUOrigin3D');
    if (typeof v[Symbol.iterator] === 'function') {
      const arr = [];
      for (const x of v) {
        arr.push(toU32(x));
        if (arr.length > 3) throw new TypeError('GPUOrigin3D sequence must have 0..3 elements');
      }
      return [arr[0] || 0, arr[1] || 0, arr[2] || 0];
    }
    return [toU32(v.x, 0), toU32(v.y, 0), toU32(v.z, 0)];
  }

  function parseOrigin2D(v) {
    if (v === undefined || v === null) return [0, 0];
    if (typeof v !== 'object') throw new TypeError('Invalid GPUOrigin2D');
    if (typeof v[Symbol.iterator] === 'function') {
      const arr = [];
      for (const x of v) {
        arr.push(toU32(x));
        if (arr.length > 2) throw new TypeError('GPUOrigin2D sequence must have 0..2 elements');
      }
      return [arr[0] || 0, arr[1] || 0];
    }
    return [toU32(v.x, 0), toU32(v.y, 0)];
  }

  function parseColor(v) {
    if (v === undefined || v === null) return [0, 0, 0, 0];
    if (typeof v !== 'object') throw new TypeError('Invalid GPUColor');
    if (typeof v[Symbol.iterator] === 'function') {
      const arr = [];
      for (const x of v) {
        const n = +x;
        if (!Number.isFinite(n)) throw new TypeError('Non-finite GPUColor component');
        arr.push(n);
      }
      if (arr.length !== 4) throw new TypeError('GPUColor sequence requires 4 elements');
      return arr;
    }
    if (v.r === undefined || v.g === undefined || v.b === undefined || v.a === undefined) {
      throw new TypeError('GPUColorDict requires r, g, b, and a');
    }
    const c = [+v.r, +v.g, +v.b, +v.a];
    if (!c.every(Number.isFinite)) throw new TypeError('Non-finite GPUColor component');
    return c;
  }

  function extractBufferSource(data) {
    if (data instanceof ArrayBuffer ||
        (typeof SharedArrayBuffer !== 'undefined' && data instanceof SharedArrayBuffer)) {
      return { ab: data, byteOffset: 0, byteLength: data.byteLength, elemSize: 1 };
    }
    if (ArrayBuffer.isView(data)) {
      const ab = data.buffer;
      const elemSize = (data instanceof DataView) ? 1 : (data.BYTES_PER_ELEMENT || 1);
      return { ab, byteOffset: data.byteOffset, byteLength: data.byteLength, elemSize };
    }
    throw new TypeError('Expected ArrayBuffer or ArrayBufferView');
  }

  function makeFlagNamespace(name, entries) {
    const ns = Object.create(Object.prototype);
    for (const [k, val] of Object.entries(entries)) {
      Object.defineProperty(ns, k, { value: val, writable: false, enumerable: true, configurable: false });
    }
    Object.defineProperty(ns, Symbol.toStringTag, { value: name, configurable: true });
    Object.defineProperty(global, name, { value: ns, writable: true, enumerable: false, configurable: true });
    return ns;
  }

  const GPUBufferUsage = makeFlagNamespace('GPUBufferUsage', {
    MAP_READ: 0x0001, MAP_WRITE: 0x0002, COPY_SRC: 0x0004, COPY_DST: 0x0008,
    INDEX: 0x0010, VERTEX: 0x0020, UNIFORM: 0x0040, STORAGE: 0x0080,
    INDIRECT: 0x0100, QUERY_RESOLVE: 0x0200
  });
  const GPUTextureUsage = makeFlagNamespace('GPUTextureUsage', {
    COPY_SRC: 0x01, COPY_DST: 0x02, TEXTURE_BINDING: 0x04,
    STORAGE_BINDING: 0x08, RENDER_ATTACHMENT: 0x10
  });
  makeFlagNamespace('GPUColorWrite', {
    RED: 0x1, GREEN: 0x2, BLUE: 0x4, ALPHA: 0x8, ALL: 0xF
  });
  const GPUMapMode = makeFlagNamespace('GPUMapMode', {
    READ: 0x0001, WRITE: 0x0002
  });
  makeFlagNamespace('GPUShaderStage', {
    VERTEX: 0x1, FRAGMENT: 0x2, COMPUTE: 0x4
  });

  /* Error & Event Classes */
  class GPUError {
    #message;
    constructor(k, msg) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#message = domStr(msg);
    }
    get message() { return this.#message; }
  }

  class GPUValidationError extends GPUError {
    constructor(message) {
      needArgs(arguments.length, 1);
      super(secret, message);
    }
  }

  class GPUOutOfMemoryError extends GPUError {
    constructor(message) {
      needArgs(arguments.length, 1);
      super(secret, message);
    }
  }

  class GPUInternalError extends GPUError {
    constructor(message) {
      needArgs(arguments.length, 1);
      super(secret, message);
    }
  }

  class GPUPipelineError extends DOMException {
    #reason;
    constructor(message = '', options) {
      const opts = (typeof options === 'string') ? { reason: options } : optDict(options);
      const reason = opts.reason === undefined ? 'validation' : domStr(opts.reason);
      if (reason !== 'validation' && reason !== 'internal') {
        throw new TypeError(`Invalid GPUPipelineErrorReason '${reason}'`);
      }
      super(domStr(message), 'GPUPipelineError');
      this.#reason = reason;
    }
    get reason() { return this.#reason; }
  }

  class GPUUncapturedErrorEvent extends Event {
    #error;
    constructor(type, eventInitDict) {
      needArgs(arguments.length, 2);
      const init = needDict(eventInitDict, 'GPUUncapturedErrorEventInit required');
      if (!(init.error instanceof GPUError)) {
        throw new TypeError('GPUUncapturedErrorEventInit.error must be a GPUError');
      }
      super(domStr(type), init);
      this.#error = init.error;
    }
    get error() { return this.#error; }
  }

  /* Capabilities, Features, Limits, AdapterInfo & Compilation Diagnostics */
  class GPUSupportedFeatures {
    #set;
    constructor(k, list) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#set = new Set(list);
    }
    get size() { return this.#set.size; }
    has(v) { needArgs(arguments.length, 1); return this.#set.has(domStr(v)); }
    values() { return this.#set.values(); }
    keys() { return this.#set.keys(); }
    entries() { return this.#set.entries(); }
    forEach(cb, thisArg) {
      if (typeof cb !== 'function') throw new TypeError('Callback function required');
      for (const v of this.#set) cb.call(thisArg, v, v, this);
    }
  }
  GPUSupportedFeatures.prototype[Symbol.iterator] = GPUSupportedFeatures.prototype.values;

  class WGSLLanguageFeatures {
    #set;
    constructor(k, list) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#set = new Set(list);
    }
    get size() { return this.#set.size; }
    has(v) { needArgs(arguments.length, 1); return this.#set.has(domStr(v)); }
    values() { return this.#set.values(); }
    keys() { return this.#set.keys(); }
    entries() { return this.#set.entries(); }
    forEach(cb, thisArg) {
      if (typeof cb !== 'function') throw new TypeError('Callback function required');
      for (const v of this.#set) cb.call(thisArg, v, v, this);
    }
  }
  WGSLLanguageFeatures.prototype[Symbol.iterator] = WGSLLanguageFeatures.prototype.values;

  const LIMIT_KEYS = [
    'maxTextureDimension1D', 'maxTextureDimension2D', 'maxTextureDimension3D',
    'maxTextureArrayLayers', 'maxBindGroups', 'maxBindGroupsPlusVertexBuffers',
    'maxBindingsPerBindGroup', 'maxDynamicUniformBuffersPerPipelineLayout',
    'maxDynamicStorageBuffersPerPipelineLayout', 'maxSampledTexturesPerShaderStage',
    'maxSamplersPerShaderStage', 'maxStorageBuffersPerShaderStage',
    'maxStorageTexturesPerShaderStage', 'maxUniformBuffersPerShaderStage',
    'maxUniformBufferBindingSize', 'maxStorageBufferBindingSize',
    'minUniformBufferOffsetAlignment', 'minStorageBufferOffsetAlignment',
    'maxVertexBuffers', 'maxBufferSize', 'maxVertexAttributes',
    'maxVertexBufferArrayStride', 'maxInterStageShaderComponents',
    'maxInterStageShaderVariables', 'maxColorAttachments',
    'maxColorAttachmentBytesPerSample', 'maxComputeWorkgroupStorageSize',
    'maxComputeInvocationsPerWorkgroup', 'maxComputeWorkgroupSizeX',
    'maxComputeWorkgroupSizeY', 'maxComputeWorkgroupSizeZ',
    'maxComputeWorkgroupsPerDimension'
  ];
  const MIN_ALIGN_LIMITS = new Set([
    'minUniformBufferOffsetAlignment', 'minStorageBufferOffsetAlignment'
  ]);

  let getLimitsRecord;
  class GPUSupportedLimits {
    #rec;
    constructor(k, rec) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#rec = rec;
    }
    static { getLimitsRecord = self => self.#rec; }
  }
  for (const lk of LIMIT_KEYS) {
    Object.defineProperty(GPUSupportedLimits.prototype, lk, {
      get() { return getLimitsRecord(this)[lk]; },
      enumerable: true,
      configurable: true
    });
  }

  class GPUAdapterInfo {
    #vendor; #architecture; #device; #description;
    constructor(k, info) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#vendor = info.vendor || '';
      this.#architecture = info.architecture || '';
      this.#device = info.device || '';
      this.#description = info.description || '';
    }
    get vendor() { return this.#vendor; }
    get architecture() { return this.#architecture; }
    get device() { return this.#device; }
    get description() { return this.#description; }
    get subgroupMinSize() { return 4; }
    get subgroupMaxSize() { return 64; }
    get isFallbackAdapter() { return false; }
  }

  class GPUDeviceLostInfo {
    #reason; #message;
    constructor(k, reason, message) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#reason = reason;
      this.#message = message;
    }
    get reason() { return this.#reason; }
    get message() { return this.#message; }
  }

  class GPUCompilationMessage {
    #message; #type; #lineNum; #linePos; #offset; #length;
    constructor(k, m) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#message = m.message || '';
      this.#type = m.type || 'error';
      this.#lineNum = m.lineNum >>> 0;
      this.#linePos = m.linePos >>> 0;
      this.#offset = m.offset >>> 0;
      this.#length = m.length >>> 0;
    }
    get message() { return this.#message; }
    get type() { return this.#type; }
    get lineNum() { return this.#lineNum; }
    get linePos() { return this.#linePos; }
    get offset() { return this.#offset; }
    get length() { return this.#length; }
  }

  class GPUCompilationInfo {
    #messages;
    constructor(k, msgs) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#messages = Object.freeze(msgs.map(m => new GPUCompilationMessage(secret, m)));
    }
    get messages() { return this.#messages; }
  }

  /* Internal maps linking JS wrappers <-> native C handles & owning GPUDevice */
  const handleMap = new WeakMap();
  const deviceOwnerMap = new WeakMap();
  const errorScopesMap = new WeakMap();

  function getHandle(obj, expectedCtor, typeName) {
    if (!(obj instanceof expectedCtor)) {
      throw new TypeError(`Expected ${typeName}`);
    }
    return handleMap.get(obj);
  }

  function makeGpuError(kind, msg) {
    if (kind === 2) return new GPUOutOfMemoryError(msg);
    if (kind === 3) return new GPUInternalError(msg);
    return new GPUValidationError(msg);
  }

  function routeDeviceError(dev, kind, msg) {
    if (!dev) return;
    const filterName = kind === 2 ? 'out-of-memory' : (kind === 3 ? 'internal' : 'validation');
    const errObj = makeGpuError(kind, msg);
    const scopes = errorScopesMap.get(dev);
    if (scopes) {
      for (let i = scopes.length - 1; i >= 0; --i) {
        if (scopes[i].filter === filterName) {
          if (scopes[i].error === null) scopes[i].error = errObj;
          return;
        }
      }
    }
    try {
      dev.dispatchEvent(new GPUUncapturedErrorEvent('uncapturederror', { error: errObj }));
    } catch (_) {}
  }

  function flushDeviceError(dev) {
    let err;
    while ((err = bridge(OP_TAKE_ERROR)) !== null) {
      routeDeviceError(dev, err[0], err[1]);
    }
  }

  function clearPendingErrors() {
    let first = null, err;
    while ((err = bridge(OP_TAKE_ERROR)) !== null) {
      if (!first) first = err;
    }
    return first;
  }

  /* Forward parser declarations */
  let normalizeBglEntries, normalizeBindGroupEntries, normalizeRenderPipelineDesc, normalizeRenderPassDesc;

  /* GPU & GPUAdapter */
  const wgslFeaturesSingleton = new WGSLLanguageFeatures(secret, [
    'readonly_and_readwrite_storage_textures',
    'packed_4x8_integer_dot_product',
    'unrestricted_pointer_parameters',
    'pointer_composite_access'
  ]);

  class GPU {
    constructor(k) {
      if (k !== secret) throw new TypeError('Illegal constructor');
    }
    get wgslLanguageFeatures() {
      if (this !== gpuSingleton) throw new TypeError('Illegal GPU receiver');
      return wgslFeaturesSingleton;
    }
    getPreferredCanvasFormat() {
      if (this !== gpuSingleton) throw new TypeError('Illegal GPU receiver');
      return bridge(OP_PREFERRED_FORMAT);
    }
    requestAdapter(options) {
      if (this !== gpuSingleton) return Promise.reject(new TypeError('Illegal GPU receiver'));
      let opts;
      try {
        opts = optDict(options);
        if (opts.powerPreference !== undefined) {
          const pp = domStr(opts.powerPreference);
          if (pp !== 'low-power' && pp !== 'high-performance') {
            return Promise.reject(new TypeError(`Invalid GPUPowerPreference '${pp}'`));
          }
        }
      } catch (e) {
        return Promise.reject(e);
      }
      if (opts.forceFallbackAdapter) return Promise.resolve(null);
      const caps = bridge(OP_QUERY_ADAPTER);
      if (!caps) return Promise.resolve(null);
      return Promise.resolve(new GPUAdapter(secret, caps));
    }
  }
  const gpuSingleton = new GPU(secret);

  const FEATURE_BITS = {
    'depth32float-stencil8': 1 << 0,
    'float32-filterable': 1 << 1,
    'timestamp-query': 1 << 2,
    'texture-compression-bc': 1 << 3,
    'texture-compression-etc2': 1 << 4,
    'texture-compression-astc': 1 << 5,
    'bgra8unorm-storage': 1 << 6,
    'depth-clip-control': 1 << 7,
    'rg11b10ufloat-renderable': 1 << 8
  };

  class GPUAdapter {
    #features; #limits; #info; #rawLimits;
    constructor(k, caps) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#features = new GPUSupportedFeatures(secret, caps.features);
      this.#rawLimits = caps.limits;
      this.#limits = new GPUSupportedLimits(secret, Object.assign({}, caps.limits));
      this.#info = new GPUAdapterInfo(secret, caps.info);
    }
    get features() { return this.#features; }
    get limits() { return this.#limits; }
    get info() { return this.#info; }
    get isFallbackAdapter() { return false; }
    requestAdapterInfo() { return Promise.resolve(this.#info); }
    requestDevice(descriptor) {
      let desc;
      try {
        desc = optDict(descriptor);
      } catch (e) {
        return Promise.reject(e);
      }
      const reqFeatNames = [];
      let featBits = 0;
      if (desc.requiredFeatures !== undefined) {
        if (desc.requiredFeatures === null || typeof desc.requiredFeatures[Symbol.iterator] !== 'function') {
          return Promise.reject(new TypeError('requiredFeatures must be a sequence'));
        }
        for (const f of desc.requiredFeatures) {
          const fname = domStr(f);
          if (!this.#features.has(fname)) {
            return Promise.reject(new TypeError(`Unsupported GPUFeatureName '${fname}'`));
          }
          if (!reqFeatNames.includes(fname)) reqFeatNames.push(fname);
          featBits |= (FEATURE_BITS[fname] || 0);
        }
      }
      const devLimitsRec = Object.assign({}, this.#rawLimits);
      if (desc.requiredLimits !== undefined && desc.requiredLimits !== null) {
        if (typeof desc.requiredLimits !== 'object') {
          return Promise.reject(new TypeError('requiredLimits must be a record'));
        }
        for (const [lk, lv] of Object.entries(desc.requiredLimits)) {
          if (lv === undefined) continue;
          if (!(lk in this.#rawLimits)) {
            return Promise.reject(new DOMException(`Unknown limit '${lk}'`, 'OperationError'));
          }
          const val = toSize64(lv, lk);
          const supported = this.#rawLimits[lk];
          if (MIN_ALIGN_LIMITS.has(lk)) {
            if (val < supported || (val & (val - 1)) !== 0) {
              return Promise.reject(new DOMException(`Invalid alignment limit '${lk}'`, 'OperationError'));
            }
          } else if (val > supported) {
            return Promise.reject(new DOMException(`Requested limit '${lk}' (${val}) exceeds adapter limit (${supported})`, 'OperationError'));
          }
          devLimitsRec[lk] = val;
        }
      }
      const devLabel = optLabel(desc);
      const qLabel = desc.defaultQueue ? optLabel(optDict(desc.defaultQueue)) : '';
      const devH = bridge(OP_CREATE_DEVICE, featBits);
      clearPendingErrors();
      const dev = new GPUDevice(secret, devH, reqFeatNames, devLimitsRec, this.#info, devLabel, qLabel);
      return Promise.resolve(dev);
    }
  }

  /* GPUDevice & GPUQueue */
  class GPUDevice extends EventTarget {
    #features; #limits; #adapterInfo; #queue; #label; #lostPromise; #resolveLost;
    #uncapturedHandler = null; #destroyed = false;

    constructor(k, devH, featNames, limitsRec, adapterInfo, label, queueLabel) {
      super();
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, devH);
      errorScopesMap.set(this, []);
      this.#features = new GPUSupportedFeatures(secret, featNames);
      this.#limits = new GPUSupportedLimits(secret, limitsRec);
      this.#adapterInfo = adapterInfo;
      this.#label = label;
      let resLost;
      this.#lostPromise = new Promise(resolve => { resLost = resolve; });
      this.#resolveLost = resLost;
      this.#queue = new GPUQueue(secret, this, queueLabel);
    }

    get features() { return this.#features; }
    get limits() { return this.#limits; }
    get adapterInfo() { return this.#adapterInfo; }
    get queue() { return this.#queue; }
    get lost() { return this.#lostPromise; }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }

    get onuncapturederror() { return this.#uncapturedHandler; }
    set onuncapturederror(fn) {
      if (this.#uncapturedHandler) {
        this.removeEventListener('uncapturederror', this.#uncapturedHandler);
        this.#uncapturedHandler = null;
      }
      if (typeof fn === 'function') {
        this.#uncapturedHandler = fn;
        this.addEventListener('uncapturederror', fn);
      }
    }

    destroy() {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      if (this.#destroyed) return;
      this.#destroyed = true;
      bridge(OP_DESTROY_DEVICE, devH);
      clearPendingErrors();
      this.#resolveLost(new GPUDeviceLostInfo(secret, 'destroyed', 'Device was destroyed.'));
    }

    pushErrorScope(filter) {
      getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const f = domStr(filter);
      if (f !== 'validation' && f !== 'out-of-memory' && f !== 'internal') {
        throw new TypeError(`Invalid GPUErrorFilter '${f}'`);
      }
      errorScopesMap.get(this).push({ filter: f, error: null });
    }

    popErrorScope() {
      try {
        getHandle(this, GPUDevice, 'GPUDevice');
      } catch (e) {
        return Promise.reject(e);
      }
      const scopes = errorScopesMap.get(this);
      if (!scopes || scopes.length === 0) {
        return Promise.reject(new DOMException('Error scope stack is empty', 'OperationError'));
      }
      const top = scopes.pop();
      return Promise.resolve(top.error);
    }

    createBuffer(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const d = needDict(descriptor, 'GPUBufferDescriptor required');
      if (d.size === undefined || d.usage === undefined) {
        throw new TypeError('GPUBufferDescriptor requires size and usage');
      }
      const size = toSize64(d.size, 'size');
      const usage = toU32(d.usage);
      const mapped = !!d.mappedAtCreation;
      if (mapped && (size % 4) !== 0) {
        throw new RangeError('Buffer size must be a multiple of 4 when mappedAtCreation is true');
      }
      const bufH = bridge(OP_CREATE_BUFFER, devH, size, usage, mapped);
      flushDeviceError(this);
      const buf = new GPUBuffer(secret, this, bufH, size, usage, optLabel(d));
      return buf;
    }

    createTexture(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const d = needDict(descriptor, 'GPUTextureDescriptor required');
      if (d.size === undefined || d.format === undefined || d.usage === undefined) {
        throw new TypeError('GPUTextureDescriptor requires size, format, and usage');
      }
      const [w, h, layers] = parseExtent3D(d.size);
      const mips = d.mipLevelCount === undefined ? 1 : toU32(d.mipLevelCount);
      const samples = d.sampleCount === undefined ? 1 : toU32(d.sampleCount);
      const dimStr = d.dimension === undefined ? '2d' : domStr(d.dimension);
      const dimCode = mapEnum(dimStr, TEX_DIM_MAP, '2d', 'GPUTextureDimension');
      const fmtCode = mapFormat(d.format);
      const usage = toU32(d.usage);
      if (d.viewFormats !== undefined) {
        if (d.viewFormats === null || typeof d.viewFormats[Symbol.iterator] !== 'function') {
          throw new TypeError('viewFormats must be a sequence');
        }
        for (const vf of d.viewFormats) {
          if (mapFormat(vf) !== fmtCode) {
            const baseA = FMT_NAMES[fmtCode].replace(/-srgb$/, '');
            const baseB = domStr(vf).replace(/-srgb$/, '');
            if (baseA !== baseB) {
              routeDeviceError(this, 1, 'Incompatible viewFormats entry');
            }
          }
        }
      }
      const texH = bridge(OP_CREATE_TEXTURE, devH, w, h, layers, mips, samples, dimCode, fmtCode, usage);
      flushDeviceError(this);
      return new GPUTexture(secret, this, texH, w, h, layers, mips, samples, dimStr, FMT_NAMES[fmtCode], usage, optLabel(d));
    }

    createSampler(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      const d = optDict(descriptor);
      const addrU = mapEnum(d.addressModeU, ADDR_MAP, 'clamp-to-edge', 'GPUAddressMode');
      const addrV = mapEnum(d.addressModeV, ADDR_MAP, 'clamp-to-edge', 'GPUAddressMode');
      const addrW = mapEnum(d.addressModeW, ADDR_MAP, 'clamp-to-edge', 'GPUAddressMode');
      const magF = mapEnum(d.magFilter, FILTER_MAP, 'nearest', 'GPUFilterMode');
      const minF = mapEnum(d.minFilter, FILTER_MAP, 'nearest', 'GPUFilterMode');
      const mipF = mapEnum(d.mipmapFilter, FILTER_MAP, 'nearest', 'GPUMipmapFilterMode');
      const lodMin = d.lodMinClamp === undefined ? 0 : +d.lodMinClamp;
      const lodMax = d.lodMaxClamp === undefined ? 32 : +d.lodMaxClamp;
      if (!Number.isFinite(lodMin) || !Number.isFinite(lodMax)) {
        throw new TypeError('Non-finite LOD clamp');
      }
      const cmp = d.compare === undefined ? -1 : mapEnum(d.compare, CMP_MAP, 'always', 'GPUCompareFunction');
      const aniso = d.maxAnisotropy === undefined ? 1 : (toSize64(d.maxAnisotropy) >>> 0);
      const smpH = bridge(OP_CREATE_SAMPLER, devH, addrU, addrV, addrW, magF, minF, mipF, lodMin, lodMax, cmp, aniso);
      flushDeviceError(this);
      return new GPUSampler(secret, this, smpH, optLabel(d));
    }

    createShaderModule(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const d = needDict(descriptor, 'GPUShaderModuleDescriptor required');
      if (d.code === undefined) throw new TypeError('GPUShaderModuleDescriptor.code is required');
      const code = domStr(d.code);
      const [modH, rawMsgs] = bridge(OP_CREATE_SHADER_MODULE, devH, code);
      flushDeviceError(this);
      return new GPUShaderModule(secret, this, modH, rawMsgs, optLabel(d));
    }

    createBindGroupLayout(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const d = needDict(descriptor, 'GPUBindGroupLayoutDescriptor required');
      const entries = normalizeBglEntries(d.entries);
      const bglH = bridge(OP_CREATE_BGL, devH, entries);
      flushDeviceError(this);
      return new GPUBindGroupLayout(secret, this, bglH, optLabel(d));
    }

    createPipelineLayout(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const d = needDict(descriptor, 'GPUPipelineLayoutDescriptor required');
      if (!d.bindGroupLayouts || typeof d.bindGroupLayouts[Symbol.iterator] !== 'function') {
        throw new TypeError('GPUPipelineLayoutDescriptor.bindGroupLayouts sequence required');
      }
      const bglHandles = [];
      for (const bgl of d.bindGroupLayouts) {
        if (bgl === null || bgl === undefined) bglHandles.push(null);
        else bglHandles.push(getHandle(bgl, GPUBindGroupLayout, 'GPUBindGroupLayout'));
      }
      const plH = bridge(OP_CREATE_PIPELINE_LAYOUT, devH, bglHandles);
      flushDeviceError(this);
      return new GPUPipelineLayout(secret, this, plH, optLabel(d));
    }

    createBindGroup(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const d = needDict(descriptor, 'GPUBindGroupDescriptor required');
      const bglH = getHandle(d.layout, GPUBindGroupLayout, 'GPUBindGroupLayout');
      const entries = normalizeBindGroupEntries(d.entries);
      const bgH = bridge(OP_CREATE_BIND_GROUP, devH, bglH, entries);
      flushDeviceError(this);
      return new GPUBindGroup(secret, this, bgH, optLabel(d));
    }

    createRenderPipeline(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const norm = normalizeRenderPipelineDesc(descriptor);
      const rpH = bridge(OP_CREATE_RENDER_PIPELINE, devH, norm.layoutH, norm);
      flushDeviceError(this);
      return new GPURenderPipeline(secret, this, rpH, norm.label);
    }

    createRenderPipelineAsync(descriptor) {
      try {
        const devH = getHandle(this, GPUDevice, 'GPUDevice');
        needArgs(arguments.length, 1);
        const norm = normalizeRenderPipelineDesc(descriptor);
        clearPendingErrors();
        const rpH = bridge(OP_CREATE_RENDER_PIPELINE, devH, norm.layoutH, norm);
        const err = clearPendingErrors();
        if (err) {
          return Promise.reject(new GPUPipelineError(err[1], err[0] === 3 ? 'internal' : 'validation'));
        }
        return Promise.resolve(new GPURenderPipeline(secret, this, rpH, norm.label));
      } catch (e) {
        return Promise.reject(e);
      }
    }

    createComputePipeline(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const d = needDict(descriptor, 'GPUComputePipelineDescriptor required');
      let layoutH = null;
      if (d.layout !== undefined && d.layout !== 'auto') {
        layoutH = getHandle(d.layout, GPUPipelineLayout, 'GPUPipelineLayout');
      }
      const comp = needDict(d.compute, 'GPUComputePipelineDescriptor.compute required');
      const modH = getHandle(comp.module, GPUShaderModule, 'GPUShaderModule');
      const ep = comp.entryPoint === undefined ? null : domStr(comp.entryPoint);
      const cpH = bridge(OP_CREATE_COMPUTE_PIPELINE, devH, layoutH, modH, ep);
      flushDeviceError(this);
      return new GPUComputePipeline(secret, this, cpH, optLabel(d));
    }

    createComputePipelineAsync(descriptor) {
      try {
        const devH = getHandle(this, GPUDevice, 'GPUDevice');
        needArgs(arguments.length, 1);
        const d = needDict(descriptor, 'GPUComputePipelineDescriptor required');
        let layoutH = null;
        if (d.layout !== undefined && d.layout !== 'auto') {
          layoutH = getHandle(d.layout, GPUPipelineLayout, 'GPUPipelineLayout');
        }
        const comp = needDict(d.compute, 'GPUComputePipelineDescriptor.compute required');
        const modH = getHandle(comp.module, GPUShaderModule, 'GPUShaderModule');
        const ep = comp.entryPoint === undefined ? null : domStr(comp.entryPoint);
        clearPendingErrors();
        const cpH = bridge(OP_CREATE_COMPUTE_PIPELINE, devH, layoutH, modH, ep);
        const err = clearPendingErrors();
        if (err) {
          return Promise.reject(new GPUPipelineError(err[1], err[0] === 3 ? 'internal' : 'validation'));
        }
        return Promise.resolve(new GPUComputePipeline(secret, this, cpH, optLabel(d)));
      } catch (e) {
        return Promise.reject(e);
      }
    }

    createCommandEncoder(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      const d = optDict(descriptor);
      const encH = bridge(OP_CREATE_COMMAND_ENCODER, devH);
      flushDeviceError(this);
      return new GPUCommandEncoder(secret, this, encH, optLabel(d));
    }

    createQuerySet(descriptor) {
      const devH = getHandle(this, GPUDevice, 'GPUDevice');
      needArgs(arguments.length, 1);
      const d = needDict(descriptor, 'GPUQuerySetDescriptor required');
      if (d.type === undefined || d.count === undefined) {
        throw new TypeError('GPUQuerySetDescriptor requires type and count');
      }
      const typeStr = domStr(d.type);
      const typeCode = mapEnum(typeStr, QUERY_TYPE_MAP, 'occlusion', 'GPUQueryType');
      const count = toU32(d.count);
      const qsH = bridge(OP_CREATE_QUERY_SET, devH, typeCode, count);
      flushDeviceError(this);
      return new GPUQuerySet(secret, this, qsH, typeStr, count, optLabel(d));
    }
  }

  class GPUQueue {
    #label;
    constructor(k, dev, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      deviceOwnerMap.set(this, dev);
      handleMap.set(this, handleMap.get(dev));
      this.#label = label || '';
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }

    submit(commandBuffers) {
      const devH = getHandle(this, GPUQueue, 'GPUQueue');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 1);
      if (commandBuffers === null || typeof commandBuffers !== 'object' ||
          typeof commandBuffers[Symbol.iterator] !== 'function') {
        throw new TypeError('commandBuffers must be a sequence');
      }
      const cbHandles = [];
      for (const cb of commandBuffers) {
        cbHandles.push(getHandle(cb, GPUCommandBuffer, 'GPUCommandBuffer'));
      }
      bridge(OP_QUEUE_SUBMIT, devH, cbHandles);
      flushDeviceError(dev);
    }

    onSubmittedWorkDone() {
      let devH, dev;
      try {
        devH = getHandle(this, GPUQueue, 'GPUQueue');
        dev = deviceOwnerMap.get(this);
      } catch (e) {
        return Promise.reject(e);
      }
      bridge(OP_QUEUE_WAIT_IDLE, devH);
      flushDeviceError(dev);
      return Promise.resolve(undefined);
    }

    writeBuffer(buffer, bufferOffset, data, dataOffset = 0, size = undefined) {
      const devH = getHandle(this, GPUQueue, 'GPUQueue');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 3);
      const bufH = getHandle(buffer, GPUBuffer, 'GPUBuffer');
      const bOff = toSize64(bufferOffset, 'bufferOffset');
      const src = extractBufferSource(data);
      const dOffElem = toSize64(dataOffset, 'dataOffset');
      const dByteOff = dOffElem * src.elemSize;
      if (dByteOff > src.byteLength) {
        throw new DOMException('dataOffset exceeds data length', 'OperationError');
      }
      const byteSize = size === undefined ? (src.byteLength - dByteOff) : (toSize64(size, 'size') * src.elemSize);
      if (dByteOff + byteSize > src.byteLength) {
        throw new DOMException('dataOffset + size exceeds data length', 'OperationError');
      }
      bridge(OP_QUEUE_WRITE_BUFFER, devH, bufH, bOff, src.ab, src.byteOffset + dByteOff, byteSize);
      flushDeviceError(dev);
    }

    writeTexture(destination, data, dataLayout, size) {
      const devH = getHandle(this, GPUQueue, 'GPUQueue');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 4);
      const dst = needDict(destination, 'GPUTexelCopyTextureInfo required');
      const texH = getHandle(dst.texture, GPUTexture, 'GPUTexture');
      const mip = toU32(dst.mipLevel, 0);
      const [ox, oy, oz] = parseOrigin3D(dst.origin);
      const aspect = mapEnum(dst.aspect, ASPECT_MAP, 'all', 'GPUTextureAspect');
      const src = extractBufferSource(data);
      const lay = optDict(dataLayout);
      const layOff = lay.offset === undefined ? 0 : toSize64(lay.offset, 'offset');
      const bpr = lay.bytesPerRow === undefined ? 0 : toU32(lay.bytesPerRow);
      const rpi = lay.rowsPerImage === undefined ? 0 : toU32(lay.rowsPerImage);
      const [w, h, d] = parseExtent3D(size);
      if (layOff > src.byteLength) {
        routeDeviceError(dev, 1, 'writeTexture dataLayout.offset exceeds data byteLength');
        return;
      }
      bridge(OP_QUEUE_WRITE_TEXTURE, devH, texH, mip, ox, oy, oz, aspect,
             src.ab, src.byteOffset + layOff, src.byteLength - layOff, bpr, rpi, w, h, d);
      flushDeviceError(dev);
    }

    copyExternalImageToTexture(source, destination, copySize) {
      const devH = getHandle(this, GPUQueue, 'GPUQueue');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 3);
      const s = needDict(source, 'GPUCopyExternalImageSourceInfo required');
      if (s.source === undefined || s.source === null) {
        throw new TypeError('GPUCopyExternalImageSourceInfo.source required');
      }
      const [sx, sy] = parseOrigin2D(s.origin);
      const flipY = !!s.flipY;
      const dst = needDict(destination, 'GPUCopyExternalImageDestInfo required');
      const texH = getHandle(dst.texture, GPUTexture, 'GPUTexture');
      const mip = toU32(dst.mipLevel, 0);
      const [dx, dy, dz] = parseOrigin3D(dst.origin);
      if (dst.colorSpace !== undefined) {
        const cs = domStr(dst.colorSpace);
        if (cs !== 'srgb' && cs !== 'display-p3') throw new TypeError(`Invalid PredefinedColorSpace '${cs}'`);
      }
      const premul = !!dst.premultipliedAlpha;
      const [w, h, d] = parseExtent3D(copySize);
      bridge(OP_QUEUE_COPY_EXT_IMAGE, devH, s.source, sx, sy, flipY, texH, mip, dx, dy, dz, premul, w, h, d);
      flushDeviceError(dev);
    }
  }

  /* Resource & Pipeline Classes */
  const MAP_STATES = ['unmapped', 'pending', 'mapped'];

  class GPUBuffer {
    #size; #usage; #label;
    constructor(k, dev, h, size, usage, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#size = size;
      this.#usage = usage;
      this.#label = label;
    }
    get size() { getHandle(this, GPUBuffer, 'GPUBuffer'); return this.#size; }
    get usage() { getHandle(this, GPUBuffer, 'GPUBuffer'); return this.#usage; }
    get mapState() {
      const h = getHandle(this, GPUBuffer, 'GPUBuffer');
      return MAP_STATES[bridge(OP_BUF_STATE, h)] || 'unmapped';
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }

    mapAsync(mode, offset = 0, size = undefined) {
      let h, dev, m, off, sz;
      try {
        h = getHandle(this, GPUBuffer, 'GPUBuffer');
        dev = deviceOwnerMap.get(this);
        needArgs(arguments.length, 1);
        m = toU32(mode);
        off = toSize64(offset, 'offset');
        if (off > this.#size) {
          routeDeviceError(dev, 1, 'mapAsync offset exceeds buffer size');
          return Promise.reject(new DOMException('mapAsync offset out of bounds', 'OperationError'));
        }
        sz = size === undefined ? (this.#size - off) : toSize64(size, 'size');
      } catch (e) {
        return Promise.reject(e);
      }
      const serial = bridge(OP_BUF_MAP_PREPARE, h, m, off, sz);
      flushDeviceError(dev);
      if (!serial) {
        return Promise.reject(new DOMException('GPUBuffer.mapAsync failed validation', 'OperationError'));
      }
      return Promise.resolve().then(() => {
        const committed = bridge(OP_BUF_MAP_COMMIT, h, serial);
        if (!committed) {
          throw new DOMException('GPUBuffer mapping was aborted before completion', 'AbortError');
        }
        return undefined;
      });
    }

    getMappedRange(offset = 0, size = undefined) {
      const h = getHandle(this, GPUBuffer, 'GPUBuffer');
      const off = toSize64(offset, 'offset');
      if (off > this.#size) {
        throw new DOMException('getMappedRange offset exceeds buffer size', 'OperationError');
      }
      const sz = size === undefined ? (this.#size - off) : toSize64(size, 'size');
      const ab = bridge(OP_BUF_GET_MAPPED_RANGE, h, off, sz);
      if (!ab) {
        throw new DOMException('Invalid getMappedRange state, alignment, bounds, or overlap', 'OperationError');
      }
      return ab;
    }

    unmap() {
      const h = getHandle(this, GPUBuffer, 'GPUBuffer');
      const dev = deviceOwnerMap.get(this);
      bridge(OP_BUF_UNMAP, h);
      flushDeviceError(dev);
    }

    destroy() {
      const h = getHandle(this, GPUBuffer, 'GPUBuffer');
      bridge(OP_BUF_DESTROY, h);
      clearPendingErrors();
    }
  }

  class GPUTexture {
    #width; #height; #depthOrArrayLayers; #mipLevelCount; #sampleCount;
    #dimension; #format; #usage; #label;
    constructor(k, dev, h, w, ht, d, mips, samples, dim, fmt, usage, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#width = w;
      this.#height = ht;
      this.#depthOrArrayLayers = d;
      this.#mipLevelCount = mips;
      this.#sampleCount = samples;
      this.#dimension = dim;
      this.#format = fmt;
      this.#usage = usage;
      this.#label = label;
    }
    get width() { getHandle(this, GPUTexture, 'GPUTexture'); return this.#width; }
    get height() { getHandle(this, GPUTexture, 'GPUTexture'); return this.#height; }
    get depthOrArrayLayers() { getHandle(this, GPUTexture, 'GPUTexture'); return this.#depthOrArrayLayers; }
    get mipLevelCount() { getHandle(this, GPUTexture, 'GPUTexture'); return this.#mipLevelCount; }
    get sampleCount() { getHandle(this, GPUTexture, 'GPUTexture'); return this.#sampleCount; }
    get dimension() { getHandle(this, GPUTexture, 'GPUTexture'); return this.#dimension; }
    get format() { getHandle(this, GPUTexture, 'GPUTexture'); return this.#format; }
    get usage() { getHandle(this, GPUTexture, 'GPUTexture'); return this.#usage; }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }

    createView(descriptor) {
      const h = getHandle(this, GPUTexture, 'GPUTexture');
      const dev = deviceOwnerMap.get(this);
      const d = optDict(descriptor);
      const fmtCode = d.format === undefined ? 0 : mapFormat(d.format);
      const vdimCode = d.dimension === undefined ? 0 : mapEnum(d.dimension, VIEW_DIM_MAP, '2d', 'GPUTextureViewDimension');
      const aspectCode = mapEnum(d.aspect, ASPECT_MAP, 'all', 'GPUTextureAspect');
      const baseMip = toU32(d.baseMipLevel, 0);
      const mipCount = d.mipLevelCount === undefined ? 0 : toU32(d.mipLevelCount);
      const baseLayer = toU32(d.baseArrayLayer, 0);
      const layerCount = d.arrayLayerCount === undefined ? 0 : toU32(d.arrayLayerCount);
      const viewH = bridge(OP_CREATE_TEXTURE_VIEW, h, fmtCode, vdimCode, aspectCode, baseMip, mipCount, baseLayer, layerCount);
      flushDeviceError(dev);
      return new GPUTextureView(secret, dev, viewH, optLabel(d));
    }

    destroy() {
      const h = getHandle(this, GPUTexture, 'GPUTexture');
      bridge(OP_TEX_DESTROY, h);
      clearPendingErrors();
    }
  }

  class GPUTextureView {
    #label;
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
  }

  class GPUSampler {
    #label;
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
  }

  class GPUShaderModule {
    #info; #label;
    constructor(k, dev, h, rawMsgs, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#info = new GPUCompilationInfo(secret, rawMsgs || []);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
    getCompilationInfo() {
      try {
        getHandle(this, GPUShaderModule, 'GPUShaderModule');
      } catch (e) {
        return Promise.reject(e);
      }
      return Promise.resolve(this.#info);
    }
  }

  class GPUBindGroupLayout {
    #label;
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
  }

  class GPUPipelineLayout {
    #label;
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
  }

  class GPUBindGroup {
    #label;
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
  }

  class GPURenderPipeline {
    #label; #bglCache = [];
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
    getBindGroupLayout(index) {
      const h = getHandle(this, GPURenderPipeline, 'GPURenderPipeline');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 1);
      const idx = toU32(index);
      if (this.#bglCache[idx]) return this.#bglCache[idx];
      const bglH = bridge(OP_PIPELINE_GET_BGL, h, idx);
      flushDeviceError(dev);
      const bgl = new GPUBindGroupLayout(secret, dev, bglH, '');
      if (idx < 4) this.#bglCache[idx] = bgl;
      return bgl;
    }
  }

  class GPUComputePipeline {
    #label; #bglCache = [];
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
    getBindGroupLayout(index) {
      const h = getHandle(this, GPUComputePipeline, 'GPUComputePipeline');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 1);
      const idx = toU32(index);
      if (this.#bglCache[idx]) return this.#bglCache[idx];
      const bglH = bridge(OP_PIPELINE_GET_BGL, h, idx);
      flushDeviceError(dev);
      const bgl = new GPUBindGroupLayout(secret, dev, bglH, '');
      if (idx < 4) this.#bglCache[idx] = bgl;
      return bgl;
    }
  }

  class GPUQuerySet {
    #type; #count; #label;
    constructor(k, dev, h, type, count, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#type = type;
      this.#count = count;
      this.#label = label;
    }
    get type() { getHandle(this, GPUQuerySet, 'GPUQuerySet'); return this.#type; }
    get count() { getHandle(this, GPUQuerySet, 'GPUQuerySet'); return this.#count; }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
    destroy() {
      const h = getHandle(this, GPUQuerySet, 'GPUQuerySet');
      bridge(OP_QUERY_SET_DESTROY, h);
      clearPendingErrors();
    }
  }

  class GPUCommandBuffer {
    #label;
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }
  }

  /* Command Encoder, Render Pass & Compute Pass Encoders */
  function extractDynamicOffsets(args) {
    if (args.length <= 2 || args[2] === undefined) return [];
    const data = args[2];
    if (args.length >= 4) {
      needArgs(args.length, 5);
      if (!(data instanceof Uint32Array)) {
        throw new TypeError('dynamicOffsetsData must be a Uint32Array for 5-argument setBindGroup');
      }
      const start = toSize64(args[3], 'dynamicOffsetsDataStart');
      const len = toSize64(args[4], 'dynamicOffsetsDataLength');
      if (start + len > data.length) {
        throw new RangeError('dynamicOffsetsDataStart + dynamicOffsetsDataLength out of bounds');
      }
      const out = [];
      for (let i = 0; i < len; ++i) out.push(data[start + i] >>> 0);
      return out;
    }
    if (data === null || typeof data !== 'object' || typeof data[Symbol.iterator] !== 'function') {
      throw new TypeError('dynamicOffsets must be a sequence');
    }
    const out = [];
    for (const v of data) out.push(toU32(v));
    return out;
  }

  class GPUCommandEncoder {
    #label;
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }

    beginRenderPass(descriptor) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 1);
      const norm = normalizeRenderPassDesc(descriptor);
      const rpassH = bridge(OP_ENC_BEGIN_RENDER_PASS, h, norm);
      flushDeviceError(dev);
      return new GPURenderPassEncoder(secret, dev, rpassH, norm.label);
    }

    beginComputePass(descriptor) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      const d = optDict(descriptor);
      let tsQsH = null, beginIdx = -1, endIdx = -1;
      if (d.timestampWrites !== undefined && d.timestampWrites !== null) {
        const tw = needDict(d.timestampWrites, 'GPUComputePassTimestampWrites must be an object');
        tsQsH = getHandle(tw.querySet, GPUQuerySet, 'GPUQuerySet');
        if (tw.beginningOfPassWriteIndex !== undefined) beginIdx = toU32(tw.beginningOfPassWriteIndex);
        if (tw.endOfPassWriteIndex !== undefined) endIdx = toU32(tw.endOfPassWriteIndex);
      }
      const cpassH = bridge(OP_ENC_BEGIN_COMPUTE_PASS, h, tsQsH, beginIdx, endIdx);
      flushDeviceError(dev);
      return new GPUComputePassEncoder(secret, dev, cpassH, optLabel(d));
    }

    copyBufferToBuffer(source, a1, a2, a3, a4) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 2);
      const srcH = getHandle(source, GPUBuffer, 'GPUBuffer');
      let srcOff, dstH, dstOff, sz;
      if (a1 instanceof GPUBuffer) {
        srcOff = 0;
        dstH = getHandle(a1, GPUBuffer, 'GPUBuffer');
        dstOff = 0;
        sz = a2 === undefined ? source.size : toSize64(a2, 'size');
      } else {
        needArgs(arguments.length, 4);
        srcOff = toSize64(a1, 'sourceOffset');
        dstH = getHandle(a2, GPUBuffer, 'GPUBuffer');
        dstOff = toSize64(a3, 'destinationOffset');
        sz = a4 === undefined ? (source.size - srcOff) : toSize64(a4, 'size');
      }
      bridge(OP_ENC_COPY_B2B, h, srcH, srcOff, dstH, dstOff, sz);
      flushDeviceError(dev);
    }

    copyBufferToTexture(source, destination, copySize) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 3);
      const src = needDict(source, 'GPUTexelCopyBufferInfo required');
      const srcBufH = getHandle(src.buffer, GPUBuffer, 'GPUBuffer');
      const off = src.offset === undefined ? 0 : toSize64(src.offset, 'offset');
      const bpr = src.bytesPerRow === undefined ? 0 : toU32(src.bytesPerRow);
      const rpi = src.rowsPerImage === undefined ? 0 : toU32(src.rowsPerImage);
      const dst = needDict(destination, 'GPUTexelCopyTextureInfo required');
      const dstTexH = getHandle(dst.texture, GPUTexture, 'GPUTexture');
      const mip = toU32(dst.mipLevel, 0);
      const [ox, oy, oz] = parseOrigin3D(dst.origin);
      const aspect = mapEnum(dst.aspect, ASPECT_MAP, 'all', 'GPUTextureAspect');
      const [w, ht, d] = parseExtent3D(copySize);
      bridge(OP_ENC_COPY_B2T, h, srcBufH, off, bpr, rpi, dstTexH, mip, ox, oy, oz, aspect, w, ht, d);
      flushDeviceError(dev);
    }

    copyTextureToBuffer(source, destination, copySize) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 3);
      const src = needDict(source, 'GPUTexelCopyTextureInfo required');
      const srcTexH = getHandle(src.texture, GPUTexture, 'GPUTexture');
      const mip = toU32(src.mipLevel, 0);
      const [ox, oy, oz] = parseOrigin3D(src.origin);
      const aspect = mapEnum(src.aspect, ASPECT_MAP, 'all', 'GPUTextureAspect');
      const dst = needDict(destination, 'GPUTexelCopyBufferInfo required');
      const dstBufH = getHandle(dst.buffer, GPUBuffer, 'GPUBuffer');
      const off = dst.offset === undefined ? 0 : toSize64(dst.offset, 'offset');
      const bpr = dst.bytesPerRow === undefined ? 0 : toU32(dst.bytesPerRow);
      const rpi = dst.rowsPerImage === undefined ? 0 : toU32(dst.rowsPerImage);
      const [w, ht, d] = parseExtent3D(copySize);
      bridge(OP_ENC_COPY_T2B, h, srcTexH, mip, ox, oy, oz, aspect, dstBufH, off, bpr, rpi, w, ht, d);
      flushDeviceError(dev);
    }

    copyTextureToTexture(source, destination, copySize) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 3);
      const src = needDict(source, 'GPUTexelCopyTextureInfo required');
      const srcTexH = getHandle(src.texture, GPUTexture, 'GPUTexture');
      const srcMip = toU32(src.mipLevel, 0);
      const [sx, sy, sz] = parseOrigin3D(src.origin);
      const dst = needDict(destination, 'GPUTexelCopyTextureInfo required');
      const dstTexH = getHandle(dst.texture, GPUTexture, 'GPUTexture');
      const dstMip = toU32(dst.mipLevel, 0);
      const [dx, dy, dz] = parseOrigin3D(dst.origin);
      const [w, ht, d] = parseExtent3D(copySize);
      bridge(OP_ENC_COPY_T2T, h, srcTexH, srcMip, sx, sy, sz, dstTexH, dstMip, dx, dy, dz, w, ht, d);
      flushDeviceError(dev);
    }

    clearBuffer(buffer, offset = 0, size = undefined) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 1);
      const bufH = getHandle(buffer, GPUBuffer, 'GPUBuffer');
      const off = toSize64(offset, 'offset');
      const sz = size === undefined ? (buffer.size - off) : toSize64(size, 'size');
      bridge(OP_ENC_CLEAR_BUFFER, h, bufH, off, sz);
      flushDeviceError(dev);
    }

    resolveQuerySet(querySet, firstQuery, queryCount, destination, destinationOffset) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 5);
      const qsH = getHandle(querySet, GPUQuerySet, 'GPUQuerySet');
      const first = toU32(firstQuery);
      const count = toU32(queryCount);
      const dstBufH = getHandle(destination, GPUBuffer, 'GPUBuffer');
      const dstOff = toSize64(destinationOffset, 'destinationOffset');
      bridge(OP_ENC_RESOLVE_QUERY_SET, h, qsH, first, count, dstBufH, dstOff);
      flushDeviceError(dev);
    }

    writeTimestamp(querySet, queryIndex) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      needArgs(arguments.length, 2);
      const qsH = getHandle(querySet, GPUQuerySet, 'GPUQuerySet');
      bridge(OP_ENC_WRITE_TIMESTAMP, h, qsH, toU32(queryIndex));
      flushDeviceError(dev);
    }

    pushDebugGroup(groupLabel) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      needArgs(arguments.length, 1);
      domStr(groupLabel);
      bridge(OP_ENC_DEBUG_GROUP, h, 0);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    popDebugGroup() {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      bridge(OP_ENC_DEBUG_GROUP, h, 1);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    insertDebugMarker(markerLabel) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      needArgs(arguments.length, 1);
      domStr(markerLabel);
      bridge(OP_ENC_DEBUG_GROUP, h, 2);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    finish(descriptor) {
      const h = getHandle(this, GPUCommandEncoder, 'GPUCommandEncoder');
      const dev = deviceOwnerMap.get(this);
      const d = optDict(descriptor);
      const cbH = bridge(OP_ENC_FINISH, h);
      flushDeviceError(dev);
      return new GPUCommandBuffer(secret, dev, cbH, optLabel(d));
    }
  }

  class GPURenderPassEncoder {
    #label;
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }

    setPipeline(pipeline) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 1);
      const rpH = getHandle(pipeline, GPURenderPipeline, 'GPURenderPipeline');
      bridge(OP_RPASS_SET_PIPELINE, h, rpH);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    setBindGroup(index, bindGroup) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 2);
      const idx = toU32(index);
      const bgH = (bindGroup === null || bindGroup === undefined) ? null : getHandle(bindGroup, GPUBindGroup, 'GPUBindGroup');
      const dyn = extractDynamicOffsets(arguments);
      bridge(OP_RPASS_SET_BIND_GROUP, h, idx, bgH, dyn);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    setVertexBuffer(slot, buffer, offset = 0, size = undefined) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 2);
      const s = toU32(slot);
      const bufH = (buffer === null || buffer === undefined) ? null : getHandle(buffer, GPUBuffer, 'GPUBuffer');
      const off = toSize64(offset, 'offset');
      const sz = size === undefined ? -1 : toSize64(size, 'size');
      bridge(OP_RPASS_SET_VERTEX_BUFFER, h, s, bufH, off, sz);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    setIndexBuffer(buffer, indexFormat, offset = 0, size = undefined) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 2);
      const bufH = getHandle(buffer, GPUBuffer, 'GPUBuffer');
      const fmt = mapEnum(indexFormat, INDEX_FMT_MAP, 'uint16', 'GPUIndexFormat');
      if (indexFormat === undefined) throw new TypeError('GPUIndexFormat required');
      const off = toSize64(offset, 'offset');
      const sz = size === undefined ? -1 : toSize64(size, 'size');
      bridge(OP_RPASS_SET_INDEX_BUFFER, h, bufH, fmt, off, sz);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    setViewport(x, y, width, height, minDepth, maxDepth) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 6);
      const vals = [+x, +y, +width, +height, +minDepth, +maxDepth];
      if (!vals.every(Number.isFinite)) throw new TypeError('Non-finite viewport value');
      bridge(OP_RPASS_SET_VIEWPORT, h, vals[0], vals[1], vals[2], vals[3], vals[4], vals[5]);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    setScissorRect(x, y, width, height) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 4);
      bridge(OP_RPASS_SET_SCISSOR, h, toU32(x), toU32(y), toU32(width), toU32(height));
      flushDeviceError(deviceOwnerMap.get(this));
    }

    setBlendConstant(color) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 1);
      const c = parseColor(color);
      bridge(OP_RPASS_SET_BLEND_CONST, h, c[0], c[1], c[2], c[3]);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    setStencilReference(reference) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 1);
      bridge(OP_RPASS_SET_STENCIL_REF, h, toU32(reference));
      flushDeviceError(deviceOwnerMap.get(this));
    }

    beginOcclusionQuery(queryIndex) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 1);
      bridge(OP_RPASS_OCCLUSION_QUERY, h, true, toU32(queryIndex));
      flushDeviceError(deviceOwnerMap.get(this));
    }

    endOcclusionQuery() {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      bridge(OP_RPASS_OCCLUSION_QUERY, h, false, 0);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    draw(vertexCount, instanceCount = 1, firstVertex = 0, firstInstance = 0) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 1);
      bridge(OP_RPASS_DRAW, h, toU32(vertexCount), toU32(instanceCount, 1), toU32(firstVertex, 0), toU32(firstInstance, 0));
      flushDeviceError(deviceOwnerMap.get(this));
    }

    drawIndexed(indexCount, instanceCount = 1, firstIndex = 0, baseVertex = 0, firstInstance = 0) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 1);
      bridge(OP_RPASS_DRAW_INDEXED, h, toU32(indexCount), toU32(instanceCount, 1), toU32(firstIndex, 0), (+baseVertex) | 0, toU32(firstInstance, 0));
      flushDeviceError(deviceOwnerMap.get(this));
    }

    drawIndirect(indirectBuffer, indirectOffset) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 2);
      const bufH = getHandle(indirectBuffer, GPUBuffer, 'GPUBuffer');
      bridge(OP_RPASS_DRAW_INDIRECT, h, false, bufH, toSize64(indirectOffset, 'indirectOffset'));
      flushDeviceError(deviceOwnerMap.get(this));
    }

    drawIndexedIndirect(indirectBuffer, indirectOffset) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 2);
      const bufH = getHandle(indirectBuffer, GPUBuffer, 'GPUBuffer');
      bridge(OP_RPASS_DRAW_INDIRECT, h, true, bufH, toSize64(indirectOffset, 'indirectOffset'));
      flushDeviceError(deviceOwnerMap.get(this));
    }

    pushDebugGroup(groupLabel) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 1);
      domStr(groupLabel);
      bridge(OP_ENC_DEBUG_GROUP, h, 0);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    popDebugGroup() {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      bridge(OP_ENC_DEBUG_GROUP, h, 1);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    insertDebugMarker(markerLabel) {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      needArgs(arguments.length, 1);
      domStr(markerLabel);
      bridge(OP_ENC_DEBUG_GROUP, h, 2);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    end() {
      const h = getHandle(this, GPURenderPassEncoder, 'GPURenderPassEncoder');
      bridge(OP_RPASS_END, h);
      flushDeviceError(deviceOwnerMap.get(this));
    }
  }

  class GPUComputePassEncoder {
    #label;
    constructor(k, dev, h, label) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      handleMap.set(this, h);
      deviceOwnerMap.set(this, dev);
      this.#label = label;
    }
    get label() { return this.#label; }
    set label(v) { this.#label = domStr(v); }

    setPipeline(pipeline) {
      const h = getHandle(this, GPUComputePassEncoder, 'GPUComputePassEncoder');
      needArgs(arguments.length, 1);
      const cpH = getHandle(pipeline, GPUComputePipeline, 'GPUComputePipeline');
      bridge(OP_CPASS_SET_PIPELINE, h, cpH);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    setBindGroup(index, bindGroup) {
      const h = getHandle(this, GPUComputePassEncoder, 'GPUComputePassEncoder');
      needArgs(arguments.length, 2);
      const idx = toU32(index);
      const bgH = (bindGroup === null || bindGroup === undefined) ? null : getHandle(bindGroup, GPUBindGroup, 'GPUBindGroup');
      const dyn = extractDynamicOffsets(arguments);
      bridge(OP_CPASS_SET_BIND_GROUP, h, idx, bgH, dyn);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    dispatchWorkgroups(workgroupCountX, workgroupCountY = 1, workgroupCountZ = 1) {
      const h = getHandle(this, GPUComputePassEncoder, 'GPUComputePassEncoder');
      needArgs(arguments.length, 1);
      bridge(OP_CPASS_DISPATCH, h, toU32(workgroupCountX), toU32(workgroupCountY, 1), toU32(workgroupCountZ, 1));
      flushDeviceError(deviceOwnerMap.get(this));
    }

    dispatchWorkgroupsIndirect(indirectBuffer, indirectOffset) {
      const h = getHandle(this, GPUComputePassEncoder, 'GPUComputePassEncoder');
      needArgs(arguments.length, 2);
      const bufH = getHandle(indirectBuffer, GPUBuffer, 'GPUBuffer');
      bridge(OP_CPASS_DISPATCH_INDIRECT, h, bufH, toSize64(indirectOffset, 'indirectOffset'));
      flushDeviceError(deviceOwnerMap.get(this));
    }

    pushDebugGroup(groupLabel) {
      const h = getHandle(this, GPUComputePassEncoder, 'GPUComputePassEncoder');
      needArgs(arguments.length, 1);
      domStr(groupLabel);
      bridge(OP_ENC_DEBUG_GROUP, h, 0);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    popDebugGroup() {
      const h = getHandle(this, GPUComputePassEncoder, 'GPUComputePassEncoder');
      bridge(OP_ENC_DEBUG_GROUP, h, 1);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    insertDebugMarker(markerLabel) {
      const h = getHandle(this, GPUComputePassEncoder, 'GPUComputePassEncoder');
      needArgs(arguments.length, 1);
      domStr(markerLabel);
      bridge(OP_ENC_DEBUG_GROUP, h, 2);
      flushDeviceError(deviceOwnerMap.get(this));
    }

    end() {
      const h = getHandle(this, GPUComputePassEncoder, 'GPUComputePassEncoder');
      bridge(OP_CPASS_END, h);
      flushDeviceError(deviceOwnerMap.get(this));
    }
  }

  /* GPUCanvasContext & Descriptor Normalizers */
  class GPUCanvasContext {
    #canvas; #config = null; #currentTex = null;
    constructor(k, canvasEl, cctxH) {
      if (k !== secret) throw new TypeError('Illegal constructor');
      this.#canvas = canvasEl;
      handleMap.set(this, cctxH);
    }
    get canvas() {
      getHandle(this, GPUCanvasContext, 'GPUCanvasContext');
      return this.#canvas;
    }

    configure(configuration) {
      const cctxH = getHandle(this, GPUCanvasContext, 'GPUCanvasContext');
      needArgs(arguments.length, 1);
      const cfg = needDict(configuration, 'GPUCanvasConfiguration required');
      const dev = cfg.device;
      const devH = getHandle(dev, GPUDevice, 'GPUDevice');
      if (cfg.format === undefined) throw new TypeError('GPUCanvasConfiguration.format is required');
      const fmtCode = mapFormat(cfg.format);
      const fmtStr = FMT_NAMES[fmtCode];
      const usage = cfg.usage === undefined ? GPUTextureUsage.RENDER_ATTACHMENT : toU32(cfg.usage);
      const alphaMode = cfg.alphaMode === undefined ? 'opaque' : domStr(cfg.alphaMode);
      if (alphaMode !== 'opaque' && alphaMode !== 'premultiplied') {
        throw new TypeError(`Invalid GPUCanvasAlphaMode '${alphaMode}'`);
      }
      const colorSpace = cfg.colorSpace === undefined ? 'srgb' : domStr(cfg.colorSpace);
      if (colorSpace !== 'srgb' && colorSpace !== 'display-p3') {
        throw new TypeError(`Invalid PredefinedColorSpace '${colorSpace}'`);
      }
      let toneMode = 'standard';
      if (cfg.toneMapping !== undefined && cfg.toneMapping !== null) {
        const tm = needDict(cfg.toneMapping, 'GPUCanvasToneMapping must be an object');
        if (tm.mode !== undefined) {
          toneMode = domStr(tm.mode);
          if (toneMode !== 'standard' && toneMode !== 'extended') {
            throw new TypeError(`Invalid GPUCanvasToneMappingMode '${toneMode}'`);
          }
        }
      }
      const viewFormats = [];
      if (cfg.viewFormats !== undefined) {
        if (cfg.viewFormats === null || typeof cfg.viewFormats[Symbol.iterator] !== 'function') {
          throw new TypeError('viewFormats must be a sequence');
        }
        for (const vf of cfg.viewFormats) {
          viewFormats.push(FMT_NAMES[mapFormat(vf)]);
        }
      }
      bridge(OP_CANVAS_CONFIGURE, cctxH, devH, fmtCode, usage, alphaMode === 'opaque');
      flushDeviceError(dev);
      this.#currentTex = null;
      this.#config = {
        device: dev,
        format: fmtStr,
        usage,
        viewFormats,
        colorSpace,
        toneMapping: { mode: toneMode },
        alphaMode
      };
    }

    unconfigure() {
      const cctxH = getHandle(this, GPUCanvasContext, 'GPUCanvasContext');
      bridge(OP_CANVAS_UNCONFIGURE, cctxH);
      clearPendingErrors();
      this.#currentTex = null;
      this.#config = null;
    }

    getConfiguration() {
      getHandle(this, GPUCanvasContext, 'GPUCanvasContext');
      if (!this.#config) return null;
      return {
        device: this.#config.device,
        format: this.#config.format,
        usage: this.#config.usage,
        viewFormats: this.#config.viewFormats.slice(),
        colorSpace: this.#config.colorSpace,
        toneMapping: { mode: this.#config.toneMapping.mode },
        alphaMode: this.#config.alphaMode
      };
    }

    getCurrentTexture() {
      const cctxH = getHandle(this, GPUCanvasContext, 'GPUCanvasContext');
      if (!this.#config) {
        throw new DOMException('GPUCanvasContext is not configured', 'InvalidStateError');
      }
      const dev = this.#config.device;
      const devH = getHandle(dev, GPUDevice, 'GPUDevice');
      const res = bridge(OP_CANVAS_GET_CURRENT_TEX, cctxH, devH);
      flushDeviceError(dev);
      if (!res) {
        throw new DOMException('GPUCanvasContext is not configured', 'InvalidStateError');
      }
      const [texH, w, h, fmtCode, usage, isNewTex] = res;
      if (!isNewTex && this.#currentTex) return this.#currentTex;
      const tex = new GPUTexture(secret, dev, texH, w, h, 1, 1, 1, '2d', FMT_NAMES[fmtCode], usage, '');
      this.#currentTex = tex;
      return tex;
    }
  }

  function unwrapViewOrTexture(v, labelName) {
    if (v instanceof GPUTextureView) return getHandle(v, GPUTextureView, 'GPUTextureView');
    if (v instanceof GPUTexture) return getHandle(v.createView(), GPUTextureView, 'GPUTextureView');
    throw new TypeError(`Expected GPUTextureView for ${labelName}`);
  }

  normalizeBglEntries = function(entriesSeq) {
    if (!entriesSeq || typeof entriesSeq[Symbol.iterator] !== 'function') {
      throw new TypeError('GPUBindGroupLayoutDescriptor.entries must be a sequence');
    }
    const out = [];
    for (const raw of entriesSeq) {
      const e = needDict(raw, 'GPUBindGroupLayoutEntry must be an object');
      if (e.binding === undefined || e.visibility === undefined) {
        throw new TypeError('GPUBindGroupLayoutEntry requires binding and visibility');
      }
      const binding = toU32(e.binding);
      const visibility = toU32(e.visibility);
      /* kind: 1=buffer, 2=sampler, 3=texture, 4=storageTexture */
      let kind = 0, subType = 0, hasDyn = false, minSize = 0, fmtCode = 0;
      let count = 0;
      if (e.buffer !== undefined) {
        count++;
        const b = optDict(e.buffer);
        const bt = b.type === undefined ? 'uniform' : domStr(b.type);
        if (bt === 'uniform') subType = 0;
        else if (bt === 'storage') subType = 1;
        else if (bt === 'read-only-storage') subType = 2;
        else throw new TypeError(`Invalid GPUBufferBindingType '${bt}'`);
        hasDyn = !!b.hasDynamicOffset;
        minSize = b.minBindingSize === undefined ? 0 : toSize64(b.minBindingSize, 'minBindingSize');
        kind = 1;
      }
      if (e.sampler !== undefined) {
        count++;
        const s = optDict(e.sampler);
        const st = s.type === undefined ? 'filtering' : domStr(s.type);
        if (st === 'filtering') subType = 0;
        else if (st === 'non-filtering') subType = 1;
        else if (st === 'comparison') subType = 2;
        else throw new TypeError(`Invalid GPUSamplerBindingType '${st}'`);
        kind = 2;
      }
      if (e.texture !== undefined) {
        count++;
        const t = optDict(e.texture);
        const st = t.sampleType === undefined ? 'float' : domStr(t.sampleType);
        if (!['float', 'unfilterable-float', 'depth', 'sint', 'uint'].includes(st)) {
          throw new TypeError(`Invalid GPUTextureSampleType '${st}'`);
        }
        if (t.viewDimension !== undefined) mapEnum(t.viewDimension, VIEW_DIM_MAP, '2d', 'GPUTextureViewDimension');
        kind = 3;
      }
      if (e.storageTexture !== undefined) {
        count++;
        const st = needDict(e.storageTexture, 'GPUStorageTextureBindingLayout must be an object');
        if (st.format === undefined) throw new TypeError('storageTexture.format required');
        fmtCode = mapFormat(st.format);
        const acc = st.access === undefined ? 'write-only' : domStr(st.access);
        if (acc === 'write-only') subType = 0;
        else if (acc === 'read-only') subType = 1;
        else if (acc === 'read-write') subType = 2;
        else throw new TypeError(`Invalid GPUStorageTextureAccess '${acc}'`);
        kind = 4;
      }
      if (count !== 1) kind = 0; /* Invalid layout entry: C will push validation error */
      out.push([binding, visibility, kind, subType, hasDyn ? 1 : 0, minSize, fmtCode]);
    }
    return out;
  };

  normalizeBindGroupEntries = function(entriesSeq) {
    if (!entriesSeq || typeof entriesSeq[Symbol.iterator] !== 'function') {
      throw new TypeError('GPUBindGroupDescriptor.entries must be a sequence');
    }
    const out = [];
    for (const raw of entriesSeq) {
      const e = needDict(raw, 'GPUBindGroupEntry must be an object');
      if (e.binding === undefined || e.resource === undefined || e.resource === null) {
        throw new TypeError('GPUBindGroupEntry requires binding and resource');
      }
      const binding = toU32(e.binding);
      const r = e.resource;
      if (r instanceof GPUSampler) {
        out.push([binding, 2, getHandle(r, GPUSampler, 'GPUSampler'), 0, 0]);
      } else if (r instanceof GPUTextureView || r instanceof GPUTexture) {
        out.push([binding, 3, unwrapViewOrTexture(r, 'resource'), 0, 0]);
      } else if (r instanceof GPUBuffer) {
        out.push([binding, 1, getHandle(r, GPUBuffer, 'GPUBuffer'), 0, -1]);
      } else if (typeof r === 'object') {
        const bufH = getHandle(r.buffer, GPUBuffer, 'GPUBuffer');
        const off = r.offset === undefined ? 0 : toSize64(r.offset, 'offset');
        const sz = r.size === undefined ? -1 : toSize64(r.size, 'size');
        out.push([binding, 1, bufH, off, sz]);
      } else {
        throw new TypeError('Invalid GPUBindingResource');
      }
    }
    return out;
  };

  function parseStencilFace(f) {
    const d = optDict(f);
    return [
      mapEnum(d.compare, CMP_MAP, 'always', 'GPUCompareFunction'),
      mapEnum(d.failOp, STENCIL_OP_MAP, 'keep', 'GPUStencilOperation'),
      mapEnum(d.depthFailOp, STENCIL_OP_MAP, 'keep', 'GPUStencilOperation'),
      mapEnum(d.passOp, STENCIL_OP_MAP, 'keep', 'GPUStencilOperation')
    ];
  }

  function parseBlendComp(b) {
    const d = optDict(b);
    return [
      mapEnum(d.operation, BLEND_OP_MAP, 'add', 'GPUBlendOperation'),
      mapEnum(d.srcFactor, BLEND_FACTOR_MAP, 'one', 'GPUBlendFactor'),
      mapEnum(d.dstFactor, BLEND_FACTOR_MAP, 'zero', 'GPUBlendFactor')
    ];
  }

  normalizeRenderPipelineDesc = function(descriptor) {
    const d = needDict(descriptor, 'GPURenderPipelineDescriptor required');
    let layoutH = null;
    if (d.layout !== undefined && d.layout !== 'auto') {
      layoutH = getHandle(d.layout, GPUPipelineLayout, 'GPUPipelineLayout');
    }
    const vert = needDict(d.vertex, 'GPURenderPipelineDescriptor.vertex required');
    const vsModH = getHandle(vert.module, GPUShaderModule, 'GPUShaderModule');
    const vsEntry = vert.entryPoint === undefined ? null : domStr(vert.entryPoint);

    const vbs = [];
    const attrs = [];
    if (vert.buffers !== undefined && vert.buffers !== null) {
      if (typeof vert.buffers[Symbol.iterator] !== 'function') {
        throw new TypeError('vertex.buffers must be a sequence');
      }
      let slot = 0;
      for (const b of vert.buffers) {
        if (b === null || b === undefined) {
          vbs.push([0, 0]);
        } else {
          const bd = needDict(b, 'GPUVertexBufferLayout must be an object');
          const stride = toU32(bd.arrayStride);
          const stepStr = bd.stepMode === undefined ? 'vertex' : domStr(bd.stepMode);
          if (stepStr !== 'vertex' && stepStr !== 'instance') {
            throw new TypeError(`Invalid GPUVertexStepMode '${stepStr}'`);
          }
          vbs.push([stride, stepStr === 'instance' ? 1 : 0]);
          if (!bd.attributes || typeof bd.attributes[Symbol.iterator] !== 'function') {
            throw new TypeError('GPUVertexBufferLayout.attributes sequence required');
          }
          for (const a of bd.attributes) {
            const ad = needDict(a, 'GPUVertexAttribute must be an object');
            const vfmt = mapEnum(ad.format, VERT_FMT_MAP, 'float32', 'GPUVertexFormat');
            if (ad.format === undefined || ad.offset === undefined || ad.shaderLocation === undefined) {
              throw new TypeError('GPUVertexAttribute requires format, offset, and shaderLocation');
            }
            attrs.push([toU32(ad.shaderLocation), slot, toU32(ad.offset), vfmt]);
          }
        }
        slot++;
      }
    }

    const prim = optDict(d.primitive);
    const topo = mapEnum(prim.topology, TOPO_MAP, 'triangle-list', 'GPUPrimitiveTopology');
    const frontFace = mapEnum(prim.frontFace, FRONT_FACE_MAP, 'ccw', 'GPUFrontFace');
    const cullMode = mapEnum(prim.cullMode, CULL_MAP, 'none', 'GPUCullMode');

    let ds = null;
    if (d.depthStencil !== undefined && d.depthStencil !== null) {
      const dsd = needDict(d.depthStencil, 'GPUDepthStencilState must be an object');
      if (dsd.format === undefined) throw new TypeError('depthStencil.format required');
      ds = {
        format: mapFormat(dsd.format),
        depthWrite: !!dsd.depthWriteEnabled,
        depthCompare: mapEnum(dsd.depthCompare, CMP_MAP, 'always', 'GPUCompareFunction'),
        stencilFront: parseStencilFace(dsd.stencilFront),
        stencilBack: parseStencilFace(dsd.stencilBack),
        stencilReadMask: dsd.stencilReadMask === undefined ? 0xFFFFFFFF : toU32(dsd.stencilReadMask),
        stencilWriteMask: dsd.stencilWriteMask === undefined ? 0xFFFFFFFF : toU32(dsd.stencilWriteMask),
        depthBias: dsd.depthBias === undefined ? 0 : +dsd.depthBias,
        depthBiasSlope: dsd.depthBiasSlopeScale === undefined ? 0 : +dsd.depthBiasSlopeScale
      };
    }

    const ms = optDict(d.multisample);
    const sampleCount = ms.count === undefined ? 1 : toU32(ms.count);
    const alphaToCoverage = !!ms.alphaToCoverageEnabled;

    let fsModH = null, fsEntry = null;
    const targets = [];
    if (d.fragment !== undefined && d.fragment !== null) {
      const frag = needDict(d.fragment, 'GPUFragmentState must be an object');
      fsModH = getHandle(frag.module, GPUShaderModule, 'GPUShaderModule');
      fsEntry = frag.entryPoint === undefined ? null : domStr(frag.entryPoint);
      if (!frag.targets || typeof frag.targets[Symbol.iterator] !== 'function') {
        throw new TypeError('fragment.targets sequence required');
      }
      for (const t of frag.targets) {
        if (t === null || t === undefined) {
          targets.push(null);
        } else {
          const td = needDict(t, 'GPUColorTargetState must be an object');
          if (td.format === undefined) throw new TypeError('GPUColorTargetState.format required');
          const fmt = mapFormat(td.format);
          const wmask = td.writeMask === undefined ? 0xF : (toU32(td.writeMask) & 0xF);
          if (td.blend !== undefined && td.blend !== null) {
            const bl = needDict(td.blend, 'GPUBlendState must be an object');
            const bc = parseBlendComp(bl.color);
            const ba = parseBlendComp(bl.alpha);
            targets.push([fmt, 1, bc[1], bc[2], bc[0], ba[1], ba[2], ba[0], wmask]);
          } else {
            targets.push([fmt, 0, 1, 0, 0, 1, 0, 0, wmask]);
          }
        }
      }
    }

    return {
      label: optLabel(d), layoutH, vsModH, vsEntry, vbs, attrs,
      topo, frontFace, cullMode, ds, sampleCount, alphaToCoverage,
      fsModH, fsEntry, targets
    };
  };

  normalizeRenderPassDesc = function(descriptor) {
    const d = needDict(descriptor, 'GPURenderPassDescriptor required');
    if (!d.colorAttachments || typeof d.colorAttachments[Symbol.iterator] !== 'function') {
      throw new TypeError('GPURenderPassDescriptor.colorAttachments sequence required');
    }
    const colors = [];
    for (const ca of d.colorAttachments) {
      if (ca === null || ca === undefined) {
        colors.push(null);
      } else {
        const cad = needDict(ca, 'GPURenderPassColorAttachment must be an object');
        const viewH = unwrapViewOrTexture(cad.view, 'colorAttachment.view');
        const resH = (cad.resolveTarget === undefined || cad.resolveTarget === null)
          ? null : unwrapViewOrTexture(cad.resolveTarget, 'colorAttachment.resolveTarget');
        if (cad.loadOp === undefined || cad.storeOp === undefined) {
          throw new TypeError('GPURenderPassColorAttachment requires loadOp and storeOp');
        }
        const loadOp = mapEnum(cad.loadOp, LOAD_OP_MAP, 'clear', 'GPULoadOp');
        const storeOp = mapEnum(cad.storeOp, STORE_OP_MAP, 'store', 'GPUStoreOp');
        const cv = parseColor(cad.clearValue);
        const depthSlice = cad.depthSlice === undefined ? -1 : toU32(cad.depthSlice);
        colors.push([viewH, resH, loadOp, storeOp, cv[0], cv[1], cv[2], cv[3], depthSlice]);
      }
    }

    let ds = null;
    if (d.depthStencilAttachment !== undefined && d.depthStencilAttachment !== null) {
      const dsa = needDict(d.depthStencilAttachment, 'GPURenderPassDepthStencilAttachment must be an object');
      const viewH = unwrapViewOrTexture(dsa.view, 'depthStencilAttachment.view');
      const dLoad = dsa.depthLoadOp === undefined ? -1 : mapEnum(dsa.depthLoadOp, LOAD_OP_MAP, 'clear', 'GPULoadOp');
      const dStore = dsa.depthStoreOp === undefined ? -1 : mapEnum(dsa.depthStoreOp, STORE_OP_MAP, 'store', 'GPUStoreOp');
      const dClear = dsa.depthClearValue === undefined ? 1.0 : +dsa.depthClearValue;
      const sLoad = dsa.stencilLoadOp === undefined ? -1 : mapEnum(dsa.stencilLoadOp, LOAD_OP_MAP, 'clear', 'GPULoadOp');
      const sStore = dsa.stencilStoreOp === undefined ? -1 : mapEnum(dsa.stencilStoreOp, STORE_OP_MAP, 'store', 'GPUStoreOp');
      const sClear = toU32(dsa.stencilClearValue, 0);
      ds = [viewH, dLoad, dStore, dClear, sLoad, sStore, sClear];
    }

    const occQsH = (d.occlusionQuerySet === undefined || d.occlusionQuerySet === null)
      ? null : getHandle(d.occlusionQuerySet, GPUQuerySet, 'GPUQuerySet');

    let tsQsH = null, tsBegin = -1, tsEnd = -1;
    if (d.timestampWrites !== undefined && d.timestampWrites !== null) {
      const tw = needDict(d.timestampWrites, 'GPURenderPassTimestampWrites must be an object');
      tsQsH = getHandle(tw.querySet, GPUQuerySet, 'GPUQuerySet');
      if (tw.beginningOfPassWriteIndex !== undefined) tsBegin = toU32(tw.beginningOfPassWriteIndex);
      if (tw.endOfPassWriteIndex !== undefined) tsEnd = toU32(tw.endOfPassWriteIndex);
    }

    return { label: optLabel(d), colors, ds, occQsH, tsQsH, tsBegin, tsEnd };
  };

  /* Expose Global Constructors & Install Navigator.prototype.gpu */
  const ALL_CLASSES = [
    GPU, GPUAdapter, GPUAdapterInfo, GPUSupportedLimits, GPUSupportedFeatures,
    WGSLLanguageFeatures, GPUDevice, GPUDeviceLostInfo, GPUQueue, GPUBuffer,
    GPUTexture, GPUTextureView, GPUSampler, GPUShaderModule, GPUCompilationInfo,
    GPUCompilationMessage, GPUBindGroupLayout, GPUPipelineLayout, GPUBindGroup,
    GPURenderPipeline, GPUComputePipeline, GPUCommandEncoder, GPURenderPassEncoder,
    GPUComputePassEncoder, GPUCommandBuffer, GPUQuerySet, GPUCanvasContext,
    GPUError, GPUValidationError, GPUOutOfMemoryError, GPUInternalError,
    GPUPipelineError, GPUUncapturedErrorEvent
  ];

  for (const ctor of ALL_CLASSES) {
    Object.defineProperty(global, ctor.name, {
      value: ctor, writable: true, enumerable: false, configurable: true
    });
    Object.defineProperty(ctor.prototype, Symbol.toStringTag, {
      value: ctor.name, configurable: true
    });
    for (const prop of Object.getOwnPropertyNames(ctor.prototype)) {
      if (prop === 'constructor') continue;
      const desc = Object.getOwnPropertyDescriptor(ctor.prototype, prop);
      if (desc && desc.configurable) {
        desc.enumerable = true;
        Object.defineProperty(ctor.prototype, prop, desc);
      }
    }
  }

  const navProto = navigatorObj ? Object.getPrototypeOf(navigatorObj) : global.Navigator?.prototype;
  if (navProto) {
    const gpuGetter = function gpu() {
      if (this !== navigatorObj) throw new TypeError('Illegal Navigator receiver');
      return gpuSingleton;
    };
    Object.defineProperty(navProto, 'gpu', {
      get: gpuGetter, enumerable: true, configurable: true
    });
  }

  const canvasCtxCache = new WeakMap();
  return function getOrCreateCanvasContext(jsCanvas, cctxH) {
    let ctxObj = canvasCtxCache.get(jsCanvas);
    if (!ctxObj) {
      ctxObj = new GPUCanvasContext(secret, jsCanvas, cctxH);
      canvasCtxCache.set(jsCanvas, ctxObj);
    }
    return ctxObj;
  };
})
