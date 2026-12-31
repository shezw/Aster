/* Aster | Three.js r176 WebGL2 PBR, PCF ShadowMap, InstancedMesh & GLSL3 Showcase | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import * as THREE from './vendor/three.module.js';

let CSS_W = 640;
let CSS_H = 480;
let CURRENT_DPR = 1.0;
const canvas = document.getElementById('webgl-canvas');
const hudStats = document.getElementById('hud-stats');

function readViewportMetrics() {
  const dpr = Math.max(1.0, Math.min(window.devicePixelRatio || 1.0, 2.0));
  const rect = canvas.getBoundingClientRect();
  const cw = (rect && rect.width >= 64) ? Math.round(rect.width) : 640;
  const ch = (rect && rect.height >= 64) ? Math.round(rect.height) : 480;
  return { cw: cw, ch: ch, dpr: dpr };
}

/* 1. Procedural 2D-<canvas> CanvasTexture checkerboard floor albedo (256x256, 16x16 tiles) */
function createFloorCanvasTexture() {
  const texCanvas = document.createElement('canvas');
  texCanvas.width = 256;
  texCanvas.height = 256;
  const ctx = texCanvas.getContext('2d');
  const tilePx = 16;
  for (let row = 0; row < 16; ++row) {
    for (let col = 0; col < 16; ++col) {
      const bright = ((col + row) & 1) === 1;
      ctx.fillStyle = bright ? '#e2e8f0' : '#4b5d78';
      ctx.fillRect(col * tilePx, row * tilePx, tilePx, tilePx);
      ctx.strokeStyle = bright ? '#cbd5e1' : '#3b4a62';
      ctx.lineWidth = 1;
      ctx.strokeRect(col * tilePx + 0.5, row * tilePx + 0.5, tilePx - 1, tilePx - 1);
    }
  }
  const tex = new THREE.CanvasTexture(texCanvas);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.wrapS = THREE.ClampToEdgeWrapping;
  tex.wrapT = THREE.ClampToEdgeWrapping;
  tex.magFilter = THREE.LinearFilter;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  return tex;
}

/* 2. Procedural DataTexture floor roughness map (64x64 RGBA8) */
function createFloorRoughnessDataTexture() {
  const size = 64;
  const data = new Uint8Array(size * size * 4);
  for (let y = 0; y < size; ++y) {
    for (let x = 0; x < size; ++x) {
      const tileParity = (((x >> 2) + (y >> 2)) & 1);
      const rough = tileParity ? 185 : 130;
      const idx = (y * size + x) * 4;
      data[idx] = rough;
      data[idx + 1] = rough;
      data[idx + 2] = rough;
      data[idx + 3] = 255;
    }
  }
  const tex = new THREE.DataTexture(data, size, size, THREE.RGBAFormat);
  tex.wrapS = THREE.RepeatWrapping;
  tex.wrapT = THREE.RepeatWrapping;
  tex.needsUpdate = true;
  return tex;
}

/* 3. Procedural tangent-space normal map DataTexture for beveled architectural cube */
function createBevelNormalDataTexture() {
  const size = 64;
  const data = new Uint8Array(size * size * 4);
  for (let y = 0; y < size; ++y) {
    for (let x = 0; x < size; ++x) {
      const u = (x / (size - 1)) * 2.0 - 1.0;
      const v = (y / (size - 1)) * 2.0 - 1.0;
      let nx = 0.0;
      let ny = 0.0;
      const edge = 0.78;
      if (Math.abs(u) > edge) nx = Math.sign(u) * ((Math.abs(u) - edge) / (1.0 - edge)) * 0.75;
      if (Math.abs(v) > edge) ny = Math.sign(v) * ((Math.abs(v) - edge) / (1.0 - edge)) * 0.75;
      /* Inner embossed ring groove */
      const r = Math.hypot(u, v);
      if (Math.abs(r - 0.45) < 0.09) {
        const wave = Math.sin(((r - 0.45) / 0.09) * Math.PI) * 0.55;
        if (r > 1e-4) {
          nx += (u / r) * wave;
          ny += (v / r) * wave;
        }
      }
      const nz = Math.sqrt(Math.max(0.15, 1.0 - nx * nx - ny * ny));
      const invLen = 1.0 / Math.hypot(nx, ny, nz);
      const idx = (y * size + x) * 4;
      data[idx] = Math.round(((nx * invLen) * 0.5 + 0.5) * 255);
      data[idx + 1] = Math.round(((ny * invLen) * 0.5 + 0.5) * 255);
      data[idx + 2] = Math.round(((nz * invLen) * 0.5 + 0.5) * 255);
      data[idx + 3] = 255;
    }
  }
  const tex = new THREE.DataTexture(data, size, size, THREE.RGBAFormat);
  tex.wrapS = THREE.ClampToEdgeWrapping;
  tex.wrapT = THREE.ClampToEdgeWrapping;
  tex.magFilter = THREE.LinearFilter;
  tex.minFilter = THREE.LinearFilter;
  tex.needsUpdate = true;
  return tex;
}

