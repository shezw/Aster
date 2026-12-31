/* Aster | WebGPU Compute (64x64 Tiled MatMul + 256-Particle N-Body) & 4x MSAA 3D Render | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

let CANVAS_W = 440;
let CANVAS_H = 360;
let CURRENT_DPR = 1.0;
const MAT_N = 64;
const PARTICLE_COUNT = 256;

const WGSL_TILED_MATMUL = `
var<workgroup> tileA: array<f32, 64>;
var<workgroup> tileB: array<f32, 64>;

@group(0) @binding(0) var<storage, read> matA: array<f32>;
@group(0) @binding(1) var<storage, read> matB: array<f32>;
@group(0) @binding(2) var<storage, read_write> matC: array<f32>;

@compute @workgroup_size(8, 8)
fn main(
  @builtin(global_invocation_id) gid: vec3<u32>,
  @builtin(local_invocation_id) lid: vec3<u32>
) {
  let row = gid.y;
  let col = gid.x;
  let lx = lid.x;
  let ly = lid.y;
  var acc: f32 = 0.0;

  var t: u32 = 0u;
  while (t < 8u) {
    let aCol = t * 8u + lx;
    let bRow = t * 8u + ly;
    tileA[ly * 8u + lx] = matA[row * 64u + aCol];
    tileB[ly * 8u + lx] = matB[bRow * 64u + col];
    workgroupBarrier();

    var k: u32 = 0u;
    while (k < 8u) {
      acc = acc + tileA[ly * 8u + k] * tileB[k * 8u + lx];
      k = k + 1u;
    }
    workgroupBarrier();
    t = t + 1u;
  }

  if (row < 64u && col < 64u) {
    matC[row * 64u + col] = acc;
  }
}
`;

const WGSL_NBODY = `
struct SimParams {
  dt: f32,
  grav: f32,
  softeningSq: f32,
  springK: f32,
};

var<workgroup> sharedBody: array<vec4<f32>, 64>;

@group(0) @binding(0) var<uniform> params: SimParams;
@group(0) @binding(1) var<storage, read> posIn: array<vec4<f32>>;
@group(0) @binding(2) var<storage, read> velIn: array<vec4<f32>>;
@group(0) @binding(3) var<storage, read_write> posOut: array<vec4<f32>>;
@group(0) @binding(4) var<storage, read_write> velOut: array<vec4<f32>>;

@compute @workgroup_size(8, 8)
fn main(
  @builtin(local_invocation_id) lid: vec3<u32>,
  @builtin(workgroup_id) wid: vec3<u32>
) {
  let tid = lid.y * 8u + lid.x;
  let idx = wid.x * 64u + tid;
  let myBody = posIn[idx];
  let myPos = myBody.xyz;
  var acc = vec3<f32>(0.0, 0.0, 0.0);

  var tile: u32 = 0u;
  while (tile < 4u) {
    sharedBody[tid] = posIn[tile * 64u + tid];
    workgroupBarrier();

    var j: u32 = 0u;
    while (j < 64u) {
      let other = sharedBody[j];
      let diff = other.xyz - myPos;
      let distSq = dot(diff, diff) + params.softeningSq;
      let invDist = inverseSqrt(distSq);
      let invDist3 = invDist * invDist * invDist;
      acc = acc + diff * (params.grav * other.w * invDist3);
      j = j + 1u;
    }
    workgroupBarrier();
    tile = tile + 1u;
  }

  /* Central harmonic confinement (0.0 during Frame-0 CPU parity gate, >0 during live 60 FPS orbit) */
  if (params.springK > 0.0) {
    acc = acc - myPos * params.springK;
  }

  let nextVel = velIn[idx].xyz + acc * params.dt;
  let nextPos = myPos + nextVel * params.dt;
  posOut[idx] = vec4<f32>(nextPos, myBody.w);
  velOut[idx] = vec4<f32>(nextVel, 0.0);
}
`;

const WGSL_PARTICLE_RENDER = `
struct CameraUbo {
  mvp: mat4x4<f32>,
  model: mat4x4<f32>,
  lightDir: vec4<f32>,
  eyePos: vec4<f32>,
  viewProj: mat4x4<f32>,
};

@group(0) @binding(0) var<uniform> cam: CameraUbo;
@group(0) @binding(1) var<storage, read> bodies: array<vec4<f32>>;

struct POut {
  @builtin(position) clipPos: vec4<f32>,
  @location(0) localUv: vec2<f32>,
  @location(1) color: vec3<f32>,
};

@vertex
fn vs_particle(
  @builtin(vertex_index) vid: u32,
  @builtin(instance_index) iid: u32
) -> POut {
  var corners = array<vec2<f32>, 6>(
    vec2<f32>(-1.0, -1.0),
    vec2<f32>( 1.0, -1.0),
    vec2<f32>(-1.0,  1.0),
    vec2<f32>(-1.0,  1.0),
    vec2<f32>( 1.0, -1.0),
    vec2<f32>( 1.0,  1.0)
  );
  let body = bodies[iid];
  let centerClip = cam.viewProj * vec4<f32>(body.xyz * 0.82, 1.0);
  let c = corners[vid];
  let sizeNdc = (0.018 + 0.008 * body.w) * max(centerClip.w, 0.25);
  var out: POut;
  out.clipPos = vec4<f32>(
    centerClip.x + c.x * sizeNdc * 0.82,
    centerClip.y + c.y * sizeNdc,
    centerClip.z,
    centerClip.w
  );
  out.localUv = c;
  let t = clamp((body.w - 0.75) / 1.0, 0.0, 1.0);
  out.color = mix(vec3<f32>(0.22, 0.86, 1.0), vec3<f32>(0.98, 0.72, 0.28), t);
  return out;
}

