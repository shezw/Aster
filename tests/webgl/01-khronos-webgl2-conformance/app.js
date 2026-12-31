/* Aster | Khronos-Modeled WebGL 1.0 & 2.0 Core Conformance Matrix (10 Categories, 95 Assertions) | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

let CANVAS_W = 760;
let CANVAS_H = 480;
let CURRENT_DPR = 1;
const TILE_COLS = 5;
const TILE_ROWS = 2;

function syncMainCanvasBacking(canvas) {
  CURRENT_DPR = Math.min(Math.max(window.devicePixelRatio || 1, 1), 2.5);
  const rect = canvas.getBoundingClientRect();
  const cssW = Math.max(320, Math.round(rect.width || 760));
  const cssH = Math.max(240, Math.round(rect.height || 480));
  const pw = Math.round(cssW * CURRENT_DPR);
  const ph = Math.round(cssH * CURRENT_DPR);
  CANVAS_W = pw;
  CANVAS_H = ph;
  if (canvas.width !== pw || canvas.height !== ph) {
    canvas.width = pw;
    canvas.height = ph;
    return true;
  }
  return false;
}

const CATEGORY_SPECS = [
  { id: 'context-attributes-and-mutex', short: '01 Context/Mutex' },
  { id: 'buffers-vao-instancing-oob', short: '02 Buf/VAO/Inst' },
  { id: 'glsl3-language-and-builtins', short: '03 GLSL3/UBO' },
  { id: 'textures-2d-3d-array-cube-srgb', short: '04 Tex3D/Cube/sRGB' },
  { id: 'pixel-store-and-pbo', short: '05 Store/PBO' },
  { id: 'fbo-mrt-msaa-blit', short: '06 FBO/MRT/MSAA' },
  { id: 'transform-feedback-and-queries', short: '07 XFB/Qry/Sync' },
  { id: 'depth-shadow-stencil-blend', short: '08 Shadow/Stencil' },
  { id: 'dom-media-and-export', short: '09 Media/Export' },
  { id: 'extensions-and-context-loss', short: '10 Exts/CtxLoss' }
];

const catStats = CATEGORY_SPECS.map((spec) => ({
  id: spec.id,
  short: spec.short,
  passed: 0,
  total: 0,
  failures: []
}));

let totalPassed = 0;
let totalAssertions = 0;

function check(catIdx, label, cond) {
  const st = catStats[catIdx];
  st.total += 1;
  totalAssertions += 1;
  if (cond) {
    st.passed += 1;
    totalPassed += 1;
  } else {
    st.failures.push(label);
  }
  return Boolean(cond);
}

function mkCanvas(w = 64, h = 64) {
  const c = document.createElement('canvas');
  c.width = w;
  c.height = h;
  return c;
}

function readPx(gl, x, y) {
  const px = new Uint8Array(4);
  gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
  return px;
}

function linkProg(gl, vsSrc, fsSrc, preLinkFn) {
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
  const prog = gl.createProgram();
  gl.attachShader(prog, vs);
  gl.attachShader(prog, fs);
  if (preLinkFn) preLinkFn(prog);
  gl.linkProgram(prog);
  if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) {
    throw new Error('Program link failed: ' + gl.getProgramInfoLog(prog));
  }
  gl.deleteShader(vs);
  gl.deleteShader(fs);
  return prog;
}

function createQuadVao(gl) {
  const vao = gl.createVertexArray();
  gl.bindVertexArray(vao);
  const vbo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
  gl.bufferData(
    gl.ARRAY_BUFFER,
    new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]),
    gl.STATIC_DRAW
  );
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
  gl.bindVertexArray(null);
  return { vao, vbo };
}

function tileRectGl(tileIdx) {
  const col = tileIdx % TILE_COLS;
  const rowTop = Math.floor(tileIdx / TILE_COLS);
  const glRow = (TILE_ROWS - 1) - rowTop;
  const tw = Math.floor(CANVAS_W / TILE_COLS);
  const th = Math.floor(CANVAS_H / TILE_ROWS);
  const s = CURRENT_DPR;
  const m = Math.max(2, Math.round(3 * s));
  const pad = Math.max(6, Math.round(10 * s));
  const hdr = Math.max(16, Math.round(20 * s));
  return {
    outerX: col * tw + m,
    outerY: glRow * th + m,
    outerW: tw - m * 2,
    outerH: th - m * 2,
    innerX: col * tw + pad,
    innerY: glRow * th + pad,
    innerW: Math.max(16, tw - pad * 2),
    innerH: Math.max(16, th - pad * 2 - hdr),
    hdrH: hdr,
    scale: s
  };
}

function drawTileChrome(gl, tileIdx, passed) {
  const r = tileRectGl(tileIdx);
  const b2 = Math.max(2, Math.round(2 * r.scale));
  const pipSz = Math.max(8, Math.round(10 * r.scale));
  gl.enable(gl.SCISSOR_TEST);

  /* Outer emerald (pass) or crimson (fail) frame */
  gl.scissor(r.outerX, r.outerY, r.outerW, r.outerH);
  if (passed) {
    gl.clearColor(0.06, 0.56, 0.40, 1.0);
  } else {
    gl.clearColor(0.72, 0.14, 0.18, 1.0);
  }
  gl.clear(gl.COLOR_BUFFER_BIT);

  /* Top status header bar inside tile */
  gl.scissor(r.outerX + b2, r.outerY + r.outerH - r.hdrH - b2, r.outerW - b2 * 2, r.hdrH);
  if (passed) {
    gl.clearColor(0.04, 0.34, 0.26, 1.0);
  } else {
    gl.clearColor(0.45, 0.08, 0.11, 1.0);
  }
  gl.clear(gl.COLOR_BUFFER_BIT);

  /* Bright status pip in top-right of tile */
  gl.scissor(r.outerX + r.outerW - pipSz - Math.round(8 * r.scale),
             r.outerY + r.outerH - pipSz - Math.round(7 * r.scale), pipSz, pipSz);
  if (passed) {
    gl.clearColor(0.20, 0.96, 0.68, 1.0);
  } else {
    gl.clearColor(0.98, 0.32, 0.36, 1.0);
  }
  gl.clear(gl.COLOR_BUFFER_BIT);

  /* Dark inner viewport well */
  gl.scissor(r.innerX, r.innerY, r.innerW, r.innerH);
  gl.clearColor(0.05, 0.09, 0.17, 1.0);
  gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT | gl.STENCIL_BUFFER_BIT);
  gl.viewport(r.innerX, r.innerY, r.innerW, r.innerH);
}

/* =========================================================================
 * Category 1: Context Attributes & Cross-Context Mutex (10 assertions)
 * ========================================================================= */
function runCat01ContextAndMutex(mainGl, quadVao, solidProg) {
  const CAT = 0;
  const c1 = mkCanvas(24, 24);
  const gl1 = c1.getContext('webgl');
  check(CAT, 'webgl1-identity-and-alias',
    gl1 !== null && c1.getContext('webgl') === gl1 && c1.getContext('experimental-webgl') === gl1);
  check(CAT, 'webgl1-prototype-and-canvas',
    gl1.canvas === c1 && gl1 instanceof WebGLRenderingContext);

  const c2 = mkCanvas(24, 24);
  const gl2 = c2.getContext('webgl2');
  check(CAT, 'webgl2-identity-and-prototype',
    gl2 !== null && c2.getContext('webgl2') === gl2 && gl2 instanceof WebGL2RenderingContext);

  const c2d = mkCanvas(16, 16);
  const ctx2d = c2d.getContext('2d');
  check(CAT, 'mutex-2d-locks-webgl',
    ctx2d !== null && c2d.getContext('webgl') === null && c2d.getContext('webgl2') === null);
  check(CAT, 'mutex-webgl1-and-webgl2-lock-peers',
    c1.getContext('2d') === null && c1.getContext('webgl2') === null &&
    c2.getContext('2d') === null && c2.getContext('webgl') === null);

  const defAttr = gl2.getContextAttributes();
  check(CAT, 'default-context-attributes',
    defAttr.alpha === true && defAttr.depth === true && defAttr.stencil === false &&
    defAttr.premultipliedAlpha === true && defAttr.preserveDrawingBuffer === false);

  const cNoAlpha = mkCanvas(16, 16);
  const glNoA = cNoAlpha.getContext('webgl2', { alpha: false, antialias: false });
  glNoA.clearColor(0.25, 0.55, 0.85, 0.2);
  glNoA.clear(glNoA.COLOR_BUFFER_BIT);
  check(CAT, 'alpha-false-forces-opaque-255',
    glNoA.getContextAttributes().alpha === false && readPx(glNoA, 8, 8)[3] === 255);

  const cNoDepth = mkCanvas(16, 16);
  const glNoD = cNoDepth.getContext('webgl2', { depth: false, stencil: false, antialias: false });
  check(CAT, 'depth-false-vs-true-bits',
    glNoD.getContextAttributes().depth === false &&
    glNoD.getParameter(glNoD.DEPTH_BITS) === 0 &&
    gl2.getParameter(gl2.DEPTH_BITS) >= 16);

  const cSt = mkCanvas(16, 16);
  const glSt = cSt.getContext('webgl2', { stencil: true, premultipliedAlpha: false, antialias: false });
  check(CAT, 'stencil-true-and-premul-false',
    glSt.getContextAttributes().stencil === true &&
    glSt.getContextAttributes().premultipliedAlpha === false &&
    glSt.getParameter(glSt.STENCIL_BITS) >= 8);

  check(CAT, 'main-preserve-drawing-buffer',
    mainGl.getContextAttributes().preserveDrawingBuffer === true);

  /* Render visual Tile 0: 4-quadrant attribute matrix swatch */
  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  const r = tileRectGl(CAT);
  const hw = Math.floor(r.innerW / 2);
  const hh = Math.floor(r.innerH / 2);
  const swatches = [
    [0, 0, [0.10, 0.78, 0.62, 1.0]],
    [hw, 0, [0.18, 0.58, 0.92, 1.0]],
    [0, hh, [0.56, 0.36, 0.94, 1.0]],
    [hw, hh, [0.95, 0.64, 0.16, 1.0]]
  ];
  mainGl.useProgram(solidProg);
  mainGl.bindVertexArray(quadVao);
  const loc = mainGl.getUniformLocation(solidProg, 'uColor');
  for (const [dx, dy, col] of swatches) {
    mainGl.scissor(r.innerX + dx + 3, r.innerY + dy + 3, hw - 6, hh - 6);
    mainGl.uniform4fv(loc, col);
    mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);
  }
  mainGl.disable(mainGl.SCISSOR_TEST);
}

/* =========================================================================
 * Category 2: Buffers, VAO Isolation, mat4 Instancing & OOB Guard (10 assertions)
 * ========================================================================= */