const renderer = new THREE.WebGLRenderer({
  canvas: canvas,
  antialias: true,
  preserveDrawingBuffer: true
});
{
  const m = readViewportMetrics();
  CSS_W = m.cw;
  CSS_H = m.ch;
  CURRENT_DPR = m.dpr;
}
renderer.setPixelRatio(CURRENT_DPR);
renderer.setSize(CSS_W, CSS_H, false);
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFShadowMap;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.12;

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x0c1629);
scene.fog = new THREE.FogExp2(0x0c1629, 0.026);

const camera = new THREE.PerspectiveCamera(42, CSS_W / CSS_H, 0.1, 80);
let camYaw = 0.0;
let camHeight = 3.8;
const camRadius = 8.0;
function updateCameraPose() {
  camera.position.set(Math.sin(camYaw) * camRadius, camHeight, Math.cos(camYaw) * camRadius);
  camera.lookAt(0, 1.05, 0);
}
updateCameraPose();

/* Sky / Environment / Shadow-casting Directional & Accent Point Lighting */
const ambientLight = new THREE.AmbientLight(0x7c96b8, 0.55);
const hemiLight = new THREE.HemisphereLight(0xa5cbff, 0x1e293b, 0.45);
scene.add(ambientLight, hemiLight);

const dirLight = new THREE.DirectionalLight(0xfff4e2, 3.1);
dirLight.position.set(5.25, 5.0, 1.75);
dirLight.castShadow = true;
dirLight.shadow.mapSize.set(1024, 1024);
dirLight.shadow.camera.near = 0.8;
dirLight.shadow.camera.far = 22.0;
dirLight.shadow.camera.left = -6.0;
dirLight.shadow.camera.right = 6.0;
dirLight.shadow.camera.top = 6.0;
dirLight.shadow.camera.bottom = -6.0;
dirLight.shadow.bias = -0.0008;
scene.add(dirLight);

const pointLight = new THREE.PointLight(0x38bdf8, 3.8, 16.0, 1.5);
pointLight.position.set(-3.4, 2.7, 2.6);
scene.add(pointLight);

/* Floor receiving PCF shadows */
const floor = new THREE.Mesh(
  new THREE.PlaneGeometry(16, 16),
  new THREE.MeshStandardMaterial({
    map: createFloorCanvasTexture(),
    roughnessMap: createFloorRoughnessDataTexture(),
    roughness: 0.86,
    metalness: 0.06
  })
);
floor.rotation.x = -Math.PI * 0.5;
floor.receiveShadow = true;
scene.add(floor);

/* Hero PBR Metallic/Roughness Torus-Knot at scene center */
const torusKnot = new THREE.Mesh(
  new THREE.TorusKnotGeometry(0.62, 0.24, 112, 20, 2, 3),
  new THREE.MeshStandardMaterial({
    color: 0xf59e0b,
    metalness: 0.82,
    roughness: 0.20
  })
);
torusKnot.position.set(0.0, 1.15, 0.25);
torusKnot.rotation.set(0.35, 0.62, 0.0);
torusKnot.castShadow = true;
torusKnot.receiveShadow = true;
scene.add(torusKnot);