@fragment
fn fs_particle(in: POut) -> @location(0) vec4<f32> {
  let r2 = dot(in.localUv, in.localUv);
  if (r2 > 1.0) {
    discard;
  }
  let glow = pow(1.0 - r2, 1.4);
  return vec4<f32>(in.color * (0.55 + 0.75 * glow), 1.0);
}
`;

const WGSL_CRYSTAL_RENDER = `
struct CameraUbo {
  mvp: mat4x4<f32>,
  model: mat4x4<f32>,
  lightDir: vec4<f32>,
  eyePos: vec4<f32>,
  viewProj: mat4x4<f32>,
};

@group(0) @binding(0) var<uniform> cam: CameraUbo;
@group(0) @binding(1) var crystalTex: texture_2d<f32>;
@group(0) @binding(2) var crystalSmp: sampler;

struct VsIn {
  @location(0) pos: vec3<f32>,
  @location(1) normal: vec3<f32>,
  @location(2) uv: vec2<f32>,
  @location(3) color: vec4<f32>,
};

struct VsOut {
  @builtin(position) clipPos: vec4<f32>,
  @location(0) worldPos: vec3<f32>,
  @location(1) worldNormal: vec3<f32>,
  @location(2) uv: vec2<f32>,
  @location(3) color: vec4<f32>,
};

@vertex
fn vs_main(in: VsIn) -> VsOut {
  var out: VsOut;
  let wp = cam.model * vec4<f32>(in.pos, 1.0);
  let wn = (cam.model * vec4<f32>(in.normal, 0.0)).xyz;
  out.clipPos = cam.mvp * vec4<f32>(in.pos, 1.0);
  out.worldPos = wp.xyz;
  out.worldNormal = wn;
  out.uv = in.uv;
  out.color = in.color;
  return out;
}