function runCat02BuffersVaoInstancingOob(mainGl) {
  const CAT = 1;
  const c = mkCanvas(64, 64);
  const gl = c.getContext('webgl2', { antialias: false });

  /* 1. Buffer target exclusivity */
  const vbo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
  const ibo16 = gl.createBuffer();
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo16);
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array([0, 1, 2, 2, 1, 3]), gl.STATIC_DRAW);
  gl.bindBuffer(gl.ARRAY_BUFFER, ibo16);
  check(CAT, 'buffer-target-exclusivity', gl.getError() === gl.INVALID_OPERATION);
  gl.bindBuffer(gl.ARRAY_BUFFER, vbo);

  /* 2. copyBufferSubData & getBufferSubData */
  const srcB = gl.createBuffer();
  const dstB = gl.createBuffer();
  gl.bindBuffer(gl.COPY_READ_BUFFER, srcB);
  gl.bufferData(gl.COPY_READ_BUFFER, new Uint32Array([101, 202, 303, 404, 505, 606]), gl.STATIC_COPY);
  gl.bindBuffer(gl.COPY_WRITE_BUFFER, dstB);
  gl.bufferData(gl.COPY_WRITE_BUFFER, 24, gl.DYNAMIC_READ);
  gl.copyBufferSubData(gl.COPY_READ_BUFFER, gl.COPY_WRITE_BUFFER, 4, 8, 16);
  const readU32 = new Uint32Array(4);
  gl.getBufferSubData(gl.COPY_WRITE_BUFFER, 8, readU32);
  check(CAT, 'copy-and-get-buffer-subdata',
    readU32[0] === 202 && readU32[1] === 303 && readU32[2] === 404 && readU32[3] === 505);

  /* 3. Two VAOs isolating distinct vertex attributes & IBOs */
  const pSimple = linkProg(
    gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;layout(location=1) in vec3 aC;out vec3 vC;void main(){vC=aC;gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;in vec3 vC;out vec4 o;void main(){o=vec4(vC,1);}'
  );
  gl.useProgram(pSimple);
  const vaoA = gl.createVertexArray();
  gl.bindVertexArray(vaoA);
  check(CAT, 'is-vertex-array-true', gl.isVertexArray(vaoA) === true);
  const vboA = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, vboA);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([
    -1, -1, 1, 0, 0,  1, -1, 1, 0, 0,  -1, 1, 1, 0, 0,  1, 1, 1, 0, 0
  ]), gl.STATIC_DRAW);
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 20, 0);
  gl.enableVertexAttribArray(1);
  gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 20, 8);
  const iboA = gl.createBuffer();
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, iboA);
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint8Array([0, 1, 2, 2, 1, 3]), gl.STATIC_DRAW);

  const vaoB = gl.createVertexArray();
  gl.bindVertexArray(vaoB);
  const vboB = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, vboB);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([
    -1, -1, 0, 1, 0,  1, -1, 0, 1, 0,  -1, 1, 0, 1, 0,  1, 1, 0, 1, 0
  ]), gl.STATIC_DRAW);
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 20, 0);
  gl.enableVertexAttribArray(1);
  gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 20, 8);
  const iboB = gl.createBuffer();
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, iboB);
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint32Array([0, 1, 2, 2, 1, 3, 77]), gl.STATIC_DRAW);
  gl.bindVertexArray(null);

  gl.bindVertexArray(vaoA);
  gl.drawElements(gl.TRIANGLES, 6, gl.UNSIGNED_BYTE, 0);
  const pxA = readPx(gl, 32, 32);
  gl.bindVertexArray(vaoB);
  gl.drawRangeElements(gl.TRIANGLES, 0, 3, 6, gl.UNSIGNED_INT, 0);
  const pxB = readPx(gl, 32, 32);
  check(CAT, 'vao-isolation-and-uint8-uint32-ibo', pxA[0] > 240 && pxA[1] < 10 && pxB[1] > 240 && pxB[0] < 10);

  /* 4. OOB index guard (index 77 exceeds 4-vertex VBO) */
  gl.drawElements(gl.TRIANGLES, 3, gl.UNSIGNED_INT, 16);
  check(CAT, 'oob-index-invalid-operation', gl.getError() === gl.INVALID_OPERATION);
  gl.bindVertexArray(null);

  /* 5. mat4 instanced attributes (locations 1..4) rendered both offscreen & into Tile 1 */
  function drawMat4Instances(targetGl) {
    const pMatInst = linkProg(
      targetGl,
      [
        '#version 300 es',
        'layout(location=0) in vec2 aPos;',
        'layout(location=1) in mat4 aInstMat;',
        'layout(location=5) in vec3 aColor;',
        'out vec3 vColor;',
        'void main() {',
        '  vColor = aColor;',
        '  gl_Position = aInstMat * vec4(aPos, 0.0, 1.0);',
        '}'
      ].join('\n'),
      [
        '#version 300 es',
        'precision highp float;',
        'in vec3 vColor;',
        'out vec4 fragColor;',
        'void main() { fragColor = vec4(vColor, 1.0); }'
      ].join('\n')
    );
    targetGl.useProgram(pMatInst);
    const ivao = targetGl.createVertexArray();
    targetGl.bindVertexArray(ivao);
    const bladeVbo = targetGl.createBuffer();
    targetGl.bindBuffer(targetGl.ARRAY_BUFFER, bladeVbo);
    targetGl.bufferData(
      targetGl.ARRAY_BUFFER,
      new Float32Array([-0.14, -0.09, 0.24, 0.0, -0.14, 0.09]),
      targetGl.STATIC_DRAW
    );
    targetGl.enableVertexAttribArray(0);
    targetGl.vertexAttribPointer(0, 2, targetGl.FLOAT, false, 0, 0);

    const INST = 8;
    const matData = new Float32Array(INST * 16);
    const colData = new Float32Array(INST * 3);
    for (let i = 0; i < INST; ++i) {
      const ang = (i / INST) * Math.PI * 2.0;
      const ca = Math.cos(ang);
      const sa = Math.sin(ang);
      const tx = ca * 0.56;
      const ty = sa * 0.56;
      const base = i * 16;
      matData.set([
        ca, sa, 0, 0,
        -sa, ca, 0, 0,
        0, 0, 1, 0,
        tx, ty, 0, 1
      ], base);
      colData.set([
        0.25 + 0.70 * (0.5 + 0.5 * ca),
        0.45 + 0.50 * (0.5 + 0.5 * sa),
        0.92 - 0.35 * (0.5 + 0.5 * ca)
      ], i * 3);
    }

    const matBuf = targetGl.createBuffer();
    targetGl.bindBuffer(targetGl.ARRAY_BUFFER, matBuf);
    targetGl.bufferData(targetGl.ARRAY_BUFFER, matData, targetGl.STATIC_DRAW);
    for (let col = 0; col < 4; ++col) {
      const loc = 1 + col;
      targetGl.enableVertexAttribArray(loc);
      targetGl.vertexAttribPointer(loc, 4, targetGl.FLOAT, false, 64, col * 16);
      targetGl.vertexAttribDivisor(loc, 1);
    }

    const colBuf = targetGl.createBuffer();
    targetGl.bindBuffer(targetGl.ARRAY_BUFFER, colBuf);
    targetGl.bufferData(targetGl.ARRAY_BUFFER, colData, targetGl.STATIC_DRAW);
    targetGl.enableVertexAttribArray(5);
    targetGl.vertexAttribPointer(5, 3, targetGl.FLOAT, false, 0, 0);
    targetGl.vertexAttribDivisor(5, 1);

    targetGl.drawArraysInstanced(targetGl.TRIANGLES, 0, 3, INST);
    targetGl.bindVertexArray(null);
  }

  gl.clearColor(0, 0, 0, 1);
  gl.clear(gl.COLOR_BUFFER_BIT);
  drawMat4Instances(gl);
  const rightBlade = readPx(gl, 50, 32);
  const leftBlade = readPx(gl, 14, 32);
  const topBlade = readPx(gl, 32, 50);
  const centerHole = readPx(gl, 32, 32);
  check(CAT, 'mat4-instanced-right-blade', rightBlade[0] > 200);
  check(CAT, 'mat4-instanced-left-blade', leftBlade[2] > 200);
  check(CAT, 'mat4-instanced-top-blade', topBlade[1] > 200);
  check(CAT, 'mat4-instanced-hollow-center', centerHole[0] === 0 && centerHole[1] === 0);
  check(CAT, 'cat02-clean-gl-error', gl.getError() === gl.NO_ERROR);

  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  drawMat4Instances(mainGl);
  mainGl.disable(mainGl.SCISSOR_TEST);
}

/* =========================================================================
 * Category 3: GLSL ES 3.00 Macros, Bit/Pack Ops, texelFetch, dFdx/dFdy & std140 UBO (10 assertions)
 * ========================================================================= */
function runCat03Glsl3LanguageAndBuiltins(mainGl, mainQuadVao) {
  const CAT = 2;
  const c = mkCanvas(64, 64);
  const gl = c.getContext('webgl2', { antialias: false });
  const { vao } = createQuadVao(gl);

  const vsSrc = [
    '#version 300 es',
    'layout(location=0) in vec2 aP;',
    'out vec2 vUv;',
    'void main() {',
    '  vUv = aP * 0.5 + 0.5;',
    '  gl_Position = vec4(aP, 0.0, 1.0);',
    '}'
  ].join('\n');

  const fsSrc = [
    '#version 300 es',
    'precision highp float;',
    'precision highp int;',
    '#define GAIN_MACRO 2.0',
    '#define MAKE_RG(a, b) vec2((a), (b))',
    'const vec3 FOLD_VEC = vec3(3.0, 4.0, 0.0) * 0.2;', /* (0.6, 0.8, 0.0) */
    'struct BeamSpec { vec3 tint; float power; };',
    'uniform BeamSpec uBeam;',
    'uniform vec4 uArr[3];',
    'uniform sampler2D uLut;',
    'layout(std140) uniform ThemeBlock {',
    '  vec4 uBias;',
    '  float uScale;',
    '};',
    'in vec2 vUv;',
    'out vec4 fragColor;',
    'void main() {',
    '  uint bits = floatBitsToUint(0.5);',
    '  float roundTrip = uintBitsToFloat(bits);', /* exact 0.5 */
    '  uint packed = packUnorm2x16(MAKE_RG(0.25, 0.75));',
    '  vec2 unpacked = unpackUnorm2x16(packed);',
    '  vec4 fetched = texelFetch(uLut, ivec2(int(vUv.x * 3.99), int(vUv.y * 3.99)), 0);',
    '  float dudx = abs(dFdx(vUv.x)) * 64.0;', /* ~1.0 across 64px viewport */
    '  float dvdy = abs(dFdy(vUv.y)) * 64.0;', /* ~1.0 across 64px viewport */
    '  int idx = int(clamp(vUv.x * 3.0, 0.0, 2.0));',
    '  vec3 base = (uBeam.tint * uBeam.power * roundTrip * GAIN_MACRO) * 0.35',
    '            + fetched.rgb * 0.35',
    '            + uArr[idx].rgb * 0.15',
    '            + (uBias.rgb * uScale) * 0.15;',
    '  float derivCheck = clamp(0.5 * (dudx + dvdy), 0.0, 1.5);',
    '  fragColor = vec4(clamp(base * derivCheck + FOLD_VEC * 0.05 + vec3(unpacked * 0.05, 0.0), 0.0, 1.0), 1.0);',
    '}'
  ].join('\n');

  /* Dedicated precision verification shader for exact builtin checks */
  const fsVerify = [
    '#version 300 es',
    'precision highp float;',
    'precision highp int;',
    '#define MUL_TWO(x) ((x) * 2.0)',
    'const vec2 K_FOLD = vec2(cos(0.0), sin(0.0));',
    'struct LightUni { vec3 col; float scale; };',
    'uniform LightUni uLight;',
    'uniform vec4 uPal[2];',
    'uniform sampler2D uFetchTex;',
    'layout(std140) uniform StdBlk { vec4 uBlkCol; float uBlkGain; };',
    'in vec2 vUv;',
    'out vec4 o;',
    'void main() {',
    '  float rt = uintBitsToFloat(floatBitsToUint(0.25));',
    '  vec2 up = unpackUnorm2x16(packUnorm2x16(vec2(0.5, 1.0)));',
    '  float dx = abs(dFdx(vUv.x)) * 64.0;',
    '  float dy = abs(dFdy(vUv.y)) * 64.0;',
    '  vec4 tf = texelFetch(uFetchTex, ivec2(2, 1), 0);',
    '  if (vUv.x < 0.5 && vUv.y < 0.5) {',
    '    o = vec4(MUL_TWO(rt), up.x, K_FOLD.x, 1.0);', /* (0.5, 0.5, 1.0, 1.0) */
    '  } else if (vUv.x >= 0.5 && vUv.y < 0.5) {',
    '    o = vec4(dx * 0.5, dy * 0.5, tf.r, 1.0);', /* (~0.5, ~0.5, 0.8, 1.0) */
    '  } else if (vUv.x < 0.5 && vUv.y >= 0.5) {',
    '    o = vec4(uLight.col * uLight.scale + uPal[1].rgb, 1.0);',
    '  } else {',
    '    o = vec4(uBlkCol.rgb * uBlkGain, 1.0);',
    '  }',
    '}'
  ].join('\n');

  const pVer = linkProg(gl, vsSrc, fsVerify);
  gl.useProgram(pVer);

  const lutData = new Uint8Array(4 * 4 * 4);
  for (let i = 0; i < 16; ++i) lutData.set([20, 40, 60, 255], i * 4);
  lutData.set([204, 100, 255, 255], (1 * 4 + 2) * 4); /* texel (2, 1) R=204 (~0.8) */
  const lutTex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, lutTex);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 4, 4, 0, gl.RGBA, gl.UNSIGNED_BYTE, lutData);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);

  gl.uniform3f(gl.getUniformLocation(pVer, 'uLight.col'), 0.2, 0.3, 0.1);
  gl.uniform1f(gl.getUniformLocation(pVer, 'uLight.scale'), 2.0);
  gl.uniform4fv(gl.getUniformLocation(pVer, 'uPal[0]'), new Float32Array([
    0.0, 0.0, 0.0, 1.0,
    0.4, 0.1, 0.6, 1.0
  ]));

  const blkIdx = gl.getUniformBlockIndex(pVer, 'StdBlk');
  check(CAT, 'std140-block-index-valid', blkIdx !== gl.INVALID_INDEX);
  gl.uniformBlockBinding(pVer, blkIdx, 1);
  const blkSize = gl.getActiveUniformBlockParameter(pVer, blkIdx, gl.UNIFORM_BLOCK_DATA_SIZE);
  check(CAT, 'std140-block-data-size', blkSize >= 20);

  const align = gl.getParameter(gl.UNIFORM_BUFFER_OFFSET_ALIGNMENT) || 256;
  const uboBytes = new Uint8Array(align + 32);
  new Float32Array(uboBytes.buffer, align, 8).set([0.45, 0.25, 0.35, 1.0, 2.0, 0, 0, 0]);
  const ubo = gl.createBuffer();
  gl.bindBuffer(gl.UNIFORM_BUFFER, ubo);
  gl.bufferData(gl.UNIFORM_BUFFER, uboBytes, gl.STATIC_DRAW);
  gl.bindBufferRange(gl.UNIFORM_BUFFER, 1, ubo, align, 32);

  gl.bindVertexArray(vao);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

  const q00 = readPx(gl, 16, 16);
  const q10 = readPx(gl, 48, 16);
  const q01 = readPx(gl, 16, 48);
  const q11 = readPx(gl, 48, 48);

  check(CAT, 'macro-and-floatBitsToUint-roundtrip', Math.abs(q00[0] - 128) <= 4);
  check(CAT, 'packUnorm2x16-unpackUnorm2x16', Math.abs(q00[1] - 128) <= 4);
  check(CAT, 'const-trig-folding', q00[2] >= 250);
  check(CAT, 'dFdx-dFdy-screen-derivatives', Math.abs(q10[0] - 128) <= 16 && Math.abs(q10[1] - 128) <= 16);
  check(CAT, 'texelFetch-exact-integer-coord', Math.abs(q10[2] - 204) <= 4);
  check(CAT, 'struct-and-array-uniforms', Math.abs(q01[0] - 204) <= 5 && Math.abs(q01[1] - 179) <= 5 && Math.abs(q01[2] - 204) <= 5);
  check(CAT, 'std140-ubo-bindBufferRange-output', Math.abs(q11[0] - 230) <= 5 && Math.abs(q11[1] - 128) <= 5 && Math.abs(q11[2] - 179) <= 5);
  check(CAT, 'glsl3-clean-gl-error', gl.getError() === gl.NO_ERROR);

  /* Visual Tile 2 on main canvas */
  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  const pTile = linkProg(mainGl, vsSrc, fsSrc);
  mainGl.useProgram(pTile);
  const mTex = mainGl.createTexture();
  mainGl.bindTexture(mainGl.TEXTURE_2D, mTex);
  const mPixels = new Uint8Array(4 * 4 * 4);
  for (let y = 0; y < 4; ++y) {
    for (let x = 0; x < 4; ++x) {
      mPixels.set([40 + x * 55, 70 + y * 50, 220 - x * 35, 255], (y * 4 + x) * 4);
    }
  }
  mainGl.texImage2D(mainGl.TEXTURE_2D, 0, mainGl.RGBA, 4, 4, 0, mainGl.RGBA, mainGl.UNSIGNED_BYTE, mPixels);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_MIN_FILTER, mainGl.NEAREST);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_MAG_FILTER, mainGl.NEAREST);
  mainGl.uniform3f(mainGl.getUniformLocation(pTile, 'uBeam.tint'), 0.2, 0.85, 0.72);
  mainGl.uniform1f(mainGl.getUniformLocation(pTile, 'uBeam.power'), 1.15);
  mainGl.uniform4fv(mainGl.getUniformLocation(pTile, 'uArr[0]'), new Float32Array([
    0.95, 0.35, 0.45, 1.0,
    0.25, 0.90, 0.60, 1.0,
    0.35, 0.65, 1.00, 1.0
  ]));
  const mBlk = mainGl.getUniformBlockIndex(pTile, 'ThemeBlock');
  mainGl.uniformBlockBinding(pTile, mBlk, 0);
  const mUbo = mainGl.createBuffer();
  mainGl.bindBuffer(mainGl.UNIFORM_BUFFER, mUbo);
  mainGl.bufferData(mainGl.UNIFORM_BUFFER, new Float32Array([0.3, 0.6, 0.95, 1.0, 1.2, 0, 0, 0]), mainGl.STATIC_DRAW);
  mainGl.bindBufferBase(mainGl.UNIFORM_BUFFER, 0, mUbo);
  mainGl.bindVertexArray(mainQuadVao);
  mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);
  mainGl.disable(mainGl.SCISSOR_TEST);
}

