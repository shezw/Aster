/*
    Aster
    tests/webgl/05-deferred-mrt-ssao-bloom/app.js    2026-12-31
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

  const PROJECT_NAME = '05-deferred-mrt-ssao-bloom';
  const WIDTH = 760;
  const HEIGHT = 480;
  const HALF_W = WIDTH >> 1;
  const HALF_H = HEIGHT >> 1;

  const canvas = document.getElementById('gl-canvas');
  const gateBadge = document.getElementById('gate-badge');
  const hudLine1 = document.getElementById('hud-line1');
  const hudLine2 = document.getElementById('hud-line2');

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
      subtestsTotal: 9,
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

  const extColorFloat = gl.getExtension('EXT_color_buffer_float');
  const extFloatLinear = gl.getExtension('OES_texture_float_linear');
  if (!extColorFloat) {
    failEarly('EXT_color_buffer_float unavailable');
    return;
  }

  /* =========================================================================
   * Column-major 4x4 Matrix Utilities
   * ========================================================================= */
  function mat4Perspective(fovRad, aspect, near, far) {
    const f = 1.0 / Math.tan(fovRad * 0.5);
    const nf = 1.0 / (near - far);
    const out = new Float32Array(16);
    out[0] = f / aspect;
    out[5] = f;
    out[10] = (far + near) * nf;
    out[11] = -1.0;
    out[14] = (2.0 * far * near) * nf;
    return out;
  }

  function mat4LookAt(eye, target, up) {
    let zx = eye[0] - target[0];
    let zy = eye[1] - target[1];
    let zz = eye[2] - target[2];
    let zLen = Math.hypot(zx, zy, zz);
    zx /= zLen; zy /= zLen; zz /= zLen;

    let xx = up[1] * zz - up[2] * zy;
    let xy = up[2] * zx - up[0] * zz;
    let xz = up[0] * zy - up[1] * zx;
    let xLen = Math.hypot(xx, xy, xz);
    xx /= xLen; xy /= xLen; xz /= xLen;

    const yx = zy * xz - zz * xy;
    const yy = zz * xx - zx * xz;
    const yz = zx * xy - zy * xx;

    const out = new Float32Array(16);
    out[0] = xx; out[4] = xy; out[8]  = xz; out[12] = -(xx * eye[0] + xy * eye[1] + xz * eye[2]);
    out[1] = yx; out[5] = yy; out[9]  = yz; out[13] = -(yx * eye[0] + yy * eye[1] + yz * eye[2]);
    out[2] = zx; out[6] = zy; out[10] = zz; out[14] = -(zx * eye[0] + zy * eye[1] + zz * eye[2]);
    out[3] = 0;  out[7] = 0;  out[11] = 0;  out[15] = 1.0;
    return out;
  }

  function mat4Multiply(a, b) {
    const out = new Float32Array(16);
    for (let col = 0; col < 4; ++col) {
      const b0 = b[col * 4], b1 = b[col * 4 + 1], b2 = b[col * 4 + 2], b3 = b[col * 4 + 3];
      out[col * 4]     = a[0] * b0 + a[4] * b1 + a[8]  * b2 + a[12] * b3;
      out[col * 4 + 1] = a[1] * b0 + a[5] * b1 + a[9]  * b2 + a[13] * b3;
      out[col * 4 + 2] = a[2] * b0 + a[6] * b1 + a[10] * b2 + a[14] * b3;
      out[col * 4 + 3] = a[3] * b0 + a[7] * b1 + a[11] * b2 + a[15] * b3;
    }
    return out;
  }

  function transformVec3(m, x, y, z, w) {
    return [
      m[0] * x + m[4] * y + m[8]  * z + m[12] * w,
      m[1] * x + m[5] * y + m[9]  * z + m[13] * w,
      m[2] * x + m[6] * y + m[10] * z + m[14] * w,
      m[3] * x + m[7] * y + m[11] * z + m[15] * w
    ];
  }

  function projectToGlPixel(viewProj, wx, wy, wz) {
    const clip = transformVec3(viewProj, wx, wy, wz, 1.0);
    const ndcX = clip[0] / clip[3];
    const ndcY = clip[1] / clip[3];
    return {
      x: Math.max(0, Math.min(WIDTH - 1, Math.floor((ndcX * 0.5 + 0.5) * WIDTH))),
      y: Math.max(0, Math.min(HEIGHT - 1, Math.floor((ndcY * 0.5 + 0.5) * HEIGHT)))
    };
  }

  /* =========================================================================
   * Procedural Architectural Courtyard Mesh Builder
   * Vertex stride: 15 floats
   *   loc 0: vec3 aPos
   *   loc 1: vec3 aNormal
   *   loc 2: vec3 aAlbedo
   *   loc 3: vec3 aMatParams (roughness, metallic, matId)
   *   loc 4: vec3 aEmissive  (HDR RGB >= 0.0)
   * ========================================================================= */
  const verts = [];
  const indices = [];
  let vertCount = 0;

  function pushVert(px, py, pz, nx, ny, nz, r, g, b, rough, metal, matId, er, eg, eb) {
    verts.push(px, py, pz, nx, ny, nz, r, g, b, rough, metal, matId, er, eg, eb);
    return vertCount++;
  }

  function addBox(cx, cy, cz, hx, hy, hz, col, rough, metal, matId, emi) {
    const e = emi || [0, 0, 0];
    const faces = [
      { n: [0, 0, 1],  v: [[-hx, -hy, hz], [hx, -hy, hz], [hx, hy, hz], [-hx, hy, hz]] },
      { n: [0, 0, -1], v: [[hx, -hy, -hz], [-hx, -hy, -hz], [-hx, hy, -hz], [hx, hy, -hz]] },
      { n: [0, 1, 0],  v: [[-hx, hy, hz], [hx, hy, hz], [hx, hy, -hz], [-hx, hy, -hz]] },
      { n: [0, -1, 0], v: [[-hx, -hy, -hz], [hx, -hy, -hz], [hx, -hy, hz], [-hx, -hy, hz]] },
      { n: [1, 0, 0],  v: [[hx, -hy, hz], [hx, -hy, -hz], [hx, hy, -hz], [hx, hy, hz]] },
      { n: [-1, 0, 0], v: [[-hx, -hy, -hz], [-hx, -hy, hz], [-hx, hy, hz], [-hx, hy, -hz]] }
    ];
    for (let f = 0; f < 6; ++f) {
      const n = faces[f].n;
      const fv = faces[f].v;
      const base = vertCount;
      for (let k = 0; k < 4; ++k) {
        pushVert(
          cx + fv[k][0], cy + fv[k][1], cz + fv[k][2],
          n[0], n[1], n[2],
          col[0], col[1], col[2],
          rough, metal, matId,
          e[0], e[1], e[2]
        );
      }
      indices.push(base, base + 1, base + 2, base, base + 2, base + 3);
    }
  }

  function addCylinder(cx, cy, cz, rBot, rTop, height, segs, col, rough, metal, matId) {
    const h2 = height * 0.5;
    for (let i = 0; i < segs; ++i) {
      const a0 = (i / segs) * Math.PI * 2.0;
      const a1 = ((i + 1) / segs) * Math.PI * 2.0;
      const c0 = Math.cos(a0), s0 = Math.sin(a0);
      const c1 = Math.cos(a1), s1 = Math.sin(a1);
      const slope = (rBot - rTop) / height;
      const nl = Math.hypot(1.0, slope);
      const ny = slope / nl;
      const nr = 1.0 / nl;

      const b = vertCount;
      pushVert(cx + c0 * rBot, cy - h2, cz + s0 * rBot, c0 * nr, ny, s0 * nr, col[0], col[1], col[2], rough, metal, matId, 0, 0, 0);
      pushVert(cx + c1 * rBot, cy - h2, cz + s1 * rBot, c1 * nr, ny, s1 * nr, col[0], col[1], col[2], rough, metal, matId, 0, 0, 0);
      pushVert(cx + c1 * rTop, cy + h2, cz + s1 * rTop, c1 * nr, ny, s1 * nr, col[0], col[1], col[2], rough, metal, matId, 0, 0, 0);
      pushVert(cx + c0 * rTop, cy + h2, cz + s0 * rTop, c0 * nr, ny, s0 * nr, col[0], col[1], col[2], rough, metal, matId, 0, 0, 0);
      indices.push(b, b + 1, b + 2, b, b + 2, b + 3);
    }
    const topCenter = pushVert(cx, cy + h2, cz, 0, 1, 0, col[0], col[1], col[2], rough, metal, matId, 0, 0, 0);
    for (let i = 0; i < segs; ++i) {
      const a0 = (i / segs) * Math.PI * 2.0;
      const a1 = ((i + 1) / segs) * Math.PI * 2.0;
      const v0 = pushVert(cx + Math.cos(a0) * rTop, cy + h2, cz + Math.sin(a0) * rTop, 0, 1, 0, col[0], col[1], col[2], rough, metal, matId, 0, 0, 0);
      const v1 = pushVert(cx + Math.cos(a1) * rTop, cy + h2, cz + Math.sin(a1) * rTop, 0, 1, 0, col[0], col[1], col[2], rough, metal, matId, 0, 0, 0);
      indices.push(topCenter, v1, v0);
    }
  }

  function addSphere(cx, cy, cz, radius, latSegs, lonSegs, col, rough, metal, matId, emi) {
    const e = emi || [0, 0, 0];
    const startVert = vertCount;
    for (let lat = 0; lat <= latSegs; ++lat) {
      const theta = (lat / latSegs) * Math.PI;
      const sinT = Math.sin(theta);
      const cosT = Math.cos(theta);
      for (let lon = 0; lon <= lonSegs; ++lon) {
        const phi = (lon / lonSegs) * Math.PI * 2.0;
        const nx = sinT * Math.cos(phi);
        const ny = cosT;
        const nz = sinT * Math.sin(phi);
        pushVert(
          cx + radius * nx, cy + radius * ny, cz + radius * nz,
          nx, ny, nz,
          col[0], col[1], col[2],
          rough, metal, matId,
          e[0], e[1], e[2]
        );
      }
    }
    const stride = lonSegs + 1;
    for (let lat = 0; lat < latSegs; ++lat) {
      for (let lon = 0; lon < lonSegs; ++lon) {
        const i0 = startVert + lat * stride + lon;
        const i1 = i0 + stride;
        indices.push(i0, i1, i0 + 1, i0 + 1, i1, i1 + 1);
      }
    }
  }

  function addTorusRing(cx, cy, cz, majorR, minorR, uSegs, vSegs, tiltX, tiltZ, col, rough, metal, matId) {
    const cxCos = Math.cos(tiltX), cxSin = Math.sin(tiltX);
    const czCos = Math.cos(tiltZ), czSin = Math.sin(tiltZ);
    function rot(x, y, z) {
      const y1 = y * cxCos - z * cxSin;
      const z1 = y * cxSin + z * cxCos;
      const x2 = x * czCos - y1 * czSin;
      const y2 = x * czSin + y1 * czCos;
      return [x2, y2, z1];
    }
    const startVert = vertCount;
    for (let i = 0; i <= uSegs; ++i) {
      const u = (i / uSegs) * Math.PI * 2.0;
      const cu = Math.cos(u), su = Math.sin(u);
      for (let j = 0; j <= vSegs; ++j) {
        const v = (j / vSegs) * Math.PI * 2.0;
        const cv = Math.cos(v), sv = Math.sin(v);
        const lx = (majorR + minorR * cv) * cu;
        const ly = minorR * sv;
        const lz = (majorR + minorR * cv) * su;
        const p = rot(lx, ly, lz);
        const n = rot(cv * cu, sv, cv * su);
        pushVert(
          cx + p[0], cy + p[1], cz + p[2],
          n[0], n[1], n[2],
          col[0], col[1], col[2],
          rough, metal, matId,
          0, 0, 0
        );
      }
    }
    const stride = vSegs + 1;
    for (let i = 0; i < uSegs; ++i) {
      for (let j = 0; j < vSegs; ++j) {
        const i0 = startVert + i * stride + j;
        const i1 = i0 + stride;
        indices.push(i0, i0 + 1, i1, i0 + 1, i1 + 1, i1);
      }
    }
  }

  /* 1. Courtyard stone floor & perimeter stepped curbs */
  const stoneFloorCol = [0.56, 0.59, 0.65];
  const stoneTrimCol  = [0.44, 0.48, 0.56];
  addBox(0.0, -0.15, 0.0, 6.8, 0.15, 6.8, stoneFloorCol, 0.62, 0.05, 1.0);

  /* 2. Front-left trihedral concave corner pocket facing (+x, +y, +z) for deterministic SSAO verification */
  addBox(-1.75, 0.36, 1.72, 0.46, 0.36, 0.28, stoneTrimCol, 0.58, 0.06, 2.0); /* Back riser z = 2.00 */
  addBox(-1.90, 0.36, 2.38, 0.30, 0.36, 0.38, stoneTrimCol, 0.58, 0.06, 2.0); /* Side wing  x = -1.60 */

  /* Symmetric front-right balustrade accent */
  addBox(1.85, 0.24, 1.95, 0.42, 0.24, 0.34, stoneTrimCol, 0.58, 0.06, 2.0);

  /* 3. Stepped central sanctuary plinth + Hero Metallic Sculpture */
  addBox(0.0, 0.14, -0.45, 1.55, 0.14, 1.55, [0.48, 0.52, 0.60], 0.50, 0.08, 2.0);
  addBox(0.0, 0.40, -0.45, 1.12, 0.12, 1.12, [0.58, 0.61, 0.68], 0.42, 0.12, 2.0);
  addBox(0.0, 0.66, -0.45, 0.72, 0.14, 0.72, [0.34, 0.38, 0.46], 0.32, 0.30, 2.0);

  addTorusRing(0.0, 1.65, -0.45, 0.66, 0.14, 36, 16, 0.48, 0.32, [0.95, 0.74, 0.32], 0.20, 0.88, 3.0);
  addTorusRing(0.0, 1.65, -0.45, 0.46, 0.10, 32, 14, -0.62, 0.85, [0.76, 0.86, 0.96], 0.16, 0.92, 3.0);
  addSphere(0.0, 1.65, -0.45, 0.23, 16, 24, [0.22, 0.76, 0.95], 0.15, 0.78, 3.0);

  /* 4. Architectural Colonnade (8 Pillars + Capitals + Vaulted Lintels + Dark Obsidian Bloom Backplate) */
  const pillarCoords = [
    [-3.4, -2.6], [-1.35, -3.15], [1.35, -3.15], [3.4, -2.6],
    [-3.8, -0.2], [3.8, -0.2], [-3.5, 2.1], [3.5, 2.1]
  ];
  for (let i = 0; i < pillarCoords.length; ++i) {
    const px = pillarCoords[i][0];
    const pz = pillarCoords[i][1];
    addBox(px, 0.16, pz, 0.40, 0.16, 0.40, stoneTrimCol, 0.56, 0.08, 2.0);
    addCylinder(px, 1.52, pz, 0.25, 0.21, 2.40, 16, [0.64, 0.67, 0.74], 0.44, 0.08, 2.0);
    addBox(px, 2.82, pz, 0.38, 0.12, 0.38, stoneTrimCol, 0.50, 0.08, 2.0);
  }
  /* Architrave lintels spanning back colonnade */
  addBox(0.0, 3.06, -3.15, 1.85, 0.14, 0.30, stoneTrimCol, 0.48, 0.10, 2.0);
  addBox(-2.38, 3.04, -2.88, 1.20, 0.12, 0.26, stoneTrimCol, 0.48, 0.10, 2.0);
  addBox(2.38, 3.04, -2.88, 1.20, 0.12, 0.26, stoneTrimCol, 0.48, 0.10, 2.0);

  /* Dark obsidian sanctuary backdrop behind central arch so HDR bloom halo radiates cleanly */
  addBox(0.0, 1.95, -4.15, 2.35, 1.95, 0.16, [0.025, 0.03, 0.045], 0.85, 0.04, 4.0);

  /* 5. 16 Dynamic Point Lights + Matching HDR Emissive Neon Orbs (RGBA16F > 1.0) */
  const LIGHT_COUNT = 16;
  const lightSpecs = [];
  /* Light #0: Hero HDR cyan-blue beacon centered against dark obsidian backdrop at (0.0, 2.35, -2.75) */
  lightSpecs.push({
    pos: [0.0, 2.35, -2.75],
    radius: 3.8,
    color: [0.22, 0.78, 1.00],
    intensity: 2.8,
    emissive: [1.8, 6.2, 9.5],
    orbR: 0.16
  });

  const palette = [
    [1.00, 0.42, 0.18],
    [0.24, 0.82, 1.00],
    [0.76, 0.32, 1.00],
    [0.20, 0.95, 0.65],
    [1.00, 0.72, 0.20]
  ];
  for (let i = 1; i < LIGHT_COUNT; ++i) {
    const t = (i - 1) / (LIGHT_COUNT - 1);
    const ang = t * Math.PI * 2.0 + 0.35;
    const rad = (i % 2 === 0) ? 3.55 : 2.65;
    const lx = Math.cos(ang) * rad;
    const lz = -0.55 + Math.sin(ang) * (rad * 0.82);
    const ly = 0.85 + (i % 3) * 0.72;
    const c = palette[i % palette.length];
    lightSpecs.push({
      pos: [lx, ly, lz],
      radius: 3.2,
      color: c,
      intensity: 1.55,
      emissive: [c[0] * 5.2, c[1] * 5.2, c[2] * 5.2],
      orbR: 0.10
    });
  }

  for (let i = 0; i < LIGHT_COUNT; ++i) {
    const L = lightSpecs[i];
    addSphere(L.pos[0], L.pos[1], L.pos[2], L.orbR, 10, 14, L.color, 0.2, 0.0, 5.0, L.emissive);
  }

  /* Upload Courtyard VAO */
  const sceneVao = gl.createVertexArray();
  gl.bindVertexArray(sceneVao);

  const sceneVbo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, sceneVbo);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(verts), gl.STATIC_DRAW);

  const sceneIbo = gl.createBuffer();
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, sceneIbo);
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array(indices), gl.STATIC_DRAW);

  const STRIDE = 15 * 4;
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 3, gl.FLOAT, false, STRIDE, 0);
  gl.enableVertexAttribArray(1);
  gl.vertexAttribPointer(1, 3, gl.FLOAT, false, STRIDE, 12);
  gl.enableVertexAttribArray(2);
  gl.vertexAttribPointer(2, 3, gl.FLOAT, false, STRIDE, 24);
  gl.enableVertexAttribArray(3);
  gl.vertexAttribPointer(3, 3, gl.FLOAT, false, STRIDE, 36);
  gl.enableVertexAttribArray(4);
  gl.vertexAttribPointer(4, 3, gl.FLOAT, false, STRIDE, 48);

  /* Fullscreen Quad VAO */
  const quadVao = gl.createVertexArray();
  gl.bindVertexArray(quadVao);
  const quadVbo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, quadVbo);
  gl.bufferData(
    gl.ARRAY_BUFFER,
    new Float32Array([-1, -1, 1, -1, -1, 1, -1, 1, 1, -1, 1, 1]),
    gl.STATIC_DRAW
  );
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
  gl.bindVertexArray(null);

  /* =========================================================================
   * Framebuffers:
   *  1. G-Buffer MRT FBO: 4x RGBA16F + DEPTH_COMPONENT24 texture
   *  2. SSAO Raw FBO + SSAO Bilateral Blur FBO (RGBA8)
   *  3. HDR Deferred Lighting FBO (RGBA16F)
   *  4. Half-Res Separable Gaussian Bloom Ping-Pong FBOs A & B (RGBA16F)
   * ========================================================================= */
  function createTex2D(w, h, internalFmt, fmt, type, filter) {
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texImage2D(gl.TEXTURE_2D, 0, internalFmt, w, h, 0, fmt, type, null);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, filter);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, filter);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    return tex;
  }

  const gPosDepthTex = createTex2D(WIDTH, HEIGHT, gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT, gl.NEAREST);
  const gNormRoughTex = createTex2D(WIDTH, HEIGHT, gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT, gl.NEAREST);
  const gAlbMetalTex = createTex2D(WIDTH, HEIGHT, gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT, gl.NEAREST);
  const gEmissiveTex = createTex2D(WIDTH, HEIGHT, gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT, gl.NEAREST);
  const gDepthTex    = createTex2D(WIDTH, HEIGHT, gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, gl.NEAREST);

  const gbufferFbo = gl.createFramebuffer();
  gl.bindFramebuffer(gl.FRAMEBUFFER, gbufferFbo);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, gPosDepthTex, 0);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT1, gl.TEXTURE_2D, gNormRoughTex, 0);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT2, gl.TEXTURE_2D, gAlbMetalTex, 0);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT3, gl.TEXTURE_2D, gEmissiveTex, 0);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, gDepthTex, 0);
  gl.drawBuffers([
    gl.COLOR_ATTACHMENT0,
    gl.COLOR_ATTACHMENT1,
    gl.COLOR_ATTACHMENT2,
    gl.COLOR_ATTACHMENT3
  ]);
  const gbufferComplete = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;

  function createSingleColorFbo(w, h, internalFmt, fmt, type, filter) {
    const tex = createTex2D(w, h, internalFmt, fmt, type, filter);
    const fbo = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
    const ok = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
    return { fbo: fbo, tex: tex, ok: ok };
  }

  const ssaoRawFbo  = createSingleColorFbo(WIDTH, HEIGHT, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, gl.NEAREST);
  const ssaoBlurFbo = createSingleColorFbo(WIDTH, HEIGHT, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, gl.LINEAR);
  const hdrLightFbo = createSingleColorFbo(WIDTH, HEIGHT, gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT, gl.LINEAR);
  const bloomFilter = extFloatLinear ? gl.LINEAR : gl.LINEAR; /* RGBA16F is core linear-filterable in WebGL2 */
  const bloomFboA   = createSingleColorFbo(HALF_W, HALF_H, gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT, bloomFilter);
  const bloomFboB   = createSingleColorFbo(HALF_W, HALF_H, gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT, bloomFilter);
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);

  /* 4x4 Tangent-Space SSAO Rotation Noise Texture */
  const noiseTex = gl.createTexture();
  {
    const noiseBytes = new Uint8Array(16 * 4);
    for (let i = 0; i < 16; ++i) {
      const ang = (i / 16.0) * Math.PI * 2.0 + (i % 3) * 0.71;
      noiseBytes[i * 4]     = Math.round((Math.cos(ang) * 0.5 + 0.5) * 255);
      noiseBytes[i * 4 + 1] = Math.round((Math.sin(ang) * 0.5 + 0.5) * 255);
      noiseBytes[i * 4 + 2] = 128;
      noiseBytes[i * 4 + 3] = 255;
    }
    gl.bindTexture(gl.TEXTURE_2D, noiseTex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 4, 4, 0, gl.RGBA, gl.UNSIGNED_BYTE, noiseBytes);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.REPEAT);
  }

  /* =========================================================================
   * std140 UBOs:
   *   Binding 0: SsaoKernelBlock (mat4 uProj + vec4 uSamples[16] + vec4 uParams)
   *   Binding 1: LightBlock      (vec4 uLightPosRad[16] + vec4 uLightColInt[16] + vec4 uDirLight + vec4 uAmbient)
   * ========================================================================= */
  const ssaoUboData = new Float32Array(16 + 16 * 4 + 4); /* 84 floats = 336 bytes */
  for (let i = 0; i < 16; ++i) {
    /* Deterministic Halton/Golden-Ratio hemisphere samples in +Z tangent space */
    const u1 = ((i + 0.5) / 16.0);
    const phi = i * 2.39996323;
    const cosTheta = 1.0 - u1 * 0.86; /* keep above grazing plane to prevent flat-surface self-occlusion */
    const sinTheta = Math.sqrt(Math.max(0.0, 1.0 - cosTheta * cosTheta));
    let sx = Math.cos(phi) * sinTheta;
    let sy = Math.sin(phi) * sinTheta;
    let sz = cosTheta;
    const t = i / 16.0;
    const scale = 0.14 + 0.86 * (t * t);
    sx *= scale; sy *= scale; sz *= scale;
    const off = 16 + i * 4;
    ssaoUboData[off]     = sx;
    ssaoUboData[off + 1] = sy;
    ssaoUboData[off + 2] = sz;
    ssaoUboData[off + 3] = 0.0;
  }
  const ssaoUbo = gl.createBuffer();
  gl.bindBuffer(gl.UNIFORM_BUFFER, ssaoUbo);
  gl.bufferData(gl.UNIFORM_BUFFER, ssaoUboData.byteLength, gl.DYNAMIC_DRAW);

  const lightUboData = new Float32Array(16 * 4 + 16 * 4 + 8); /* 136 floats = 544 bytes */
  const lightUbo = gl.createBuffer();
  gl.bindBuffer(gl.UNIFORM_BUFFER, lightUbo);
  gl.bufferData(gl.UNIFORM_BUFFER, lightUboData.byteLength, gl.DYNAMIC_DRAW);
  gl.bindBuffer(gl.UNIFORM_BUFFER, null);

  /* =========================================================================
   * Shader Programs
   * ========================================================================= */
  function buildProgram(vsSrc, fsSrc) {
    const vs = gl.createShader(gl.VERTEX_SHADER);
    gl.shaderSource(vs, vsSrc);
    gl.compileShader(vs);
    if (!gl.getShaderParameter(vs, gl.COMPILE_STATUS)) {
      throw new Error('VS compile error: ' + gl.getShaderInfoLog(vs));
    }
    const fs = gl.createShader(gl.FRAGMENT_SHADER);
    gl.shaderSource(fs, fsSrc);
    gl.compileShader(fs);
    if (!gl.getShaderParameter(fs, gl.COMPILE_STATUS)) {
      throw new Error('FS compile error: ' + gl.getShaderInfoLog(fs));
    }
    const p = gl.createProgram();
    gl.attachShader(p, vs);
    gl.attachShader(p, fs);
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
      throw new Error('Program link error: ' + gl.getProgramInfoLog(p));
    }
    gl.deleteShader(vs);
    gl.deleteShader(fs);
    return p;
  }

  const QUAD_VS = [
    '#version 300 es',
    'precision highp float;',
    'layout(location = 0) in vec2 aPos;',
    'out vec2 vUv;',
    'void main() {',
    '  vUv = aPos * 0.5 + 0.5;',
    '  gl_Position = vec4(aPos, 0.0, 1.0);',
    '}'
  ].join('\n');

  const GBUFFER_VS = [
    '#version 300 es',
    'precision highp float;',
    'layout(location = 0) in vec3 aPos;',
    'layout(location = 1) in vec3 aNormal;',
    'layout(location = 2) in vec3 aAlbedo;',
    'layout(location = 3) in vec3 aMatParams;',
    'layout(location = 4) in vec3 aEmissive;',
    'uniform mat4 uView;',
    'uniform mat4 uProj;',
    'out vec3 vViewPos;',
    'out vec3 vViewNormal;',
    'out vec3 vWorldPos;',
    'out vec3 vAlbedo;',
    'out vec3 vMatParams;',
    'out vec3 vEmissive;',
    'void main() {',
    '  vec4 vp = uView * vec4(aPos, 1.0);',
    '  vViewPos = vp.xyz;',
    '  vViewNormal = mat3(uView) * aNormal;',
    '  vWorldPos = aPos;',
    '  vAlbedo = aAlbedo;',
    '  vMatParams = aMatParams;',
    '  vEmissive = aEmissive;',
    '  gl_Position = uProj * vp;',
    '}'
  ].join('\n');

  const GBUFFER_FS = [
    '#version 300 es',
    'precision highp float;',
    'in vec3 vViewPos;',
    'in vec3 vViewNormal;',
    'in vec3 vWorldPos;',
    'in vec3 vAlbedo;',
    'in vec3 vMatParams;',
    'in vec3 vEmissive;',
    'layout(location = 0) out vec4 gPositionDepth;',
    'layout(location = 1) out vec4 gNormalRough;',
    'layout(location = 2) out vec4 gAlbedoMetal;',
    'layout(location = 3) out vec4 gEmissiveMat;',
    'void main() {',
    '  vec3 alb = vAlbedo;',
    '  /* Subtle architectural courtyard border lines outside front SSAO test zone */',
    '  if (vMatParams.z < 1.5 && (abs(vWorldPos.x) > 2.4 || vWorldPos.z < 0.8)) {',
    '    vec2 grid = abs(fract(vWorldPos.xz * 0.5) - 0.5);',
    '    float seam = smoothstep(0.02, 0.045, min(grid.x, grid.y));',
    '    alb *= mix(0.84, 1.0, seam);',
    '  }',
    '  gPositionDepth = vec4(vViewPos, -vViewPos.z);',
    '  gNormalRough   = vec4(normalize(vViewNormal), vMatParams.x);',
    '  gAlbedoMetal   = vec4(alb, vMatParams.y);',
    '  gEmissiveMat   = vec4(vEmissive, vMatParams.z);',
    '}'
  ].join('\n');

  const SSAO_FS = [
    '#version 300 es',
    'precision highp float;',
    'in vec2 vUv;',
    'uniform sampler2D uPosDepthTex;',
    'uniform sampler2D uNormRoughTex;',
    'uniform sampler2D uNoiseTex;',
    'layout(std140) uniform SsaoKernelBlock {',
    '  mat4 uProj;',
    '  vec4 uSamples[16];',
    '  vec4 uParams;', /* x=radius, y=bias, z=noiseScaleX, w=noiseScaleY */
    '};',
    'out vec4 outColor;',
    'void main() {',
    '  vec4 posDepth = texture(uPosDepthTex, vUv);',
    '  if (posDepth.w <= 0.001) {',
    '    outColor = vec4(1.0);',
    '    return;',
    '  }',
    '  vec3 fragPos = posDepth.xyz;',
    '  vec3 normal  = normalize(texture(uNormRoughTex, vUv).xyz);',
    '  vec3 randVec = normalize(vec3(texture(uNoiseTex, vUv * uParams.zw).xy * 2.0 - 1.0, 0.0));',
    '  vec3 tangent = normalize(randVec - normal * dot(randVec, normal));',
    '  vec3 bitan   = cross(normal, tangent);',
    '  mat3 tbn     = mat3(tangent, bitan, normal);',
    '',
    '  float radius = uParams.x;',
    '  float bias   = uParams.y;',
    '  float occ    = 0.0;',
    '  for (int i = 0; i < 16; ++i) {',
    '    vec3 samplePos = fragPos + (tbn * uSamples[i].xyz) * radius;',
    '    vec4 offset = uProj * vec4(samplePos, 1.0);',
    '    vec2 sUv = (offset.xy / offset.w) * 0.5 + 0.5;',
    '    vec4 sData = texture(uPosDepthTex, clamp(sUv, vec2(0.001), vec2(0.999)));',
    '    if (sData.w > 0.001) {',
    '      float sampleZ = sData.z;',
    '      float rangeCheck = smoothstep(0.0, 1.0, radius / (abs(fragPos.z - sampleZ) + 0.0001));',
    '      occ += (sampleZ >= samplePos.z + bias ? 1.0 : 0.0) * rangeCheck;',
    '    }',
    '  }',
    '  float ao = clamp(1.0 - (occ / 16.0), 0.0, 1.0);',
    '  ao = pow(ao, 1.75);',
    '  outColor = vec4(ao, ao, ao, 1.0);',
    '}'
  ].join('\n');

  const BILATERAL_FS = [
    '#version 300 es',
    'precision highp float;',
    'in vec2 vUv;',
    'uniform sampler2D uSsaoTex;',
    'uniform sampler2D uPosDepthTex;',
    'uniform sampler2D uNormRoughTex;',
    'uniform vec2 uTexelSize;',
    'out vec4 outColor;',
    'void main() {',
    '  float centerDepth = texture(uPosDepthTex, vUv).w;',
    '  if (centerDepth <= 0.001) {',
    '    outColor = vec4(1.0);',
    '    return;',
    '  }',
    '  vec3 centerNorm = normalize(texture(uNormRoughTex, vUv).xyz);',
    '  float sum = 0.0;',
    '  float wSum = 0.0;',
    '  for (int y = -2; y <= 2; ++y) {',
    '    for (int x = -2; x <= 2; ++x) {',
    '      vec2 uv = vUv + vec2(float(x), float(y)) * uTexelSize;',
    '      float ao = texture(uSsaoTex, uv).r;',
    '      float d  = texture(uPosDepthTex, uv).w;',
    '      vec3  n  = normalize(texture(uNormRoughTex, uv).xyz);',
    '      float wSpatial = exp(-float(x * x + y * y) * 0.22);',
    '      float wDepth   = exp(-abs(centerDepth - d) * 3.5);',
    '      float wNorm    = pow(max(dot(centerNorm, n), 0.0), 8.0);',
    '      float w = wSpatial * wDepth * max(wNorm, 0.02);',
    '      sum += ao * w;',
    '      wSum += w;',
    '    }',
    '  }',
    '  float res = sum / max(wSum, 0.0001);',
    '  outColor = vec4(res, res, res, 1.0);',
    '}'
  ].join('\n');

  const DEFERRED_LIGHT_FS = [
    '#version 300 es',
    'precision highp float;',
    'in vec2 vUv;',
    'uniform sampler2D uPosDepthTex;',
    'uniform sampler2D uNormRoughTex;',
    'uniform sampler2D uAlbMetalTex;',
    'uniform sampler2D uEmissiveTex;',
    'uniform sampler2D uSsaoBlurTex;',
    'layout(std140) uniform LightBlock {',
    '  vec4 uLightPosRad[16];',
    '  vec4 uLightColInt[16];',
    '  vec4 uDirLight;',  /* xyz = view-space light dir, w = intensity */
    '  vec4 uAmbient;',   /* rgb = sky ambient color, w = strength */
    '};',
    'out vec4 outHdrColor;',
    '',
    'vec3 evalPbrLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float rough, float metal, float ao) {',
    '  float NdotL = max(dot(N, L), 0.0);',
    '  if (NdotL <= 0.0) return vec3(0.0);',
    '  vec3 H = normalize(V + L);',
    '  float NdotV = max(dot(N, V), 0.001);',
    '  float NdotH = max(dot(N, H), 0.0);',
    '  float HdotV = max(dot(H, V), 0.0);',
    '',
    '  vec3 F0 = mix(vec3(0.04), albedo, metal);',
    '  vec3 F  = F0 + (1.0 - F0) * pow(1.0 - HdotV, 5.0);',
    '  float a = max(rough * rough, 0.025);',
    '  float a2 = a * a;',
    '  float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;',
    '  float D = a2 / (3.14159265 * denom * denom);',
    '  float k = ((rough + 1.0) * (rough + 1.0)) * 0.125;',
    '  float G = (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));',
    '  vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);',
    '  vec3 kD = (vec3(1.0) - F) * (1.0 - metal) * mix(1.0, ao, 0.52);',
    '  return (kD * albedo / 3.14159265 + spec * mix(1.0, ao, 0.25)) * radiance * NdotL;',
    '}',
    '',
    'void main() {',
    '  vec4 posDepth = texture(uPosDepthTex, vUv);',
    '  if (posDepth.w <= 0.001) {',
    '    vec3 skyTop = vec3(0.025, 0.045, 0.105);',
    '    vec3 skyHor = vec3(0.08, 0.14, 0.25);',
    '    outHdrColor = vec4(mix(skyHor, skyTop, clamp(vUv.y, 0.0, 1.0)), 1.0);',
    '    return;',
    '  }',
    '  vec3 P = posDepth.xyz;',
    '  vec4 nr = texture(uNormRoughTex, vUv);',
    '  vec3 N = normalize(nr.xyz);',
    '  float rough = clamp(nr.w, 0.05, 1.0);',
    '  vec4 am = texture(uAlbMetalTex, vUv);',
    '  vec3 albedo = am.rgb;',
    '  float metal = clamp(am.a, 0.0, 1.0);',
    '  vec3 emissive = texture(uEmissiveTex, vUv).rgb;',
    '  float ao = texture(uSsaoBlurTex, vUv).r;',
    '',
    '  vec3 V = normalize(-P);',
    '  /* Ambient term strongly weighted so SSAO crevices show clear physically-plausible occlusion */',
    '  vec3 color = albedo * uAmbient.rgb * uAmbient.w * ao;',
    '',
    '  /* Directional Key Light */',
    '  color += evalPbrLight(N, V, normalize(uDirLight.xyz), vec3(1.0, 0.95, 0.88) * uDirLight.w, albedo, rough, metal, ao);',
    '',
    '  /* 16 Dynamic Point Lights from std140 UBO */',
    '  for (int i = 0; i < 16; ++i) {',
    '    vec3 lVec = uLightPosRad[i].xyz - P;',
    '    float dist = length(lVec);',
    '    float rad  = uLightPosRad[i].w;',
    '    if (dist < rad) {',
    '      float att = clamp(1.0 - (dist / rad), 0.0, 1.0);',
    '      att = (att * att) / (1.0 + 0.45 * dist * dist);',
    '      vec3 radiance = uLightColInt[i].rgb * (uLightColInt[i].w * att);',
    '      color += evalPbrLight(N, V, lVec / max(dist, 0.0001), radiance, albedo, rough, metal, ao);',
    '    }',
    '  }',
    '',
    '  color += emissive;',
    '  outHdrColor = vec4(color, 1.0);',
    '}'
  ].join('\n');

  const BRIGHT_PASS_FS = [
    '#version 300 es',
    'precision highp float;',
    'in vec2 vUv;',
    'uniform sampler2D uHdrTex;',
    'out vec4 outBloom;',
    'void main() {',
    '  vec3 c = texture(uHdrTex, vUv).rgb;',
    '  float br = max(c.r, max(c.g, c.b));',
    '  float knee = smoothstep(1.05, 2.20, br);',
    '  outBloom = vec4(c * knee, 1.0);',
    '}'
  ].join('\n');

  const GAUSS_BLUR_FS = [
    '#version 300 es',
    'precision highp float;',
    'in vec2 vUv;',
    'uniform sampler2D uSrcTex;',
    'uniform vec2 uStep;',
    'out vec4 outBlur;',
    'void main() {',
    '  const float w0 = 0.227027;',
    '  const float w1 = 0.1945946;',
    '  const float w2 = 0.1216216;',
    '  const float w3 = 0.054054;',
    '  const float w4 = 0.016216;',
    '  vec3 res = texture(uSrcTex, vUv).rgb * w0;',
    '  res += texture(uSrcTex, vUv + uStep * 1.0).rgb * w1;',
    '  res += texture(uSrcTex, vUv - uStep * 1.0).rgb * w1;',
    '  res += texture(uSrcTex, vUv + uStep * 2.0).rgb * w2;',
    '  res += texture(uSrcTex, vUv - uStep * 2.0).rgb * w2;',
    '  res += texture(uSrcTex, vUv + uStep * 3.0).rgb * w3;',
    '  res += texture(uSrcTex, vUv - uStep * 3.0).rgb * w3;',
    '  res += texture(uSrcTex, vUv + uStep * 4.0).rgb * w4;',
    '  res += texture(uSrcTex, vUv - uStep * 4.0).rgb * w4;',
    '  outBlur = vec4(res, 1.0);',
    '}'
  ].join('\n');

  const COMPOSITE_FS = [
    '#version 300 es',
    'precision highp float;',
    'in vec2 vUv;',
    'uniform sampler2D uHdrTex;',
    'uniform sampler2D uBloomTex;',
    'uniform sampler2D uSsaoTex;',
    'uniform sampler2D uNormTex;',
    'uniform sampler2D uPosDepthTex;',
    'uniform int uViewMode;', /* 0=ACES+Bloom, 1=SSAO, 2=G-Normal, 3=G-Depth */
    'out vec4 outColor;',
    'vec3 aces(vec3 x) {',
    '  return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);',
    '}',
    'void main() {',
    '  if (uViewMode == 1) {',
    '    float ao = texture(uSsaoTex, vUv).r;',
    '    outColor = vec4(vec3(ao), 1.0);',
    '    return;',
    '  }',
    '  if (uViewMode == 2) {',
    '    vec3 n = texture(uNormTex, vUv).xyz * 0.5 + 0.5;',
    '    outColor = vec4(n, 1.0);',
    '    return;',
    '  }',
    '  if (uViewMode == 3) {',
    '    float d = texture(uPosDepthTex, vUv).w;',
    '    float vis = d > 0.0 ? clamp(1.0 - d / 16.0, 0.0, 1.0) : 0.0;',
    '    outColor = vec4(vec3(vis), 1.0);',
    '    return;',
    '  }',
    '  vec3 hdr = texture(uHdrTex, vUv).rgb;',
    '  vec3 bloom = texture(uBloomTex, vUv).rgb;',
    '  vec3 mapped = aces((hdr + bloom * 0.85) * 1.08);',
    '  outColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);',
    '}'
  ].join('\n');

  let gbufProg, ssaoProg, blurSsaoProg, lightProg, brightProg, gaussProg, compProg;
  try {
    gbufProg     = buildProgram(GBUFFER_VS, GBUFFER_FS);
    ssaoProg     = buildProgram(QUAD_VS, SSAO_FS);
    blurSsaoProg = buildProgram(QUAD_VS, BILATERAL_FS);
    lightProg    = buildProgram(QUAD_VS, DEFERRED_LIGHT_FS);
    brightProg   = buildProgram(QUAD_VS, BRIGHT_PASS_FS);
    gaussProg    = buildProgram(QUAD_VS, GAUSS_BLUR_FS);
    compProg     = buildProgram(QUAD_VS, COMPOSITE_FS);
  } catch (err) {
    failEarly(err.message);
    return;
  }

  /* Bind std140 UBO blocks */
  const ssaoBlkIdx = gl.getUniformBlockIndex(ssaoProg, 'SsaoKernelBlock');
  if (ssaoBlkIdx !== gl.INVALID_INDEX) {
    gl.uniformBlockBinding(ssaoProg, ssaoBlkIdx, 0);
  }
  const lightBlkIdx = gl.getUniformBlockIndex(lightProg, 'LightBlock');
  if (lightBlkIdx !== gl.INVALID_INDEX) {
    gl.uniformBlockBinding(lightProg, lightBlkIdx, 1);
  }

  let orbitAngle = 0.0;
  let viewMode = 0;

  function renderPipeline() {
    const camRadius = 7.55;
    const eye = [Math.sin(orbitAngle) * camRadius, 4.05, Math.cos(orbitAngle) * camRadius];
    const target = [0.0, 1.35, -0.45];
    const viewMat = mat4LookAt(eye, target, [0.0, 1.0, 0.0]);
    const projMat = mat4Perspective((44.0 * Math.PI) / 180.0, WIDTH / HEIGHT, 0.25, 36.0);
    const viewProj = mat4Multiply(projMat, viewMat);

    /* Update SsaoKernelBlock UBO */
    ssaoUboData.set(projMat, 0);
    const pOff = 16 + 16 * 4;
    ssaoUboData[pOff]     = 0.72;        /* SSAO hemisphere radius */
    ssaoUboData[pOff + 1] = 0.035;       /* depth bias */
    ssaoUboData[pOff + 2] = WIDTH / 4.0; /* noise repeat X */
    ssaoUboData[pOff + 3] = HEIGHT / 4.0;/* noise repeat Y */
    gl.bindBuffer(gl.UNIFORM_BUFFER, ssaoUbo);
    gl.bufferSubData(gl.UNIFORM_BUFFER, 0, ssaoUboData);
    gl.bindBufferBase(gl.UNIFORM_BUFFER, 0, ssaoUbo);

    /* Update LightBlock UBO in View Space */
    for (let i = 0; i < LIGHT_COUNT; ++i) {
      const L = lightSpecs[i];
      const vp = transformVec3(viewMat, L.pos[0], L.pos[1], L.pos[2], 1.0);
      lightUboData[i * 4]     = vp[0];
      lightUboData[i * 4 + 1] = vp[1];
      lightUboData[i * 4 + 2] = vp[2];
      lightUboData[i * 4 + 3] = L.radius;

      const cOff = 64 + i * 4;
      lightUboData[cOff]     = L.color[0];
      lightUboData[cOff + 1] = L.color[1];
      lightUboData[cOff + 2] = L.color[2];
      lightUboData[cOff + 3] = L.intensity;
    }
    const dirWorld = [0.45, 0.78, 0.43];
    const dirView = transformVec3(viewMat, dirWorld[0], dirWorld[1], dirWorld[2], 0.0);
    lightUboData[128] = dirView[0];
    lightUboData[129] = dirView[1];
    lightUboData[130] = dirView[2];
    lightUboData[131] = 0.70; /* Directional key intensity */
    lightUboData[132] = 0.68; /* Sky ambient R */
    lightUboData[133] = 0.76; /* Sky ambient G */
    lightUboData[134] = 0.92; /* Sky ambient B */
    lightUboData[135] = 0.86; /* Ambient strength (modulated by SSAO) */

    gl.bindBuffer(gl.UNIFORM_BUFFER, lightUbo);
    gl.bufferSubData(gl.UNIFORM_BUFFER, 0, lightUboData);
    gl.bindBufferBase(gl.UNIFORM_BUFFER, 1, lightUbo);

    /* PASS 1: Geometry G-Buffer (4x RGBA16F MRT + DEPTH_COMPONENT24) */
    gl.bindFramebuffer(gl.FRAMEBUFFER, gbufferFbo);
    gl.viewport(0, 0, WIDTH, HEIGHT);
    gl.enable(gl.DEPTH_TEST);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
    gl.clearColor(0.0, 0.0, 0.0, 0.0);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

    gl.useProgram(gbufProg);
    gl.uniformMatrix4fv(gl.getUniformLocation(gbufProg, 'uView'), false, viewMat);
    gl.uniformMatrix4fv(gl.getUniformLocation(gbufProg, 'uProj'), false, projMat);
    gl.bindVertexArray(sceneVao);
    gl.drawElements(gl.TRIANGLES, indices.length, gl.UNSIGNED_SHORT, 0);

    gl.disable(gl.DEPTH_TEST);
    gl.bindVertexArray(quadVao);

    /* PASS 2A: 16-Tap Hemisphere SSAO */
    gl.bindFramebuffer(gl.FRAMEBUFFER, ssaoRawFbo.fbo);
    gl.viewport(0, 0, WIDTH, HEIGHT);
    gl.useProgram(ssaoProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, gPosDepthTex);
    gl.uniform1i(gl.getUniformLocation(ssaoProg, 'uPosDepthTex'), 0);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, gNormRoughTex);
    gl.uniform1i(gl.getUniformLocation(ssaoProg, 'uNormRoughTex'), 1);
    gl.activeTexture(gl.TEXTURE2);
    gl.bindTexture(gl.TEXTURE_2D, noiseTex);
    gl.uniform1i(gl.getUniformLocation(ssaoProg, 'uNoiseTex'), 2);
    gl.drawArrays(gl.TRIANGLES, 0, 6);

    /* PASS 2B: Depth + Normal Edge-Preserving Bilateral Blur */
    gl.bindFramebuffer(gl.FRAMEBUFFER, ssaoBlurFbo.fbo);
    gl.useProgram(blurSsaoProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, ssaoRawFbo.tex);
    gl.uniform1i(gl.getUniformLocation(blurSsaoProg, 'uSsaoTex'), 0);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, gPosDepthTex);
    gl.uniform1i(gl.getUniformLocation(blurSsaoProg, 'uPosDepthTex'), 1);
    gl.activeTexture(gl.TEXTURE2);
    gl.bindTexture(gl.TEXTURE_2D, gNormRoughTex);
    gl.uniform1i(gl.getUniformLocation(blurSsaoProg, 'uNormRoughTex'), 2);
    gl.uniform2f(gl.getUniformLocation(blurSsaoProg, 'uTexelSize'), 1.0 / WIDTH, 1.0 / HEIGHT);
    gl.drawArrays(gl.TRIANGLES, 0, 6);

    /* PASS 3: Deferred 16-Point-Light + Directional + SSAO HDR Lighting */
    gl.bindFramebuffer(gl.FRAMEBUFFER, hdrLightFbo.fbo);
    gl.viewport(0, 0, WIDTH, HEIGHT);
    gl.useProgram(lightProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, gPosDepthTex);
    gl.uniform1i(gl.getUniformLocation(lightProg, 'uPosDepthTex'), 0);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, gNormRoughTex);
    gl.uniform1i(gl.getUniformLocation(lightProg, 'uNormRoughTex'), 1);
    gl.activeTexture(gl.TEXTURE2);
    gl.bindTexture(gl.TEXTURE_2D, gAlbMetalTex);
    gl.uniform1i(gl.getUniformLocation(lightProg, 'uAlbMetalTex'), 2);
    gl.activeTexture(gl.TEXTURE3);
    gl.bindTexture(gl.TEXTURE_2D, gEmissiveTex);
    gl.uniform1i(gl.getUniformLocation(lightProg, 'uEmissiveTex'), 3);
    gl.activeTexture(gl.TEXTURE4);
    gl.bindTexture(gl.TEXTURE_2D, ssaoBlurFbo.tex);
    gl.uniform1i(gl.getUniformLocation(lightProg, 'uSsaoBlurTex'), 4);
    gl.drawArrays(gl.TRIANGLES, 0, 6);

    /* PASS 4A: Half-Res HDR Bright-Pass Extraction */
    gl.bindFramebuffer(gl.FRAMEBUFFER, bloomFboA.fbo);
    gl.viewport(0, 0, HALF_W, HALF_H);
    gl.useProgram(brightProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, hdrLightFbo.tex);
    gl.uniform1i(gl.getUniformLocation(brightProg, 'uHdrTex'), 0);
    gl.drawArrays(gl.TRIANGLES, 0, 6);

    /* PASS 4B: 3-Iteration Separable 9-Tap Gaussian Bloom Blur */
    gl.useProgram(gaussProg);
    const uSrcLoc = gl.getUniformLocation(gaussProg, 'uSrcTex');
    const uStepLoc = gl.getUniformLocation(gaussProg, 'uStep');
    gl.uniform1i(uSrcLoc, 0);
    for (let it = 0; it < 3; ++it) {
      const spread = 1.0 + it * 0.65;
      gl.bindFramebuffer(gl.FRAMEBUFFER, bloomFboB.fbo);
      gl.activeTexture(gl.TEXTURE0);
      gl.bindTexture(gl.TEXTURE_2D, bloomFboA.tex);
      gl.uniform2f(uStepLoc, spread / HALF_W, 0.0);
      gl.drawArrays(gl.TRIANGLES, 0, 6);

      gl.bindFramebuffer(gl.FRAMEBUFFER, bloomFboA.fbo);
      gl.bindTexture(gl.TEXTURE_2D, bloomFboB.tex);
      gl.uniform2f(uStepLoc, 0.0, spread / HALF_H);
      gl.drawArrays(gl.TRIANGLES, 0, 6);
    }

    /* PASS 5: ACES Filmic Tone-Mapping + HDR Bloom Composite to Default Framebuffer */
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, WIDTH, HEIGHT);
    gl.useProgram(compProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, hdrLightFbo.tex);
    gl.uniform1i(gl.getUniformLocation(compProg, 'uHdrTex'), 0);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, bloomFboA.tex);
    gl.uniform1i(gl.getUniformLocation(compProg, 'uBloomTex'), 1);
    gl.activeTexture(gl.TEXTURE2);
    gl.bindTexture(gl.TEXTURE_2D, ssaoBlurFbo.tex);
    gl.uniform1i(gl.getUniformLocation(compProg, 'uSsaoTex'), 2);
    gl.activeTexture(gl.TEXTURE3);
    gl.bindTexture(gl.TEXTURE_2D, gNormRoughTex);
    gl.uniform1i(gl.getUniformLocation(compProg, 'uNormTex'), 3);
    gl.activeTexture(gl.TEXTURE4);
    gl.bindTexture(gl.TEXTURE_2D, gPosDepthTex);
    gl.uniform1i(gl.getUniformLocation(compProg, 'uPosDepthTex'), 4);
    gl.uniform1i(gl.getUniformLocation(compProg, 'uViewMode'), viewMode);
    gl.drawArrays(gl.TRIANGLES, 0, 6);

    return viewProj;
  }

  function readU8(fbo, x, y) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    const px = new Uint8Array(4);
    gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
    return [px[0], px[1], px[2], px[3]];
  }

  function readF32Attachment(fbo, attachment, x, y) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.readBuffer(attachment);
    const px = new Float32Array(4);
    gl.readPixels(x, y, 1, 1, gl.RGBA, gl.FLOAT, px);
    gl.readBuffer(gl.COLOR_ATTACHMENT0);
    return [px[0], px[1], px[2], px[3]];
  }

  function luma(px) {
    return 0.2126 * px[0] + 0.7152 * px[1] + 0.0722 * px[2];
  }

  function verifyGate() {
    const vp = renderPipeline();

    /* Landmark coordinates */
    /* 1. SSAO trihedral concave corner (-1.48, 0.0, 2.12) vs open flat floor (-0.15, 0.0, 2.85) */
    const cornerCoord = projectToGlPixel(vp, -1.48, 0.01, 2.12);
    const openFloorCoord = projectToGlPixel(vp, -0.15, 0.01, 2.85);

    /* 2. Hero HDR neon beacon (#0 at (0.0, 2.35, -2.75), r=0.16) against dark obsidian backdrop */
    const beaconCoreCoord = projectToGlPixel(vp, 0.0, 2.35, -2.75);
    /* Beacon geometric radius on screen is ~8.3 px; sample halo at +14 px and dark backdrop at +42 px */
    const haloNearX = Math.min(WIDTH - 1, beaconCoreCoord.x + 14);
    const haloFarX  = Math.min(WIDTH - 1, beaconCoreCoord.x + 42);
    const haloY     = beaconCoreCoord.y;

    /* G-Buffer RGBA16F float verification */
    const gPosFloor = readF32Attachment(gbufferFbo, gl.COLOR_ATTACHMENT0, openFloorCoord.x, openFloorCoord.y);
    const gNormFloor = readF32Attachment(gbufferFbo, gl.COLOR_ATTACHMENT1, openFloorCoord.x, openFloorCoord.y);
    const gEmissiveCore = readF32Attachment(gbufferFbo, gl.COLOR_ATTACHMENT3, beaconCoreCoord.x, beaconCoreCoord.y);

    const normLen = Math.hypot(gNormFloor[0], gNormFloor[1], gNormFloor[2]);
    const gPosValid = Number.isFinite(gPosFloor[2]) && gPosFloor[2] < -1.5 && gPosFloor[3] > 1.5;
    const gNormValid = Number.isFinite(normLen) && Math.abs(normLen - 1.0) < 0.05;
    const gHdrUnclamped = Number.isFinite(gEmissiveCore[2]) && gEmissiveCore[2] > 4.0;

    /* SSAO buffer & final composite corner occlusion verification */
    const ssaoCornerU8 = readU8(ssaoBlurFbo.fbo, cornerCoord.x, cornerCoord.y)[0];
    const ssaoOpenU8   = readU8(ssaoBlurFbo.fbo, openFloorCoord.x, openFloorCoord.y)[0];

    const compCornerPx = readU8(null, cornerCoord.x, cornerCoord.y);
    const compOpenPx   = readU8(null, openFloorCoord.x, openFloorCoord.y);
    const compCornerLuma = luma(compCornerPx);
    const compOpenLuma   = luma(compOpenPx);

    /* Emissive Bloom halo verification on default framebuffer */
    const corePx     = readU8(null, beaconCoreCoord.x, beaconCoreCoord.y);
    const haloNearPx = readU8(null, haloNearX, haloY);
    const haloFarPx  = readU8(null, haloFarX, haloY);
    const coreLuma     = luma(corePx);
    const haloNearLuma = luma(haloNearPx);
    const haloFarLuma  = luma(haloFarPx);

    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    const glErr = gl.getError();
    const dataUrl = canvas.toDataURL('image/png');
    const dataUrlOk = typeof dataUrl === 'string' && dataUrl.indexOf('data:image/png;base64,') === 0 && dataUrl.length > 1024;

    const allFbosOk = Boolean(
      gbufferComplete && ssaoRawFbo.ok && ssaoBlurFbo.ok &&
      hdrLightFbo.ok && bloomFboA.ok && bloomFboB.ok
    );

    const checks = [
      { name: 'ext_color_buffer_float_4mrt_fbo', pass: Boolean(extColorFloat) && allFbosOk },
      { name: 'gbuffer_float_position_depth', pass: gPosValid },
      { name: 'gbuffer_float_unit_normal', pass: gNormValid },
      { name: 'gbuffer_rgba16f_hdr_unclamped', pass: gHdrUnclamped },
      { name: 'ssao_buffer_corner_occlusion', pass: ssaoOpenU8 > 210 && ssaoCornerU8 < ssaoOpenU8 * 0.76 },
      { name: 'composite_ssao_corner_darker', pass: compOpenLuma > 50.0 && compCornerLuma < compOpenLuma * 0.85 },
      { name: 'hdr_bloom_halo_radiation', pass: coreLuma > 185.0 && haloNearLuma > haloFarLuma + 8.0 && coreLuma > haloNearLuma + 20.0 },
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
        mrtColorAttachments: 4,
        pointLights: LIGHT_COUNT,
        triangles: indices.length / 3,
        gPosLinearDepth: +gPosFloor[3].toFixed(3),
        gNormalLength: +normLen.toFixed(4),
        gHdrEmissiveB: +gEmissiveCore[2].toFixed(2),
        ssaoCornerU8: ssaoCornerU8,
        ssaoOpenU8: ssaoOpenU8,
        compCornerLuma: +compCornerLuma.toFixed(2),
        compOpenLuma: +compOpenLuma.toFixed(2),
        bloomCoreLuma: +coreLuma.toFixed(2),
        bloomHaloNearLuma: +haloNearLuma.toFixed(2),
        bloomHaloFarLuma: +haloFarLuma.toFixed(2),
        subtests: checks
      },
      dataUrlOk: dataUrlOk
    };

    window.__WEBGL_GATE__ = gate;
    gateBadge.textContent = allOk ? ('PASS ' + passedCount + '/' + checks.length) : ('FAIL ' + passedCount + '/' + checks.length);
    gateBadge.className = allOk ? 'badge pass' : 'badge fail';
    hudLine1.textContent =
      '4x RGBA16F MRT + DEPTH24 | 16 UBO Lights | Tris=' + (indices.length / 3) +
      ' | SSAO=(' + ssaoCornerU8 + ' vs ' + ssaoOpenU8 + ') | Comp=(' + compCornerLuma.toFixed(1) + ' < ' + compOpenLuma.toFixed(1) + ')';
    hudLine2.textContent =
      'HDR RGBA16F=' + gEmissiveCore[2].toFixed(2) +
      ' | BloomHalo=(' + coreLuma.toFixed(1) + ' -> ' + haloNearLuma.toFixed(1) + ' -> ' + haloFarLuma.toFixed(1) + ')' +
      ' | glError=' + glErr;

    console.log(JSON.stringify(gate));
  }

  function switchView(mode, btnId) {
    viewMode = mode;
    ['btn-comp', 'btn-ssao', 'btn-norm', 'btn-pos'].forEach(function (id) {
      document.getElementById(id).className = (id === btnId) ? 'active' : '';
    });
    renderPipeline();
  }

  document.getElementById('btn-comp').addEventListener('click', function () { switchView(0, 'btn-comp'); });
  document.getElementById('btn-ssao').addEventListener('click', function () { switchView(1, 'btn-ssao'); });
  document.getElementById('btn-norm').addEventListener('click', function () { switchView(2, 'btn-norm'); });
  document.getElementById('btn-pos').addEventListener('click', function () { switchView(3, 'btn-pos'); });
  document.getElementById('btn-orbit').addEventListener('click', function () {
    orbitAngle += Math.PI / 10.0;
    renderPipeline();
  });

  verifyGate();
})();