@fragment
fn fs_main(in: VsOut) -> @location(0) vec4<f32> {
  let n = normalize(in.worldNormal);
  let l = normalize(cam.lightDir.xyz);
  let v = normalize(cam.eyePos.xyz - in.worldPos);
  let h = normalize(l + v);
  let texel = textureSample(crystalTex, crystalSmp, in.uv);
  let albedo = in.color.rgb * (0.52 + 0.68 * texel.rgb);
  let diff = max(dot(n, l), 0.0);
  let spec = pow(max(dot(n, h), 0.0), 32.0);
  let rim = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 2.4);
  let lit = albedo * (0.26 + 0.88 * diff) +
            vec3<f32>(0.90, 0.96, 1.0) * (0.52 * spec) +
            vec3<f32>(0.22, 0.80, 1.0) * (0.40 * rim);
  return vec4<f32>(clamp(lit, vec3<f32>(0.0), vec3<f32>(1.0)), 1.0);
}
`;

function createDeterministicMatrices() {
  const a = new Float32Array(MAT_N * MAT_N);
  const b = new Float32Array(MAT_N * MAT_N);
  let seed = 0x13579bdf >>> 0;
  function nextF32() {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
    return Math.fround(((seed >>> 8) / 8388608.0) - 1.0);
  }
  for (let i = 0; i < MAT_N * MAT_N; ++i) {
    a[i] = nextF32();
    b[i] = nextF32();
  }
  const ref = new Float32Array(MAT_N * MAT_N);
  const f = Math.fround;
  for (let r = 0; r < MAT_N; ++r) {
    for (let c = 0; c < MAT_N; ++c) {
      let sum = 0.0;
      for (let k = 0; k < MAT_N; ++k) {
        sum = f(sum + f(a[r * MAT_N + k] * b[k * MAT_N + c]));
      }
      ref[r * MAT_N + c] = sum;
    }
  }
  return { a: a, b: b, ref: ref };
}

function createInitialParticles() {
  const pos = new Float32Array(PARTICLE_COUNT * 4);
  const vel = new Float32Array(PARTICLE_COUNT * 4);
  const f = Math.fround;
  for (let i = 0; i < PARTICLE_COUNT; ++i) {
    const t = (i / PARTICLE_COUNT) * Math.PI * 2.0;
    const shell = 1.2 + (i % 8) * 0.28;
    const z = ((i % 16) - 7.5) * 0.14;
    const px = f(Math.cos(t * 3.0) * shell);
    const py = f(Math.sin(t * 3.0) * shell);
    const pz = f(z);
    const mass = f(0.75 + (i % 5) * 0.25);
    pos[i * 4] = px;
    pos[i * 4 + 1] = py;
    pos[i * 4 + 2] = pz;
    pos[i * 4 + 3] = mass;

    /* Tangential orbital velocity */
    vel[i * 4] = f(-Math.sin(t * 3.0) * 0.45);
    vel[i * 4 + 1] = f(Math.cos(t * 3.0) * 0.45);
    vel[i * 4 + 2] = f(0.05 * Math.cos(t));
    vel[i * 4 + 3] = 0.0;
  }
  return { pos: pos, vel: vel };
}

function computeTotalEnergy(pos, vel, grav, softeningSq) {
  let kinetic = 0.0;
  let potential = 0.0;
  for (let i = 0; i < PARTICLE_COUNT; ++i) {
    const m = pos[i * 4 + 3];
    const vx = vel[i * 4], vy = vel[i * 4 + 1], vz = vel[i * 4 + 2];
    kinetic += 0.5 * m * (vx * vx + vy * vy + vz * vz);
    for (let j = i + 1; j < PARTICLE_COUNT; ++j) {
      const dx = pos[j * 4] - pos[i * 4];
      const dy = pos[j * 4 + 1] - pos[i * 4 + 1];
      const dz = pos[j * 4 + 2] - pos[i * 4 + 2];
      const dist = Math.sqrt(dx * dx + dy * dy + dz * dz + softeningSq);
      potential -= (grav * m * pos[j * 4 + 3]) / dist;
    }
  }
  return kinetic + potential;
}

function cpuReferenceNBodyStep(posIn, velIn, dt, grav, softeningSq) {
  const f = Math.fround;
  const posOut = new Float32Array(PARTICLE_COUNT * 4);
  const velOut = new Float32Array(PARTICLE_COUNT * 4);
  for (let i = 0; i < PARTICLE_COUNT; ++i) {
    const px = posIn[i * 4], py = posIn[i * 4 + 1], pz = posIn[i * 4 + 2], pm = posIn[i * 4 + 3];
    let ax = 0.0, ay = 0.0, az = 0.0;
    for (let j = 0; j < PARTICLE_COUNT; ++j) {
      const dx = f(posIn[j * 4] - px);
      const dy = f(posIn[j * 4 + 1] - py);
      const dz = f(posIn[j * 4 + 2] - pz);
      const d2 = f(f(f(dx * dx) + f(dy * dy)) + f(f(dz * dz) + softeningSq));
      const inv = f(1.0 / Math.sqrt(d2));
      const inv3 = f(f(inv * inv) * inv);
      const s = f(f(grav * posIn[j * 4 + 3]) * inv3);
      ax = f(ax + f(dx * s));
      ay = f(ay + f(dy * s));
      az = f(az + f(dz * s));
    }
    const nvx = f(velIn[i * 4] + f(ax * dt));
    const nvy = f(velIn[i * 4 + 1] + f(ay * dt));
    const nvz = f(velIn[i * 4 + 2] + f(az * dt));
    velOut[i * 4] = nvx;
    velOut[i * 4 + 1] = nvy;
    velOut[i * 4 + 2] = nvz;
    velOut[i * 4 + 3] = 0.0;
    posOut[i * 4] = f(px + f(nvx * dt));
    posOut[i * 4 + 1] = f(py + f(nvy * dt));
    posOut[i * 4 + 2] = f(pz + f(nvz * dt));
    posOut[i * 4 + 3] = pm;
  }
  return { posOut: posOut, velOut: velOut };
}

function buildCrystalGeometry() {
  /* 8-sided bipyramid crystal + inner tilted gem facets (flat-shaded per-triangle normals) */
  const SIDES = 8;
  const verts = [];
  const topApex = [0.0, 1.32, 0.0];
  const botApex = [0.0, -1.32, 0.0];
  const ringUpper = [];
  const ringLower = [];
  for (let i = 0; i < SIDES; ++i) {
    const a = (i / SIDES) * Math.PI * 2.0;
    const r = (i & 1) === 0 ? 0.92 : 0.78;
    ringUpper.push([Math.cos(a) * r, 0.28, Math.sin(a) * r]);
    const a2 = a + Math.PI / SIDES;
    ringLower.push([Math.cos(a2) * 0.84, -0.28, Math.sin(a2) * 0.84]);
  }

  const palette = [
    [0.20, 0.78, 1.00, 1.0],
    [0.36, 0.56, 0.98, 1.0],
    [0.14, 0.88, 0.82, 1.0],
    [0.62, 0.44, 0.98, 1.0]
  ];

  function pushTri(p0, p1, p2, col, uv0, uv1, uv2) {
    const ux = p1[0] - p0[0], uy = p1[1] - p0[1], uz = p1[2] - p0[2];
    const vx = p2[0] - p0[0], vy = p2[1] - p0[1], vz = p2[2] - p0[2];
    let nx = uy * vz - uz * vy;
    let ny = uz * vx - ux * vz;
    let nz = ux * vy - uy * vx;
    const len = Math.hypot(nx, ny, nz) || 1.0;
    nx /= len; ny /= len; nz /= len;
    const pts = [p0, p1, p2];
    const uvs = [uv0, uv1, uv2];
    for (let k = 0; k < 3; ++k) {
      verts.push(
        pts[k][0], pts[k][1], pts[k][2],
        nx, ny, nz,
        uvs[k][0], uvs[k][1],
        col[0], col[1], col[2], col[3]
      );
    }
  }

  for (let i = 0; i < SIDES; ++i) {
    const next = (i + 1) % SIDES;
    const colA = palette[i % palette.length];
    const colB = palette[(i + 1) % palette.length];
    /* Upper crown pyramid (CCW outward) */
    pushTri(topApex, ringUpper[next], ringUpper[i], colA, [0.5, 0.0], [1.0, 1.0], [0.0, 1.0]);
    /* Waist belt (2 triangles per side) */
    pushTri(ringUpper[i], ringUpper[next], ringLower[i], colB, [0.0, 0.0], [1.0, 0.0], [0.2, 1.0]);
    pushTri(ringUpper[next], ringLower[next], ringLower[i], colA, [1.0, 0.0], [1.0, 1.0], [0.2, 1.0]);
    /* Lower pavilion pyramid */
    pushTri(botApex, ringLower[i], ringLower[next], colB, [0.5, 1.0], [0.0, 0.0], [1.0, 0.0]);
  }

  const vertexCount = verts.length / 12;
  const indices = new Uint16Array(vertexCount);
  for (let i = 0; i < vertexCount; ++i) indices[i] = i;

  return {
    vertexData: new Float32Array(verts),
    indexData: indices,
    indexCount: vertexCount
  };
}

function createProceduralCrystalTexture() {
  const size = 64;
  const data = new Uint8Array(size * size * 4);
  for (let y = 0; y < size; ++y) {
    for (let x = 0; x < size; ++x) {
      const u = x / size;
      const v = y / size;
      const diag = Math.abs(((u + v) * 4.0) % 1.0 - 0.5) * 2.0;
      const cross = Math.abs(((u - v + 2.0) * 4.0) % 1.0 - 0.5) * 2.0;
      const sparkle = Math.min(1.0, 0.45 + 0.35 * diag + 0.30 * cross);
      const idx = (y * size + x) * 4;
      data[idx] = Math.round(170 * sparkle + 55);
      data[idx + 1] = Math.round(215 * sparkle + 40);
      data[idx + 2] = Math.round(245 * sparkle + 10);
      data[idx + 3] = 255;
    }
  }
  return { data: data, width: size, height: size };
}

function mat4Multiply(a, b) {
  const out = new Float32Array(16);
  for (let c = 0; c < 4; ++c) {
    for (let r = 0; r < 4; ++r) {
      out[c * 4 + r] =
        a[0 * 4 + r] * b[c * 4 + 0] +
        a[1 * 4 + r] * b[c * 4 + 1] +
        a[2 * 4 + r] * b[c * 4 + 2] +
        a[3 * 4 + r] * b[c * 4 + 3];
    }
  }
  return out;
}

function mat4PerspectiveZO(fovRad, aspect, near, far) {
  const f = 1.0 / Math.tan(fovRad * 0.5);
  const nf = 1.0 / (near - far);
  const m = new Float32Array(16);
  m[0] = f / aspect;
  m[5] = f;
  m[10] = far * nf;
  m[11] = -1.0;
  m[14] = far * near * nf;
  return m;
}

function mat4LookAt(eye, target, up) {
  let zx = eye[0] - target[0], zy = eye[1] - target[1], zz = eye[2] - target[2];
  let zLen = Math.hypot(zx, zy, zz) || 1.0;
  zx /= zLen; zy /= zLen; zz /= zLen;

  let xx = up[1] * zz - up[2] * zy;
  let xy = up[2] * zx - up[0] * zz;
  let xz = up[0] * zy - up[1] * zx;
  let xLen = Math.hypot(xx, xy, xz) || 1.0;
  xx /= xLen; xy /= xLen; xz /= xLen;

  const yx = zy * xz - zz * xy;
  const yy = zz * xx - zx * xz;
  const yz = zx * xy - zy * xx;

  const m = new Float32Array(16);
  m[0] = xx; m[1] = yx; m[2] = zx; m[3] = 0;
  m[4] = xy; m[5] = yy; m[6] = zy; m[7] = 0;
  m[8] = xz; m[9] = yz; m[10] = zz; m[11] = 0;
  m[12] = -(xx * eye[0] + xy * eye[1] + xz * eye[2]);
  m[13] = -(yx * eye[0] + yy * eye[1] + yz * eye[2]);
  m[14] = -(zx * eye[0] + zy * eye[1] + zz * eye[2]);
  m[15] = 1.0;
  return m;
}

function mat4RotationXY(rx, ry) {
  const cx = Math.cos(rx), sx = Math.sin(rx);
  const cy = Math.cos(ry), sy = Math.sin(ry);
  const mx = new Float32Array([
    1, 0, 0, 0,
    0, cx, sx, 0,
    0, -sx, cx, 0,
    0, 0, 0, 1
  ]);
  const my = new Float32Array([
    cy, 0, -sy, 0,
    0, 1, 0, 0,
    sy, 0, cy, 0,
    0, 0, 0, 1
  ]);
  return mat4Multiply(mx, my);
}

async function readBackFloat32(device, srcBuffer, byteLength) {
  const staging = device.createBuffer({
    size: byteLength,
    usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST
  });
  const enc = device.createCommandEncoder();
  enc.copyBufferToBuffer(srcBuffer, 0, staging, 0, byteLength);
  device.queue.submit([enc.finish()]);
  await staging.mapAsync(GPUMapMode.READ);
  const copy = new Float32Array(staging.getMappedRange().slice(0));
  staging.unmap();
  staging.destroy();
  return copy;
}

async function main() {
  const gatePill = document.getElementById('gate-pill');
  if (!navigator.gpu) {
    const fail = {
      gate: 'WEBGPU_GATE',
      ok: false,
      adapter: 'unavailable',
      computeMaxErr: null,
      particleEnergyOk: false,
      renderedPixelOk: false,
      error: 'navigator.gpu missing'
    };
    window.__WEBGPU_GATE__ = fail;
    console.log(JSON.stringify(fail));
    return;
  }

  const adapter = await navigator.gpu.requestAdapter();
  if (!adapter) {
    const fail = {
      gate: 'WEBGPU_GATE',
      ok: false,
      adapter: 'null',
      computeMaxErr: null,
      particleEnergyOk: false,
      renderedPixelOk: false,
      error: 'requestAdapter returned null'
    };
    window.__WEBGPU_GATE__ = fail;
    console.log(JSON.stringify(fail));
    return;
  }

  const info = adapter.info || {};
  const adapterLabel = (info.vendor || info.architecture || info.device || 'xuper3d-webgpu') +
    (info.description ? ' (' + info.description + ')' : '');
  document.getElementById('m-adapter').textContent = adapterLabel;

  const device = await adapter.requestDevice();

  /* =========================================================================
   * PART A1: 64x64 Tiled Float32 Matrix Multiplication (@workgroup_size(8, 8))
   * ========================================================================= */
  const mats = createDeterministicMatrices();
  const matBytes = mats.a.byteLength;

  const bufA = device.createBuffer({ size: matBytes, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
  const bufB = device.createBuffer({ size: matBytes, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
  const bufC = device.createBuffer({ size: matBytes, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC });
  device.queue.writeBuffer(bufA, 0, mats.a);
  device.queue.writeBuffer(bufB, 0, mats.b);

  const sgemmModule = device.createShaderModule({ code: WGSL_TILED_MATMUL });
  const sgemmPipe = device.createComputePipeline({
    layout: 'auto',
    compute: { module: sgemmModule, entryPoint: 'main' }
  });
  const sgemmBg = device.createBindGroup({
    layout: sgemmPipe.getBindGroupLayout(0),
    entries: [
      { binding: 0, resource: { buffer: bufA } },
      { binding: 1, resource: { buffer: bufB } },
      { binding: 2, resource: { buffer: bufC } }
    ]
  });

  /* =========================================================================
   * PART A2: 256-Particle Gravitational N-Body Step (@workgroup_size(8, 8))
   * ========================================================================= */
  const dt = Math.fround(0.005);
  const grav = Math.fround(0.015);
  const softeningSq = Math.fround(0.04);
  const particles = createInitialParticles();
  const energyBefore = computeTotalEnergy(particles.pos, particles.vel, grav, softeningSq);
  const cpuNBody = cpuReferenceNBodyStep(particles.pos, particles.vel, dt, grav, softeningSq);

  const pBytes = particles.pos.byteLength;
  const simParamData = new ArrayBuffer(16);
  const simF32 = new Float32Array(simParamData);
  simF32[0] = dt;
  simF32[1] = grav;
  simF32[2] = softeningSq;
  simF32[3] = 0.0; /* springK = 0.0 on Frame 0 for exact CPU parity */

  const bufSim = device.createBuffer({ size: 16, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  const pingUsage = GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST | GPUBufferUsage.COPY_SRC;
  const bufPosIn  = device.createBuffer({ size: pBytes, usage: pingUsage });
  const bufVelIn  = device.createBuffer({ size: pBytes, usage: pingUsage });
  const bufPosOut = device.createBuffer({ size: pBytes, usage: pingUsage });
  const bufVelOut = device.createBuffer({ size: pBytes, usage: pingUsage });
  device.queue.writeBuffer(bufSim, 0, simParamData);
  device.queue.writeBuffer(bufPosIn, 0, particles.pos);
  device.queue.writeBuffer(bufVelIn, 0, particles.vel);

  const nbodyModule = device.createShaderModule({ code: WGSL_NBODY });
  const nbodyPipe = device.createComputePipeline({
    layout: 'auto',
    compute: { module: nbodyModule, entryPoint: 'main' }
  });
  const nbodyBg = device.createBindGroup({
    layout: nbodyPipe.getBindGroupLayout(0),
    entries: [
      { binding: 0, resource: { buffer: bufSim } },
      { binding: 1, resource: { buffer: bufPosIn } },
      { binding: 2, resource: { buffer: bufVelIn } },
      { binding: 3, resource: { buffer: bufPosOut } },
      { binding: 4, resource: { buffer: bufVelOut } }
    ]
  });
  const nbodyBgReverse = device.createBindGroup({
    layout: nbodyPipe.getBindGroupLayout(0),
    entries: [
      { binding: 0, resource: { buffer: bufSim } },
      { binding: 1, resource: { buffer: bufPosOut } },
      { binding: 2, resource: { buffer: bufVelOut } },
      { binding: 3, resource: { buffer: bufPosIn } },
      { binding: 4, resource: { buffer: bufVelIn } }
    ]
  });

  const computeEnc = device.createCommandEncoder();
  const cPass = computeEnc.beginComputePass();
  cPass.setPipeline(sgemmPipe);
  cPass.setBindGroup(0, sgemmBg);
  cPass.dispatchWorkgroups(8, 8, 1);

  cPass.setPipeline(nbodyPipe);
  cPass.setBindGroup(0, nbodyBg);
  cPass.dispatchWorkgroups(4, 1, 1);
  cPass.end();
  device.queue.submit([computeEnc.finish()]);

  const gpuMatC = await readBackFloat32(device, bufC, matBytes);
  const gpuPosOut = await readBackFloat32(device, bufPosOut, pBytes);
  const gpuVelOut = await readBackFloat32(device, bufVelOut, pBytes);

  let sgemmMaxErr = 0.0;
  for (let i = 0; i < gpuMatC.length; ++i) {
    const err = Math.abs(gpuMatC[i] - mats.ref[i]);
    if (err > sgemmMaxErr || Number.isNaN(err)) sgemmMaxErr = Number.isNaN(err) ? 1e9 : err;
  }

  let nbodyMaxErr = 0.0;
  for (let i = 0; i < gpuPosOut.length; ++i) {
    const ep = Math.abs(gpuPosOut[i] - cpuNBody.posOut[i]);
    const ev = Math.abs(gpuVelOut[i] - cpuNBody.velOut[i]);
    const m = Math.max(ep, ev);
    if (m > nbodyMaxErr || Number.isNaN(m)) nbodyMaxErr = Number.isNaN(m) ? 1e9 : m;
  }

  const energyAfter = computeTotalEnergy(gpuPosOut, gpuVelOut, grav, softeningSq);
  const relEnergyDrift = Math.abs(energyAfter - energyBefore) / Math.max(1e-6, Math.abs(energyBefore));
  const particleEnergyOk = Number.isFinite(relEnergyDrift) && relEnergyDrift < 0.01 && nbodyMaxErr < 1e-4;
  const computeMaxErr = Math.max(sgemmMaxErr, nbodyMaxErr);

  document.getElementById('m-sgemm-err').textContent = sgemmMaxErr.toExponential(2);
  document.getElementById('m-nbody-err').textContent = nbodyMaxErr.toExponential(2);
  document.getElementById('m-energy').textContent = (relEnergyDrift * 100).toFixed(4) + '%';

  /* =========================================================================
   * PART B: 4x MSAA + Depth32Float 3D Lit Crystal + 256 Live GPU Particles
   * ========================================================================= */
  const canvas = document.getElementById('webgpu-canvas');
  const renderMeta = document.getElementById('render-meta');

  function computeCanvasMetrics() {
    const dpr = Math.max(1.0, Math.min(window.devicePixelRatio || 1.0, 2.0));
    const rect = canvas.getBoundingClientRect();
    const cw = (rect && rect.width >= 64) ? Math.round(rect.width) : 440;
    const ch = (rect && rect.height >= 64) ? Math.round(rect.height) : 360;
    return {
      dpr: dpr,
      pw: Math.max(128, Math.round(cw * dpr)),
      ph: Math.max(128, Math.round(ch * dpr))
    };
  }

  {
    const m = computeCanvasMetrics();
    CURRENT_DPR = m.dpr;
    CANVAS_W = m.pw;
    CANVAS_H = m.ph;
    canvas.width = CANVAS_W;
    canvas.height = CANVAS_H;
  }

  const ctx = canvas.getContext('webgpu');
  const format = navigator.gpu.getPreferredCanvasFormat
    ? navigator.gpu.getPreferredCanvasFormat()
    : 'bgra8unorm';
  document.getElementById('m-format').textContent = format;

  let canCopyCanvas = false;
  function configureCanvasContext() {
    try {
      ctx.configure({
        device: device,
        format: format,
        alphaMode: 'opaque',
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
      });
      canCopyCanvas = true;
    } catch (_) {
      ctx.configure({
        device: device,
        format: format,
        alphaMode: 'opaque',
        usage: GPUTextureUsage.RENDER_ATTACHMENT
      });
      canCopyCanvas = false;
    }
  }
  configureCanvasContext();

  const crystal = buildCrystalGeometry();
  const vbo = device.createBuffer({
    size: crystal.vertexData.byteLength,
    usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST
  });
  device.queue.writeBuffer(vbo, 0, crystal.vertexData);

  const iboByteSize = (crystal.indexData.byteLength + 3) & ~3;
  const ibo = device.createBuffer({
    size: iboByteSize,
    usage: GPUBufferUsage.INDEX | GPUBufferUsage.COPY_DST
  });
  const paddedIndices = new Uint8Array(iboByteSize);
  paddedIndices.set(new Uint8Array(crystal.indexData.buffer));
  device.queue.writeBuffer(ibo, 0, paddedIndices);

  const camUbo = device.createBuffer({
    size: 224,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
  });

  const texImg = createProceduralCrystalTexture();
  const tex = device.createTexture({
    size: [texImg.width, texImg.height, 1],
    format: 'rgba8unorm',
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST
  });
  device.queue.writeTexture(
    { texture: tex },
    texImg.data,
    { bytesPerRow: texImg.width * 4, rowsPerImage: texImg.height },
    [texImg.width, texImg.height, 1]
  );
  const sampler = device.createSampler({
    magFilter: 'linear',
    minFilter: 'linear',
    addressModeU: 'repeat',
    addressModeV: 'repeat'
  });

  const renderModule = device.createShaderModule({ code: WGSL_CRYSTAL_RENDER });
  const renderPipe = device.createRenderPipeline({
    layout: 'auto',
    vertex: {
      module: renderModule,
      entryPoint: 'vs_main',
      buffers: [{
        arrayStride: 48,
        attributes: [
          { shaderLocation: 0, offset: 0, format: 'float32x3' },
          { shaderLocation: 1, offset: 12, format: 'float32x3' },
          { shaderLocation: 2, offset: 24, format: 'float32x2' },
          { shaderLocation: 3, offset: 32, format: 'float32x4' }
        ]
      }]
    },
    fragment: {
      module: renderModule,
      entryPoint: 'fs_main',
      targets: [{ format: format }]
    },
    primitive: {
      topology: 'triangle-list',
      cullMode: 'back',
      frontFace: 'ccw'
    },
    depthStencil: {
      format: 'depth32float',
      depthWriteEnabled: true,
      depthCompare: 'less'
    },
    multisample: { count: 4 }
  });

  const renderBg = device.createBindGroup({
    layout: renderPipe.getBindGroupLayout(0),
    entries: [
      { binding: 0, resource: { buffer: camUbo } },
      { binding: 1, resource: tex.createView() },
      { binding: 2, resource: sampler }
    ]
  });

  const particleModule = device.createShaderModule({ code: WGSL_PARTICLE_RENDER });
  const particlePipe = device.createRenderPipeline({
    layout: 'auto',
    vertex: {
      module: particleModule,
      entryPoint: 'vs_particle'
    },
    fragment: {
      module: particleModule,
      entryPoint: 'fs_particle',
      targets: [{ format: format }]
    },
    primitive: {
      topology: 'triangle-list',
      cullMode: 'none'
    },
    depthStencil: {
      format: 'depth32float',
      depthWriteEnabled: true,
      depthCompare: 'less'
    },
    multisample: { count: 4 }
  });

  const particleBgOut = device.createBindGroup({
    layout: particlePipe.getBindGroupLayout(0),
    entries: [
      { binding: 0, resource: { buffer: camUbo } },
      { binding: 1, resource: { buffer: bufPosOut } }
    ]
  });
  const particleBgIn = device.createBindGroup({
    layout: particlePipe.getBindGroupLayout(0),
    entries: [
      { binding: 0, resource: { buffer: camUbo } },
      { binding: 1, resource: { buffer: bufPosIn } }
    ]
  });

  let msaaColor = null;
  let msaaDepth = null;
  let fallbackResolve = null;

  function rebuildMsaaAttachments() {
    if (msaaColor) msaaColor.destroy();
    if (msaaDepth) msaaDepth.destroy();
    if (fallbackResolve) fallbackResolve.destroy();
    msaaColor = device.createTexture({
      size: [CANVAS_W, CANVAS_H, 1],
      sampleCount: 4,
      format: format,
      usage: GPUTextureUsage.RENDER_ATTACHMENT
    });
    msaaDepth = device.createTexture({
      size: [CANVAS_W, CANVAS_H, 1],
      sampleCount: 4,
      format: 'depth32float',
      usage: GPUTextureUsage.RENDER_ATTACHMENT
    });
    fallbackResolve = canCopyCanvas ? null : device.createTexture({
      size: [CANVAS_W, CANVAS_H, 1],
      sampleCount: 1,
      format: format,
      usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
    });
    if (renderMeta) {
      renderMeta.textContent =
        '4x MSAA · DPR=' + CURRENT_DPR.toFixed(2) + ' (' + CANVAS_W + 'x' + CANVAS_H + ')';
    }
  }
  rebuildMsaaAttachments();

  let yawAngle = 0.58;
  let pitchAngle = 0.24;
  let pingForward = false; /* Frame 0 already wrote bufPosOut, so active body buffer is bufPosOut */

  function computeViewProj() {
    const eye = [0.0, 0.75, 3.65];
    const proj = mat4PerspectiveZO((42 * Math.PI) / 180, CANVAS_W / CANVAS_H, 0.1, 30.0);
    const view = mat4LookAt(eye, [0.0, 0.0, 0.0], [0.0, 1.0, 0.0]);
    return { eye: eye, vp: mat4Multiply(proj, view) };
  }

  function drawCrystalFrame(captureRowBuf, stepLiveCompute) {
    const cam = computeViewProj();
    const model = mat4RotationXY(pitchAngle, yawAngle);
    const mvp = mat4Multiply(cam.vp, model);
    const uboFloats = new Float32Array(56);
    uboFloats.set(mvp, 0);
    uboFloats.set(model, 16);
    uboFloats.set([0.55, 0.72, 0.65, 0.0], 32);
    uboFloats.set([cam.eye[0], cam.eye[1], cam.eye[2], 1.0], 36);
    uboFloats.set(cam.vp, 40);
    device.queue.writeBuffer(camUbo, 0, uboFloats);

    const canvasTex = ctx.getCurrentTexture();
    const enc = device.createCommandEncoder();

    if (stepLiveCompute) {
      const cPassLive = enc.beginComputePass();
      cPassLive.setPipeline(nbodyPipe);
      cPassLive.setBindGroup(0, pingForward ? nbodyBg : nbodyBgReverse);
      cPassLive.dispatchWorkgroups(4, 1, 1);
      cPassLive.end();
      pingForward = !pingForward;
    }

    const activeParticleBg = pingForward ? particleBgIn : particleBgOut;

    function recordSceneDraws(pass) {
      pass.setPipeline(renderPipe);
      pass.setBindGroup(0, renderBg);
      pass.setVertexBuffer(0, vbo);
      pass.setIndexBuffer(ibo, 'uint16');
      pass.drawIndexed(crystal.indexCount, 1, 0, 0, 0);

      /* Draw 256 live GPU-simulated orbiting N-body particles after Frame-0 crystal center check */
      if (!captureRowBuf) {
        pass.setPipeline(particlePipe);
        pass.setBindGroup(0, activeParticleBg);
        pass.draw(6, PARTICLE_COUNT, 0, 0);
      }
    }

    const pass = enc.beginRenderPass({
      colorAttachments: [{
        view: msaaColor.createView(),
        resolveTarget: canvasTex.createView(),
        clearValue: { r: 0.043, g: 0.075, b: 0.141, a: 1.0 },
        loadOp: 'clear',
        storeOp: 'store'
      }],
      depthStencilAttachment: {
        view: msaaDepth.createView(),
        depthClearValue: 1.0,
        depthLoadOp: 'clear',
        depthStoreOp: 'discard'
      }
    });
    recordSceneDraws(pass);
    pass.end();

    if (captureRowBuf) {
      let srcTex = canvasTex;
      if (!canCopyCanvas && fallbackResolve) {
        const p2 = enc.beginRenderPass({
          colorAttachments: [{
            view: msaaColor.createView(),
            resolveTarget: fallbackResolve.createView(),
            clearValue: { r: 0.043, g: 0.075, b: 0.141, a: 1.0 },
            loadOp: 'clear',
            storeOp: 'store'
          }],
          depthStencilAttachment: {
            view: msaaDepth.createView(),
            depthClearValue: 1.0,
            depthLoadOp: 'clear',
            depthStoreOp: 'discard'
          }
        });
        recordSceneDraws(p2);
        p2.end();
        srcTex = fallbackResolve;
      }
      enc.copyTextureToBuffer(
        { texture: srcTex, origin: { x: Math.max(0, Math.floor(CANVAS_W / 2) - 32), y: Math.floor(CANVAS_H / 2), z: 0 } },
        { buffer: captureRowBuf, bytesPerRow: 256, rowsPerImage: 1 },
        { width: 64, height: 1, depthOrArrayLayers: 1 }
      );
    }
    device.queue.submit([enc.finish()]);
  }

  const pixelStage = device.createBuffer({
    size: 256,
    usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST
  });
  drawCrystalFrame(pixelStage, false);
  await pixelStage.mapAsync(GPUMapMode.READ);
  const rowBytes = new Uint8Array(pixelStage.getMappedRange().slice(0));
  pixelStage.unmap();
  pixelStage.destroy();

  const isBgra = format.indexOf('bgra') === 0;
  function decodePixel(slot) {
    const o = slot * 4;
    const r = isBgra ? rowBytes[o + 2] : rowBytes[o];
    const g = rowBytes[o + 1];
    const b = isBgra ? rowBytes[o] : rowBytes[o + 2];
    return [r, g, b, rowBytes[o + 3]];
  }

  const centerRgba = decodePixel(32);
  let litCount = 0;
  const distinctShades = new Set();
  for (let s = 0; s < 64; ++s) {
    const p = decodePixel(s);
    const luma = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
    if (luma > 45.0) {
      ++litCount;
      distinctShades.add((p[0] >> 3) + ':' + (p[1] >> 3) + ':' + (p[2] >> 3));
    }
  }
  const renderedPixelOk = litCount >= 12 && distinctShades.size >= 3 &&
    (centerRgba[0] + centerRgba[1] + centerRgba[2]) > 140;

  document.getElementById('m-pixel').textContent =
    'rgba(' + centerRgba.join(',') + ')';

  document.getElementById('btn-rotate').addEventListener('click', function () {
    yawAngle += (25 * Math.PI) / 180;
    drawCrystalFrame(null, false);
  });

  const ok = Boolean(
    computeMaxErr < 1e-4 &&
    particleEnergyOk &&
    renderedPixelOk
  );

  const gate = {
    gate: 'WEBGPU_GATE',
    ok: ok,
    adapter: adapterLabel,
    computeMaxErr: +computeMaxErr.toExponential(4),
    sgemmMaxErr: +sgemmMaxErr.toExponential(4),
    nbodyMaxErr: +nbodyMaxErr.toExponential(4),
    particleEnergyOk: particleEnergyOk,
    relativeEnergyDrift: +relEnergyDrift.toExponential(4),
    renderedPixelOk: renderedPixelOk,
    centerPixel: centerRgba
  };

  window.__WEBGPU_GATE__ = gate;
  gatePill.textContent = ok ? 'WEBGPU GATE: PASS' : 'WEBGPU GATE: FAIL';
  if (ok) gatePill.classList.add('ok');
  console.log(JSON.stringify(gate));

  /* Enable live orbital confinement for continuous 60 FPS GPU N-body swarm animation */
  simF32[0] = Math.fround(0.016);
  simF32[3] = Math.fround(0.24);
  device.queue.writeBuffer(bufSim, 0, simParamData);

  function syncCanvasSizeIfNeeded() {
    const m = computeCanvasMetrics();
    if (m.pw !== CANVAS_W || m.ph !== CANVAS_H || m.dpr !== CURRENT_DPR) {
      CURRENT_DPR = m.dpr;
      CANVAS_W = m.pw;
      CANVAS_H = m.ph;
      canvas.width = CANVAS_W;
      canvas.height = CANVAS_H;
      configureCanvasContext();
      rebuildMsaaAttachments();
      return true;
    }
    return false;
  }

  window.addEventListener('resize', function () {
    if (syncCanvasSizeIfNeeded()) {
      drawCrystalFrame(null, false);
    }
  });

  let paused = false;
  let simTime = 0.0;
  let lastNow = performance.now();
  let dragging = false;
  let dragLastX = 0;
  let dragLastY = 0;

  document.getElementById('btn-pause').addEventListener('click', function (ev) {
    paused = !paused;
    ev.currentTarget.textContent = paused ? 'Resume' : 'Pause';
    ev.currentTarget.className = paused ? 'active' : '';
    lastNow = performance.now();
  });

  canvas.addEventListener('mousedown', function (ev) {
    dragging = true;
    dragLastX = ev.clientX;
    dragLastY = ev.clientY;
  });
  window.addEventListener('mousemove', function (ev) {
    if (!dragging) return;
    const dx = ev.clientX - dragLastX;
    const dy = ev.clientY - dragLastY;
    dragLastX = ev.clientX;
    dragLastY = ev.clientY;
    yawAngle += dx * 0.008;
    pitchAngle = Math.max(-1.2, Math.min(1.2, pitchAngle + dy * 0.008));
    if (paused) drawCrystalFrame(null, false);
  });
  window.addEventListener('mouseup', function () {
    dragging = false;
  });

  function tick(now) {
    const dtSec = Math.min(0.05, Math.max(0.0, (now - lastNow) * 0.001));
    lastNow = now;
    syncCanvasSizeIfNeeded();
    if (!paused) {
      simTime += dtSec;
      if (!dragging) {
        yawAngle += dtSec * 0.92;
        pitchAngle = 0.24 + 0.14 * Math.sin(simTime * 1.15);
      }
      drawCrystalFrame(null, true);
    }
    requestAnimationFrame(tick);
  }
  requestAnimationFrame(tick);
}

main().catch(function (err) {
  const fail = {
    gate: 'WEBGPU_GATE',
    ok: false,
    adapter: 'error',
    computeMaxErr: null,
    particleEnergyOk: false,
    renderedPixelOk: false,
    error: String(err && err.message ? err.message : err)
  };
  window.__WEBGPU_GATE__ = fail;
  console.log(JSON.stringify(fail));
});