/* =========================================================================
 * Category 4: Textures (texStorage2D/3D, 3D, 2DArray, CubeMap, sRGB, RGBA16F, Sampler) (10 assertions)
 * ========================================================================= */
function runCat04TexturesAndSamplers(mainGl, mainQuadVao) {
  const CAT = 3;
  const c = mkCanvas(64, 64);
  const gl = c.getContext('webgl2', { antialias: false });
  gl.getExtension('OES_texture_float_linear');
  const { vao } = createQuadVao(gl);
  gl.bindVertexArray(vao);

  const vs = '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vU;void main(){vU=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}';

  /* 1. texStorage2D immutability */
  const tImm = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, tImm);
  gl.texStorage2D(gl.TEXTURE_2D, 2, gl.RGBA8, 8, 8);
  check(CAT, 'texStorage2D-immutable-format',
    gl.getTexParameter(gl.TEXTURE_2D, gl.TEXTURE_IMMUTABLE_FORMAT) === true &&
    gl.getTexParameter(gl.TEXTURE_2D, gl.TEXTURE_IMMUTABLE_LEVELS) === 2);

  /* 2. TEXTURE_3D + texStorage3D */
  const t3d = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_3D, t3d);
  gl.texStorage3D(gl.TEXTURE_3D, 1, gl.RGBA8, 2, 2, 2);
  const vol = new Uint8Array(2 * 2 * 2 * 4);
  for (let i = 0; i < 4; ++i) vol.set([250, 30, 40, 255], i * 4);
  for (let i = 4; i < 8; ++i) vol.set([30, 220, 250, 255], i * 4);
  gl.texSubImage3D(gl.TEXTURE_3D, 0, 0, 0, 0, 2, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, vol);
  gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_WRAP_R, gl.CLAMP_TO_EDGE);
  const p3d = linkProg(gl, vs,
    '#version 300 es\nprecision highp float;precision highp sampler3D;in vec2 vU;uniform sampler3D uV;uniform float uW;out vec4 o;void main(){o=texture(uV,vec3(0.5,0.5,uW));}');
  gl.useProgram(p3d);
  gl.uniform1f(gl.getUniformLocation(p3d, 'uW'), 0.5);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const mid3d = readPx(gl, 16, 16);
  check(CAT, 'texture3d-linear-w-interpolation', mid3d[0] >= 110 && mid3d[0] <= 170 && mid3d[2] >= 110 && mid3d[2] <= 175);

  /* 3. TEXTURE_2D_ARRAY */
  const tArr = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D_ARRAY, tArr);
  gl.texStorage3D(gl.TEXTURE_2D_ARRAY, 1, gl.RGBA8, 2, 2, 2);
  gl.texSubImage3D(gl.TEXTURE_2D_ARRAY, 0, 0, 0, 0, 2, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, vol);
  gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
  const pArr = linkProg(gl, vs,
    '#version 300 es\nprecision highp float;precision highp sampler2DArray;in vec2 vU;uniform sampler2DArray uA;uniform float uL;out vec4 o;void main(){o=texture(uA,vec3(vU,uL));}');
  gl.useProgram(pArr);
  gl.uniform1f(gl.getUniformLocation(pArr, 'uL'), 0.0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const l0 = readPx(gl, 16, 16);
  gl.uniform1f(gl.getUniformLocation(pArr, 'uL'), 1.0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const l1 = readPx(gl, 16, 16);
  check(CAT, 'texture2d-array-layer0', l0[0] > 235 && l0[2] < 60);
  check(CAT, 'texture2d-array-layer1', l1[2] > 235 && l1[0] < 50);

  /* 4. TEXTURE_CUBE_MAP 6-face sampling */
  const tCube = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_CUBE_MAP, tCube);
  const cubeCols = [
    [255, 20, 20, 255], [20, 255, 20, 255], [20, 40, 255, 255],
    [255, 240, 20, 255], [255, 20, 240, 255], [20, 245, 245, 255]
  ];
  for (let f = 0; f < 6; ++f) {
    gl.texImage2D(gl.TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(cubeCols[f]));
  }
  gl.texParameteri(gl.TEXTURE_CUBE_MAP, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_CUBE_MAP, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
  const pCube = linkProg(gl, vs,
    '#version 300 es\nprecision highp float;in vec2 vU;uniform samplerCube uC;uniform vec3 uD;out vec4 o;void main(){o=texture(uC,uD);}');
  gl.useProgram(pCube);
  gl.uniform3f(gl.getUniformLocation(pCube, 'uD'), 1, 0, 0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const cx = readPx(gl, 8, 8);
  gl.uniform3f(gl.getUniformLocation(pCube, 'uD'), 0, 0, -1);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const cnz = readPx(gl, 8, 8);
  check(CAT, 'cubemap-posX-and-negZ', cx[0] > 240 && cnz[1] > 230 && cnz[2] > 230);

  /* 5. SRGB8_ALPHA8 hardware decode */
  const p2d = linkProg(gl, vs,
    '#version 300 es\nprecision highp float;in vec2 vU;uniform sampler2D uT;out vec4 o;void main(){o=texture(uT,vU);}');
  gl.useProgram(p2d);
  const tSrgb = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, tSrgb);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.SRGB8_ALPHA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([128, 128, 128, 255]));
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const srgbVal = readPx(gl, 8, 8)[0];
  check(CAT, 'srgb8-alpha8-hardware-linearize', srgbVal >= 45 && srgbVal <= 65);

  /* 6. RGBA16F float linear filtering + Sampler object override */
  const tF16 = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, tF16);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, 2, 1, 0, gl.RGBA, gl.FLOAT,
    new Float32Array([0.0, 0.2, 1.0, 1.0,  1.0, 0.8, 0.0, 1.0]));
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const nearMid = readPx(gl, 33, 16)[0];
  check(CAT, 'rgba16f-nearest-sharp', nearMid > 240 || nearMid < 15);

  const smp = gl.createSampler();
  check(CAT, 'is-sampler-object', gl.isSampler(smp) === true);
  gl.samplerParameteri(smp, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.samplerParameteri(smp, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.samplerParameteri(smp, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.samplerParameteri(smp, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  gl.bindSampler(0, smp);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const linMid = readPx(gl, 32, 16)[0];
  check(CAT, 'rgba16f-sampler-linear-override', linMid >= 95 && linMid <= 165);
  gl.bindSampler(0, null);
  gl.deleteSampler(smp);
  check(CAT, 'cat04-clean-gl-error', gl.getError() === gl.NO_ERROR);

  /* Visual Tile 3: CubeMap reflection sphere + 3D volume ring */
  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  const mCube = mainGl.createTexture();
  mainGl.bindTexture(mainGl.TEXTURE_CUBE_MAP, mCube);
  for (let f = 0; f < 6; ++f) {
    mainGl.texImage2D(mainGl.TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, mainGl.RGBA, 1, 1, 0, mainGl.RGBA, mainGl.UNSIGNED_BYTE, new Uint8Array(cubeCols[f]));
  }
  mainGl.texParameteri(mainGl.TEXTURE_CUBE_MAP, mainGl.TEXTURE_MIN_FILTER, mainGl.LINEAR);
  mainGl.texParameteri(mainGl.TEXTURE_CUBE_MAP, mainGl.TEXTURE_MAG_FILTER, mainGl.LINEAR);
  const pTile = linkProg(mainGl, vs, [
    '#version 300 es',
    'precision highp float;',
    'in vec2 vU;',
    'uniform samplerCube uC;',
    'out vec4 o;',
    'void main() {',
    '  vec2 p = vU * 2.0 - 1.0;',
    '  float r2 = dot(p, p);',
    '  if (r2 < 0.72) {',
    '    vec3 n = normalize(vec3(p, sqrt(0.72 - r2)));',
    '    o = vec4(texture(uC, n).rgb * (0.45 + 0.65 * n.z), 1.0);',
    '  } else {',
    '    float srgbRamp = pow(vU.x, 2.2);',
    '    o = vec4(0.08 + 0.35 * srgbRamp, 0.22 + 0.45 * vU.y, 0.38 + 0.45 * srgbRamp, 1.0);',
    '  }',
    '}'
  ].join('\n'));
  mainGl.useProgram(pTile);
  mainGl.bindVertexArray(mainQuadVao);
  mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);
  mainGl.disable(mainGl.SCISSOR_TEST);
}

/* =========================================================================
 * Category 5: PixelStore Unpack/Pack Subrects & PBOs (9 assertions)
 * ========================================================================= */
function runCat05PixelStoreAndPbo(mainGl, mainQuadVao) {
  const CAT = 4;
  const c = mkCanvas(32, 32);
  const gl = c.getContext('webgl2', { antialias: false });
  const { vao } = createQuadVao(gl);
  gl.bindVertexArray(vao);
  const p2d = linkProg(gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vU;void main(){vU=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;in vec2 vU;uniform sampler2D uT;out vec4 o;void main(){o=texture(uT,vU);}');
  gl.useProgram(p2d);

  const tex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, tex);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);

  /* 1. UNPACK_FLIP_Y_WEBGL */
  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 2, 0, gl.RGBA, gl.UNSIGNED_BYTE,
    new Uint8Array([255, 10, 20, 255,  20, 30, 250, 255]));
  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  check(CAT, 'unpack-flip-y-top-and-bottom', readPx(gl, 16, 28)[0] > 240 && readPx(gl, 16, 4)[2] > 235);

  /* 2. UNPACK_PREMULTIPLY_ALPHA_WEBGL */
  gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, true);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE,
    new Uint8Array([200, 120, 60, 128]));
  gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const pm = readPx(gl, 16, 16);
  check(CAT, 'unpack-premultiply-alpha', Math.abs(pm[0] - 100) <= 3 && Math.abs(pm[1] - 60) <= 3 && Math.abs(pm[2] - 30) <= 3);

  /* 3. UNPACK_ROW_LENGTH, UNPACK_SKIP_PIXELS, UNPACK_SKIP_ROWS */
  const subSrc = new Uint8Array(6 * 5 * 4);
  subSrc.set([42, 218, 174, 255], (3 * 6 + 2) * 4);
  gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 6);
  gl.pixelStorei(gl.UNPACK_SKIP_PIXELS, 2);
  gl.pixelStorei(gl.UNPACK_SKIP_ROWS, 3);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, subSrc);
  gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
  gl.pixelStorei(gl.UNPACK_SKIP_PIXELS, 0);
  gl.pixelStorei(gl.UNPACK_SKIP_ROWS, 0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const upPx = readPx(gl, 8, 8);
  check(CAT, 'unpack-row-length-skip-pixels-rows', upPx[0] === 42 && upPx[1] === 218 && upPx[2] === 174);

  /* 4. PACK_ROW_LENGTH, PACK_SKIP_PIXELS, PACK_SKIP_ROWS */
  const packBuf = new Uint8Array(8 * 4 * 4);
  gl.pixelStorei(gl.PACK_ROW_LENGTH, 8);
  gl.pixelStorei(gl.PACK_SKIP_PIXELS, 5);
  gl.pixelStorei(gl.PACK_SKIP_ROWS, 2);
  gl.readPixels(8, 8, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, packBuf);
  gl.pixelStorei(gl.PACK_ROW_LENGTH, 0);
  gl.pixelStorei(gl.PACK_SKIP_PIXELS, 0);
  gl.pixelStorei(gl.PACK_SKIP_ROWS, 0);
  const pOff = (2 * 8 + 5) * 4;
  check(CAT, 'pack-row-length-skip-pixels-rows', packBuf[pOff] === 42 && packBuf[pOff + 1] === 218 && packBuf[pOff + 2] === 174);

  /* 5. PIXEL_UNPACK_BUFFER PBO upload + PBO ArrayBufferView conflict guard */
  const pboUp = gl.createBuffer();
  gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER, pboUp);
  gl.bufferData(gl.PIXEL_UNPACK_BUFFER, new Uint8Array([0, 0, 0, 0,  0, 0, 0, 0,  77, 195, 240, 255]), gl.STATIC_DRAW);
  /* ArrayBufferView upload while PBO bound must emit INVALID_OPERATION */
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(4));
  check(CAT, 'pbo-unpack-view-conflict-guard', gl.getError() === gl.INVALID_OPERATION);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, 8);
  gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER, null);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const pboPx = readPx(gl, 8, 8);
  check(CAT, 'pbo-unpack-offset-upload', pboPx[0] === 77 && pboPx[1] === 195 && pboPx[2] === 240);

  /* 6. PIXEL_PACK_BUFFER PBO readPixels + ArrayBufferView conflict guard */
  const pboPk = gl.createBuffer();
  gl.bindBuffer(gl.PIXEL_PACK_BUFFER, pboPk);
  gl.bufferData(gl.PIXEL_PACK_BUFFER, 32, gl.DYNAMIC_READ);
  gl.readPixels(8, 8, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(4));
  check(CAT, 'pbo-pack-view-conflict-guard', gl.getError() === gl.INVALID_OPERATION);
  gl.readPixels(8, 8, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, 12);
  const pkRead = new Uint8Array(4);
  gl.getBufferSubData(gl.PIXEL_PACK_BUFFER, 12, pkRead);
  gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null);
  check(CAT, 'pbo-pack-offset-readback', pkRead[0] === 77 && pkRead[1] === 195 && pkRead[2] === 240);
  check(CAT, 'cat05-clean-gl-error', gl.getError() === gl.NO_ERROR);

  /* Visual Tile 4: PBO-uploaded 16x16 procedural plasma tile on mainGl */
  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  const plasma = new Uint8Array(16 + 16 * 16 * 4);
  for (let y = 0; y < 16; ++y) {
    for (let x = 0; x < 16; ++x) {
      const w = 0.5 + 0.5 * Math.sin(x * 0.55 + y * 0.45);
      const off = 16 + (y * 16 + x) * 4;
      plasma[off] = Math.round(30 + 180 * w);
      plasma[off + 1] = Math.round(140 + 95 * (1.0 - w));
      plasma[off + 2] = Math.round(190 + 60 * w);
      plasma[off + 3] = 255;
    }
  }
  const mPbo = mainGl.createBuffer();
  mainGl.bindBuffer(mainGl.PIXEL_UNPACK_BUFFER, mPbo);
  mainGl.bufferData(mainGl.PIXEL_UNPACK_BUFFER, plasma, mainGl.STATIC_DRAW);
  const mTex = mainGl.createTexture();
  mainGl.bindTexture(mainGl.TEXTURE_2D, mTex);
  mainGl.texImage2D(mainGl.TEXTURE_2D, 0, mainGl.RGBA, 16, 16, 0, mainGl.RGBA, mainGl.UNSIGNED_BYTE, 16);
  mainGl.bindBuffer(mainGl.PIXEL_UNPACK_BUFFER, null);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_MIN_FILTER, mainGl.LINEAR);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_MAG_FILTER, mainGl.LINEAR);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_WRAP_S, mainGl.CLAMP_TO_EDGE);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_WRAP_T, mainGl.CLAMP_TO_EDGE);
  const pTile = linkProg(mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vU;void main(){vU=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;in vec2 vU;uniform sampler2D uT;out vec4 o;void main(){o=texture(uT,vU);}');
  mainGl.useProgram(pTile);
  mainGl.bindVertexArray(mainQuadVao);
  mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);
  mainGl.disable(mainGl.SCISSOR_TEST);
}

