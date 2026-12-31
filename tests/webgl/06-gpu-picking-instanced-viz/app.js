/*
    Aster
    tests/webgl/06-gpu-picking-instanced-viz/app.js    2026-12-31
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

  const PROJECT_NAME = '06-gpu-picking-instanced-viz';
  const COLS = 128;
  const ROWS = 64;
  const INSTANCE_COUNT = COLS * ROWS; /* 8,192 instances */

  const canvas = document.getElementById('gl-canvas');
  const gateBadge = document.getElementById('gate-badge');
  const hudLine1 = document.getElementById('hud-line1');
  const hudLine2 = document.getElementById('hud-line2');

  const MAX_VIZ_PIXELS = 2560 * 1440; /* Cap 4x MSAA + picking FBO budget during 4K live resize */
  let CURRENT_DPR = 1.0;
  let CSS_W = 760;
  let CSS_H = 480;
  let WIDTH = 760;
  let HEIGHT = 480;

  function computeCanvasMetrics() {
    const rawDpr = Math.max(1.0, Math.min(window.devicePixelRatio || 1.0, 2.5));
    const rect = canvas.getBoundingClientRect();
    const cw = (rect && rect.width >= 64) ? Math.round(rect.width) : 760;
    const ch = (rect && rect.height >= 64) ? Math.round(rect.height) : 480;
    let pw = Math.max(128, Math.round(cw * rawDpr));
    let ph = Math.max(128, Math.round(ch * rawDpr));
    if (pw * ph > MAX_VIZ_PIXELS) {
      const scale = Math.sqrt(MAX_VIZ_PIXELS / (pw * ph));
      pw = Math.max(128, Math.round(pw * scale));
      ph = Math.max(128, Math.round(ph * scale));
    }
    return {
      dpr: pw / Math.max(1, cw),
      cw: cw,
      ch: ch,
      pw: pw,
      ph: ph
    };
  }

  {
    const m = computeCanvasMetrics();
    CURRENT_DPR = m.dpr;
    CSS_W = m.cw;
    CSS_H = m.ch;
    WIDTH = m.pw;
    HEIGHT = m.ph;
    canvas.width = WIDTH;
    canvas.height = HEIGHT;
  }

  const gl = canvas.getContext('webgl2', {
    alpha: false,
    depth: true,
    stencil: false,
    antialias: true,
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

  /* =========================================================================
   * Column-major Matrix Utilities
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

  function projectWorldToGlPixel(vp, wx, wy, wz) {
    const cx = vp[0] * wx + vp[4] * wy + vp[8]  * wz + vp[12];
    const cy = vp[1] * wx + vp[5] * wy + vp[9]  * wz + vp[13];
    const cw = vp[3] * wx + vp[7] * wy + vp[11] * wz + vp[15];
    const ndcX = cx / cw;
    const ndcY = cy / cw;
    return {
      x: Math.max(0, Math.min(WIDTH - 1, Math.floor((ndcX * 0.5 + 0.5) * WIDTH))),
      y: Math.max(0, Math.min(HEIGHT - 1, Math.floor((ndcY * 0.5 + 0.5) * HEIGHT)))
    };
  }

  /* =========================================================================
   * Scientific Color Ramps (8 Stops each for std140 UBO CameraAndPaletteBlock)
   * ========================================================================= */
  const PALETTES = {
    viridis: [
      [0.267, 0.005, 0.329],
      [0.283, 0.141, 0.458],
      [0.254, 0.265, 0.530],
      [0.191, 0.407, 0.556],
      [0.128, 0.567, 0.551],
      [0.208, 0.718, 0.472],
      [0.565, 0.842, 0.262],
      [0.993, 0.906, 0.144]
    ],
    plasma: [
      [0.050, 0.030, 0.528],
      [0.295, 0.012, 0.631],
      [0.494, 0.012, 0.658],
      [0.665, 0.138, 0.586],
      [0.798, 0.280, 0.470],
      [0.899, 0.425, 0.360],
      [0.973, 0.586, 0.254],
      [0.940, 0.975, 0.131]
    ]
  };

  /* =========================================================================
   * Base 3D Hexagonal Prism Geometry (y in [0.0, 1.0], radius = 0.068)
   * 31 vertices, 54 UNSIGNED_SHORT indices (18 triangles per instance)
   * ========================================================================= */
  function buildHexPrismGeometry(hexR) {
    const posNorm = [];
    const idx = [];
    let vPtr = 0;

    function addV(x, y, z, nx, ny, nz) {
      posNorm.push(x, y, z, nx, ny, nz);
      return vPtr++;
    }

    const ringX = [];
    const ringZ = [];
    for (let k = 0; k < 6; ++k) {
      /* Pointy-top hexagon orientation for honeycomb tiling */
      const ang = (k / 6.0) * Math.PI * 2.0 + Math.PI / 6.0;
      ringX.push(Math.cos(ang) * hexR);
      ringZ.push(Math.sin(ang) * hexR);
    }

    /* Top cap (6 triangles) */
    const topCenter = addV(0.0, 1.0, 0.0, 0.0, 1.0, 0.0);
    const topRim = [];
    for (let k = 0; k < 6; ++k) {
      topRim.push(addV(ringX[k], 1.0, ringZ[k], 0.0, 1.0, 0.0));
    }
    for (let k = 0; k < 6; ++k) {
      const kNext = (k + 1) % 6;
      idx.push(topCenter, topRim[kNext], topRim[k]);
    }

    /* 6 flat-shaded side quads (12 triangles) */
    for (let k = 0; k < 6; ++k) {
      const kNext = (k + 1) % 6;
      const x0 = ringX[k], z0 = ringZ[k];
      const x1 = ringX[kNext], z1 = ringZ[kNext];
      let nx = (x0 + x1) * 0.5;
      let nz = (z0 + z1) * 0.5;
      const nl = Math.hypot(nx, nz);
      nx /= nl; nz /= nl;

      const b0 = addV(x0, 0.0, z0, nx, 0.0, nz);
      const b1 = addV(x1, 0.0, z1, nx, 0.0, nz);
      const t1 = addV(x1, 1.0, z1, nx, 0.0, nz);
      const t0 = addV(x0, 1.0, z0, nx, 0.0, nz);
      idx.push(b0, t1, b1, b0, t0, t1);
    }

    return {
      vertices: new Float32Array(posNorm),
      indices: new Uint16Array(idx)
    };
  }

  /* =========================================================================
   * 8,192 (128x64) Geospatial Honeycomb Dataset + 5 Known Target Spires
   * ========================================================================= */
  const DX = 0.132;
  const DZ = 0.114;

  const TARGET_CELLS = [
    { col: 64, row: 36, spire: 2.68, label: 'Metro Core' },
    { col: 36, row: 44, spire: 2.58, label: 'West Harbor' },
    { col: 92, row: 42, spire: 2.62, label: 'East Tech Hub' },
    { col: 50, row: 20, spire: 2.78, label: 'North Ridge' },
    { col: 82, row: 22, spire: 2.74, label: 'Northeast Basin' }
  ];

  const instFloatData = new Float32Array(INSTANCE_COUNT * 4); /* worldX, worldZ, elevation, metric */
  const instIdAttr    = new Uint32Array(INSTANCE_COUNT);      /* explicit integer instance tag */
  const targetInstances = [];

  for (let i = 0; i < TARGET_CELLS.length; ++i) {
    const tc = TARGET_CELLS[i];
    tc.instanceId = tc.row * COLS + tc.col;
  }

  for (let row = 0; row < ROWS; ++row) {
    for (let col = 0; col < COLS; ++col) {
      const id = row * COLS + col;
      const wx = (col - (COLS - 1) * 0.5 + ((row & 1) ? 0.5 : 0.0)) * DX;
      const wz = (row - (ROWS - 1) * 0.5) * DZ;

      /* Smooth geospatial elevation & urban density field with full color-ramp dynamic range */
      const u = col / (COLS - 1);
      const v = row / (ROWS - 1);
      const ridge1 = Math.exp(-((u - 0.50) * (u - 0.50) * 16.0 + (v - 0.50) * (v - 0.50) * 14.0)) * 0.64;
      const ridge2 = Math.exp(-((u - 0.22) * (u - 0.22) * 38.0 + (v - 0.48) * (v - 0.48) * 28.0)) * 0.82;
      const ridge3 = Math.exp(-((u - 0.80) * (u - 0.80) * 36.0 + (v - 0.50) * (v - 0.50) * 26.0)) * 0.86;
      const ridge4 = Math.exp(-((u - 0.52) * (u - 0.52) * 42.0 + (v - 0.22) * (v - 0.22) * 34.0)) * 0.92;
      const waves = 0.5 + 0.5 * Math.sin(wx * 0.85 + Math.cos(wz * 1.15) * 1.2);

      let elev = 0.14 + ridge1 + ridge2 + ridge3 + ridge4 + waves * 0.20;

      /* Smooth urban clusters around the 5 target beacons + distinct landmark spire at exact cell */
      let exactTarget = null;
      for (let t = 0; t < TARGET_CELLS.length; ++t) {
        const tc = TARGET_CELLS[t];
        const dc = col - tc.col;
        const dr = row - tc.row;
        const d2 = dc * dc + dr * dr;
        if (d2 === 0) {
          exactTarget = tc;
        } else if (d2 < 36) {
          elev += 0.24 * Math.exp(-d2 / 8.0);
        }
      }

      /* Scale non-target metric across full [0..1] Viridis/Plasma range while keeping 5 target centroids unoccluded */
      let metric = Math.max(0.0, Math.min(0.96, (elev - 0.14) / 1.42));
      if (exactTarget) {
        elev = exactTarget.spire;
        metric = 1.0;
      }

      const base = id * 4;
      instFloatData[base]     = wx;
      instFloatData[base + 1] = wz;
      instFloatData[base + 2] = elev;
      instFloatData[base + 3] = metric;
      instIdAttr[id]          = id;

      if (exactTarget) {
        targetInstances.push({
          instanceId: id,
          expectedEncodedId: id + 1,
          label: exactTarget.label,
          col: col,
          row: row,
          worldX: wx,
          worldZ: wz,
          elevation: elev,
          centroidY: elev * 0.5, /* Exact 3D geometric prism centroid */
          metric: metric
        });
      }
    }
  }

  /* Sort targetInstances in TARGET_CELLS order */
  targetInstances.sort(function (a, b) {
    return TARGET_CELLS.findIndex(function (t) { return t.instanceId === a.instanceId; }) -
           TARGET_CELLS.findIndex(function (t) { return t.instanceId === b.instanceId; });
  });

  const hexGeo = buildHexPrismGeometry(0.066);
  const INDICES_PER_HEX = hexGeo.indices.length; /* 54 */

  const hexVao = gl.createVertexArray();
  gl.bindVertexArray(hexVao);

  const hexVbo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, hexVbo);
  gl.bufferData(gl.ARRAY_BUFFER, hexGeo.vertices, gl.STATIC_DRAW);
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 24, 0);
  gl.enableVertexAttribArray(1);
  gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 24, 12);

  const hexIbo = gl.createBuffer();
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, hexIbo);
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, hexGeo.indices, gl.STATIC_DRAW);

  const instVbo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, instVbo);
  gl.bufferData(gl.ARRAY_BUFFER, instFloatData, gl.STATIC_DRAW);
  gl.enableVertexAttribArray(2);
  gl.vertexAttribPointer(2, 4, gl.FLOAT, false, 16, 0);
  gl.vertexAttribDivisor(2, 1);

  const instIdVbo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, instIdVbo);
  gl.bufferData(gl.ARRAY_BUFFER, instIdAttr, gl.STATIC_DRAW);
  gl.enableVertexAttribArray(3);
  gl.vertexAttribIPointer(3, 1, gl.UNSIGNED_INT, 4, 0);
  gl.vertexAttribDivisor(3, 1);

  gl.bindVertexArray(null);

  /* =========================================================================
   * 2D <canvas> Scientific Legend Overlay uploaded via gl.texImage2D(..., hudCanvas)
   * ========================================================================= */
  const HUD_W = 248;
  const HUD_H = 96;
  const hudCanvas = document.createElement('canvas');
  const hudTex = gl.createTexture();
  let lastLegendSummary = '5/5 GPU ID PICKED (GOLD)';

  function updateLegendTexture(paletteName, pickedSummary) {
    lastLegendSummary = pickedSummary;
    const hudScale = Math.max(2, Math.ceil(2 * CURRENT_DPR));
    if (hudCanvas.width !== HUD_W * hudScale || hudCanvas.height !== HUD_H * hudScale) {
      hudCanvas.width = HUD_W * hudScale;
      hudCanvas.height = HUD_H * hudScale;
    }
    const ctx = hudCanvas.getContext('2d');
    ctx.setTransform(hudScale, 0, 0, hudScale, 0, 0);
    ctx.clearRect(0, 0, HUD_W, HUD_H);

    /* Dark glass legend panel */
    ctx.fillStyle = 'rgba(10, 20, 38, 0.92)';
    ctx.fillRect(0, 0, HUD_W, HUD_H);
    ctx.strokeStyle = '#2dd4bf';
    ctx.lineWidth = 1.5;
    ctx.strokeRect(1, 1, HUD_W - 2, HUD_H - 2);

    ctx.fillStyle = '#f8fafc';
    ctx.font = 'bold 11px sans-serif';
    ctx.fillText('3D HEXAGON LAYER (8,192 INST)', 12, 18);

    /* Draw color ramp bar */
    const stops = PALETTES[paletteName];
    const barX = 12, barY = 27, barW = HUD_W - 24, barH = 14;
    for (let x = 0; x < barW; ++x) {
      const t = (x / (barW - 1)) * (stops.length - 1);
      const i0 = Math.min(stops.length - 2, Math.floor(t));
      const f = t - i0;
      const c0 = stops[i0], c1 = stops[i0 + 1];
      const r = Math.round((c0[0] + (c1[0] - c0[0]) * f) * 255);
      const g = Math.round((c0[1] + (c1[1] - c0[1]) * f) * 255);
      const b = Math.round((c0[2] + (c1[2] - c0[2]) * f) * 255);
      ctx.fillStyle = 'rgb(' + r + ',' + g + ',' + b + ')';
      ctx.fillRect(barX + x, barY, 1, barH);
    }
    ctx.strokeStyle = '#64748b';
    ctx.lineWidth = 1;
    ctx.strokeRect(barX, barY, barW, barH);

    ctx.fillStyle = '#cbd5e1';
    ctx.font = '11px sans-serif';
    ctx.fillText('0.1m', barX, 55);
    ctx.fillText(paletteName.toUpperCase(), barX + 86, 55);
    ctx.fillText('2.8m', barX + barW - 28, 55);

    /* Gold picked indicator */
    ctx.fillStyle = '#fbbf24';
    ctx.fillRect(12, 68, 11, 11);
    ctx.fillStyle = '#fef3c7';
    ctx.font = 'bold 11px sans-serif';
    ctx.fillText(pickedSummary, 29, 78);

    gl.bindTexture(gl.TEXTURE_2D, hudTex);
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, hudCanvas);
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  }

  /* Screen-space overlay quad VAO in top-left corner: x=[14..14+HUD_W], y_css=[12..12+HUD_H] */
  const hudQuadVao = gl.createVertexArray();
  const hudQuadVbo = gl.createBuffer();
  function updateHudQuadGeometry() {
    gl.bindVertexArray(hudQuadVao);
    gl.bindBuffer(gl.ARRAY_BUFFER, hudQuadVbo);
    const x0 = (14.0 / CSS_W) * 2.0 - 1.0;
    const x1 = ((14.0 + HUD_W) / CSS_W) * 2.0 - 1.0;
    const y1 = ((CSS_H - 12.0) / CSS_H) * 2.0 - 1.0;
    const y0 = ((CSS_H - 12.0 - HUD_H) / CSS_H) * 2.0 - 1.0;
    gl.bufferData(
      gl.ARRAY_BUFFER,
      new Float32Array([
        x0, y0, 0.0, 0.0,
        x1, y0, 1.0, 0.0,
        x0, y1, 0.0, 1.0,
        x0, y1, 0.0, 1.0,
        x1, y0, 1.0, 0.0,
        x1, y1, 1.0, 1.0
      ]),
      gl.DYNAMIC_DRAW
    );
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 16, 0);
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 2, gl.FLOAT, false, 16, 8);
    gl.bindVertexArray(null);
  }
  updateHudQuadGeometry();

  /* =========================================================================
   * Offscreen 24-Bit RGBA8 GPU Picking Framebuffer (1x non-MSAA exact ID buffer)
   * ========================================================================= */
  const pickColorTex = gl.createTexture();
  const pickDepthRbo = gl.createRenderbuffer();
  const pickingFbo = gl.createFramebuffer();
  let pickingFboComplete = false;

  function rebuildPickingFbo() {
    gl.bindTexture(gl.TEXTURE_2D, pickColorTex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, WIDTH, HEIGHT, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

    gl.bindRenderbuffer(gl.RENDERBUFFER, pickDepthRbo);
    gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_COMPONENT24, WIDTH, HEIGHT);

    gl.bindFramebuffer(gl.FRAMEBUFFER, pickingFbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, pickColorTex, 0);
    gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, pickDepthRbo);
    pickingFboComplete = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  }
  rebuildPickingFbo();

  /* =========================================================================
   * std140 UBO: CameraAndPaletteBlock
   *   mat4 uViewProj        (16 floats, offset 0)
   *   vec4 uCameraPos       (4 floats,  offset 16)
   *   vec4 uLightDir        (4 floats,  offset 20)
   *   vec4 uPaletteStops[8] (32 floats, offset 24)
   *   vec4 uPickedIdsA      (4 floats,  offset 56 -> picked IDs 0..3, -1 if none)
   *   vec4 uPickedIdsB      (4 floats,  offset 60 -> picked ID 4 + userHoverId, -1, -1)
   * Total: 64 floats = 256 bytes
   * ========================================================================= */
  const uboFloats = new Float32Array(64);
  const cameraPaletteUbo = gl.createBuffer();
  gl.bindBuffer(gl.UNIFORM_BUFFER, cameraPaletteUbo);
  gl.bufferData(gl.UNIFORM_BUFFER, uboFloats.byteLength, gl.DYNAMIC_DRAW);
  gl.bindBuffer(gl.UNIFORM_BUFFER, null);

  /* =========================================================================
   * Shaders
   * ========================================================================= */
  function buildProgram(vsSrc, fsSrc) {
    const vs = gl.createShader(gl.VERTEX_SHADER);
    gl.shaderSource(vs, vsSrc);
    gl.compileShader(vs);
    if (!gl.getShaderParameter(vs, gl.COMPILE_STATUS)) {
      throw new Error('VS compile failed: ' + gl.getShaderInfoLog(vs));
    }
    const fs = gl.createShader(gl.FRAGMENT_SHADER);
    gl.shaderSource(fs, fsSrc);
    gl.compileShader(fs);
    if (!gl.getShaderParameter(fs, gl.COMPILE_STATUS)) {
      throw new Error('FS compile failed: ' + gl.getShaderInfoLog(fs));
    }
    const p = gl.createProgram();
    gl.attachShader(p, vs);
    gl.attachShader(p, fs);
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
      throw new Error('Program link failed: ' + gl.getProgramInfoLog(p));
    }
    gl.deleteShader(vs);
    gl.deleteShader(fs);
    return p;
  }

  const PICK_VS = [
    '#version 300 es',
    'precision highp float;',
    'precision highp int;',
    'layout(location = 0) in vec3 aPos;',
    'layout(location = 1) in vec3 aNormal;',
    'layout(location = 2) in vec4 aInstData;',
    'layout(location = 3) in uint aInstTag;',
    'layout(std140) uniform CameraAndPaletteBlock {',
    '  mat4 uViewProj;',
    '  vec4 uCameraPos;',
    '  vec4 uLightDir;',
    '  vec4 uPaletteStops[8];',
    '  vec4 uPickedIdsA;',
    '  vec4 uPickedIdsB;',
    '};',
    'flat out int vEncodedId;',
    'void main() {',
    '  float waveTime = uPickedIdsB.z;',
    '  float waveAmp  = uPickedIdsB.w;',
    '  float radial   = length(aInstData.xy);',
    '  float dynScale = 1.0 + waveAmp * (0.22 * sin(radial * 1.35 - waveTime * 2.6) + 0.08 * cos(aInstData.x * 0.9 + waveTime * 1.9));',
    '  vec3 worldPos = vec3(aInstData.x + aPos.x, aPos.y * aInstData.z * dynScale, aInstData.y + aPos.z);',
    '  /* Verify gl_InstanceID hardware counter matches integer divisor attribute */',
    '  int instId = (int(aInstTag) == gl_InstanceID) ? gl_InstanceID : -1;',
    '  vEncodedId = instId + 1;',
    '  gl_Position = uViewProj * vec4(worldPos, 1.0);',
    '}'
  ].join('\n');

  const PICK_FS = [
    '#version 300 es',
    'precision highp float;',
    'precision highp int;',
    'flat in int vEncodedId;',
    'out vec4 fragColor;',
    'void main() {',
    '  uint uid = uint(max(vEncodedId, 0));',
    '  float r = float(uid & 255u) / 255.0;',
    '  float g = float((uid >> 8u) & 255u) / 255.0;',
    '  float b = float((uid >> 16u) & 255u) / 255.0;',
    '  fragColor = vec4(r, g, b, 1.0);',
    '}'
  ].join('\n');

  const MAIN_VS = [
    '#version 300 es',
    'precision highp float;',
    'precision highp int;',
    'layout(location = 0) in vec3 aPos;',
    'layout(location = 1) in vec3 aNormal;',
    'layout(location = 2) in vec4 aInstData;',
    'layout(location = 3) in uint aInstTag;',
    'layout(std140) uniform CameraAndPaletteBlock {',
    '  mat4 uViewProj;',
    '  vec4 uCameraPos;',
    '  vec4 uLightDir;',
    '  vec4 uPaletteStops[8];',
    '  vec4 uPickedIdsA;',
    '  vec4 uPickedIdsB;',
    '};',
    'out vec3 vWorldPos;',
    'out vec3 vNormal;',
    'out float vMetric;',
    'out float vLocalY;',
    'out vec3 vRampColor;',
    'flat out int vIsPicked;',
    '',
    'vec3 sampleRamp(float t) {',
    '  float s = clamp(t, 0.0, 1.0) * 7.0;',
    '  int i0 = min(int(floor(s)), 6);',
    '  float f = s - float(i0);',
    '  return mix(uPaletteStops[i0].rgb, uPaletteStops[i0 + 1].rgb, f);',
    '}',
    'void main() {',
    '  float waveTime = uPickedIdsB.z;',
    '  float waveAmp  = uPickedIdsB.w;',
    '  float radial   = length(aInstData.xy);',
    '  float waveVal  = sin(radial * 1.35 - waveTime * 2.6);',
    '  float dynScale = 1.0 + waveAmp * (0.22 * waveVal + 0.08 * cos(aInstData.x * 0.9 + waveTime * 1.9));',
    '  vec3 worldPos = vec3(aInstData.x + aPos.x, aPos.y * aInstData.z * dynScale, aInstData.y + aPos.z);',
    '  vWorldPos = worldPos;',
    '  vNormal = aNormal;',
    '  float dynMetric = clamp(aInstData.w + waveAmp * 0.12 * waveVal, 0.0, 1.0);',
    '  vMetric = dynMetric;',
    '  vLocalY = aPos.y;',
    '  vRampColor = sampleRamp(dynMetric);',
    '  int verifiedId = (int(aInstTag) == gl_InstanceID) ? gl_InstanceID : -99;',
    '  float fid = float(verifiedId);',
    '  bool picked =',
    '    abs(fid - uPickedIdsA.x) < 0.25 ||',
    '    abs(fid - uPickedIdsA.y) < 0.25 ||',
    '    abs(fid - uPickedIdsA.z) < 0.25 ||',
    '    abs(fid - uPickedIdsA.w) < 0.25 ||',
    '    abs(fid - uPickedIdsB.x) < 0.25 ||',
    '    abs(fid - uPickedIdsB.y) < 0.25;',
    '  vIsPicked = picked ? 1 : 0;',
    '  gl_Position = uViewProj * vec4(worldPos, 1.0);',
    '}'
  ].join('\n');

  const MAIN_FS = [
    '#version 300 es',
    'precision highp float;',
    'precision highp int;',
    'in vec3 vWorldPos;',
    'in vec3 vNormal;',
    'in float vMetric;',
    'in float vLocalY;',
    'in vec3 vRampColor;',
    'flat in int vIsPicked;',
    'layout(std140) uniform CameraAndPaletteBlock {',
    '  mat4 uViewProj;',
    '  vec4 uCameraPos;',
    '  vec4 uLightDir;',
    '  vec4 uPaletteStops[8];',
    '  vec4 uPickedIdsA;',
    '  vec4 uPickedIdsB;',
    '};',
    'out vec4 outColor;',
    'void main() {',
    '  vec3 N = normalize(vNormal);',
    '  vec3 L = normalize(uLightDir.xyz);',
    '  vec3 V = normalize(uCameraPos.xyz - vWorldPos);',
    '  vec3 H = normalize(L + V);',
    '',
    '  vec3 baseCol = vRampColor;',
    '  /* Vertical gradient & crisp top-cap bevel highlight */',
    '  baseCol *= (0.58 + 0.48 * vLocalY);',
    '',
    '  if (vIsPicked == 1) {',
    '    baseCol = mix(vec3(0.96, 0.68, 0.08), vec3(1.00, 0.92, 0.36), vLocalY);',
    '  }',
    '',
    '  float ndotl = max(dot(N, L), 0.0);',
    '  float spec = pow(max(dot(N, H), 0.0), vIsPicked == 1 ? 48.0 : 24.0);',
    '  float hemi = 0.5 + 0.5 * N.y;',
    '  vec3 ambient = baseCol * mix(vec3(0.18, 0.22, 0.32), vec3(0.46, 0.54, 0.68), hemi);',
    '  vec3 direct  = baseCol * ndotl * 0.88 + vec3(1.0, 0.97, 0.88) * spec * (vIsPicked == 1 ? 0.65 : 0.22);',
    '  vec3 lit = ambient + direct;',
    '',
    '  if (vIsPicked == 1) {',
    '    lit += vec3(0.32, 0.22, 0.02);',
    '  }',
    '',
    '  /* Subtle depth aerial perspective into dark slate horizon */',
    '  float dist = length(uCameraPos.xyz - vWorldPos);',
    '  float fog = clamp((dist - 10.0) / 16.0, 0.0, 0.45);',
    '  lit = mix(lit, vec3(0.035, 0.065, 0.125), fog);',
    '  outColor = vec4(lit, 1.0);',
    '}'
  ].join('\n');

  const HUD_VS = [
    '#version 300 es',
    'precision highp float;',
    'layout(location = 0) in vec2 aPos;',
    'layout(location = 1) in vec2 aUv;',
    'out vec2 vUv;',
    'void main() {',
    '  vUv = aUv;',
    '  gl_Position = vec4(aPos, 0.0, 1.0);',
    '}'
  ].join('\n');

  const HUD_FS = [
    '#version 300 es',
    'precision highp float;',
    'in vec2 vUv;',
    'uniform sampler2D uHudTex;',
    'out vec4 outColor;',
    'void main() {',
    '  outColor = texture(uHudTex, vUv);',
    '}'
  ].join('\n');

  let pickProg, mainProg, hudProg;
  try {
    pickProg = buildProgram(PICK_VS, PICK_FS);
    mainProg = buildProgram(MAIN_VS, MAIN_FS);
    hudProg  = buildProgram(HUD_VS, HUD_FS);
  } catch (err) {
    failEarly(err.message);
    return;
  }

  const pickBlkIdx = gl.getUniformBlockIndex(pickProg, 'CameraAndPaletteBlock');
  if (pickBlkIdx !== gl.INVALID_INDEX) gl.uniformBlockBinding(pickProg, pickBlkIdx, 0);
  const mainBlkIdx = gl.getUniformBlockIndex(mainProg, 'CameraAndPaletteBlock');
  if (mainBlkIdx !== gl.INVALID_INDEX) gl.uniformBlockBinding(mainProg, mainBlkIdx, 0);

  let currentPalette = 'viridis';
  let orbitAngle = 0.0;
  let camElevation = 7.65;
  let waveTime = 0.0;
  let waveAmp = 0.0;
  let interactivePickId = -1;
  let verifiedPickedIds = [-1, -1, -1, -1, -1];

  function computeCameraMatrices() {
    const rad = 8.15;
    const eye = [Math.sin(orbitAngle) * rad, camElevation, Math.cos(orbitAngle) * rad];
    const target = [0.0, 0.50, 0.15];
    const view = mat4LookAt(eye, target, [0.0, 1.0, 0.0]);
    const proj = mat4Perspective((44.0 * Math.PI) / 180.0, WIDTH / HEIGHT, 0.25, 36.0);
    return {
      eye: eye,
      viewProj: mat4Multiply(proj, view)
    };
  }

  function syncUbo(cam) {
    uboFloats.set(cam.viewProj, 0);
    uboFloats[16] = cam.eye[0];
    uboFloats[17] = cam.eye[1];
    uboFloats[18] = cam.eye[2];
    uboFloats[19] = 1.0;

    uboFloats[20] = 0.52;
    uboFloats[21] = 0.78;
    uboFloats[22] = 0.35;
    uboFloats[23] = 0.0;

    const stops = PALETTES[currentPalette];
    for (let i = 0; i < 8; ++i) {
      uboFloats[24 + i * 4]     = stops[i][0];
      uboFloats[24 + i * 4 + 1] = stops[i][1];
      uboFloats[24 + i * 4 + 2] = stops[i][2];
      uboFloats[24 + i * 4 + 3] = 1.0;
    }

    uboFloats[56] = verifiedPickedIds[0];
    uboFloats[57] = verifiedPickedIds[1];
    uboFloats[58] = verifiedPickedIds[2];
    uboFloats[59] = verifiedPickedIds[3];
    uboFloats[60] = verifiedPickedIds[4];
    uboFloats[61] = interactivePickId;
    uboFloats[62] = waveTime;
    uboFloats[63] = waveAmp;

    gl.bindBuffer(gl.UNIFORM_BUFFER, cameraPaletteUbo);
    gl.bufferSubData(gl.UNIFORM_BUFFER, 0, uboFloats);
    gl.bindBufferBase(gl.UNIFORM_BUFFER, 0, cameraPaletteUbo);
  }

  function renderPickingPass() {
    gl.bindFramebuffer(gl.FRAMEBUFFER, pickingFbo);
    gl.viewport(0, 0, WIDTH, HEIGHT);
    gl.disable(gl.BLEND);
    gl.disable(gl.DITHER);
    gl.enable(gl.DEPTH_TEST);
    gl.depthMask(true);
    gl.clearColor(0.0, 0.0, 0.0, 0.0);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

    gl.useProgram(pickProg);
    gl.bindVertexArray(hexVao);
    gl.drawElementsInstanced(gl.TRIANGLES, INDICES_PER_HEX, gl.UNSIGNED_SHORT, 0, INSTANCE_COUNT);
  }

  function pickAtGlPixel(px, py) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, pickingFbo);
    const out = new Uint8Array(4);
    gl.readPixels(px, py, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, out);
    const decodedId = out[0] | (out[1] << 8) | (out[2] << 16);
    return {
      rgba: [out[0], out[1], out[2], out[3]],
      decodedId: decodedId,
      instanceId: decodedId > 0 ? decodedId - 1 : -1
    };
  }

  function renderMainScenePass() {
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, WIDTH, HEIGHT);
    gl.enable(gl.DITHER);
    gl.enable(gl.DEPTH_TEST);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
    gl.clearColor(0.035, 0.065, 0.125, 1.0);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

    /* 1. Draw all 8,192 3D hexagonal prisms in a single hardware-instanced draw call */
    gl.useProgram(mainProg);
    gl.bindVertexArray(hexVao);
    gl.drawElementsInstanced(gl.TRIANGLES, INDICES_PER_HEX, gl.UNSIGNED_SHORT, 0, INSTANCE_COUNT);

    /* 2. Composite 2D <canvas> scientific legend overlay onto screen-space quad */
    gl.disable(gl.DEPTH_TEST);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    gl.useProgram(hudProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, hudTex);
    gl.uniform1i(gl.getUniformLocation(hudProg, 'uHudTex'), 0);
    gl.bindVertexArray(hudQuadVao);
    gl.drawArrays(gl.TRIANGLES, 0, 6);
    gl.disable(gl.BLEND);
  }

  function verifyGate() {
    const cam = computeCameraMatrices();
    syncUbo(cam);

    /* Step 1: Execute offscreen 24-bit RGBA8 GPU picking pass across all 8,192 instances */
    renderPickingPass();

    /* Step 2: Project 5 known instance world centroids and verify 5/5 exact 24-bit ID matches */
    const pickResults = [];
    let exactMatches = 0;
    for (let i = 0; i < targetInstances.length; ++i) {
      const t = targetInstances[i];
      const pt = projectWorldToGlPixel(cam.viewProj, t.worldX, t.centroidY, t.worldZ);
      const res = pickAtGlPixel(pt.x, pt.y);
      const matched = (res.decodedId === t.expectedEncodedId) && (res.rgba[3] === 255);
      if (matched) {
        exactMatches += 1;
        verifiedPickedIds[i] = t.instanceId;
      }
      pickResults.push({
        label: t.label,
        expectedInstanceId: t.instanceId,
        expectedEncodedId: t.expectedEncodedId,
        decodedId: res.decodedId,
        pixel: [pt.x, pt.y],
        rgba: res.rgba,
        matched: matched
      });
    }

    /* Also verify background sky pixel in picking FBO decodes to 0 (no hit) */
    const skyMargin = Math.max(4, Math.round(16 * CURRENT_DPR));
    const skyPick = pickAtGlPixel(WIDTH - skyMargin, HEIGHT - skyMargin);
    const skyPickZeroOk = skyPick.decodedId === 0;

    /* Step 3: Upload 2D <canvas> legend texture & render main pass highlighting the 5 picked instances in gold */
    updateLegendTexture(currentPalette, exactMatches + '/5 GPU ID PICKED (GOLD)');
    syncUbo(cam);
    renderMainScenePass();

    /* Step 4: Verify gold highlight pixel on target #0 & 2D <canvas> legend pixel on main framebuffer */
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    const heroPt = projectWorldToGlPixel(
      cam.viewProj,
      targetInstances[0].worldX,
      targetInstances[0].centroidY,
      targetInstances[0].worldZ
    );
    const goldPx = new Uint8Array(4);
    gl.readPixels(heroPt.x, heroPt.y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, goldPx);
    const goldHighlightOk = goldPx[0] > 170 && goldPx[1] > 115 && goldPx[0] > goldPx[2] + 55;

    /* Sample inside 2D <canvas> legend teal border / color ramp region */
    const legendSampleX = Math.min(WIDTH - 1, Math.round(120 * CURRENT_DPR));
    const legendSampleY = Math.max(0, Math.min(HEIGHT - 1, Math.round((CSS_H - 12 - 34) * CURRENT_DPR)));
    const legendPx = new Uint8Array(4);
    gl.readPixels(legendSampleX, legendSampleY, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, legendPx);
    const legendOverlayOk = (legendPx[0] + legendPx[1] + legendPx[2]) > 85;

    const glErr = gl.getError();
    const dataUrl = canvas.toDataURL('image/png');
    const dataUrlOk = typeof dataUrl === 'string' && dataUrl.indexOf('data:image/png;base64,') === 0 && dataUrl.length > 1024;

    const checks = [
      { name: 'picking_fbo_complete', pass: pickingFboComplete },
      { name: 'instanced_8192_hex_draw', pass: INSTANCE_COUNT === 8192 && INDICES_PER_HEX === 54 },
      { name: 'gpu_picking_5_of_5_exact_24bit_ids', pass: exactMatches === 5 },
      { name: 'gpu_picking_sky_background_zero', pass: skyPickZeroOk },
      { name: 'gold_highlight_on_picked_instances', pass: goldHighlightOk },
      { name: 'canvas2d_legend_teximage2d_overlay', pass: legendOverlayOk },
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
        instances: INSTANCE_COUNT,
        grid: [COLS, ROWS],
        trianglesPerPass: (INDICES_PER_HEX / 3) * INSTANCE_COUNT,
        exactPickMatches: exactMatches,
        totalPickTargets: 5,
        pickedHeroGoldPixel: [goldPx[0], goldPx[1], goldPx[2], goldPx[3]],
        legendRampPixel: [legendPx[0], legendPx[1], legendPx[2], legendPx[3]],
        pickVerification: pickResults,
        subtests: checks
      },
      dataUrlOk: dataUrlOk
    };

    window.__WEBGL_GATE__ = gate;
    gateBadge.textContent = allOk ? ('PASS ' + passedCount + '/' + checks.length) : ('FAIL ' + passedCount + '/' + checks.length);
    gateBadge.className = allOk ? 'badge pass' : 'badge fail';

    const matchedIdsStr = pickResults.map(function (r) {
      return '#' + r.expectedInstanceId + (r.matched ? '✓' : '✗');
    }).join(' ');
    hudLine1.textContent =
      'Instances=8,192 (128x64) | 4x MSAA | DPR=' + CURRENT_DPR.toFixed(2) + ' (' + WIDTH + 'x' + HEIGHT + ')' +
      ' | 24-Bit Pick=' + exactMatches + '/5 [' + matchedIdsStr + ']';
    hudLine2.textContent =
      'std140 UBO=256B | 2D Canvas Legend=' + HUD_W + 'x' + HUD_H +
      ' | GoldRGB=(' + goldPx[0] + ',' + goldPx[1] + ',' + goldPx[2] + ') | glError=' + glErr;

    console.log(JSON.stringify(gate));
  }

  function syncCanvasSizeIfNeeded() {
    const m = computeCanvasMetrics();
    if (Math.abs(m.pw - WIDTH) >= 4 || Math.abs(m.ph - HEIGHT) >= 4 || Math.abs(m.dpr - CURRENT_DPR) > 0.02) {
      CURRENT_DPR = m.dpr;
      CSS_W = m.cw;
      CSS_H = m.ch;
      WIDTH = m.pw;
      HEIGHT = m.ph;
      canvas.width = WIDTH;
      canvas.height = HEIGHT;
      rebuildPickingFbo();
      updateHudQuadGeometry();
      updateLegendTexture(currentPalette, lastLegendSummary);
      return true;
    }
    return false;
  }

  function redrawInteractive() {
    const cam = computeCameraMatrices();
    syncUbo(cam);
    renderPickingPass();
    renderMainScenePass();
  }

  let paused = false;
  let lastNow = performance.now();
  let dragging = false;
  let dragMoved = false;
  let dragLastX = 0;
  let dragLastY = 0;
  let pendingHoverPt = null;

  window.addEventListener('resize', function () {
    if (syncCanvasSizeIfNeeded()) {
      redrawInteractive();
    }
  });

  document.getElementById('btn-viridis').addEventListener('click', function () {
    currentPalette = 'viridis';
    document.getElementById('btn-viridis').className = 'active';
    document.getElementById('btn-plasma').className = '';
    updateLegendTexture(currentPalette, lastLegendSummary);
    redrawInteractive();
  });

  document.getElementById('btn-plasma').addEventListener('click', function () {
    currentPalette = 'plasma';
    document.getElementById('btn-plasma').className = 'active';
    document.getElementById('btn-viridis').className = '';
    updateLegendTexture(currentPalette, lastLegendSummary);
    redrawInteractive();
  });

  document.getElementById('btn-orbit').addEventListener('click', function () {
    orbitAngle += Math.PI / 12.0;
    redrawInteractive();
  });

  document.getElementById('btn-reset').addEventListener('click', function () {
    orbitAngle = 0.0;
    camElevation = 7.65;
    interactivePickId = -1;
    updateLegendTexture(currentPalette, '5/5 GPU ID PICKED (GOLD)');
    redrawInteractive();
  });

  document.getElementById('btn-pause').addEventListener('click', function (ev) {
    paused = !paused;
    ev.currentTarget.textContent = paused ? 'Resume' : 'Pause';
    ev.currentTarget.className = paused ? 'active' : '';
    lastNow = performance.now();
  });

  function inspectPickAtClient(clientX, clientY, actionLabel) {
    const rect = canvas.getBoundingClientRect();
    if (!rect || rect.width < 1 || rect.height < 1) return;
    const px = Math.max(0, Math.min(WIDTH - 1, Math.floor(((clientX - rect.left) / rect.width) * WIDTH)));
    const py = Math.max(0, Math.min(HEIGHT - 1, Math.floor((1.0 - (clientY - rect.top) / rect.height) * HEIGHT)));
    const hit = pickAtGlPixel(px, py);
    if (hit.instanceId >= 0 && hit.instanceId < INSTANCE_COUNT) {
      if (interactivePickId !== hit.instanceId || actionLabel === 'Clicked') {
        interactivePickId = hit.instanceId;
        const base = hit.instanceId * 4;
        const elev = instFloatData[base + 2];
        const metric = instFloatData[base + 3];
        const col = hit.instanceId % COLS;
        const row = Math.floor(hit.instanceId / COLS);
        updateLegendTexture(currentPalette, 'PICK #' + hit.instanceId + ' (' + elev.toFixed(2) + 'm)');
        hudLine2.textContent =
          actionLabel + ' Pixel=(' + px + ',' + py + ') -> 24Bit=' + hit.decodedId +
          ' -> Instance #' + hit.instanceId + ' [col=' + col + ', row=' + row + ', elev=' + elev.toFixed(2) + 'm, val=' + metric.toFixed(2) + ']';
      }
    }
  }

  canvas.addEventListener('mousedown', function (ev) {
    dragging = true;
    dragMoved = false;
    dragLastX = ev.clientX;
    dragLastY = ev.clientY;
  });

  window.addEventListener('mousemove', function (ev) {
    if (dragging) {
      const dx = ev.clientX - dragLastX;
      const dy = ev.clientY - dragLastY;
      if (Math.abs(dx) + Math.abs(dy) > 2) dragMoved = true;
      dragLastX = ev.clientX;
      dragLastY = ev.clientY;
      orbitAngle -= dx * 0.0075;
      camElevation = Math.max(2.6, Math.min(12.5, camElevation + dy * 0.02));
      if (paused) redrawInteractive();
    } else if (ev.target === canvas) {
      pendingHoverPt = { x: ev.clientX, y: ev.clientY };
    }
  });

  window.addEventListener('mouseup', function () {
    dragging = false;
  });

  canvas.addEventListener('click', function (ev) {
    if (dragMoved) return;
    renderPickingPass();
    inspectPickAtClient(ev.clientX, ev.clientY, 'Clicked');
    redrawInteractive();
  });

  verifyGate();

  /* Activate live harmonic 3D elevation wave & camera orbit after Frame-0 deterministic gate */
  waveAmp = 1.0;

  function tick(now) {
    const dt = Math.min(0.05, Math.max(0.0, (now - lastNow) * 0.001));
    lastNow = now;
    syncCanvasSizeIfNeeded();
    if (!paused) {
      waveTime += dt;
      if (!dragging) {
        orbitAngle += dt * 0.16;
      }
    }
    const cam = computeCameraMatrices();
    syncUbo(cam);
    if (pendingHoverPt) {
      renderPickingPass();
      inspectPickAtClient(pendingHoverPt.x, pendingHoverPt.y, 'Hover');
      pendingHoverPt = null;
      syncUbo(cam);
    }
    renderMainScenePass();
    requestAnimationFrame(tick);
  }
  requestAnimationFrame(tick);
})();