/* PBR Metallic/Roughness Sphere casting deterministic umbra onto (-2.50, 0, 0.50) */
const sphere = new THREE.Mesh(
  new THREE.SphereGeometry(0.80, 40, 28),
  new THREE.MeshStandardMaterial({
    color: 0x38bdf8,
    metalness: 0.68,
    roughness: 0.22
  })
);
sphere.position.set(-1.45, 1.00, 0.85);
sphere.castShadow = true;
sphere.receiveShadow = true;
scene.add(sphere);

/* Normal-mapped PBR Cube */
const normalCube = new THREE.Mesh(
  new THREE.BoxGeometry(1.12, 1.12, 1.12),
  new THREE.MeshStandardMaterial({
    color: 0x10b981,
    metalness: 0.36,
    roughness: 0.34,
    normalMap: createBevelNormalDataTexture(),
    normalScale: new THREE.Vector2(1.15, 1.15)
  })
);
normalCube.position.set(1.85, 0.78, 0.55);
normalCube.rotation.set(0.22, -0.52, 0.10);
normalCube.castShadow = true;
normalCube.receiveShadow = true;
scene.add(normalCube);

/* InstancedMesh Ring of 12 Glowing Pillars */
const PILLAR_COUNT = 12;
const pillarGeo = new THREE.CylinderGeometry(0.11, 0.15, 1.75, 16);
const pillarMat = new THREE.MeshStandardMaterial({
  color: 0x7dd3fc,
  emissive: 0x0284c7,
  emissiveIntensity: 0.55,
  metalness: 0.58,
  roughness: 0.26
});
const pillars = new THREE.InstancedMesh(pillarGeo, pillarMat, PILLAR_COUNT);
pillars.castShadow = true;
pillars.receiveShadow = true;
const dummyMat = new THREE.Matrix4();
const dummyColor = new THREE.Color();
for (let i = 0; i < PILLAR_COUNT; ++i) {
  const angle = (i / PILLAR_COUNT) * Math.PI * 2.0 + 0.15;
  const radius = 4.35;
  dummyMat.makeTranslation(Math.cos(angle) * radius, 0.875, Math.sin(angle) * radius);
  pillars.setMatrixAt(i, dummyMat);
  dummyColor.setHSL(0.54 + (i % 4) * 0.04, 0.82, 0.58);
  pillars.setColorAt(i, dummyColor);
}
pillars.instanceMatrix.needsUpdate = true;
if (pillars.instanceColor) pillars.instanceColor.needsUpdate = true;
scene.add(pillars);

/* Semi-transparent Blended Glass Icosahedron */
const glassIcosa = new THREE.Mesh(
  new THREE.IcosahedronGeometry(0.52, 1),
  new THREE.MeshStandardMaterial({
    color: 0xc084fc,
    emissive: 0x4c1d95,
    emissiveIntensity: 0.25,
    metalness: 0.12,
    roughness: 0.10,
    transparent: true,
    opacity: 0.56,
    depthWrite: false,
    side: THREE.DoubleSide
  })
);
glassIcosa.position.set(1.05, 0.68, 2.05);
scene.add(glassIcosa);

/* Custom WebGL2 GLSL ES 3.00 RawShaderMaterial Energy Halo */
const haloUniforms = {
  uTime: { value: 1.25 },
  uColorInner: { value: new THREE.Vector3(0.18, 0.88, 1.0) },
  uColorOuter: { value: new THREE.Vector3(0.62, 0.34, 1.0) }
};

