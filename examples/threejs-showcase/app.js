/* Aster | Three.js r176 WebGL2 PBR, PCF ShadowMap, InstancedMesh & GLSL3 Showcase | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import * as THREE from './vendor/three.module.js';

const WIDTH = 640;
const HEIGHT = 480;
const canvas = document.getElementById('webgl-canvas');
const hudStats = document.getElementById('hud-stats');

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
renderer.setPixelRatio(1);
renderer.setSize(WIDTH, HEIGHT, false);
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFShadowMap;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.12;

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x0c1629);
scene.fog = new THREE.FogExp2(0x0c1629, 0.026);

const camera = new THREE.PerspectiveCamera(42, WIDTH / HEIGHT, 0.1, 80);
camera.position.set(0, 3.8, 8.0);
camera.lookAt(0, 1.05, 0);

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

function worldToGlPixel(worldVec) {
  const ndc = worldVec.clone().project(camera);
  return {
    x: Math.max(0, Math.min(WIDTH - 1, Math.round((ndc.x * 0.5 + 0.5) * (WIDTH - 1)))),
    y: Math.max(0, Math.min(HEIGHT - 1, Math.round((ndc.y * 0.5 + 0.5) * (HEIGHT - 1))))
  };
}

function readGlPixel(gl, x, y) {
  const px = new Uint8Array(4);
  gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
  return [px[0], px[1], px[2], px[3]];
}

function luminance(rgba) {
  return 0.2126 * rgba[0] + 0.7152 * rgba[1] + 0.0722 * rgba[2];
}

function renderAndVerify() {
  scene.updateMatrixWorld(true);
  camera.updateMatrixWorld(true);
  renderer.render(scene, camera);

  const gl = renderer.getContext();
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);

  /* Exact projected sample coordinates in WebGL bottom-left pixel space */
  const centerCoord = worldToGlPixel(new THREE.Vector3(-0.18, 1.68, 0.35));
  const halfVec = dirLight.position.clone().normalize()
    .add(camera.position.clone().sub(sphere.position).normalize())
    .normalize();
  const litSphereWorld = sphere.position.clone().add(halfVec.multiplyScalar(0.80));
  const litSphereCoord = worldToGlPixel(litSphereWorld);

  /* Ray from directional light (5.25, 5.0, 1.75) through sphere (-1.45, 1.0, 0.85) hits floor at (-2.50, 0, 0.50) */
  const shadowFloorWorld = new THREE.Vector3(-2.50, 0.0, 0.50);
  const litFloorWorld = new THREE.Vector3(-2.50, 0.0, 2.50);
  const shadowCoord = worldToGlPixel(shadowFloorWorld);
  const litFloorCoord = worldToGlPixel(litFloorWorld);

  const centerPixel = readGlPixel(gl, centerCoord.x, centerCoord.y);
  const litSpherePixel = readGlPixel(gl, litSphereCoord.x, litSphereCoord.y);
  const shadowPixel = readGlPixel(gl, shadowCoord.x, shadowCoord.y);
  const litFloorPixel = readGlPixel(gl, litFloorCoord.x, litFloorCoord.y);
  const skyPixel = readGlPixel(gl, 24, HEIGHT - 24);

  const dataUrl = canvas.toDataURL('image/png');
  const dataUrlPrefix = typeof dataUrl === 'string' ? dataUrl.slice(0, 36) : '';
  const glErr = gl.getError();

  const shadowLuma = luminance(shadowPixel);
  const litFloorLuma = luminance(litFloorPixel);
  const litSphereLuma = luminance(litSpherePixel);
  const centerLuma = luminance(centerPixel);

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
      center: centerCoord,
      shadow: shadowCoord,
      litSphere: litSphereCoord,
      litFloor: litFloorCoord
    },
    dataUrlPrefix: dataUrlPrefix
  };

  window.__THREE_GATE__ = gate;
  hudStats.textContent =
    'r' + THREE.REVISION +
    ' | WebGL2=' + isWebGL2 +
    ' | calls=' + drawCalls +
    ' | tris=' + triangles +
    ' | gate=' + (ok ? 'PASS' : 'FAIL');

  console.log(JSON.stringify(gate));
}

document.getElementById('btn-step').addEventListener('click', function () {
  torusKnot.rotation.y += Math.PI / 12;
  normalCube.rotation.y -= Math.PI / 12;
  haloUniforms.uTime.value += 0.35;
  renderAndVerify();
});

document.getElementById('btn-reset').addEventListener('click', function () {
  torusKnot.rotation.set(0.35, 0.62, 0.0);
  normalCube.rotation.set(0.22, -0.52, 0.10);
  haloUniforms.uTime.value = 1.25;
  renderAndVerify();
});

renderAndVerify();