/* =========================================================================
 * Category 6: FBOs, MRT, clearBufferfv/iv/uiv, 4x MSAA Blit & Feedback Guard (9 assertions)
 * ========================================================================= */
function runCat06FboMrtMsaaBlit(mainGl, mainQuadVao) {
  const CAT = 5;
  const c = mkCanvas(64, 64);
  const gl = c.getContext('webgl2', { antialias: false });
  const { vao } = createQuadVao(gl);
  gl.bindVertexArray(vao);

  /* 1. MRT drawBuffers + clearBufferfv */
  const fbo = gl.createFramebuffer();
  gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
  const t0 = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, t0);
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 32, 32);
  const t1 = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, t1);
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 32, 32);
  gl.bindTexture(gl.TEXTURE_2D, null);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, t0, 0);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT1, gl.TEXTURE_2D, t1, 0);
  check(CAT, 'mrt-fbo-complete', gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE);

  gl.viewport(0, 0, 32, 32);
  gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1]);
  gl.clearBufferfv(gl.COLOR, 0, new Float32Array([0.1, 0.8, 0.2, 1.0]));
  gl.clearBufferfv(gl.COLOR, 1, new Float32Array([0.8, 0.2, 0.9, 1.0]));
  gl.readBuffer(gl.COLOR_ATTACHMENT0);
  const clr0 = readPx(gl, 8, 8);
  gl.readBuffer(gl.COLOR_ATTACHMENT1);
  const clr1 = readPx(gl, 8, 8);
  check(CAT, 'clearBufferfv-per-attachment', clr0[1] > 190 && clr1[0] > 190 && clr1[2] > 215);

  const pMrt = linkProg(gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;layout(location=0) out vec4 c0;layout(location=1) out vec4 c1;void main(){c0=vec4(0.95,0.45,0.15,1);c1=vec4(0.15,0.75,0.95,1);}');
  gl.useProgram(pMrt);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  gl.readBuffer(gl.COLOR_ATTACHMENT0);
  const m0 = readPx(gl, 16, 16);
  gl.readBuffer(gl.COLOR_ATTACHMENT1);
  const m1 = readPx(gl, 16, 16);
  check(CAT, 'mrt-shader-dual-outputs', m0[0] > 230 && m1[2] > 230);

  /* 2. Feedback loop INVALID_OPERATION */
  const pSample = linkProg(gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vU;void main(){vU=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;in vec2 vU;uniform sampler2D uT;out vec4 o;void main(){o=texture(uT,vU);}');
  gl.useProgram(pSample);
  gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
  gl.bindTexture(gl.TEXTURE_2D, t0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  check(CAT, 'fbo-feedback-loop-invalid-operation', gl.getError() === gl.INVALID_OPERATION);
  gl.bindTexture(gl.TEXTURE_2D, null);

  /* 3. Integer attachments: clearBufferiv (RGBA32I) & clearBufferuiv (RGBA32UI) */
  const intFbo = gl.createFramebuffer();
  gl.bindFramebuffer(gl.FRAMEBUFFER, intFbo);
  const tInt = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, tInt);
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA32I, 8, 8);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tInt, 0);
  gl.clearBufferiv(gl.COLOR, 0, new Int32Array([-42, 1337, -7, 1]));
  const iOut = new Int32Array(4);
  gl.readPixels(2, 2, 1, 1, gl.RGBA_INTEGER, gl.INT, iOut);
  check(CAT, 'clearBufferiv-rgba32i-readback', iOut[0] === -42 && iOut[1] === 1337 && iOut[2] === -7);

  const tUint = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, tUint);
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA32UI, 8, 8);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tUint, 0);
  gl.clearBufferuiv(gl.COLOR, 0, new Uint32Array([9001, 42, 777, 255]));
  const uOut = new Uint32Array(4);
  gl.readPixels(2, 2, 1, 1, gl.RGBA_INTEGER, gl.UNSIGNED_INT, uOut);
  check(CAT, 'clearBufferuiv-rgba32ui-readback', uOut[0] === 9001 && uOut[1] === 42 && uOut[2] === 777);

  /* 4. 4x MSAA renderbufferStorageMultisample + blitFramebuffer */
  const msFbo = gl.createFramebuffer();
  gl.bindFramebuffer(gl.FRAMEBUFFER, msFbo);
  const msRbo = gl.createRenderbuffer();
  gl.bindRenderbuffer(gl.RENDERBUFFER, msRbo);
  gl.renderbufferStorageMultisample(gl.RENDERBUFFER, 4, gl.RGBA8, 32, 32);
  check(CAT, 'msaa-renderbuffer-samples-ge-4', gl.getRenderbufferParameter(gl.RENDERBUFFER, gl.RENDERBUFFER_SAMPLES) >= 4);
  gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, msRbo);
  gl.viewport(0, 0, 32, 32);
  gl.clearColor(0.05, 0.10, 0.18, 1.0);
  gl.clear(gl.COLOR_BUFFER_BIT);
  const pSolid = linkProg(gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP*0.7,0,1);}',
    '#version 300 es\nprecision highp float;out vec4 o;void main(){o=vec4(0.18,0.92,0.68,1);}');
  gl.useProgram(pSolid);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

  const resFbo = gl.createFramebuffer();
  gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, resFbo);
  const resTex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, resTex);
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 32, 32);
  gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, resTex, 0);
  gl.bindFramebuffer(gl.READ_FRAMEBUFFER, msFbo);
  gl.blitFramebuffer(0, 0, 32, 32, 0, 0, 32, 32, gl.COLOR_BUFFER_BIT, gl.NEAREST);
  gl.invalidateFramebuffer(gl.READ_FRAMEBUFFER, [gl.COLOR_ATTACHMENT0]);
  gl.bindFramebuffer(gl.FRAMEBUFFER, resFbo);
  const msPx = readPx(gl, 16, 16);
  check(CAT, 'msaa-blit-resolve-pixel', msPx[1] > 220 && msPx[2] > 160);
  check(CAT, 'cat06-clean-gl-error', gl.getError() === gl.NO_ERROR);

  /* Visual Tile 5 on mainGl: Render 4x MSAA rotated diamond into offscreen MSAA FBO & blit directly onto main canvas tile! */
  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  const r = tileRectGl(CAT);
  const tileMsFbo = mainGl.createFramebuffer();
  mainGl.bindFramebuffer(mainGl.FRAMEBUFFER, tileMsFbo);
  const tileMsRbo = mainGl.createRenderbuffer();
  mainGl.bindRenderbuffer(mainGl.RENDERBUFFER, tileMsRbo);
  mainGl.renderbufferStorageMultisample(mainGl.RENDERBUFFER, 4, mainGl.RGBA8, r.innerW, r.innerH);
  mainGl.framebufferRenderbuffer(mainGl.FRAMEBUFFER, mainGl.COLOR_ATTACHMENT0, mainGl.RENDERBUFFER, tileMsRbo);
  mainGl.disable(mainGl.SCISSOR_TEST);
  mainGl.viewport(0, 0, r.innerW, r.innerH);
  mainGl.clearColor(0.05, 0.09, 0.17, 1.0);
  mainGl.clear(mainGl.COLOR_BUFFER_BIT);
  const pDiamond = linkProg(mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vP;void main(){vP=aP;gl_Position=vec4(aP,0,1);}',
    [
      '#version 300 es',
      'precision highp float;',
      'in vec2 vP;',
      'out vec4 o;',
      'void main() {',
      '  float d = abs(vP.x) + abs(vP.y);',
      '  float ring = smoothstep(0.92, 0.88, d) - smoothstep(0.54, 0.50, d);',
      '  float core = smoothstep(0.36, 0.32, length(vP));',
      '  vec3 c = vec3(0.06, 0.11, 0.20) + ring * vec3(0.14, 0.84, 0.66) + core * vec3(0.95, 0.68, 0.22);',
      '  o = vec4(c, 1.0);',
      '}'
    ].join('\n'));
  mainGl.useProgram(pDiamond);
  mainGl.bindVertexArray(mainQuadVao);
  mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);

  const tileResFbo = mainGl.createFramebuffer();
  mainGl.bindFramebuffer(mainGl.DRAW_FRAMEBUFFER, tileResFbo);
  const tileResTex = mainGl.createTexture();
  mainGl.bindTexture(mainGl.TEXTURE_2D, tileResTex);
  mainGl.texStorage2D(mainGl.TEXTURE_2D, 1, mainGl.RGBA8, r.innerW, r.innerH);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_MIN_FILTER, mainGl.LINEAR);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_MAG_FILTER, mainGl.LINEAR);
  mainGl.framebufferTexture2D(mainGl.DRAW_FRAMEBUFFER, mainGl.COLOR_ATTACHMENT0, mainGl.TEXTURE_2D, tileResTex, 0);
  mainGl.bindFramebuffer(mainGl.READ_FRAMEBUFFER, tileMsFbo);
  mainGl.blitFramebuffer(0, 0, r.innerW, r.innerH, 0, 0, r.innerW, r.innerH, mainGl.COLOR_BUFFER_BIT, mainGl.NEAREST);

  mainGl.bindFramebuffer(mainGl.FRAMEBUFFER, null);
  mainGl.enable(mainGl.SCISSOR_TEST);
  mainGl.viewport(r.innerX, r.innerY, r.innerW, r.innerH);
  mainGl.scissor(r.innerX, r.innerY, r.innerW, r.innerH);
  const pBlitQuad = linkProg(mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vU;void main(){vU=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;in vec2 vU;uniform sampler2D uT;out vec4 o;void main(){o=texture(uT,vU);}');
  mainGl.useProgram(pBlitQuad);
  mainGl.activeTexture(mainGl.TEXTURE0);
  mainGl.bindTexture(mainGl.TEXTURE_2D, tileResTex);
  mainGl.bindVertexArray(mainQuadVao);
  mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);
  mainGl.disable(mainGl.SCISSOR_TEST);
}