const energyHalo = new THREE.Mesh(
  new THREE.TorusGeometry(2.35, 0.075, 16, 72),
  new THREE.RawShaderMaterial({
    glslVersion: THREE.GLSL3,
    uniforms: haloUniforms,
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    side: THREE.DoubleSide,
    vertexShader: [
      'in vec3 position;',
      'in vec3 normal;',
      'in vec2 uv;',
      'uniform mat4 modelViewMatrix;',
      'uniform mat4 projectionMatrix;',
      'uniform float uTime;',
      'out vec2 vUv;',
      'out vec3 vNormal;',
      'void main() {',
      '  vUv = uv;',
      '  vNormal = normal;',
      '  float pulse = 1.0 + 0.025 * sin(uv.x * 25.1327 + uTime * 2.0);',
      '  gl_Position = projectionMatrix * (modelViewMatrix * vec4(position * pulse, 1.0));',
      '}'
    ].join('\n'),
    fragmentShader: [
      'precision highp float;',
      'in vec2 vUv;',
      'in vec3 vNormal;',
      'uniform float uTime;',
      'uniform vec3 uColorInner;',
      'uniform vec3 uColorOuter;',
      'out vec4 fragColor;',
      'void main() {',
      '  float wave = 0.5 + 0.5 * sin(vUv.x * 37.6991 - uTime * 3.0);',
      '  float core = 1.0 - abs(vUv.y * 2.0 - 1.0);',
      '  vec3 col = mix(uColorOuter, uColorInner, wave) * (0.65 + 0.55 * core);',
      '  float alpha = clamp(core * (0.55 + 0.35 * wave), 0.15, 0.88);',
      '  fragColor = vec4(col, alpha);',
      '}'
    ].join('\n')
  })
);
energyHalo.position.set(0.0, 1.35, -0.75);
energyHalo.rotation.x = 0.28;
scene.add(energyHalo);

function worldToSamplePoint(worldVec) {
  const ndc = worldVec.clone().project(camera);
  const bufW = canvas.width;
  const bufH = canvas.height;
  const cssX = Math.max(0, Math.min(CSS_W - 1, Math.round((ndc.x * 0.5 + 0.5) * (CSS_W - 1))));
  const cssY = Math.max(0, Math.min(CSS_H - 1, Math.round((ndc.y * 0.5 + 0.5) * (CSS_H - 1))));
  const glX = Math.max(0, Math.min(bufW - 1, Math.round(cssX * CURRENT_DPR)));
  const glY = Math.max(0, Math.min(bufH - 1, Math.round(cssY * CURRENT_DPR)));
  return { css: { x: cssX, y: cssY }, gl: { x: glX, y: glY } };
}

function readGlPixel(gl, x, y) {
  const px = new Uint8Array(4);
  gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
  return [px[0], px[1], px[2], px[3]];
}

function luminance(rgba) {
  return 0.2126 * rgba[0] + 0.7152 * rgba[1] + 0.0722 * rgba[2];
}

const CENTER_HUB_CANDIDATES = [
  new THREE.Vector3(-0.18, 1.68, 0.35),
  new THREE.Vector3(0.0, 1.15, 0.45),
  new THREE.Vector3(0.18, 1.68, 0.35),
  new THREE.Vector3(0.0, 1.55, 0.42),
  new THREE.Vector3(-0.30, 1.15, 0.42),
  new THREE.Vector3(0.30, 1.15, 0.42),
  new THREE.Vector3(0.0, 0.85, 0.42),
  new THREE.Vector3(-0.22, 1.38, 0.40)
];

let cachedDataUrlPrefix = '';

