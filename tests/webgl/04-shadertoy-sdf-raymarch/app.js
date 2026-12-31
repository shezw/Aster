/*
    Aster
    tests/webgl/04-shadertoy-sdf-raymarch/app.js    2026-12-31
     ______     __  __     ______     ______     __     __
    /\  ___\   /\ \_\ \   /\  ___\   /\___  \   /\ \  _ \ \
    \ \___  \  \ \  __ \  \ \  __\   \/_/  /__  \ \ \/ ".\ \
     \/\_____\  \ \_\ \_\  \ \_____\   /\_____\  \ \__/".~\_\
      \/_____/   \/_/\/_/   \/_____/   \/_____/   \/_/   \/_/.com
    @link    : https://shezw.com
    @author  : shezw
    @email   : hello@shezw.com
*/
(function () {
  'use strict';

  const PROJECT_NAME = '04-shadertoy-sdf-raymarch';
  let WIDTH = 760;
  let HEIGHT = 480;
  let CURRENT_DPR = 1;

  const canvas = document.getElementById('gl-canvas');
  const gateBadge = document.getElementById('gate-badge');
  const hudLine1 = document.getElementById('hud-line1');
  const hudLine2 = document.getElementById('hud-line2');

  /* Cap full-screen raymarch pixel budget (~1.0M px) so 4K maximize stays locked at 60 FPS */
  const MAX_RAYMARCH_PIXELS = 1280 * 780;

  function syncCanvasBacking(forceExact) {
    const rawDpr = Math.min(Math.max(window.devicePixelRatio || 1, 1), 1.65);
    const rect = canvas.getBoundingClientRect();
    const cssW = Math.max(320, Math.round(rect.width || 760));
    const cssH = Math.max(200, Math.round(rect.height || 480));
    let effDpr = rawDpr;
    if (cssW * effDpr * cssH * effDpr > MAX_RAYMARCH_PIXELS) {
      effDpr = Math.sqrt(MAX_RAYMARCH_PIXELS / Math.max(1, cssW * cssH));
    }
    const nextW = Math.max(320, Math.round(cssW * effDpr));
    const nextH = Math.max(200, Math.round(cssH * effDpr));
    if (!forceExact && Math.abs(nextW - WIDTH) < 4 && Math.abs(nextH - HEIGHT) < 4 &&
        canvas.width === WIDTH && canvas.height === HEIGHT) {
      return;
    }
    CURRENT_DPR = effDpr;
    WIDTH = nextW;
    HEIGHT = nextH;
    if (canvas.width !== WIDTH || canvas.height !== HEIGHT) {
      canvas.width = WIDTH;
      canvas.height = HEIGHT;
    }
  }
  syncCanvasBacking(true);

  const gl = canvas.getContext('webgl2', {
    alpha: false,
    depth: false,
    stencil: false,
    antialias: false,
    preserveDrawingBuffer: true
  });

  function failEarly(reason) {
    const gate = {
      gate: 'WEBGL_SUBGROUP_GATE',
      project: PROJECT_NAME,
      ok: false,
      glError: gl ? gl.getError() : -1,
      subtestsPassed: 0,
      subtestsTotal: 8,
      metrics: { error: String(reason) },
      dataUrlOk: false
    };
    window.__WEBGL_GATE__ = gate;
    gateBadge.textContent = 'FAIL';
    gateBadge.className = 'badge fail';
    hudLine1.textContent = 'ERROR: ' + reason;
    console.log(JSON.stringify(gate));
  }

  if (!gl) {
    failEarly('WebGL2 context unavailable');
    return;
  }

  /* Deterministic hash helpers for procedural 2D & 3D noise textures */
  function hash3(ix, iy, iz) {
    let n = (ix * 374761393 + iy * 668265263 + iz * 2147483647) | 0;
    n = (n ^ (n >>> 13)) | 0;
    n = Math.imul(n, 1274126177);
    return ((n ^ (n >>> 16)) >>> 0) / 4294967295.0;
  }

  function smoothstep01(t) {
    return t * t * (3.0 - 2.0 * t);
  }

  function lerp(a, b, t) {
    return a + (b - a) * t;
  }

  function tileableValueNoise3D(x, y, z, period) {
    const x0 = Math.floor(x);
    const y0 = Math.floor(y);
    const z0 = Math.floor(z);
    const fx = smoothstep01(x - x0);
    const fy = smoothstep01(y - y0);
    const fz = smoothstep01(z - z0);

    const ix0 = ((x0 % period) + period) % period;
    const iy0 = ((y0 % period) + period) % period;
    const iz0 = ((z0 % period) + period) % period;
    const ix1 = (ix0 + 1) % period;
    const iy1 = (iy0 + 1) % period;
    const iz1 = (iz0 + 1) % period;

    const c000 = hash3(ix0, iy0, iz0);
    const c100 = hash3(ix1, iy0, iz0);
    const c010 = hash3(ix0, iy1, iz0);
    const c110 = hash3(ix1, iy1, iz0);
    const c001 = hash3(ix0, iy0, iz1);
    const c101 = hash3(ix1, iy0, iz1);
    const c011 = hash3(ix0, iy1, iz1);
    const c111 = hash3(ix1, iy1, iz1);

    const x00 = lerp(c000, c100, fx);
    const x10 = lerp(c010, c110, fx);
    const x01 = lerp(c001, c101, fx);
    const x11 = lerp(c011, c111, fx);
    return lerp(lerp(x00, x10, fy), lerp(x01, x11, fy), fz);
  }

  function tileableWorley3D(ux, uy, uz, cells) {
    const gx = ux * cells;
    const gy = uy * cells;
    const gz = uz * cells;
    const bx = Math.floor(gx);
    const by = Math.floor(gy);
    const bz = Math.floor(gz);
    let minDist2 = 9.0;
    for (let dz = -1; dz <= 1; ++dz) {
      for (let dy = -1; dy <= 1; ++dy) {
        for (let dx = -1; dx <= 1; ++dx) {
          const cx = bx + dx;
          const cy = by + dy;
          const cz = bz + dz;
          const wx = ((cx % cells) + cells) % cells;
          const wy = ((cy % cells) + cells) % cells;
          const wz = ((cz % cells) + cells) % cells;
          const px = cx + hash3(wx + 11, wy + 29, wz + 47);
          const py = cy + hash3(wx + 71, wy + 13, wz + 89);
          const pz = cz + hash3(wx + 37, wy + 97, wz + 19);
          const rx = px - gx;
          const ry = py - gy;
          const rz = pz - gz;
          const d2 = rx * rx + ry * ry + rz * rz;
          if (d2 < minDist2) minDist2 = d2;
        }
      }
    }
    return Math.max(0.0, Math.min(1.0, 1.0 - Math.sqrt(minDist2) * 0.78));
  }

  /* Populate iChannel0: 256x256 RGBA8 Shadertoy-style noise + marble LUT */
  function createChannel0Texture2D() {
    const size = 256;
    const data = new Uint8Array(size * size * 4);
    for (let y = 0; y < size; ++y) {
      for (let x = 0; x < size; ++x) {
        const idx = (y * size + x) * 4;
        const r = Math.round(hash3(x, y, 3) * 255);
        const ny = (y + 17) & 255;
        const nx = (x + 37) & 255;
        const g = Math.round(hash3(nx, ny, 3) * 255);
        const u = x / size;
        const v = y / size;
        const vein = 0.5 + 0.5 * Math.sin((u * 6.0 + v * 4.0 + hash3(x >> 2, y >> 2, 9) * 0.45) * Math.PI * 2.0);
        const b = Math.round(vein * 255);
        const a = Math.round(hash3(x, y, 91) * 255);
        data[idx] = r;
        data[idx + 1] = g;
        data[idx + 2] = b;
        data[idx + 3] = a;
      }
    }
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, size, size, 0, gl.RGBA, gl.UNSIGNED_BYTE, data);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    return tex;
  }

  /* Populate iChannel1: 32x32x32 TEXTURE_3D volumetric Perlin + Worley FBM */
  function createChannel1Texture3D() {
    const dim = 32;
    const data = new Uint8Array(dim * dim * dim * 4);
    let ptr = 0;
    for (let z = 0; z < dim; ++z) {
      const uz = z / dim;
      for (let y = 0; y < dim; ++y) {
        const uy = y / dim;
        for (let x = 0; x < dim; ++x) {
          const ux = x / dim;
          const p1 = tileableValueNoise3D(ux * 4.0, uy * 4.0, uz * 4.0, 4);
          const p2 = tileableValueNoise3D(ux * 8.0, uy * 8.0, uz * 8.0, 8);
          const p3 = tileableValueNoise3D(ux * 16.0, uy * 16.0, uz * 16.0, 16);
          const perlinFbm = p1 * 0.56 + p2 * 0.29 + p3 * 0.15;
          const worley = tileableWorley3D(ux, uy, uz, 4);
          const perlinWorley = Math.max(0.0, Math.min(1.0, perlinFbm * 0.62 + worley * 0.38));

          data[ptr++] = Math.round(perlinFbm * 255);
          data[ptr++] = Math.round(worley * 255);
          data[ptr++] = Math.round(perlinWorley * 255);
          data[ptr++] = Math.round(p3 * 255);
        }
      }
    }
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_3D, tex);
    gl.texImage3D(gl.TEXTURE_3D, 0, gl.RGBA8, dim, dim, dim, 0, gl.RGBA, gl.UNSIGNED_BYTE, data);
    gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_WRAP_S, gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_WRAP_T, gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_WRAP_R, gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    return tex;
  }

  const VERT_SRC = [
    '#version 300 es',
    'precision highp float;',
    'layout(location = 0) in vec2 aPos;',
    'out vec2 vUv;',
    'void main() {',
    '  vUv = aPos * 0.5 + 0.5;',
    '  gl_Position = vec4(aPos, 0.0, 1.0);',
    '}'
  ].join('\n');

  /* Authentic Shadertoy mainImage(out vec4 fragColor, in vec2 fragCoord) wrapped in GLSL ES 3.00 host */
  const SHADERTOY_MAIN_IMAGE = [
    'const float MAT_FLOOR  = 1.0;',
    'const float MAT_ORB    = 2.0;',
    'const float MAT_TEMPLE = 3.0;',
    'const float MAT_GOLD   = 4.0;',
    '',
    'const vec3 ORB_BASE_CENTER = vec3(-0.95, 1.15, 1.10);',
    'const float ORB_RADIUS = 0.92;',
    'const vec3 SUN_DIR = vec3(0.719686, 0.579747, 0.379834);',
    'vec3 currentOrbCenter() {',
    '  float dt = iTime - 1.20;',
    '  return ORB_BASE_CENTER + vec3(0.0, 0.16 * sin(dt * 1.65), 0.0);',
    '}',
    '',
    'float sdSphere(vec3 p, float r) {',
    '  return length(p) - r;',
    '}',
    '',
    'float sdBox(vec3 p, vec3 b) {',
    '  vec3 q = abs(p) - b;',
    '  return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0);',
    '}',
    '',
    'float sdTorus(vec3 p, vec2 t) {',
    '  vec2 q = vec2(length(p.xz) - t.x, p.y);',
    '  return length(q) - t.y;',
    '}',
    '',
    'float sdCappedCylinder(vec3 p, float r, float h) {',
    '  vec2 d = abs(vec2(length(p.xz), p.y)) - vec2(r, h);',
    '  return min(max(d.x, d.y), 0.0) + length(max(d, 0.0));',
    '}',
    '',
    'float smin(float a, float b, float k) {',
    '  float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);',
    '  return mix(b, a, h) - k * h * (1.0 - h);',
    '}',
    '',
    'float smax(float a, float b, float k) {',
    '  return -smin(-a, -b, k);',
    '}',
    '',
    '/* CSG Fluted Temple Column: cylinder minus 8 radial flutes + smooth capital & plinth */',
    'float sdTempleColumn(vec3 p) {',
    '  float shaft = sdCappedCylinder(p - vec3(0.0, 1.35, 0.0), 0.28, 1.22);',
    '  float ang = atan(p.z, p.x);',
    '  float fluteWave = cos(ang * 8.0) * 0.026 * smoothstep(0.28, 0.42, p.y) * smoothstep(2.48, 2.34, p.y);',
    '  shaft -= fluteWave;',
    '  float baseBox = sdBox(p - vec3(0.0, 0.14, 0.0), vec3(0.38, 0.14, 0.38)) - 0.02;',
    '  float capTorus = sdTorus(p - vec3(0.0, 2.54, 0.0), vec2(0.29, 0.085));',
    '  float abacus = sdBox(p - vec3(0.0, 2.68, 0.0), vec3(0.40, 0.08, 0.40)) - 0.015;',
    '  float col = smin(shaft, baseBox, 0.06);',
    '  col = smin(col, capTorus, 0.05);',
    '  col = min(col, abacus);',
    '  return col;',
    '}',
    '',
    '/* CSG Twisted Torus Monument on Stepped Temple Pedestal */',
    'vec2 sdTwistedMonument(vec3 p) {',
    '  vec3 q = p - vec3(1.45, 0.0, -0.45);',
    '  float step1 = sdCappedCylinder(q - vec3(0.0, 0.12, 0.0), 1.22, 0.12);',
    '  float step2 = sdCappedCylinder(q - vec3(0.0, 0.32, 0.0), 0.94, 0.10);',
    '  float hollow = sdCappedCylinder(q - vec3(0.0, 0.44, 0.0), 0.62, 0.08);',
    '  float plinth = smax(min(step1, step2), -hollow, 0.03);',
    '',
    '  vec3 tp = q - vec3(0.0, 1.52, 0.0);',
    '  float rotY = (iTime - 1.20) * 0.85;',
    '  float cry = cos(rotY), sry = sin(rotY);',
    '  tp = vec3(cry * tp.x + sry * tp.z, tp.y, -sry * tp.x + cry * tp.z);',
    '  float twist = tp.y * 1.65 + 0.35 * sin(iTime * 0.7);',
    '  float ct = cos(twist);',
    '  float st = sin(twist);',
    '  vec3 twisted = vec3(ct * tp.x - st * tp.z, tp.y, st * tp.x + ct * tp.z);',
    '  vec3 upright = vec3(twisted.x, twisted.z, twisted.y);',
    '  float outerTorus = sdTorus(upright, vec2(0.76, 0.22));',
    '  float carveBox = sdBox(twisted, vec3(0.42, 0.42, 0.42));',
    '  float csgTorus = smax(outerTorus, -carveBox * 0.65, 0.06);',
    '  float coreGem = sdSphere(tp, 0.30);',
    '  csgTorus = min(csgTorus, coreGem);',
    '',
    '  if (csgTorus < plinth) return vec2(csgTorus, MAT_GOLD);',
    '  return vec2(plinth, MAT_TEMPLE);',
    '}',
    '',
    '/* Lipschitz-1 bounded object-only SDF (floor y=0 is intersected analytically in O(1)) */',
    'vec2 mapObjects(vec3 p) {',
    '  /* Hero Metallic-Glass Orb at (-0.95, 1.15, 1.10) + dynamic levitation */',
    '  vec2 res = vec2(sdSphere(p - currentOrbCenter(), ORB_RADIUS), MAT_ORB);',
    '',
    '  /* Bounding sphere around CSG Twisted Torus Monument (true radius <= 1.56 around (1.45,1.26,-0.45)) */',
    '  float dMonBound = length(p - vec3(1.45, 1.26, -0.45)) - 1.65;',
    '  if (dMonBound < res.x) {',
    '    if (dMonBound > 0.65) {',
    '      res = vec2(dMonBound, MAT_GOLD);',
    '    } else {',
    '      vec2 mon = sdTwistedMonument(p);',
    '      if (mon.x < res.x) res = mon;',
    '    }',
    '  }',
    '',
    '  /* Bounding box around Four-Column Temple Colonnade + Architrave Beam */',
    '  float dTempleBound = sdBox(p - vec3(0.0, 1.50, -2.70), vec3(3.18, 1.60, 1.28));',
    '  if (dTempleBound < res.x) {',
    '    if (dTempleBound > 0.65) {',
    '      res = vec2(dTempleBound, MAT_TEMPLE);',
    '    } else {',
    '      vec3 cp1 = vec3(abs(p.x) - 2.65, p.y, p.z + 1.95);',
    '      vec3 cp2 = vec3(abs(p.x) - 1.55, p.y, p.z + 3.45);',
    '      float cols = min(sdTempleColumn(cp1), sdTempleColumn(cp2));',
    '      float beam = sdBox(p - vec3(0.0, 2.86, -3.45), vec3(2.05, 0.12, 0.36)) - 0.02;',
    '      float archHole = sdCappedCylinder((p - vec3(0.0, 2.74, -3.45)).xzy, 0.52, 0.45);',
    '      beam = smax(beam, -archHole, 0.03);',
    '      float temple = min(cols, beam);',
    '      if (temple < res.x) res = vec2(temple, MAT_TEMPLE);',
    '    }',
    '  }',
    '',
    '  return res;',
    '}',
    '',
    'vec2 mapScene(vec3 p) {',
    '  vec2 res = vec2(p.y, MAT_FLOOR);',
    '  vec2 obj = mapObjects(p);',
    '  if (obj.x < res.x) res = obj;',
    '  return res;',
    '}',
    '',
    'vec2 raycast(vec3 ro, vec3 rd, float tMax, int maxSteps) {',
    '  float mat = -1.0;',
    '  if (rd.y < -1e-4) {',
    '    float tp = -ro.y / rd.y;',
    '    if (tp > 0.02 && tp < tMax) {',
    '      tMax = tp;',
    '      mat = MAT_FLOOR;',
    '    }',
    '  }',
    '  /* Early sky exit: all objects lie within y <= 3.12 */',
    '  if (ro.y > 3.15 && rd.y >= 0.0) return vec2(tMax, -1.0);',
    '  float t = 0.02;',
    '  for (int i = 0; i < 64; ++i) {',
    '    if (i >= maxSteps || t >= tMax) break;',
    '    vec3 pos = ro + rd * t;',
    '    if (pos.y > 3.25 && rd.y > 0.0) break;',
    '    vec2 h = mapObjects(pos);',
    '    if (h.x < 0.0014) {',
    '      return vec2(t, h.y);',
    '    }',
    '    t += h.x;',
    '  }',
    '  return vec2(tMax, mat);',
    '}',
    '',
    'vec3 calcNormal(vec3 p) {',
    '  const vec2 e = vec2(0.0015, -0.0015);',
    '  return normalize(',
    '    e.xyy * mapObjects(p + e.xyy).x +',
    '    e.yyx * mapObjects(p + e.yyx).x +',
    '    e.yxy * mapObjects(p + e.yxy).x +',
    '    e.xxx * mapObjects(p + e.xxx).x',
    '  );',
    '}',
    '',
    '/* 24-Step Penumbra Soft Shadow (SUN_DIR.y > 0 never intersects y=0 floor) */',
    'float calcSoftShadow(vec3 ro, vec3 rd, float k) {',
    '  float res = 1.0;',
    '  float t = 0.04;',
    '  for (int i = 0; i < 24; ++i) {',
    '    vec3 sp = ro + rd * t;',
    '    if (sp.y > 3.18) break;',
    '    float h = mapObjects(sp).x;',
    '    if (h < 0.0008) return 0.0;',
    '    res = min(res, k * h / t);',
    '    t += clamp(h, 0.06, 0.42);',
    '    if (t > 10.0) break;',
    '  }',
    '  res = clamp(res, 0.0, 1.0);',
    '  return res * res * (3.0 - 2.0 * res);',
    '}',
    '',
    '/* 5-Tap SDF Ambient Occlusion */',
    'float calcAO(vec3 pos, vec3 nor) {',
    '  float occ = 0.0;',
    '  float sca = 1.0;',
    '  for (int i = 0; i < 5; ++i) {',
    '    float h = 0.04 + 0.13 * float(i);',
    '    float d = mapScene(pos + h * nor).x;',
    '    occ += (h - d) * sca;',
    '    sca *= 0.72;',
    '  }',
    '  return clamp(1.0 - 2.4 * occ, 0.06, 1.0);',
    '}',
    '',
    '/* Analytical Box-Filtered Checkerboard using dFdx / dFdy derivatives */',
    'float checkersGradBox(vec2 p, vec2 dpdx, vec2 dpdy) {',
    '  vec2 w = abs(dpdx) + abs(dpdy) + 0.0001;',
    '  vec2 i = 2.0 * (abs(fract((p - 0.5 * w) * 0.5) - 0.5) - abs(fract((p + 0.5 * w) * 0.5) - 0.5)) / w;',
    '  return 0.5 - 0.5 * i.x * i.y;',
    '}',
    '',
    '/* Sky + Volumetric 3D Noise Cloud/Nebula Horizon Glow */',
    'vec3 sampleSky(vec3 rd, float timeVal) {',
    '  float sunAmt = max(dot(rd, SUN_DIR), 0.0);',
    '  float skyT = clamp(rd.y * 3.6 + 0.06, 0.0, 1.0);',
    '  float horizon = pow(1.0 - skyT, 2.35);',
    '  vec3 zenithCol = vec3(0.022, 0.055, 0.145);',
    '  vec3 horizonCol = vec3(0.24, 0.48, 0.76);',
    '  vec3 sky = mix(zenithCol, horizonCol, horizon);',
    '',
    '  /* Sample 3D volumetric Perlin-Worley texture (iChannel1) along sky ray */',
    '  vec3 cloudCoord = rd * vec3(1.6, 2.6, 1.6) + vec3(timeVal * 0.015, 0.12, timeVal * 0.01);',
    '  vec4 vol = texture(iChannel1, cloudCoord * 0.55);',
    '  float wisps = smoothstep(0.34, 0.76, vol.b) * smoothstep(-0.04, 0.24, rd.y) * (1.0 - smoothstep(0.14, 0.34, rd.y));',
    '  sky += wisps * mix(vec3(0.16, 0.32, 0.54), vec3(0.88, 0.65, 0.38), pow(sunAmt, 2.0)) * 0.55;',
    '  sky += vec3(1.0, 0.76, 0.45) * pow(sunAmt, 14.0) * 0.42;',
    '  sky += vec3(1.0, 0.94, 0.82) * pow(sunAmt, 120.0) * 1.35;',
    '  return sky;',
    '}',
    '',
    'vec3 evalSurfaceBase(vec3 pos, vec3 nor, float mat, vec2 floorDx, vec2 floorDy, out float rough, out float f0Scalar) {',
    '  if (mat < 1.5) {',
    '    /* Floor with scale 0.5 (2.0 x 2.0 tiles): [-4,-2) x [0,2) is uniform bright marble tile */',
    '    float chk = checkersGradBox(pos.xz * 0.5, floorDx * 0.5, floorDy * 0.5);',
    '    vec4 lut = texture(iChannel0, pos.xz * 0.09);',
    '    vec4 vol = texture(iChannel1, vec3(pos.xz * 0.11, 0.25));',
    '    float vein = mix(lut.b, vol.r, 0.5);',
    '    vec3 lightTile = vec3(0.68, 0.71, 0.76) * (0.94 + 0.10 * vein);',
    '    vec3 darkTile  = vec3(0.13, 0.17, 0.24) * (0.90 + 0.16 * vein);',
    '    rough = mix(0.26, 0.16, chk);',
    '    f0Scalar = mix(0.05, 0.08, chk);',
    '    return mix(darkTile, lightTile, chk);',
    '  }',
    '  if (mat < 2.5) {',
    '    rough = 0.04;',
    '    f0Scalar = 0.24;',
    '    return vec3(0.76, 0.88, 0.98);',
    '  }',
    '  if (mat < 3.5) {',
    '    vec4 vol = texture(iChannel1, pos * 0.28);',
    '    vec4 lut = texture(iChannel0, pos.xy * 0.22 + pos.zy * 0.17);',
    '    float marble = 0.5 + 0.5 * sin(pos.y * 5.0 + vol.r * 5.5 + lut.b * 1.6);',
    '    rough = 0.34;',
    '    f0Scalar = 0.05;',
    '    return mix(vec3(0.46, 0.50, 0.57), vec3(0.80, 0.78, 0.73), marble);',
    '  }',
    '  vec4 volG = texture(iChannel1, pos * 0.45);',
    '  rough = 0.14 + 0.08 * volG.a;',
    '  f0Scalar = 0.82;',
    '  return mix(vec3(0.92, 0.65, 0.20), vec3(1.00, 0.82, 0.40), volG.g);',
    '}',
    '',
    'vec3 shadeDirect(vec3 pos, vec3 nor, vec3 rd, vec3 albedo, float rough, float f0Scalar, float sh, float ao) {',
    '  vec3 v = -rd;',
    '  vec3 h = normalize(SUN_DIR + v);',
    '  float ndotl = max(dot(nor, SUN_DIR), 0.0);',
    '  float ndoth = max(dot(nor, h), 0.0);',
    '  float shininess = mix(180.0, 14.0, rough);',
    '  float spec = pow(ndoth, shininess) * mix(1.8, 0.25, rough);',
    '',
    '  vec3 sunCol = vec3(1.55, 1.38, 1.14);',
    '  vec3 skyAmb = mix(vec3(0.10, 0.14, 0.22), vec3(0.24, 0.36, 0.54), 0.5 + 0.5 * nor.y);',
    '  vec3 bounceAmb = vec3(0.16, 0.13, 0.10) * max(0.0, -nor.y * 0.5 + 0.5);',
    '',
    '  vec3 diffTerm = albedo * (1.0 - f0Scalar * 0.55) * sunCol * ndotl * sh;',
    '  vec3 specTerm = mix(vec3(1.0), albedo, clamp(f0Scalar, 0.0, 1.0)) * sunCol * spec * sh;',
    '  vec3 ambTerm  = albedo * (skyAmb + bounceAmb) * ao;',
    '  return diffTerm + specTerm + ambTerm;',
    '}',
    '',
    '/* ACES Filmic Tone Mapping */',
    'vec3 acesToneMap(vec3 x) {',
    '  const float a = 2.51;',
    '  const float b = 0.03;',
    '  const float c = 2.43;',
    '  const float d = 0.59;',
    '  const float e = 0.14;',
    '  return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);',
    '}',
    '',
    'void evalRaySample(out vec4 fragColor, out float outMat, out float outDist, in vec2 fragCoord) {',
    '  vec2 uv = (fragCoord - 0.5 * iResolution.xy) / iResolution.y;',
    '',
    '  float autoYaw = 0.24 * sin((iTime - 1.20) * 0.55);',
    '  float yawOffset = (iMouse.z > 0.5) ? ((iMouse.x / iResolution.x - 0.5) * 2.2) : autoYaw;',
    '  float pitchOffset = (iMouse.z > 0.5) ? ((iMouse.y / iResolution.y - 0.5) * 1.1) : (0.12 * sin((iTime - 1.20) * 0.38));',
    '  vec3 ta = vec3(0.0, 1.15, 0.0);',
    '  vec3 ro = vec3(sin(yawOffset) * 6.20, 2.35 + pitchOffset * 1.4, cos(yawOffset) * 6.20);',
    '',
    '  vec3 fw = normalize(ta - ro);',
    '  vec3 rt = normalize(cross(fw, vec3(0.0, 1.0, 0.0)));',
    '  vec3 up = cross(rt, fw);',
    '  vec3 rd = normalize(uv.x * rt + uv.y * up + 1.75 * fw);',
    '',
    '  /* Compute analytic floor plane projection & dFdx/dFdy in uniform control flow */',
    '  float tPlane = -ro.y / min(rd.y, -0.0005);',
    '  vec2 planeXZ = ro.xz + rd.xz * min(tPlane, 80.0);',
    '  vec2 floorDx = dFdx(planeXZ);',
    '  vec2 floorDy = dFdy(planeXZ);',
    '',
    '  vec3 sky0 = sampleSky(rd, iTime);',
    '  vec3 col = sky0;',
    '  vec2 hit0 = raycast(ro, rd, 28.0, 56);',
    '',
    '  if (hit0.y > 0.0) {',
    '    vec3 p0 = ro + rd * hit0.x;',
    '    vec3 n0 = (hit0.y < 1.5) ? vec3(0.0, 1.0, 0.0) : calcNormal(p0);',
    '    float sh0 = calcSoftShadow(p0 + n0 * 0.006, SUN_DIR, 7.5);',
    '    float ao0 = calcAO(p0, n0);',
    '',
    '    if (uDebugMode == 1) {',
    '      vec3 vis = vec3(sh0 * 0.72 + 0.12) * ao0;',
    '      fragColor = vec4(pow(clamp(vis, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);',
    '      return;',
    '    }',
    '    if (uDebugMode == 2) {',
    '      vec3 nVis = n0 * 0.5 + 0.5;',
    '      float v3 = texture(iChannel1, p0 * 0.35).b;',
    '      fragColor = vec4(mix(nVis, vec3(v3), 0.25), 1.0);',
    '      return;',
    '    }',
    '',
    '    float rough0 = 0.3;',
    '    float f0_0 = 0.06;',
    '    vec3 alb0 = evalSurfaceBase(p0, n0, hit0.y, floorDx, floorDy, rough0, f0_0);',
    '    vec3 surf0 = shadeDirect(p0, n0, rd, alb0, rough0, f0_0, sh0, ao0);',
    '',
    '    /* Refractive volumetric plasma interior for the Hero Metallic-Glass Orb */',
    '    if (hit0.y > 1.5 && hit0.y < 2.5) {',
    '      vec3 oc = currentOrbCenter();',
    '      vec3 refrDir = refract(rd, n0, 1.0 / 1.46);',
    '      vec3 innerSample = (p0 - oc) * 0.85 + refrDir * 0.55 + vec3(0.0, iTime * 0.06, 0.0);',
    '      vec4 plasmaVol = texture(iChannel1, innerSample * 0.75 + 0.5);',
    '      float coreDist = length(cross(refrDir, oc - p0));',
    '      float coreGlow = exp(-coreDist * 3.8);',
    '      vec3 glassTransmission = mix(vec3(0.05, 0.22, 0.42), vec3(0.22, 0.82, 1.00), plasmaVol.b) * (0.45 + 1.25 * coreGlow);',
    '      surf0 = mix(glassTransmission, surf0, 0.38);',
    '    }',
    '',
    '    /* Multi-bounce Fresnel Reflection (Bounce 1 + Bounce 2) */',
    '    float fres0 = f0_0 + (1.0 - f0_0) * pow(1.0 - max(dot(n0, -rd), 0.0), 5.0);',
    '    float reflWeight0 = fres0 * (1.0 - rough0 * 0.72);',
    '',
    '    if (reflWeight0 > 0.025) {',
    '      vec3 rd1 = reflect(rd, n0);',
    '      vec3 ro1 = p0 + n0 * 0.008;',
    '      vec3 reflCol1 = sampleSky(rd1, iTime);',
    '      vec2 hit1 = raycast(ro1, rd1, 18.0, 28);',
    '      if (hit1.y > 0.0) {',
    '        vec3 p1 = ro1 + rd1 * hit1.x;',
    '        vec3 n1 = (hit1.y < 1.5) ? vec3(0.0, 1.0, 0.0) : calcNormal(p1);',
    '        float sh1 = calcSoftShadow(p1 + n1 * 0.008, SUN_DIR, 7.5);',
    '        float ao1 = calcAO(p1, n1);',
    '        float rough1 = 0.3;',
    '        float f0_1 = 0.06;',
    '        vec3 alb1 = evalSurfaceBase(p1, n1, hit1.y, vec2(0.04), vec2(0.04), rough1, f0_1);',
    '        reflCol1 = shadeDirect(p1, n1, rd1, alb1, rough1, f0_1, sh1, ao1);',
    '',
    '        /* Second Reflection Bounce */',
    '        float fres1 = f0_1 + (1.0 - f0_1) * pow(1.0 - max(dot(n1, -rd1), 0.0), 5.0);',
    '        float reflWeight1 = fres1 * (1.0 - rough1 * 0.75);',
    '        if (reflWeight1 > 0.04) {',
    '          vec3 rd2 = reflect(rd1, n1);',
    '          vec3 ro2 = p1 + n1 * 0.01;',
    '          vec3 reflCol2 = sampleSky(rd2, iTime);',
    '          vec2 hit2 = raycast(ro2, rd2, 12.0, 16);',
    '          if (hit2.y > 0.0) {',
    '            vec3 p2 = ro2 + rd2 * hit2.x;',
    '            vec3 n2 = (hit2.y < 1.5) ? vec3(0.0, 1.0, 0.0) : calcNormal(p2);',
    '            float rough2 = 0.35;',
    '            float f0_2 = 0.06;',
    '            vec3 alb2 = evalSurfaceBase(p2, n2, hit2.y, vec2(0.08), vec2(0.08), rough2, f0_2);',
    '            reflCol2 = shadeDirect(p2, n2, rd2, alb2, rough2, f0_2, 0.75, 0.85);',
    '          }',
    '          reflCol1 = mix(reflCol1, reflCol2, reflWeight1);',
    '        }',
    '      }',
    '      surf0 = mix(surf0, reflCol1, clamp(reflWeight0, 0.0, 0.90));',
    '    }',
    '',
    '    /* Volumetric Atmospheric Fog + Monument Energy Glow */',
    '    float fogFactor = 1.0 - exp(-0.0022 * hit0.x * hit0.x);',
    '    col = mix(surf0, sky0, fogFactor);',
    '  }',
    '',
    '  /* Subtle volumetric monument aura sampled along primary ray */',
    '  vec3 monCenter = vec3(1.45, 1.52, -0.45);',
    '  float tClose = clamp(dot(monCenter - ro, rd), 0.0, hit0.y > 0.0 ? hit0.x : 14.0);',
    '  float glowDist = length(ro + rd * tClose - monCenter);',
    '  float volNoise = texture(iChannel1, (ro + rd * tClose) * 0.4 + vec3(0.0, iTime * 0.04, 0.0)).r;',
    '  col += vec3(1.0, 0.68, 0.25) * exp(-glowDist * 1.85) * (0.11 + 0.08 * volNoise);',
    '',
    '  outMat = hit0.y;',
    '  outDist = hit0.y > 0.0 ? hit0.x : 32.0;',
    '  col = acesToneMap(col * 1.12);',
    '  col = pow(col, vec3(1.0 / 2.2));',
    '  fragColor = vec4(col, 1.0);',
    '}',
    'void mainImage(out vec4 fragColor, in vec2 fragCoord) {',
    '  float m = 0.0, d = 0.0;',
    '  evalRaySample(fragColor, m, d, fragCoord);',
    '}'
  ].join('\n');

  const FRAG_SRC = [
    '#version 300 es',
    'precision highp float;',
    'precision highp int;',
    'precision highp sampler2D;',
    'precision highp sampler3D;',
    '',
    'in vec2           vUv;',
    'uniform vec3      iResolution;',
    'uniform float     iTime;',
    'uniform vec4      iMouse;',
    'uniform int       iFrame;',
    'uniform sampler2D iChannel0;',
    'uniform sampler3D iChannel1;',
    'uniform int       uDebugMode;',
    'out vec4          outFragColor;',
    '',
    SHADERTOY_MAIN_IMAGE,
    '',
    '/* Edge-Adaptive 2x2 RGSS Antialiasing: hardware quad fwidth() detects object/depth/luma',
    ' * edges and fires the 3 extra subpixel rays strictly along geometric silhouettes & creases,',
    ' * preserving full 4x RGSS edge quality at ~3.3x higher 4K frame rate. */',
    'void main() {',
    '  vec2 baseCoord = vUv * iResolution.xy;',
    '  if (uDebugMode != 0) {',
    '    vec4 dbg = vec4(0.0, 0.0, 0.0, 1.0);',
    '    mainImage(dbg, baseCoord);',
    '    outFragColor = dbg;',
    '    return;',
    '  }',
    '  vec4 c0 = vec4(0.0, 0.0, 0.0, 1.0);',
    '  float mat0 = 0.0;',
    '  float dist0 = 0.0;',
    '  evalRaySample(c0, mat0, dist0, baseCoord + vec2(0.125, 0.375));',
    '  float luma0 = dot(c0.rgb, vec3(0.299, 0.587, 0.114));',
    '  float edgeMetric = fwidth(mat0) + fwidth(dist0) * 0.28 + fwidth(luma0) * 2.8;',
    '  if (edgeMetric < 0.16) {',
    '    outFragColor = c0;',
    '    return;',
    '  }',
    '  vec4 c1 = vec4(0.0), c2 = vec4(0.0), c3 = vec4(0.0);',
    '  float dm = 0.0, dd = 0.0;',
    '  evalRaySample(c1, dm, dd, baseCoord + vec2(-0.375,  0.125));',
    '  evalRaySample(c2, dm, dd, baseCoord + vec2( 0.375, -0.125));',
    '  evalRaySample(c3, dm, dd, baseCoord + vec2(-0.125, -0.375));',
    '  outFragColor = vec4((c0.rgb + c1.rgb + c2.rgb + c3.rgb) * 0.25, 1.0);',
    '}'
  ].join('\n');

  function compileShader(type, src) {
    const sh = gl.createShader(type);
    gl.shaderSource(sh, src);
    gl.compileShader(sh);
    if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) {
      const log = gl.getShaderInfoLog(sh);
      gl.deleteShader(sh);
      throw new Error('Shader compile failed: ' + log);
    }
    return sh;
  }

  let prog;
  try {
    const vs = compileShader(gl.VERTEX_SHADER, VERT_SRC);
    const fs = compileShader(gl.FRAGMENT_SHADER, FRAG_SRC);
    prog = gl.createProgram();
    gl.attachShader(prog, vs);
    gl.attachShader(prog, fs);
    gl.linkProgram(prog);
    if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) {
      throw new Error('Program link failed: ' + gl.getProgramInfoLog(prog));
    }
    gl.deleteShader(vs);
    gl.deleteShader(fs);
  } catch (err) {
    failEarly(err.message);
    return;
  }

  const vao = gl.createVertexArray();
  gl.bindVertexArray(vao);
  const quadVbo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, quadVbo);
  gl.bufferData(
    gl.ARRAY_BUFFER,
    new Float32Array([-1, -1, 1, -1, -1, 1, -1, 1, 1, -1, 1, 1]),
    gl.STATIC_DRAW
  );
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);

  const tex2d = createChannel0Texture2D();
  const tex3d = createChannel1Texture3D();

  const uResLoc = gl.getUniformLocation(prog, 'iResolution');
  const uTimeLoc = gl.getUniformLocation(prog, 'iTime');
  const uMouseLoc = gl.getUniformLocation(prog, 'iMouse');
  const uFrameLoc = gl.getUniformLocation(prog, 'iFrame');
  const uChan0Loc = gl.getUniformLocation(prog, 'iChannel0');
  const uChan1Loc = gl.getUniformLocation(prog, 'iChannel1');
  const uDebugLoc = gl.getUniformLocation(prog, 'uDebugMode');

  let currentTime = 1.20;
  let currentFrame = 0;
  let debugMode = 0;
  const mouseState = [0, 0, 0, 0];

  /* Exact camera projection helper matching mainImage's ray camera */
  function projectWorldToPixel(wx, wy, wz) {
    const ro = [0.0, 2.35, 6.20];
    const ta = [0.0, 1.15, 0.0];
    let fx = ta[0] - ro[0];
    let fy = ta[1] - ro[1];
    let fz = ta[2] - ro[2];
    const fLen = Math.hypot(fx, fy, fz);
    fx /= fLen; fy /= fLen; fz /= fLen;

    /* rt = normalize(cross(fw, (0,1,0))) = (-fz, 0, fx) normalized */
    let rx = -fz, ry = 0.0, rz = fx;
    const rLen = Math.hypot(rx, ry, rz);
    rx /= rLen; ry /= rLen; rz /= rLen;

    /* up = cross(rt, fw) */
    const ux = ry * fz - rz * fy;
    const uy = rz * fx - rx * fz;
    const uz = rx * fy - ry * fx;

    const dx = wx - ro[0];
    const dy = wy - ro[1];
    const dz = wz - ro[2];

    const zCam = dx * fx + dy * fy + dz * fz;
    const xCam = dx * rx + dy * ry + dz * rz;
    const yCam = dx * ux + dy * uy + dz * uz;

    const uvX = (xCam / zCam) * 1.75;
    const uvY = (yCam / zCam) * 1.75;

    const px = Math.max(0, Math.min(WIDTH - 1, Math.floor(uvX * HEIGHT + 0.5 * WIDTH)));
    const py = Math.max(0, Math.min(HEIGHT - 1, Math.floor(uvY * HEIGHT + 0.5 * HEIGHT)));
    return { x: px, y: py };
  }

  function readPixel(x, y) {
    const buf = new Uint8Array(4);
    gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, buf);
    return [buf[0], buf[1], buf[2], buf[3]];
  }

  function luma(px) {
    return 0.2126 * px[0] + 0.7152 * px[1] + 0.0722 * px[2];
  }

  function drawScene() {
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, WIDTH, HEIGHT);
    gl.useProgram(prog);
    gl.bindVertexArray(vao);

    gl.uniform3f(uResLoc, WIDTH, HEIGHT, 1.0);
    gl.uniform1f(uTimeLoc, currentTime);
    gl.uniform4f(uMouseLoc, mouseState[0], mouseState[1], mouseState[2], mouseState[3]);
    gl.uniform1i(uFrameLoc, currentFrame);
    gl.uniform1i(uDebugLoc, debugMode);

    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, tex2d);
    gl.uniform1i(uChan0Loc, 0);

    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_3D, tex3d);
    gl.uniform1i(uChan1Loc, 1);

    gl.drawArrays(gl.TRIANGLES, 0, 6);
    currentFrame += 1;
  }

  function verifyGate() {
    drawScene();

    /* 1. Specular highlight on Hero Metallic-Glass Orb (-0.95, 1.15, 1.10), R=0.92 */
    const sunDir = [0.719686, 0.579747, 0.379834];
    const orbCenter = [-0.95, 1.15, 1.10];
    const ro = [0.0, 2.35, 6.20];
    let vx = ro[0] - orbCenter[0];
    let vy = ro[1] - orbCenter[1];
    let vz = ro[2] - orbCenter[2];
    const vLen = Math.hypot(vx, vy, vz);
    vx /= vLen; vy /= vLen; vz /= vLen;

    let hx = sunDir[0] + vx;
    let hy = sunDir[1] + vy;
    let hz = sunDir[2] + vz;
    const hLen = Math.hypot(hx, hy, hz);
    hx /= hLen; hy /= hLen; hz /= hLen;

    const orbSpecCoord = projectWorldToPixel(
      orbCenter[0] + 0.92 * hx,
      orbCenter[1] + 0.92 * hy,
      orbCenter[2] + 0.92 * hz
    );
    const orbCoreCoord = projectWorldToPixel(orbCenter[0], orbCenter[1], orbCenter[2] + 0.92);

    /* 2. Soft-shadow penumbra gradient across single bright marble tile [-4,-2) x [0,2) */
    const litFloorCoord = projectWorldToPixel(-2.25, 0.0, 1.82);
    const penumbraCoord = projectWorldToPixel(-2.38, 0.0, 1.48);
    const umbraCoord    = projectWorldToPixel(-2.38, 0.0, 0.35);

    /* 3. Foreground checkerboard bright vs dark tile + distant dFdx/dFdy anti-aliased floor */
    const fgBrightTileCoord = projectWorldToPixel(-0.90, 0.0, 2.90); /* floor(-0.45)+floor(1.45) = -1+1 = 0 (even=bright) */
    const fgDarkTileCoord   = projectWorldToPixel(0.90, 0.0, 2.90);  /* floor(0.45)+floor(1.45)  =  0+1 = 1 (odd=dark) */
    const farAaFloorCoord   = projectWorldToPixel(0.0, 0.0, -24.0);

    /* 4. Sky zenith vs lower horizon volumetric glow (sampled through open central temple gap) */
    const skyX = Math.floor(WIDTH * (360.0 / 760.0));
    const skyZenithPx  = readPixel(skyX, HEIGHT - Math.max(4, Math.round(14 * CURRENT_DPR)));
    const skyHorizonPx = readPixel(skyX, Math.floor(HEIGHT * 0.52));

    const orbSpecPx  = readPixel(orbSpecCoord.x, orbSpecCoord.y);
    const orbCorePx  = readPixel(orbCoreCoord.x, orbCoreCoord.y);
    const litFloorPx = readPixel(litFloorCoord.x, litFloorCoord.y);
    const penumbraPx = readPixel(penumbraCoord.x, penumbraCoord.y);
    const umbraPx    = readPixel(umbraCoord.x, umbraCoord.y);
    const fgBrightPx = readPixel(fgBrightTileCoord.x, fgBrightTileCoord.y);
    const fgDarkPx   = readPixel(fgDarkTileCoord.x, fgDarkTileCoord.y);
    const farAaPx    = readPixel(farAaFloorCoord.x, farAaFloorCoord.y);

    const orbSpecLuma    = luma(orbSpecPx);
    const orbCoreLuma    = luma(orbCorePx);
    const litFloorLuma   = luma(litFloorPx);
    const penumbraLuma   = luma(penumbraPx);
    const umbraLuma      = luma(umbraPx);
    const skyZenithLuma  = luma(skyZenithPx);
    const skyHorizonLuma = luma(skyHorizonPx);
    const fgBrightLuma   = luma(fgBrightPx);
    const fgDarkLuma     = luma(fgDarkPx);
    const farAaLuma      = luma(farAaPx);

    const glErr = gl.getError();
    const dataUrl = canvas.toDataURL('image/png');
    const dataUrlOk = typeof dataUrl === 'string' && dataUrl.indexOf('data:image/png;base64,') === 0 && dataUrl.length > 1024;

    const checks = [
      { name: 'webgl2_glsl300_program', pass: Boolean(prog) && gl.getParameter(gl.MAX_3D_TEXTURE_SIZE) >= 32 },
      { name: 'channel1_tex3d_bound', pass: Boolean(tex3d) && Boolean(tex2d) },
      { name: 'orb_specular_and_reflection', pass: orbSpecLuma > 135.0 && orbSpecLuma > orbCoreLuma + 15.0 },
      { name: 'soft_shadow_penumbra_gradient', pass: litFloorLuma > penumbraLuma + 8.0 && penumbraLuma > umbraLuma + 8.0 },
      { name: 'sky_horizon_volumetric_gradient', pass: skyHorizonLuma > skyZenithLuma + 18.0 },
      { name: 'dfdx_dfdy_checkerboard_contrast_and_aa', pass: fgBrightLuma > fgDarkLuma + 35.0 && farAaLuma > fgDarkLuma + 6.0 && farAaLuma < fgBrightLuma - 4.0 },
      { name: 'gl_no_error', pass: glErr === 0 },
      { name: 'canvas_to_data_url', pass: dataUrlOk }
    ];

    const passedCount = checks.filter(function (c) { return c.pass; }).length;
    const allOk = passedCount === checks.length && glErr === 0 && dataUrlOk;

    const gate = {
      gate: 'WEBGL_SUBGROUP_GATE',
      project: PROJECT_NAME,
      ok: allOk,
      glError: glErr,
      subtestsPassed: passedCount,
      subtestsTotal: checks.length,
      metrics: {
        resolution: [WIDTH, HEIGHT],
        orbSpecLuma: +orbSpecLuma.toFixed(2),
        orbCoreLuma: +orbCoreLuma.toFixed(2),
        litFloorLuma: +litFloorLuma.toFixed(2),
        penumbraLuma: +penumbraLuma.toFixed(2),
        umbraLuma: +umbraLuma.toFixed(2),
        skyZenithLuma: +skyZenithLuma.toFixed(2),
        skyHorizonLuma: +skyHorizonLuma.toFixed(2),
        fgBrightLuma: +fgBrightLuma.toFixed(2),
        fgDarkLuma: +fgDarkLuma.toFixed(2),
        farAaLuma: +farAaLuma.toFixed(2),
        subtests: checks
      },
      dataUrlOk: dataUrlOk
    };

    window.__WEBGL_GATE__ = gate;
    gateBadge.textContent = allOk ? ('PASS ' + passedCount + '/' + checks.length) : ('FAIL ' + passedCount + '/' + checks.length);
    gateBadge.className = allOk ? 'badge pass' : 'badge fail';
    hudLine1.textContent =
      'iChannel0=256x256 RGBA8 | iChannel1=32^3 TEXTURE_3D | OrbSpec=' + orbSpecLuma.toFixed(1) +
      ' | SoftShadow=(' + litFloorLuma.toFixed(1) + ' > ' + penumbraLuma.toFixed(1) + ' > ' + umbraLuma.toFixed(1) + ')';
    hudLine2.textContent =
      'dFdx/dFdy Tiles=(' + fgBrightLuma.toFixed(1) + ' vs ' + fgDarkLuma.toFixed(1) + ', horizonAA=' + farAaLuma.toFixed(1) + ')' +
      ' | Sky=(' + skyZenithLuma.toFixed(1) + ' -> ' + skyHorizonLuma.toFixed(1) + ') | glError=' + glErr;

    console.log(JSON.stringify(gate));
  }

  function setMode(mode, activeId) {
    debugMode = mode;
    ['btn-full', 'btn-ao', 'btn-norm'].forEach(function (id) {
      document.getElementById(id).className = (id === activeId) ? 'active' : '';
    });
    drawScene();
  }

  document.getElementById('btn-full').addEventListener('click', function () { setMode(0, 'btn-full'); });
  document.getElementById('btn-ao').addEventListener('click', function () { setMode(1, 'btn-ao'); });
  document.getElementById('btn-norm').addEventListener('click', function () { setMode(2, 'btn-norm'); });

  let paused = false;
  const btnToggle = document.getElementById('btn-toggle');
  if (btnToggle) {
    btnToggle.addEventListener('click', function () {
      paused = !paused;
      btnToggle.textContent = paused ? 'Resume' : 'Pause';
    });
  }

  let dragging = false;
  function updateMouseFromEvent(ev) {
    const rect = canvas.getBoundingClientRect();
    const rw = Math.max(1, rect.width);
    const rh = Math.max(1, rect.height);
    mouseState[0] = ((ev.clientX - rect.left) / rw) * WIDTH;
    mouseState[1] = (1.0 - (ev.clientY - rect.top) / rh) * HEIGHT;
    mouseState[2] = 1.0;
  }
  canvas.addEventListener('mousedown', function (ev) {
    dragging = true;
    updateMouseFromEvent(ev);
  });
  window.addEventListener('mouseup', function () { dragging = false; });
  window.addEventListener('mousemove', function (ev) {
    if (!dragging) return;
    updateMouseFromEvent(ev);
  });
  window.addEventListener('resize', function () {
    syncCanvasBacking(false);
  });

  verifyGate();

  let prevTs = performance.now();
  function animate(now) {
    const dt = Math.min(0.05, Math.max(0, (now - prevTs) * 0.001));
    prevTs = now;
    if (!paused) {
      currentTime += dt;
    }
    syncCanvasBacking(false);
    drawScene();
    hudLine1.textContent =
      'Adaptive 4x RGSS AA · Scale=' + CURRENT_DPR.toFixed(2) + ' (' + WIDTH + 'x' + HEIGHT + ')' +
      ' · t=' + currentTime.toFixed(2) + 's · iChannel0=256^2 · iChannel1=32^3 TEXTURE_3D';
    requestAnimationFrame(animate);
  }
  requestAnimationFrame(animate);
})();