/* =========================================================================
 * Category 7: Transform Feedback, Occlusion Queries & Fence Sync (9 assertions)
 * ========================================================================= */
async function runCat07TransformFeedbackQueriesSync(mainGl) {
  const CAT = 6;
  const c = mkCanvas(64, 64);
  const gl = c.getContext('webgl2', { antialias: false, depth: true });

  /* 1. Transform Feedback INTERLEAVED_ATTRIBS + RASTERIZER_DISCARD + pause/resume */
  const xprog = linkProg(
    gl,
    '#version 300 es\nlayout(location=0) in vec2 aIn;out vec2 vOut;void main(){vOut=vec2(aIn.x*2.0+1.0, aIn.y*3.0-1.0);gl_Position=vec4(0,0,0,1);}',
    '#version 300 es\nprecision highp float;out vec4 o;void main(){o=vec4(1);}',
    (p) => gl.transformFeedbackVaryings(p, ['vOut'], gl.INTERLEAVED_ATTRIBS)
  );
  const varyingInfo = gl.getTransformFeedbackVarying(xprog, 0);
  check(CAT, 'xfb-varying-reflection', varyingInfo !== null && varyingInfo.name === 'vOut' && varyingInfo.type === gl.FLOAT_VEC2);

  gl.useProgram(xprog);
  const xVao = gl.createVertexArray();
  gl.bindVertexArray(xVao);
  const xIn = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, xIn);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([
    1, 2,  3, 4,  5, 6,
    10, 10,  20, 20,  30, 30
  ]), gl.STATIC_DRAW);
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);

  const tf = gl.createTransformFeedback();
  gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, tf);
  check(CAT, 'is-transform-feedback', gl.isTransformFeedback(tf) === true);
  const xOut = gl.createBuffer();
  gl.bindBuffer(gl.TRANSFORM_FEEDBACK_BUFFER, xOut);
  gl.bufferData(gl.TRANSFORM_FEEDBACK_BUFFER, 12 * 4, gl.DYNAMIC_READ);
  gl.bindBufferBase(gl.TRANSFORM_FEEDBACK_BUFFER, 0, xOut);

  const qPrim = gl.createQuery();
  gl.clearColor(0, 0, 0, 1);
  gl.clear(gl.COLOR_BUFFER_BIT);
  gl.enable(gl.RASTERIZER_DISCARD);
  gl.beginQuery(gl.TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN, qPrim);
  gl.beginTransformFeedback(gl.TRIANGLES);
  gl.drawArrays(gl.TRIANGLES, 0, 3); /* writes 1 triangle (3 vec2s) */
  gl.pauseTransformFeedback();
  gl.drawArrays(gl.TRIANGLES, 0, 3); /* paused -> ignored by XFB */
  gl.resumeTransformFeedback();
  gl.drawArrays(gl.TRIANGLES, 3, 3); /* writes 2nd triangle (3 vec2s) */
  gl.endTransformFeedback();
  gl.endQuery(gl.TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN);
  gl.disable(gl.RASTERIZER_DISCARD);
  gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, null);

  check(CAT, 'rasterizer-discard-kept-fb-black', readPx(gl, 16, 16)[0] === 0);
  const captured = new Float32Array(12);
  gl.getBufferSubData(gl.TRANSFORM_FEEDBACK_BUFFER, 0, captured);
  check(CAT, 'xfb-interleaved-and-pause-resume',
    captured[0] === 3 && captured[1] === 5 &&
    captured[6] === 21 && captured[7] === 29 &&
    captured[10] === 61 && captured[11] === 89);

  /* 2. Occlusion queries ANY_SAMPLES_PASSED & CONSERVATIVE */
  const { vao } = createQuadVao(gl);
  gl.bindVertexArray(vao);
  const pDepth = linkProg(gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;uniform float uZ;void main(){gl_Position=vec4(aP,uZ,1);}',
    '#version 300 es\nprecision highp float;out vec4 o;void main(){o=vec4(0.2,0.8,0.5,1);}');
  gl.useProgram(pDepth);
  gl.enable(gl.DEPTH_TEST);
  gl.depthFunc(gl.LESS);
  gl.clearDepth(1.0);
  gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

  const qVis = gl.createQuery();
  const qOcc = gl.createQuery();
  gl.uniform1f(gl.getUniformLocation(pDepth, 'uZ'), -0.4);
  gl.beginQuery(gl.ANY_SAMPLES_PASSED, qVis);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  gl.endQuery(gl.ANY_SAMPLES_PASSED);

  gl.uniform1f(gl.getUniformLocation(pDepth, 'uZ'), 0.4);
  gl.beginQuery(gl.ANY_SAMPLES_PASSED_CONSERVATIVE, qOcc);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  gl.endQuery(gl.ANY_SAMPLES_PASSED_CONSERVATIVE);

  /* 3. Fence Sync */
  const sync = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0);
  check(CAT, 'is-sync-true', gl.isSync(sync) === true);
  gl.waitSync(sync, 0, gl.TIMEOUT_IGNORED);
  const waitRes = gl.clientWaitSync(sync, gl.SYNC_FLUSH_COMMANDS_BIT, 1000000);
  check(CAT, 'fence-sync-signaled',
    (waitRes === gl.ALREADY_SIGNALED || waitRes === gl.CONDITION_SATISFIED) &&
    gl.getSyncParameter(sync, gl.SYNC_STATUS) === gl.SIGNALED);
  gl.deleteSync(sync);

  gl.finish();
  await new Promise((r) => setTimeout(r, 0));
  check(CAT, 'xfb-primitives-written-eq-2', Number(gl.getQueryParameter(qPrim, gl.QUERY_RESULT)) === 2);
  check(CAT, 'occlusion-query-visible-vs-occluded',
    Number(gl.getQueryParameter(qVis, gl.QUERY_RESULT)) >= 1 &&
    Number(gl.getQueryParameter(qOcc, gl.QUERY_RESULT)) === 0);
  check(CAT, 'cat07-clean-gl-error', gl.getError() === gl.NO_ERROR);

  /* Visual Tile 6 on mainGl: GPU Transform-Feedback-generated spiral ribbon rendered from XFB output buffer! */
  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  const N_VERTS = 48;
  const pXfbSpiral = linkProg(
    mainGl,
    [
      '#version 300 es',
      'layout(location=0) in float aT;',
      'out vec2 vPos;',
      'out vec3 vCol;',
      'void main() {',
      '  float r = 0.16 + 0.68 * aT;',
      '  float ang = aT * 14.0;',
      '  vPos = vec2(cos(ang) * r, sin(ang) * r);',
      '  vCol = vec3(0.20 + 0.75 * aT, 0.92 - 0.35 * aT, 0.65 + 0.35 * sin(ang));',
      '  gl_Position = vec4(0.0, 0.0, 0.0, 1.0);',
      '}'
    ].join('\n'),
    '#version 300 es\nprecision highp float;out vec4 o;void main(){o=vec4(1);}',
    (p) => mainGl.transformFeedbackVaryings(p, ['vPos', 'vCol'], mainGl.INTERLEAVED_ATTRIBS)
  );
  mainGl.useProgram(pXfbSpiral);
  const tArr = new Float32Array(N_VERTS);
  for (let i = 0; i < N_VERTS; ++i) tArr[i] = i / (N_VERTS - 1);
  const tVao = mainGl.createVertexArray();
  mainGl.bindVertexArray(tVao);
  const tBuf = mainGl.createBuffer();
  mainGl.bindBuffer(mainGl.ARRAY_BUFFER, tBuf);
  mainGl.bufferData(mainGl.ARRAY_BUFFER, tArr, mainGl.STATIC_DRAW);
  mainGl.enableVertexAttribArray(0);
  mainGl.vertexAttribPointer(0, 1, mainGl.FLOAT, false, 0, 0);

  const mTf = mainGl.createTransformFeedback();
  mainGl.bindTransformFeedback(mainGl.TRANSFORM_FEEDBACK, mTf);
  const spiralOut = mainGl.createBuffer();
  mainGl.bindBuffer(mainGl.TRANSFORM_FEEDBACK_BUFFER, spiralOut);
  mainGl.bufferData(mainGl.TRANSFORM_FEEDBACK_BUFFER, N_VERTS * 5 * 4, mainGl.DYNAMIC_COPY);
  mainGl.bindBufferBase(mainGl.TRANSFORM_FEEDBACK_BUFFER, 0, spiralOut);
  mainGl.enable(mainGl.RASTERIZER_DISCARD);
  mainGl.beginTransformFeedback(mainGl.POINTS);
  mainGl.drawArrays(mainGl.POINTS, 0, N_VERTS);
  mainGl.endTransformFeedback();
  mainGl.disable(mainGl.RASTERIZER_DISCARD);

  const spiralVerts = new Float32Array(N_VERTS * 5);
  mainGl.getBufferSubData(mainGl.TRANSFORM_FEEDBACK_BUFFER, 0, spiralVerts);
  mainGl.bindBufferBase(mainGl.TRANSFORM_FEEDBACK_BUFFER, 0, null);
  mainGl.bindBuffer(mainGl.TRANSFORM_FEEDBACK_BUFFER, null);
  mainGl.bindTransformFeedback(mainGl.TRANSFORM_FEEDBACK, null);
  mainGl.deleteTransformFeedback(mTf);

  const pDrawLine = linkProg(
    mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;layout(location=1) in vec3 aC;out vec3 vC;void main(){vC=aC;gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;in vec3 vC;out vec4 o;void main(){o=vec4(vC,1);}'
  );
  const pDrawPts = linkProg(
    mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;layout(location=1) in vec3 aC;out vec3 vC;void main(){vC=aC;gl_Position=vec4(aP,0,1);gl_PointSize=5.0;}',
    '#version 300 es\nprecision highp float;in vec3 vC;out vec4 o;void main(){o=vec4(vC,1);}'
  );
  const dVao = mainGl.createVertexArray();
  mainGl.bindVertexArray(dVao);
  const drawSpiralVbo = mainGl.createBuffer();
  mainGl.bindBuffer(mainGl.ARRAY_BUFFER, drawSpiralVbo);
  mainGl.bufferData(mainGl.ARRAY_BUFFER, spiralVerts, mainGl.STATIC_DRAW);
  mainGl.enableVertexAttribArray(0);
  mainGl.vertexAttribPointer(0, 2, mainGl.FLOAT, false, 20, 0);
  mainGl.enableVertexAttribArray(1);
  mainGl.vertexAttribPointer(1, 3, mainGl.FLOAT, false, 20, 8);
  mainGl.useProgram(pDrawLine);
  mainGl.drawArrays(mainGl.LINE_STRIP, 0, N_VERTS);
  mainGl.useProgram(pDrawPts);
  mainGl.drawArrays(mainGl.POINTS, 0, N_VERTS);
  mainGl.bindVertexArray(null);
  mainGl.disable(mainGl.SCISSOR_TEST);
}