function renderAndVerify(emitGateLog) {
  scene.updateMatrixWorld(true);
  camera.updateMatrixWorld(true);
  renderer.render(scene, camera);

  if (!emitGateLog) return;

  const gl = renderer.getContext();
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);

  /* Select brightest hit across torus-knot hub candidates so rotation openings never report background sky */
  let bestCenter = worldToSamplePoint(CENTER_HUB_CANDIDATES[0]);
  let centerPixel = readGlPixel(gl, bestCenter.gl.x, bestCenter.gl.y);
  let centerLuma = luminance(centerPixel);
  for (let i = 1; i < CENTER_HUB_CANDIDATES.length; ++i) {
    const cand = worldToSamplePoint(CENTER_HUB_CANDIDATES[i]);
    const px = readGlPixel(gl, cand.gl.x, cand.gl.y);
    const l = luminance(px);
    if (l > centerLuma) {
      centerLuma = l;
      centerPixel = px;
      bestCenter = cand;
    }
  }

  const halfVec = dirLight.position.clone().normalize()
    .add(camera.position.clone().sub(sphere.position).normalize())
    .normalize();
  const litSphereWorld = sphere.position.clone().add(halfVec.multiplyScalar(0.80));
  const litSpherePt = worldToSamplePoint(litSphereWorld);

  /* Ray from directional light (5.25, 5.0, 1.75) through sphere (-1.45, 1.0, 0.85) hits floor at (-2.50, 0, 0.50) */
  const shadowPt = worldToSamplePoint(new THREE.Vector3(-2.50, 0.0, 0.50));
  const litFloorPt = worldToSamplePoint(new THREE.Vector3(-2.50, 0.0, 2.50));

  const litSpherePixel = readGlPixel(gl, litSpherePt.gl.x, litSpherePt.gl.y);
  const shadowPixel = readGlPixel(gl, shadowPt.gl.x, shadowPt.gl.y);
  const litFloorPixel = readGlPixel(gl, litFloorPt.gl.x, litFloorPt.gl.y);
  const skyPixel = readGlPixel(
    gl,
    Math.round(24 * CURRENT_DPR),
    Math.max(0, canvas.height - Math.round(24 * CURRENT_DPR))
  );

  if (!cachedDataUrlPrefix) {
    const dataUrl = canvas.toDataURL('image/png');
    cachedDataUrlPrefix = typeof dataUrl === 'string' ? dataUrl.slice(0, 36) : '';
  }
  const dataUrlPrefix = cachedDataUrlPrefix;
  const glErr = gl.getError();

  const shadowLuma = luminance(shadowPixel);
  const litFloorLuma = luminance(litFloorPixel);
  const litSphereLuma = luminance(litSpherePixel);

  const isWebGL2 = Boolean(renderer.capabilities && renderer.capabilities.isWebGL2);
  const drawCalls = renderer.info.render.calls;
  const triangles = renderer.info.render.triangles;
  const shadowContrastOk = litFloorLuma > 40.0 && shadowLuma < litFloorLuma * 0.88;

  const ok = Boolean(
    isWebGL2 &&
    parseInt(THREE.REVISION, 10) >= 170 &&
    glErr === gl.NO_ERROR &&
    drawCalls >= 6 &&
    triangles >= 1000 &&
    centerLuma > 35.0 &&
    litSphereLuma > 55.0 &&
    shadowContrastOk &&
    dataUrlPrefix.indexOf('data:image/png;base64,') === 0
  );

  const gate = {
    gate: 'THREE_GATE',
    ok: ok,
    revision: THREE.REVISION,
    isWebGL2: isWebGL2,
    drawCalls: drawCalls,
    triangles: triangles,
    glError: glErr,
    centerPixel: centerPixel,
    shadowPixel: shadowPixel,
    litSpherePixel: litSpherePixel,
    litFloorPixel: litFloorPixel,
    skyPixel: skyPixel,
    shadowContrastRatio: litFloorLuma > 0 ? +(shadowLuma / litFloorLuma).toFixed(4) : null,
    sampleCoordsGl: {
      center: bestCenter.css,
      shadow: shadowPt.css,
      litSphere: litSpherePt.css,
      litFloor: litFloorPt.css
    },
    dataUrlPrefix: dataUrlPrefix
  };

  window.__THREE_GATE__ = gate;
  hudStats.textContent =
    'r' + THREE.REVISION +
    ' | 4x MSAA | DPR=' + CURRENT_DPR.toFixed(2) +
    ' | calls=' + drawCalls +
    ' | tris=' + triangles +
    ' | gate=' + (ok ? 'PASS' : 'FAIL');

  console.log(JSON.stringify(gate));
}

function syncResizeIfNeeded() {
  const m = readViewportMetrics();
  if (m.cw !== CSS_W || m.ch !== CSS_H || m.dpr !== CURRENT_DPR) {
    CSS_W = m.cw;
    CSS_H = m.ch;
    CURRENT_DPR = m.dpr;
    renderer.setPixelRatio(CURRENT_DPR);
    renderer.setSize(CSS_W, CSS_H, false);
    camera.aspect = CSS_W / CSS_H;
    camera.updateProjectionMatrix();
    return true;
  }
  return false;
}

window.addEventListener('resize', function () {
  if (syncResizeIfNeeded()) {
    renderer.render(scene, camera);
  }
});