/* =========================================================================
 * Category 8: Depth32F Shadow Compare, Stencil Masking & Blend Min/Max/Separate (9 assertions)
 * ========================================================================= */
function runCat08DepthShadowStencilBlend(mainGl, mainQuadVao, gl) {
  const CAT = 7;
  mainGl.flush();
  gl.viewport(0, 0, 64, 64);
  const { vao } = createQuadVao(gl);
  gl.bindVertexArray(vao);

  /* 1. DEPTH_COMPONENT32F + sampler2DShadow hardware compare */
  const dTex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, dTex);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH_COMPONENT32F, 1, 1, 0, gl.DEPTH_COMPONENT, gl.FLOAT, new Float32Array([0.5]));
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_FUNC, gl.LEQUAL);

  const pShadow = linkProg(gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;precision highp sampler2DShadow;uniform sampler2DShadow uS;uniform float uRef;out vec4 o;void main(){float lit=texture(uS,vec3(0.5,0.5,uRef));o=vec4(lit,lit,lit,1.0);}');
  gl.useProgram(pShadow);
  gl.uniform1f(gl.getUniformLocation(pShadow, 'uRef'), 0.25);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  check(CAT, 'shadow-compare-lit-ref', readPx(gl, 16, 16)[0] > 240);
  gl.uniform1f(gl.getUniformLocation(pShadow, 'uRef'), 0.75);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  check(CAT, 'shadow-compare-occluded-ref', readPx(gl, 16, 16)[0] < 15);

  /* 2. Scissored hardware stencil masking */
  const pCol = linkProg(gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;uniform vec4 uC;out vec4 o;void main(){o=uC;}');
  gl.useProgram(pCol);
  const locC = gl.getUniformLocation(pCol, 'uC');
  gl.enable(gl.STENCIL_TEST);
  gl.clearColor(0, 0, 0, 1);
  gl.clearStencil(0);
  gl.clear(gl.COLOR_BUFFER_BIT | gl.STENCIL_BUFFER_BIT);
  gl.enable(gl.SCISSOR_TEST);
  gl.scissor(16, 16, 32, 32);
  gl.stencilFunc(gl.ALWAYS, 3, 0xFF);
  gl.stencilOp(gl.KEEP, gl.KEEP, gl.REPLACE);
  gl.colorMask(false, false, false, false);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  gl.disable(gl.SCISSOR_TEST);
  gl.colorMask(true, true, true, true);
  gl.stencilFunc(gl.EQUAL, 3, 0xFF);
  gl.stencilOp(gl.KEEP, gl.KEEP, gl.KEEP);
  gl.uniform4f(locC, 0.1, 0.9, 0.4, 1.0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  gl.disable(gl.STENCIL_TEST);
  check(CAT, 'stencil-inside-window-lit', readPx(gl, 32, 32)[1] > 220);
  check(CAT, 'stencil-outside-window-masked', readPx(gl, 6, 6)[1] === 0);

  /* 3. GL_MIN & GL_MAX blend equations */
  gl.clearColor(0.30, 0.70, 0.50, 1.0);
  gl.clear(gl.COLOR_BUFFER_BIT);
  gl.enable(gl.BLEND);
  gl.blendEquation(gl.MAX);
  gl.blendFunc(gl.ONE, gl.ONE);
  gl.uniform4f(locC, 0.80, 0.20, 0.60, 1.0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const maxPx = readPx(gl, 16, 16);
  check(CAT, 'blend-equation-gl-max',
    Math.abs(maxPx[0] - 204) <= 4 && Math.abs(maxPx[1] - 179) <= 4 && Math.abs(maxPx[2] - 153) <= 4);

  gl.blendEquation(gl.MIN);
  gl.uniform4f(locC, 0.40, 0.25, 0.90, 1.0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const minPx = readPx(gl, 16, 16);
  check(CAT, 'blend-equation-gl-min',
    Math.abs(minPx[0] - 102) <= 4 && Math.abs(minPx[1] - 64) <= 4 && Math.abs(minPx[2] - 153) <= 4);

  /* 4. Separate RGB/Alpha blending */
  gl.clearColor(0.20, 0.40, 0.60, 0.20);
  gl.clear(gl.COLOR_BUFFER_BIT);
  gl.blendEquationSeparate(gl.FUNC_ADD, gl.MAX);
  gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE);
  gl.uniform4f(locC, 1.0, 0.0, 0.0, 0.50);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const sepPx = readPx(gl, 16, 16);
  gl.disable(gl.BLEND);
  check(CAT, 'blend-func-and-equation-separate-rgb', Math.abs(sepPx[0] - 153) <= 5 && Math.abs(sepPx[1] - 51) <= 5);
  check(CAT, 'blend-func-and-equation-separate-alpha', Math.abs(sepPx[3] - 128) <= 5);
  check(CAT, 'cat08-clean-gl-error', gl.getError() === gl.NO_ERROR);

  /* Visual Tile 7 on mainGl: Shadow-mapped lit sphere with Depth32F sampler2DShadow */
  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  const mDepth = mainGl.createTexture();
  mainGl.bindTexture(mainGl.TEXTURE_2D, mDepth);
  const smap = new Float32Array(32 * 32);
  for (let y = 0; y < 32; ++y) {
    for (let x = 0; x < 32; ++x) {
      const dx = (x / 31.0) * 2.0 - 1.0;
      const dy = (y / 31.0) * 2.0 - 1.0;
      smap[y * 32 + x] = (dx * dx + dy * dy < 0.34) ? 0.38 : 0.92;
    }
  }
  mainGl.texImage2D(mainGl.TEXTURE_2D, 0, mainGl.DEPTH_COMPONENT32F, 32, 32, 0, mainGl.DEPTH_COMPONENT, mainGl.FLOAT, smap);
  mainGl.texParameteri(mainGl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, mainGl.NEAREST);
  mainGl.texParameteri(mainGl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, mainGl.NEAREST);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_WRAP_S, mainGl.CLAMP_TO_EDGE);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_WRAP_T, mainGl.CLAMP_TO_EDGE);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_COMPARE_MODE, mainGl.COMPARE_REF_TO_TEXTURE);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_COMPARE_FUNC, mainGl.LEQUAL);
  const pTile = linkProg(mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vU;void main(){vU=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',
    [
      '#version 300 es',
      'precision highp float;',
      'precision highp sampler2DShadow;',
      'in vec2 vU;',
      'uniform sampler2DShadow uS;',
      'out vec4 o;',
      'void main() {',
      '  vec2 p = vU * 2.0 - 1.0;',
      '  vec2 sp = p - vec2(-0.18, 0.22);',
      '  float r2 = dot(sp, sp);',
      '  if (r2 < 0.24) {',
      '    vec3 n = normalize(vec3(sp / 0.49, sqrt(1.0 - r2 / 0.24)));',
      '    float d = max(dot(n, normalize(vec3(-0.5, 0.7, 0.8))), 0.0);',
      '    o = vec4(vec3(0.18, 0.78, 0.96) * (0.25 + 0.85 * d), 1.0);',
      '  } else {',
      '    float sh = texture(uS, vec3(vU - vec2(0.16, -0.14), 0.60));',
      '    vec3 flr = vec3(0.20, 0.34, 0.50) * (0.32 + 0.68 * sh);',
      '    o = vec4(flr, 1.0);',
      '  }',
      '}'
    ].join('\n'));
  mainGl.useProgram(pTile);
  mainGl.bindVertexArray(mainQuadVao);
  mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);
  mainGl.disable(mainGl.SCISSOR_TEST);
}

/* =========================================================================
 * Category 9: DOM Media Uploads (ImageData, 2D, WebGL, ImageBitmap) & PNG/JPEG Export (9 assertions)
 * ========================================================================= */
async function runCat09DomMediaAndExport(mainGl, mainQuadVao) {
  const CAT = 8;
  const c = mkCanvas(48, 36);
  const gl = c.getContext('webgl2', { preserveDrawingBuffer: true, antialias: false });
  const { vao } = createQuadVao(gl);
  gl.bindVertexArray(vao);
  const p2d = linkProg(gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vU;void main(){vU=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;in vec2 vU;uniform sampler2D uT;out vec4 o;void main(){o=texture(uT,vU);}');
  gl.useProgram(p2d);

  const tex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, tex);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);

  /* 1. ImageData -> texImage2D */
  const imgData = new ImageData(4, 4);
  for (let i = 0; i < 16; ++i) imgData.data.set([235, 85, 35, 255], i * 4);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, imgData);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const pxId = readPx(gl, 12, 12);
  check(CAT, 'imagedata-texImage2D', Math.abs(pxId[0] - 235) <= 2 && Math.abs(pxId[1] - 85) <= 2);

  /* 2. 2D <canvas> -> texImage2D */
  const c2d = mkCanvas(8, 8);
  const ctx2d = c2d.getContext('2d');
  ctx2d.fillStyle = '#18c97e';
  ctx2d.fillRect(0, 0, 8, 8);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, c2d);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const px2d = readPx(gl, 12, 12);
  check(CAT, 'canvas2d-texImage2D', Math.abs(px2d[0] - 0x18) <= 3 && Math.abs(px2d[1] - 0xc9) <= 3);

  /* 3. WebGL <canvas> -> texImage2D */
  const c3d = mkCanvas(8, 8);
  const sgl = c3d.getContext('webgl2', { preserveDrawingBuffer: true, antialias: false });
  sgl.clearColor(0.65, 0.25, 0.92, 1.0);
  sgl.clear(sgl.COLOR_BUFFER_BIT);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, c3d);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const px3d = readPx(gl, 12, 12);
  check(CAT, 'webgl-canvas-texImage2D', Math.abs(px3d[0] - 166) <= 4 && Math.abs(px3d[2] - 235) <= 4);

  /* 4. createImageBitmap -> texImage2D */
  const bmpSeed = new ImageData(4, 4);
  for (let i = 0; i < 16; ++i) bmpSeed.data.set([40, 175, 245, 255], i * 4);
  const bmp = await createImageBitmap(bmpSeed);
  check(CAT, 'createImageBitmap-dimensions', bmp !== null && bmp.width === 4 && bmp.height === 4);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, bmp);
  bmp.close();
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  const pxBmp = readPx(gl, 12, 12);
  check(CAT, 'imagebitmap-texImage2D', Math.abs(pxBmp[0] - 40) <= 3 && Math.abs(pxBmp[2] - 245) <= 3);

  /* 5. toDataURL('image/png') & toDataURL('image/jpeg', 0.9) */
  const b64ToBytes = (b64) => {
    const s = atob(b64);
    const out = new Uint8Array(s.length);
    for (let i = 0; i < s.length; ++i) out[i] = s.charCodeAt(i);
    return out;
  };
  const pngUrl = c.toDataURL('image/png');
  check(CAT, 'toDataURL-png-prefix', pngUrl.startsWith('data:image/png;base64,'));
  const pngBytes = b64ToBytes(pngUrl.slice('data:image/png;base64,'.length));
  const pngW = (pngBytes[16] << 24) | (pngBytes[17] << 16) | (pngBytes[18] << 8) | pngBytes[19];
  const pngH = (pngBytes[20] << 24) | (pngBytes[21] << 16) | (pngBytes[22] << 8) | pngBytes[23];
  check(CAT, 'toDataURL-png-signature-and-ihdr',
    pngBytes[0] === 0x89 && pngBytes[1] === 0x50 && pngW === 48 && pngH === 36);

  const jpgUrl = c.toDataURL('image/jpeg', 0.9);
  const jpgBytes = jpgUrl.startsWith('data:image/jpeg;base64,')
    ? b64ToBytes(jpgUrl.slice('data:image/jpeg;base64,'.length))
    : new Uint8Array(0);
  check(CAT, 'toDataURL-jpeg-soi-eoi',
    jpgBytes.length > 64 &&
    jpgBytes[0] === 0xFF && jpgBytes[1] === 0xD8 &&
    jpgBytes[jpgBytes.length - 2] === 0xFF && jpgBytes[jpgBytes.length - 1] === 0xD9);
  check(CAT, 'cat09-clean-gl-error', gl.getError() === gl.NO_ERROR);

  /* Visual Tile 8 on mainGl: 2x2 mosaic uploaded from real 2D <canvas> & ImageData sources */
  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  const mosaic2d = mkCanvas(64, 64);
  const mctx = mosaic2d.getContext('2d');
  mctx.fillStyle = '#eb5523'; mctx.fillRect(0, 0, 32, 32);
  mctx.fillStyle = '#18c97e'; mctx.fillRect(32, 0, 32, 32);
  mctx.fillStyle = '#a640eb'; mctx.fillRect(0, 32, 32, 32);
  mctx.fillStyle = '#28aff5'; mctx.fillRect(32, 32, 32, 32);
  mctx.strokeStyle = '#0b1324'; mctx.lineWidth = 3;
  mctx.strokeRect(2, 2, 60, 60);
  mctx.beginPath(); mctx.moveTo(32, 0); mctx.lineTo(32, 64); mctx.moveTo(0, 32); mctx.lineTo(64, 32); mctx.stroke();

  const mTex = mainGl.createTexture();
  mainGl.bindTexture(mainGl.TEXTURE_2D, mTex);
  mainGl.texImage2D(mainGl.TEXTURE_2D, 0, mainGl.RGBA, mainGl.RGBA, mainGl.UNSIGNED_BYTE, mosaic2d);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_MIN_FILTER, mainGl.LINEAR);
  mainGl.texParameteri(mainGl.TEXTURE_2D, mainGl.TEXTURE_MAG_FILTER, mainGl.LINEAR);
  const pTile = linkProg(mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vU;void main(){vU=vec2(aP.x*0.5+0.5,0.5-aP.y*0.5);gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;in vec2 vU;uniform sampler2D uT;out vec4 o;void main(){o=texture(uT,vU);}');
  mainGl.useProgram(pTile);
  mainGl.bindVertexArray(mainQuadVao);
  mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);
  mainGl.disable(mainGl.SCISSOR_TEST);
}

/* =========================================================================
 * Category 10: Extensions Catalog, Debug Info/Shaders & Context Loss/Restore (10 assertions)
 * ========================================================================= */
async function runCat10ExtensionsAndContextLoss(mainGl, mainQuadVao) {
  const CAT = 9;
  const c1 = mkCanvas(24, 24);
  const gl1 = c1.getContext('webgl', { antialias: false });
  const c2 = mkCanvas(32, 32);
  const gl2 = c2.getContext('webgl2', { antialias: false });

  const exts1 = gl1.getSupportedExtensions() || [];
  const exts2 = gl2.getSupportedExtensions() || [];
  check(CAT, 'supported-extensions-nonempty', exts1.length >= 8 && exts2.length >= 4);
  check(CAT, 'unknown-extension-returns-null', gl2.getExtension('WEBGL_nonexistent_test_ext') === null);

  let idOk = true;
  for (const name of exts1) {
    const a = gl1.getExtension(name);
    const b = gl1.getExtension(name);
    if (!a || a !== b) idOk = false;
  }
  for (const name of exts2) {
    const a = gl2.getExtension(name);
    const b = gl2.getExtension(name);
    if (!a || a !== b) idOk = false;
  }
  check(CAT, 'extension-object-caching-identity', idOk);

  const dbgInfo = gl2.getExtension('WEBGL_debug_renderer_info');
  const vendor = dbgInfo ? gl2.getParameter(dbgInfo.UNMASKED_VENDOR_WEBGL) : '';
  const renderer = dbgInfo ? gl2.getParameter(dbgInfo.UNMASKED_RENDERER_WEBGL) : '';
  check(CAT, 'debug-renderer-info-strings',
    dbgInfo !== null && typeof vendor === 'string' && vendor.length > 0 &&
    typeof renderer === 'string' && renderer.length > 0);

  const dbgShaders = gl2.getExtension('WEBGL_debug_shaders');
  let transSrc = '';
  if (dbgShaders) {
    const sh = gl2.createShader(gl2.VERTEX_SHADER);
    gl2.shaderSource(sh, '#version 300 es\nvoid main(){gl_Position=vec4(0,0,0,1);}');
    gl2.compileShader(sh);
    transSrc = dbgShaders.getTranslatedShaderSource(sh);
    gl2.deleteShader(sh);
  }
  check(CAT, 'debug-shaders-translated-source', dbgShaders !== null && typeof transSrc === 'string' && transSrc.length > 0);

  /* WEBGL_lose_context + webglcontextlost / webglcontextrestored lifecycle */
  let lostEvCount = 0;
  let restoredEvCount = 0;
  let lostCancelable = false;
  c2.addEventListener('webglcontextlost', (ev) => {
    lostCancelable = ev.cancelable === true && (ev instanceof WebGLContextEvent);
    ev.preventDefault();
    lostEvCount += 1;
  });
  c2.addEventListener('webglcontextrestored', (ev) => {
    if (ev instanceof WebGLContextEvent) restoredEvCount += 1;
  });

  const loseExt = gl2.getExtension('WEBGL_lose_context');
  check(CAT, 'webgl-lose-context-present', loseExt !== null);
  loseExt.loseContext();
  await new Promise((r) => setTimeout(r, 0));

  check(CAT, 'context-lost-state-and-event',
    gl2.isContextLost() === true && lostEvCount === 1 && lostCancelable);
  const firstLostErr = gl2.getError();
  const secondLostErr = gl2.getError();
  check(CAT, 'context-lost-error-latched-once',
    firstLostErr === gl2.CONTEXT_LOST_WEBGL && secondLostErr === gl2.NO_ERROR);

  loseExt.restoreContext();
  await new Promise((r) => setTimeout(r, 0));
  check(CAT, 'context-restored-state-and-event',
    gl2.isContextLost() === false && restoredEvCount === 1);

  gl2.clearColor(0.12, 0.88, 0.56, 1.0);
  gl2.clear(gl2.COLOR_BUFFER_BIT);
  const recPx = readPx(gl2, 16, 16);
  check(CAT, 'post-restore-draw-verified', recPx[1] > 210 && gl2.getError() === gl2.NO_ERROR);

  /* Visual Tile 9 on mainGl: Post-restore emerald concentric recovery pulse */
  drawTileChrome(mainGl, CAT, catStats[CAT].failures.length === 0);
  const pTile = linkProg(mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vP;void main(){vP=aP;gl_Position=vec4(aP,0,1);}',
    [
      '#version 300 es',
      'precision highp float;',
      'in vec2 vP;',
      'out vec4 o;',
      'void main() {',
      '  float r = length(vP);',
      '  float waves = 0.5 + 0.5 * cos(r * 22.0);',
      '  float mask = smoothstep(0.92, 0.15, r);',
      '  vec3 col = mix(vec3(0.06, 0.14, 0.24), vec3(0.16, 0.94, 0.66), waves * mask);',
      '  o = vec4(col, 1.0);',
      '}'
    ].join('\n'));
  mainGl.useProgram(pTile);
  mainGl.bindVertexArray(mainQuadVao);
  mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);
  mainGl.disable(mainGl.SCISSOR_TEST);
}