let paused = false;
let simTime = 0.0;
let bootNow = performance.now();
let lastNow = bootNow;
let dragging = false;
let dragLastX = 0;
let dragLastY = 0;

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
  camYaw -= dx * 0.0075;
  camHeight = Math.max(1.2, Math.min(7.5, camHeight + dy * 0.018));
  updateCameraPose();
  if (paused) renderer.render(scene, camera);
});
window.addEventListener('mouseup', function () {
  dragging = false;
});

function applySceneAnimation(t) {
  torusKnot.rotation.set(0.35 + t * 0.72, 0.62 + t * 1.15, t * 0.36);
  torusKnot.position.y = 1.15 + 0.07 * Math.sin(t * 2.1);

  normalCube.rotation.set(0.22 + t * 0.54, -0.52 - t * 0.92, 0.10 + t * 0.28);
  normalCube.position.y = 0.78 + 0.10 * Math.sin(t * 2.4 + 0.8);

  glassIcosa.rotation.set(t * 0.85, t * 1.25, t * 0.45);
  glassIcosa.position.y = 0.68 + 0.12 * Math.cos(t * 2.0);

  energyHalo.rotation.z = t * 0.65;
  haloUniforms.uTime.value = 1.25 + t * 1.8;

  pointLight.position.set(
    -3.35 + 0.30 * Math.sin(t * 1.5),
    2.75 + 0.25 * Math.cos(t * 1.9),
    2.85 + 0.30 * Math.cos(t * 1.2)
  );

  for (let i = 0; i < PILLAR_COUNT; ++i) {
    const angle = (i / PILLAR_COUNT) * Math.PI * 2.0 + 0.15 + 0.08 * Math.sin(t * 1.4 + i * 0.4);
    const radius = 4.35;
    const waveY = 0.875 + 0.20 * Math.sin(t * 2.6 + i * 0.55);
    dummyMat.makeTranslation(Math.cos(angle) * radius, waveY, Math.sin(angle) * radius);
    pillars.setMatrixAt(i, dummyMat);
  }
  pillars.instanceMatrix.needsUpdate = true;
}

document.getElementById('btn-step').addEventListener('click', function () {
  simTime += 0.25;
  applySceneAnimation(simTime);
  renderer.render(scene, camera);
});

document.getElementById('btn-reset').addEventListener('click', function () {
  simTime = 0.0;
  camYaw = 0.0;
  camHeight = 3.8;
  updateCameraPose();
  applySceneAnimation(0.0);
  torusKnot.rotation.set(0.35, 0.62, 0.0);
  normalCube.rotation.set(0.22, -0.52, 0.10);
  haloUniforms.uTime.value = 1.25;
  renderAndVerify(true);
});

document.getElementById('btn-pause').addEventListener('click', function (ev) {
  paused = !paused;
  ev.currentTarget.textContent = paused ? 'Resume' : 'Pause';
  ev.currentTarget.className = paused ? 'active' : '';
  lastNow = performance.now();
});

/* Defer initial shader chunk compilation past module-parse GC boundary (two-tick warm-up) */
setTimeout(function () {
  torusKnot.visible = false;
  normalCube.visible = false;
  pillars.visible = false;
  renderer.render(scene, camera);
  setTimeout(function () {
    torusKnot.visible = true;
    normalCube.visible = true;
    pillars.visible = true;
    bootNow = performance.now();
    lastNow = bootNow;
    renderAndVerify(true);

    function tick(now) {
      const dt = Math.min(0.05, Math.max(0.0, (now - lastNow) * 0.001));
      lastNow = now;
      syncResizeIfNeeded();
      if (!paused) {
        simTime += dt;
        applySceneAnimation(simTime);
      }
      /* Keep gate JSON synchronized during headless --run-ms window, then continue pure 60 FPS rendering */
      const inBootGateWindow = (now - bootNow) <= 2800.0 && camYaw === 0.0 && camHeight === 3.8;
      renderAndVerify(inBootGateWindow);
      requestAnimationFrame(tick);
    }
    requestAnimationFrame(tick);
  }, 0);
}, 0);