async function main() {
  const canvas = document.getElementById('webgl-canvas');
  const badge = document.getElementById('gate-badge');
  const hudSummary = document.getElementById('hud-summary');
  const catGrid = document.getElementById('cat-grid');

  syncMainCanvasBacking(canvas);

  const mainGl = canvas.getContext('webgl2', {
    alpha: false,
    depth: true,
    stencil: true,
    antialias: true,
    preserveDrawingBuffer: true
  });
  const shadowBenchGl = mkCanvas(64, 64).getContext('webgl2', {
    stencil: true,
    depth: true,
    antialias: false
  });

  mainGl.viewport(0, 0, CANVAS_W, CANVAS_H);
  mainGl.clearColor(0.043, 0.075, 0.141, 1.0);
  mainGl.clear(mainGl.COLOR_BUFFER_BIT | mainGl.DEPTH_BUFFER_BIT | mainGl.STENCIL_BUFFER_BIT);

  const { vao: mainQuadVao } = createQuadVao(mainGl);
  const solidProg = linkProg(
    mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;void main(){gl_Position=vec4(aP,0,1);}',
    '#version 300 es\nprecision highp float;uniform vec4 uColor;out vec4 o;void main(){o=uColor;}'
  );

  runCat01ContextAndMutex(mainGl, mainQuadVao, solidProg);
  runCat02BuffersVaoInstancingOob(mainGl);
  runCat03Glsl3LanguageAndBuiltins(mainGl, mainQuadVao);
  runCat04TexturesAndSamplers(mainGl, mainQuadVao);
  runCat05PixelStoreAndPbo(mainGl, mainQuadVao);
  runCat06FboMrtMsaaBlit(mainGl, mainQuadVao);
  await runCat07TransformFeedbackQueriesSync(mainGl);
  runCat08DepthShadowStencilBlend(mainGl, mainQuadVao, shadowBenchGl);
  await runCat09DomMediaAndExport(mainGl, mainQuadVao);
  await runCat10ExtensionsAndContextLoss(mainGl, mainQuadVao);

  mainGl.bindFramebuffer(mainGl.FRAMEBUFFER, null);
  mainGl.disable(mainGl.SCISSOR_TEST);
  mainGl.viewport(0, 0, CANVAS_W, CANVAS_H);

  /* Verify all 10 rendered visual tiles on the visible canvas contain non-dark rendered pixels */
  let tilesRenderedOk = 0;
  for (let t = 0; t < 10; ++t) {
    const r = tileRectGl(t);
    const cx = r.innerX + Math.floor(r.innerW * 0.5);
    const cy = r.innerY + Math.floor(r.innerH * 0.5);
    const pMid = readPx(mainGl, cx, cy);
    const pOff = readPx(mainGl, r.innerX + Math.floor(r.innerW * 0.72), r.innerY + Math.floor(r.innerH * 0.5));
    const maxCh = Math.max(pMid[0], pMid[1], pMid[2], pOff[0], pOff[1], pOff[2]);
    if (maxCh > 35) tilesRenderedOk += 1;
  }

  const glErr = mainGl.getError();
  const dataUrl = canvas.toDataURL('image/png');
  const dataUrlOk = typeof dataUrl === 'string' && dataUrl.startsWith('data:image/png;base64,') && dataUrl.length > 2048;

  const categoriesPassed = catStats.filter((c) => c.failures.length === 0 && c.total > 0).length;
  const categoryBreakdown = {};
  catGrid.innerHTML = '';
  for (const c of catStats) {
    const catOk = c.failures.length === 0 && c.passed === c.total;
    categoryBreakdown[c.id] = {
      passed: c.passed,
      total: c.total,
      ok: catOk,
      failures: c.failures
    };
    const pill = document.createElement('div');
    pill.className = 'cat-pill ' + (catOk ? 'ok' : 'err');
    pill.innerHTML =
      '<span class="cat-name">' + c.short + '</span>' +
      '<span class="cat-count">' + c.passed + '/' + c.total + '</span>';
    catGrid.appendChild(pill);
  }

  const ok = Boolean(
    glErr === 0 &&
    categoriesPassed === 10 &&
    totalAssertions >= 80 &&
    totalPassed === totalAssertions &&
    tilesRenderedOk === 10 &&
    dataUrlOk
  );

  hudSummary.textContent =
    categoriesPassed + '/10 cats · ' + totalPassed + '/' + totalAssertions + ' assertions · glErr=' + glErr;
  badge.textContent = ok ? 'PASS' : 'FAIL';
  badge.className = 'badge ' + (ok ? 'pass' : 'fail');

  const gate = {
    gate: 'WEBGL_SUBGROUP_GATE',
    project: '01-khronos-webgl2-conformance',
    ok: ok,
    glError: glErr,
    subtestsPassed: totalPassed,
    subtestsTotal: totalAssertions,
    metrics: {
      categoriesPassed: categoriesPassed,
      categoriesTotal: 10,
      tilesRenderedOk: tilesRenderedOk,
      renderer: mainGl.getParameter(mainGl.RENDERER),
      version: mainGl.getParameter(mainGl.VERSION),
      categories: categoryBreakdown
    },
    dataUrlOk: dataUrlOk
  };

  window.__WEBGL_GATE__ = gate;
  console.log(JSON.stringify(gate));

  /* =========================================================================
   * Real-Time 60 FPS Dynamic 10-Tile Dashboard Renderer (4x MSAA + Retina DPR)
   * ========================================================================= */
  const liveShaderProg = linkProg(
    mainGl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vP;void main(){vP=aP;gl_Position=vec4(aP,0.0,1.0);}',
    [
      '#version 300 es',
      'precision highp float;',
      'in vec2 vP;',
      'uniform float uTime;',
      'uniform int uTile;',
      'uniform float uAspect;',
      'out vec4 o;',
      'void main() {',
      '  vec2 p = vec2(vP.x * uAspect, vP.y);',
      '  float r = length(p);',
      '  float a = atan(p.y, p.x);',
      '  vec3 col = vec3(0.05, 0.09, 0.17);',
      '  if (uTile == 0) {',
      '    vec2 q = sign(vP);',
      '    float idx = (q.x > 0.0 ? 1.0 : 0.0) + (q.y > 0.0 ? 2.0 : 0.0);',
      '    float pulse = 0.78 + 0.22 * sin(uTime * 2.4 + idx * 1.57);',
      '    vec3 base = idx < 0.5 ? vec3(0.10, 0.78, 0.62) : (idx < 1.5 ? vec3(0.18, 0.58, 0.92) : (idx < 2.5 ? vec3(0.56, 0.36, 0.94) : vec3(0.95, 0.64, 0.16)));',
      '    float gap = smoothstep(0.03, 0.06, min(abs(vP.x), abs(vP.y)));',
      '    col = mix(col, base * pulse, gap);',
      '  } else if (uTile == 2) {',
      '    float w1 = sin(p.x * 5.0 + uTime * 2.2) * cos(p.y * 5.0 - uTime * 1.7);',
      '    float w2 = sin(r * 9.0 - uTime * 3.1);',
      '    col = vec3(0.22 + 0.35 * w1, 0.56 + 0.35 * w2, 0.86 - 0.28 * w1);',
      '  } else if (uTile == 3) {',
      '    if (r < 0.78) {',
      '      vec3 n = normalize(vec3(p / 0.78, sqrt(max(0.0, 1.0 - dot(p, p) / 0.6084))));',
      '      float cs = cos(uTime * 1.2), sn = sin(uTime * 1.2);',
      '      vec3 nr = vec3(n.x * cs - n.z * sn, n.y, n.x * sn + n.z * cs);',
      '      vec3 env = 0.5 + 0.5 * cos(nr * 3.2 + vec3(0.0, 2.1, 4.2));',
      '      float spec = pow(max(dot(n, normalize(vec3(0.45, 0.6, 0.7))), 0.0), 28.0);',
      '      float edge = smoothstep(0.78, 0.75, r);',
      '      col = mix(col, env * (0.35 + 0.7 * n.z) + vec3(spec * 0.7), edge);',
      '    } else {',
      '      col = vec3(0.08 + 0.18 * (vP.x * 0.5 + 0.5), 0.16 + 0.20 * (vP.y * 0.5 + 0.5), 0.34);',
      '    }',
      '  } else if (uTile == 4) {',
      '    vec2 gv = floor((vP * 0.5 + 0.5) * 6.0);',
      '    float h = 0.5 + 0.5 * sin(gv.x * 1.4 + gv.y * 1.9 + uTime * 2.8);',
      '    col = mix(vec3(0.10, 0.32, 0.58), vec3(0.18, 0.90, 0.72), h);',
      '  } else if (uTile == 5) {',
      '    float gear = 0.52 + 0.14 * cos(a * 8.0 + uTime * 2.4);',
      '    float d = r - gear;',
      '    float fw = max(fwidth(d), 0.008);',
      '    float mask = 1.0 - smoothstep(-fw, fw, d);',
      '    float hole = smoothstep(-fw, fw, r - 0.18);',
      '    vec3 gcol = mix(vec3(0.95, 0.52, 0.18), vec3(1.0, 0.84, 0.32), 0.5 + 0.5 * sin(a * 3.0 - uTime));',
      '    col = mix(col, gcol, mask * hole);',
      '  } else if (uTile == 6) {',
      '    float waveY = 0.48 * sin(vP.x * 3.6 - uTime * 3.4) * cos(vP.x * 1.2 + uTime);',
      '    float dist = abs(vP.y - waveY);',
      '    float glow = exp(-dist * 10.0);',
      '    float core = 1.0 - smoothstep(0.02, 0.045, dist);',
      '    col += vec3(0.18, 0.74, 0.98) * glow * 0.8 + vec3(0.85, 0.96, 1.0) * core;',
      '  } else if (uTile == 7) {',
      '    vec2 lp = vec2(0.45 * cos(uTime * 1.5), 0.38 * sin(uTime * 1.5));',
      '    float occl = length(p - vec2(0.0, 0.05)) < 0.28 ? 1.0 : 0.0;',
      '    vec2 toC = normalize(vec2(0.0, 0.05) - lp);',
      '    float sh = (dot(normalize(p - lp), toC) > 0.92 && length(p - lp) > length(vec2(0.0, 0.05) - lp)) ? 0.28 : 1.0;',
      '    float fall = 1.0 / (1.0 + 2.4 * dot(p - lp, p - lp));',
      '    col = occl > 0.5 ? vec3(0.32, 0.78, 0.96) : vec3(0.75, 0.82, 0.92) * fall * sh;',
      '  } else if (uTile == 8) {',
      '    float ring = abs(r - (0.46 + 0.06 * sin(uTime * 2.0)));',
      '    float sweep = 0.5 + 0.5 * sin(a * 3.0 - uTime * 2.6);',
      '    col = mix(vec3(0.08, 0.16, 0.30), vec3(0.96, 0.42, 0.68), exp(-ring * 11.0) * (0.4 + 0.6 * sweep));',
      '  } else {',
      '    float waves = 0.5 + 0.5 * cos(r * 22.0 - uTime * 4.2);',
      '    float mask = smoothstep(0.92, 0.12, r);',
      '    col = mix(vec3(0.06, 0.14, 0.24), vec3(0.16, 0.94, 0.66), waves * mask);',
      '  }',
      '  o = vec4(col, 1.0);',
      '}'
    ].join('\n')
  );

  /* Live hardware-instanced 3D turbine for Tile 1 (4x MSAA geometric triangles!) */
  const instTileProg = linkProg(
    mainGl,
    [
      '#version 300 es',
      'layout(location=0) in vec2 aPos;',
      'layout(location=1) in mat4 aInstMat;',
      'layout(location=5) in vec3 aColor;',
      'out vec3 vColor;',
      'void main() {',
      '  vColor = aColor;',
      '  gl_Position = aInstMat * vec4(aPos, 0.0, 1.0);',
      '}'
    ].join('\n'),
    '#version 300 es\nprecision highp float;in vec3 vColor;out vec4 o;void main(){o=vec4(vColor,1.0);}'
  );
  const instVao = mainGl.createVertexArray();
  mainGl.bindVertexArray(instVao);
  const instBladeVbo = mainGl.createBuffer();
  mainGl.bindBuffer(mainGl.ARRAY_BUFFER, instBladeVbo);
  mainGl.bufferData(mainGl.ARRAY_BUFFER, new Float32Array([-0.16, -0.10, 0.28, 0.0, -0.16, 0.10]), mainGl.STATIC_DRAW);
  mainGl.enableVertexAttribArray(0);
  mainGl.vertexAttribPointer(0, 2, mainGl.FLOAT, false, 0, 0);

  const LIVE_INST = 10;
  const liveMatData = new Float32Array(LIVE_INST * 16);
  const liveColData = new Float32Array(LIVE_INST * 3);
  for (let i = 0; i < LIVE_INST; ++i) {
    const a = (i / LIVE_INST) * Math.PI * 2.0;
    liveColData.set([0.30 + 0.65 * (0.5 + 0.5 * Math.cos(a)), 0.50 + 0.45 * (0.5 + 0.5 * Math.sin(a)), 0.95], i * 3);
  }
  const liveMatBuf = mainGl.createBuffer();
  mainGl.bindBuffer(mainGl.ARRAY_BUFFER, liveMatBuf);
  mainGl.bufferData(mainGl.ARRAY_BUFFER, liveMatData.byteLength, mainGl.DYNAMIC_DRAW);
  for (let col = 0; col < 4; ++col) {
    mainGl.enableVertexAttribArray(1 + col);
    mainGl.vertexAttribPointer(1 + col, 4, mainGl.FLOAT, false, 64, col * 16);
    mainGl.vertexAttribDivisor(1 + col, 1);
  }
  const liveColBuf = mainGl.createBuffer();
  mainGl.bindBuffer(mainGl.ARRAY_BUFFER, liveColBuf);
  mainGl.bufferData(mainGl.ARRAY_BUFFER, liveColData, mainGl.STATIC_DRAW);
  mainGl.enableVertexAttribArray(5);
  mainGl.vertexAttribPointer(5, 3, mainGl.FLOAT, false, 0, 0);
  mainGl.vertexAttribDivisor(5, 1);
  mainGl.bindVertexArray(null);

  const uLiveTime = mainGl.getUniformLocation(liveShaderProg, 'uTime');
  const uLiveTile = mainGl.getUniformLocation(liveShaderProg, 'uTile');
  const uLiveAspect = mainGl.getUniformLocation(liveShaderProg, 'uAspect');

  let paused = false;
  let animTime = 0;
  let lastTs = performance.now();
  const btnToggle = document.getElementById('btn-toggle');
  if (btnToggle) {
    btnToggle.addEventListener('click', () => {
      paused = !paused;
      btnToggle.textContent = paused ? 'Resume' : 'Pause';
    });
  }
  window.addEventListener('resize', () => {
    syncMainCanvasBacking(canvas);
  });

  function renderAnimatedDashboard(now) {
    const dt = Math.min(0.05, Math.max(0, (now - lastTs) * 0.001));
    lastTs = now;
    if (!paused) animTime += dt;

    syncMainCanvasBacking(canvas);
    mainGl.bindFramebuffer(mainGl.FRAMEBUFFER, null);
    mainGl.disable(mainGl.SCISSOR_TEST);
    mainGl.viewport(0, 0, CANVAS_W, CANVAS_H);
    mainGl.clearColor(0.043, 0.075, 0.141, 1.0);
    mainGl.clear(mainGl.COLOR_BUFFER_BIT | mainGl.DEPTH_BUFFER_BIT | mainGl.STENCIL_BUFFER_BIT);

    for (let t = 0; t < 10; ++t) {
      const catOk = catStats[t].failures.length === 0;
      drawTileChrome(mainGl, t, catOk);
      const r = tileRectGl(t);
      const aspect = r.innerW / Math.max(1, r.innerH);

      if (t === 1) {
        for (let i = 0; i < LIVE_INST; ++i) {
          const ang = (i / LIVE_INST) * Math.PI * 2.0 + animTime * 1.65;
          const rad = 0.54 + 0.08 * Math.sin(animTime * 2.5 + i);
          const ca = Math.cos(ang), sa = Math.sin(ang);
          const sx = 1.0 / Math.max(0.5, aspect);
          liveMatData.set([
            ca * sx, sa, 0, 0,
            -sa * sx, ca, 0, 0,
            0, 0, 1, 0,
            Math.cos(ang) * rad * sx, Math.sin(ang) * rad, 0, 1
          ], i * 16);
        }
        mainGl.bindBuffer(mainGl.ARRAY_BUFFER, liveMatBuf);
        mainGl.bufferSubData(mainGl.ARRAY_BUFFER, 0, liveMatData);
        mainGl.useProgram(instTileProg);
        mainGl.bindVertexArray(instVao);
        mainGl.drawArraysInstanced(mainGl.TRIANGLES, 0, 3, LIVE_INST);
      } else {
        mainGl.useProgram(liveShaderProg);
        mainGl.uniform1f(uLiveTime, animTime);
        mainGl.uniform1i(uLiveTile, t);
        mainGl.uniform1f(uLiveAspect, aspect);
        mainGl.bindVertexArray(mainQuadVao);
        mainGl.drawArrays(mainGl.TRIANGLE_STRIP, 0, 4);
      }
    }
    mainGl.disable(mainGl.SCISSOR_TEST);
    hudSummary.textContent =
      categoriesPassed + '/10 cats · ' + totalPassed + '/' + totalAssertions +
      ' assertions · 4x MSAA · DPR=' + CURRENT_DPR.toFixed(2) + ' (' + CANVAS_W + 'x' + CANVAS_H + ')';
    requestAnimationFrame(renderAnimatedDashboard);
  }
  requestAnimationFrame(renderAnimatedDashboard);
}

main().catch((err) => {
  const badge = document.getElementById('gate-badge');
  if (badge) {
    badge.textContent = 'FAIL';
    badge.className = 'badge fail';
  }
  const failGate = {
    gate: 'WEBGL_SUBGROUP_GATE',
    project: '01-khronos-webgl2-conformance',
    ok: false,
    glError: -1,
    subtestsPassed: totalPassed,
    subtestsTotal: Math.max(totalAssertions, 80),
    metrics: { error: String((err && err.stack) || err) },
    dataUrlOk: false
  };
  window.__WEBGL_GATE__ = failGate;
  console.log(JSON.stringify(failGate));
});
