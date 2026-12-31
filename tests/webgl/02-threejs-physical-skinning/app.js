/* Aster | Three.js r176 MeshPhysicalMaterial, 4-Bone SkinnedMesh, MorphTargets & Post-FX RT | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import * as THREE from './vendor/three.module.js';

const WIDTH = 640;
const HEIGHT = 480;
const canvas = document.getElementById('webgl-canvas');
const badge = document.getElementById('gate-badge');
const footerStats = document.getElementById('footer-stats');

/* 1. Procedural Equirectangular Studio HDR-style Environment Map (128x64 RGBA8) */
function createStudioEquirectTexture() {
  const w = 128;
  const h = 64;
  const data = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; ++y) {
    const v = y / (h - 1); /* 0 bottom .. 1 top in DataTexture */
    for (let x = 0; x < w; ++x) {
      const u = x / (w - 1);
      const sky = Math.max(0.0, (v - 0.45) / 0.55);
      const ground = Math.max(0.0, (0.45 - v) / 0.45);
      /* Two bright studio softboxes for crisp clearcoat & metallic reflections */
      const sb1 = Math.exp(-(((u - 0.28) * (u - 0.28)) / 0.008 + ((v - 0.76) * (v - 0.76)) / 0.012));
      const sb2 = Math.exp(-(((u - 0.74) * (u - 0.74)) / 0.010 + ((v - 0.68) * (v - 0.68)) / 0.015));
      const horizon = Math.exp(-((v - 0.48) * (v - 0.48)) / 0.006);

      const r = Math.min(255, Math.round((0.10 + 0.28 * sky + 0.08 * ground + 0.35 * horizon + 0.95 * sb1 + 0.55 * sb2) * 255));
      const g = Math.min(255, Math.round((0.14 + 0.42 * sky + 0.10 * ground + 0.42 * horizon + 0.90 * sb1 + 0.78 * sb2) * 255));
      const b = Math.min(255, Math.round((0.22 + 0.66 * sky + 0.14 * ground + 0.52 * horizon + 0.80 * sb1 + 0.98 * sb2) * 255));
      const idx = (y * w + x) * 4;
      data[idx] = r;
      data[idx + 1] = g;
      data[idx + 2] = b;
      data[idx + 3] = 255;
    }
  }
  const tex = new THREE.DataTexture(data, w, h, THREE.RGBAFormat);
  tex.mapping = THREE.EquirectangularReflectionMapping;
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.magFilter = THREE.LinearFilter;
  tex.minFilter = THREE.LinearFilter;
  tex.needsUpdate = true;
  return tex;
}

/* 2. Tangent-space micro-dimple normal map DataTexture (64x64) */
function createMicrofacetNormalTexture() {
  const size = 64;
  const data = new Uint8Array(size * size * 4);
  for (let y = 0; y < size; ++y) {
    for (let x = 0; x < size; ++x) {
      const ax = ((x % 8) / 3.5) - 1.0;
      const ay = ((y % 8) / 3.5) - 1.0;
      const r2 = ax * ax + ay * ay;
      let nx = 0.0;
      let ny = 0.0;
      if (r2 < 0.75) {
        nx = ax * 0.48;
        ny = ay * 0.48;
      }
      const nz = Math.sqrt(Math.max(0.2, 1.0 - nx * nx - ny * ny));
      const inv = 1.0 / Math.hypot(nx, ny, nz);
      const idx = (y * size + x) * 4;
      data[idx] = Math.round(((nx * inv) * 0.5 + 0.5) * 255);
      data[idx + 1] = Math.round(((ny * inv) * 0.5 + 0.5) * 255);
      data[idx + 2] = Math.round(((nz * inv) * 0.5 + 0.5) * 255);
      data[idx + 3] = 255;
    }
  }
  const tex = new THREE.DataTexture(data, size, size, THREE.RGBAFormat);
  tex.wrapS = THREE.RepeatWrapping;
  tex.wrapT = THREE.RepeatWrapping;
  tex.repeat.set(3, 3);
  tex.magFilter = THREE.LinearFilter;
  tex.minFilter = THREE.LinearFilter;
  tex.needsUpdate = true;
  return tex;
}

/* 3. Smooth architectural studio floor texture (high-albedo slate for clean PCFSoftShadow contrast) */
function createStudioFloorTexture() {
  const c2d = document.createElement('canvas');
  c2d.width = 256;
  c2d.height = 256;
  const ctx = c2d.getContext('2d');
  const grad = ctx.createRadialGradient(128, 128, 12, 128, 128, 175);
  grad.addColorStop(0.0, '#d8e3f0');
  grad.addColorStop(0.7, '#b5c6dc');
  grad.addColorStop(1.0, '#7c93b0');
  ctx.fillStyle = grad;
  ctx.fillRect(0, 0, 256, 256);

  ctx.strokeStyle = 'rgba(51, 75, 108, 0.25)';
  ctx.lineWidth = 1;
  for (let i = 32; i < 256; i += 32) {
    ctx.beginPath();
    ctx.moveTo(i, 0);
    ctx.lineTo(i, 256);
    ctx.moveTo(0, i);
    ctx.lineTo(256, i);
    ctx.stroke();
  }
  const tex = new THREE.CanvasTexture(c2d);
  tex.colorSpace = THREE.SRGBColorSpace;
  return tex;
}

/* 4. Procedural 4-Bone SkinnedMesh Articulated Robotic Spire */
function buildArticulatedSkinnedSpire() {
  const TOTAL_H = 2.80;
  const SEG_Y = 24;
  const SEG_R = 18;
  const geo = new THREE.CylinderGeometry(0.26, 0.36, TOTAL_H, SEG_R, SEG_Y, false);
  /* Shift base to y = 0, tip to y = 2.80 */
  geo.translate(0, TOTAL_H * 0.5, 0);

  const pos = geo.attributes.position;
  const vCount = pos.count;
  const skinIndices = new Uint16Array(vCount * 4);
  const skinWeights = new Float32Array(vCount * 4);
  const colors = new Float32Array(vCount * 3);

  const boneHeights = [0.0, 0.75, 1.50, 2.25];
  const segLen = 0.75;

  for (let i = 0; i < vCount; ++i) {
    let vx = pos.getX(i);
    const vy = pos.getY(i);
    let vz = pos.getZ(i);

    /* Sculpt mechanical joint ribs and a wider glowing golden beacon bulb near the tip (y in [2.22..2.80]) */
    let radialScale = 1.0 + 0.12 * Math.sin(vy * 14.0);
    if (vy > 2.18) {
      const t = (vy - 2.18) / (TOTAL_H - 2.18);
      const bulb = Math.sin(Math.min(1.0, t) * Math.PI);
      radialScale = 1.05 + 0.55 * bulb;
    }
    vx *= radialScale;
    vz *= radialScale;
    pos.setXYZ(i, vx, vy, vz);

    /* Smooth 2-bone linear blend skinning across the 4-bone chain */
    const clampedY = Math.max(0.0, Math.min(2.249, vy));
    const b0 = Math.min(3, Math.floor(clampedY / segLen));
    const b1 = Math.min(3, b0 + 1);
    let w1 = (vy - boneHeights[b0]) / segLen;
    w1 = Math.max(0.0, Math.min(1.0, w1));
    if (b0 === 3) w1 = 0.0;
    const w0 = 1.0 - w1;

    skinIndices[i * 4] = b0;
    skinIndices[i * 4 + 1] = b1;
    skinIndices[i * 4 + 2] = 0;
    skinIndices[i * 4 + 3] = 0;

    skinWeights[i * 4] = w0;
    skinWeights[i * 4 + 1] = w1;
    skinWeights[i * 4 + 2] = 0.0;
    skinWeights[i * 4 + 3] = 0.0;

    /* Vertex colors: bright golden-amber beacon head at tip, cyan-titanium armor segments below */
    if (vy > 2.12) {
      colors[i * 3] = 1.00;
      colors[i * 3 + 1] = 0.80;
      colors[i * 3 + 2] = 0.22;
    } else {
      const band = (Math.floor(vy * 5.0) & 1) === 0;
      colors[i * 3] = band ? 0.22 : 0.58;
      colors[i * 3 + 1] = band ? 0.82 : 0.72;
      colors[i * 3 + 2] = band ? 0.96 : 0.88;
    }
  }

  geo.computeVertexNormals();
  geo.setAttribute('skinIndex', new THREE.Uint16BufferAttribute(skinIndices, 4));
  geo.setAttribute('skinWeight', new THREE.Float32BufferAttribute(skinWeights, 4));
  geo.setAttribute('color', new THREE.Float32BufferAttribute(colors, 3));

  const mat = new THREE.MeshPhysicalMaterial({
    vertexColors: true,
    emissive: new THREE.Color(0x3b2506),
    emissiveIntensity: 0.38,
    metalness: 0.38,
    roughness: 0.20,
    clearcoat: 1.0,
    clearcoatRoughness: 0.08,
    ior: 1.6,
    sheen: 0.6,
    sheenRoughness: 0.24,
    sheenColor: new THREE.Color(0xbae6fd)
  });

  const bone0 = new THREE.Bone();
  bone0.name = 'rootBone';
  bone0.position.set(0, 0.0, 0);

  const bone1 = new THREE.Bone();
  bone1.name = 'lowerArmBone';
  bone1.position.set(0, 0.75, 0);
  bone0.add(bone1);

  const bone2 = new THREE.Bone();
  bone2.name = 'upperArmBone';
  bone2.position.set(0, 0.75, 0);
  bone1.add(bone2);

  const bone3 = new THREE.Bone();
  bone3.name = 'wristTipBone';
  bone3.position.set(0, 0.75, 0);
  bone2.add(bone3);

  const bones = [bone0, bone1, bone2, bone3];
  const skeleton = new THREE.Skeleton(bones);

  const skinnedMesh = new THREE.SkinnedMesh(geo, mat);
  skinnedMesh.position.set(-2.15, 0.25, -0.20);
  skinnedMesh.castShadow = false;
  skinnedMesh.receiveShadow = false;
  skinnedMesh.frustumCulled = false;
  skinnedMesh.add(bone0);
  skinnedMesh.bind(skeleton);

  return { skinnedMesh, skeleton, bones };
}

/* 5. Procedural MorphTarget Geometry (2 Morph Targets: Crown Spire + Helical Twist) */
function buildMorphCrystalMesh() {
  const baseRadius = 0.62;
  const geo = new THREE.SphereGeometry(baseRadius, 28, 20);
  const pos = geo.attributes.position;
  const vCount = pos.count;

  const morph0 = new Float32Array(vCount * 3); /* Polar Crown Spire + 4 Equatorial Lobes */
  const morph1 = new Float32Array(vCount * 3); /* Helical Faceted Twist */

  for (let i = 0; i < vCount; ++i) {
    const x = pos.getX(i);
    const y = pos.getY(i);
    const z = pos.getZ(i);
    const len = Math.hypot(x, y, z) || 1.0;
    const nx = x / len;
    const ny = y / len;
    const nz = z / len;

    /* Morph 0: tall broad upper polar crown spire + 4 radial crystal fins */
    let mx0 = x;
    let my0 = y;
    let mz0 = z;
    if (ny > 0.30) {
      const t = (ny - 0.30) / 0.70;
      my0 += 0.96 * Math.pow(t, 1.15);
      const flare = 1.0 + 0.28 * Math.sin(t * Math.PI);
      mx0 *= flare;
      mz0 *= flare;
    }
    const az = Math.atan2(z, x);
    const eqMask = Math.pow(Math.max(0.0, 1.0 - Math.abs(ny) * 1.45), 2.0);
    const lobe = Math.max(0.0, Math.cos(az * 4.0)) * eqMask * 0.42;
    mx0 += nx * lobe;
    mz0 += nz * lobe;

    morph0[i * 3] = mx0;
    morph0[i * 3 + 1] = my0;
    morph0[i * 3 + 2] = mz0;

    /* Morph 1: helical twist + waist bevel */
    const twist = ny * 1.35;
    const ct = Math.cos(twist);
    const st = Math.sin(twist);
    const belt = 1.0 + 0.25 * Math.cos(ny * Math.PI * 2.0);
    morph1[i * 3] = (x * ct - z * st) * belt;
    morph1[i * 3 + 1] = y * 1.08;
    morph1[i * 3 + 2] = (x * st + z * ct) * belt;
  }

  geo.morphAttributes.position = [
    new THREE.Float32BufferAttribute(morph0, 3),
    new THREE.Float32BufferAttribute(morph1, 3)
  ];

  const mat = new THREE.MeshPhysicalMaterial({
    color: 0xf43f5e,
    emissive: 0x4c0519,
    emissiveIntensity: 0.34,
    metalness: 0.18,
    roughness: 0.16,
    clearcoat: 1.0,
    clearcoatRoughness: 0.08,
    ior: 1.6,
    sheen: 0.6,
    sheenRoughness: 0.26,
    sheenColor: new THREE.Color(0xfda4af)
  });

  const mesh = new THREE.Mesh(geo, mat);
  mesh.position.set(1.95, 1.25, 0.20);
  mesh.morphTargetInfluences = [0.75, 0.35];
  mesh.castShadow = false;
  mesh.receiveShadow = false;
  return mesh;
}

const renderer = new THREE.WebGLRenderer({
  canvas: canvas,
  antialias: false,
  preserveDrawingBuffer: true
});
renderer.setPixelRatio(1);
renderer.setSize(WIDTH, HEIGHT, false);
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.15;

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x091120);

/* Generate PMREM prefiltered environment reflection map from equirectangular DataTexture */
const equirectTex = createStudioEquirectTexture();
const pmremGen = new THREE.PMREMGenerator(renderer);
const pmremRT = pmremGen.fromEquirectangular(equirectTex);
scene.environment = pmremRT.texture;

const camera = new THREE.PerspectiveCamera(40, WIDTH / HEIGHT, 0.1, 80);
camera.position.set(0.0, 3.35, 7.60);
camera.lookAt(0.0, 1.40, 0.0);

const ambientLight = new THREE.AmbientLight(0x88a4c8, 0.52);
const hemiLight = new THREE.HemisphereLight(0xc2e2ff, 0x1e293b, 0.46);
scene.add(ambientLight, hemiLight);

const dirLight = new THREE.DirectionalLight(0xfff5e4, 3.25);
dirLight.position.set(4.80, 6.00, 3.00);
dirLight.castShadow = true;
dirLight.shadow.mapSize.set(1024, 1024);
dirLight.shadow.camera.near = 0.8;
dirLight.shadow.camera.far = 24.0;
dirLight.shadow.camera.left = -6.0;
dirLight.shadow.camera.right = 6.0;
dirLight.shadow.camera.top = 6.0;
dirLight.shadow.camera.bottom = -6.0;
dirLight.shadow.bias = -0.0008;
dirLight.shadow.radius = 2.5;
scene.add(dirLight);

const accentLight = new THREE.PointLight(0x38bdf8, 3.4, 16.0, 1.4);
accentLight.position.set(-2.8, 3.1, 3.0);
scene.add(accentLight);

const normalMap = createMicrofacetNormalTexture();

/* Shadow-receiving studio floor */
const floor = new THREE.Mesh(
  new THREE.PlaneGeometry(16, 16),
  new THREE.MeshStandardMaterial({
    map: createStudioFloorTexture(),
    roughness: 0.82,
    metalness: 0.05
  })
);
floor.rotation.x = -Math.PI * 0.5;
floor.receiveShadow = true;
scene.add(floor);

/* Pedestal under SkinnedMesh spire (reuses floor material program) */
const pedestal = new THREE.Mesh(
  new THREE.CylinderGeometry(0.52, 0.62, 0.25, 20),
  floor.material
);
pedestal.position.set(-2.15, 0.125, -0.20);
pedestal.castShadow = false;
pedestal.receiveShadow = true;
scene.add(pedestal);

/* Hero Centerpiece MeshPhysicalMaterial Clearcoat + Sheen + IOR 1.6 Sphere */
const physicalSphere = new THREE.Mesh(
  new THREE.SphereGeometry(0.78, 32, 24),
  new THREE.MeshPhysicalMaterial({
    color: 0x0ea5e9,
    metalness: 0.22,
    roughness: 0.16,
    clearcoat: 1.0,
    clearcoatRoughness: 0.08,
    ior: 1.6,
    reflectivity: 0.9,
    sheen: 0.6,
    sheenRoughness: 0.24,
    sheenColor: new THREE.Color(0xe0f2fe),
    normalMap: normalMap,
    normalScale: new THREE.Vector2(0.42, 0.42),
    envMapIntensity: 1.3
  })
);
physicalSphere.position.set(0.0, 1.10, 0.60);
physicalSphere.castShadow = true;
physicalSphere.receiveShadow = true;
scene.add(physicalSphere);

/* 4-Bone SkinnedMesh Articulated Spire */
const { skinnedMesh, skeleton, bones } = buildArticulatedSkinnedSpire();
scene.add(skinnedMesh);

function applyArmPose(angleScale) {
  bones[0].rotation.set(0.06 * angleScale, 0.0, -0.18 * angleScale);
  bones[1].rotation.set(0.05 * angleScale, 0.0, -0.42 * angleScale);
  bones[2].rotation.set(0.04 * angleScale, 0.0, -0.48 * angleScale);
  bones[3].rotation.set(0.0, 0.0, -0.36 * angleScale);
}
applyArmPose(1.0);

/* MorphTarget Crystal Mesh (added after Stage-1 shader warm-up tick) */
const morphMesh = buildMorphCrystalMesh();

/* Pass 1 Offscreen WebGLRenderTarget(640, 480) + Pass 2 GLSL3 Bloom/Vignette Composite */
const offscreenRT = new THREE.WebGLRenderTarget(WIDTH, HEIGHT, {
  minFilter: THREE.LinearFilter,
  magFilter: THREE.LinearFilter,
  format: THREE.RGBAFormat,
  type: THREE.UnsignedByteType,
  depthBuffer: true,
  stencilBuffer: false
});

const postScene = new THREE.Scene();
const postCam = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1);
const postUniforms = {
  uSceneTex: { value: offscreenRT.texture },
  uTexelSize: { value: new THREE.Vector2(1.0 / WIDTH, 1.0 / HEIGHT) },
  uBloomGain: { value: 0.24 }
};

const postQuad = new THREE.Mesh(
  new THREE.PlaneGeometry(2, 2),
  new THREE.RawShaderMaterial({
    glslVersion: THREE.GLSL3,
    uniforms: postUniforms,
    depthTest: false,
    depthWrite: false,
    vertexShader: [
      'in vec3 position;',
      'in vec2 uv;',
      'out vec2 vUv;',
      'void main() {',
      '  vUv = uv;',
      '  gl_Position = vec4(position.xy, 0.0, 1.0);',
      '}'
    ].join('\n'),
    fragmentShader: [
      'precision highp float;',
      'in vec2 vUv;',
      'uniform sampler2D uSceneTex;',
      'uniform vec2 uTexelSize;',
      'uniform float uBloomGain;',
      'out vec4 fragColor;',
      'vec3 brightPass(vec3 c) {',
      '  float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));',
      '  return c * smoothstep(0.52, 0.92, lum);',
      '}',
      'void main() {',
      '  vec4 base = texture(uSceneTex, vUv);',
      '  vec3 bloom = vec3(0.0);',
      '  vec2 step1 = uTexelSize * 2.5;',
      '  vec2 step2 = uTexelSize * 5.5;',
      '  bloom += brightPass(texture(uSceneTex, vUv + vec2( step1.x, 0.0)).rgb);',
      '  bloom += brightPass(texture(uSceneTex, vUv + vec2(-step1.x, 0.0)).rgb);',
      '  bloom += brightPass(texture(uSceneTex, vUv + vec2(0.0,  step1.y)).rgb);',
      '  bloom += brightPass(texture(uSceneTex, vUv + vec2(0.0, -step1.y)).rgb);',
      '  bloom += brightPass(texture(uSceneTex, vUv + vec2( step2.x,  step2.y)).rgb) * 0.7;',
      '  bloom += brightPass(texture(uSceneTex, vUv + vec2(-step2.x,  step2.y)).rgb) * 0.7;',
      '  bloom += brightPass(texture(uSceneTex, vUv + vec2( step2.x, -step2.y)).rgb) * 0.7;',
      '  bloom += brightPass(texture(uSceneTex, vUv + vec2(-step2.x, -step2.y)).rgb) * 0.7;',
      '  bloom /= 6.8;',
      '  vec2 centered = vUv * 2.0 - 1.0;',
      '  float vig = 1.0 - 0.16 * dot(centered, centered) * 0.5;',
      '  vec3 col = clamp((base.rgb + bloom * uBloomGain) * vig, 0.0, 1.0);',
      '  /* Bottom-right mini diagnostic PIP frame (116x84) showing Pass-1 raw + bloom energy */',
      '  if (vUv.x > 0.795 && vUv.x < 0.980 && vUv.y > 0.030 && vUv.y < 0.210) {',
      '    vec2 pipUv = (vUv - vec2(0.795, 0.030)) / vec2(0.185, 0.180);',
      '    bool border = pipUv.x < 0.025 || pipUv.x > 0.975 || pipUv.y < 0.035 || pipUv.y > 0.965;',
      '    if (border) {',
      '      col = vec3(0.22, 0.74, 0.97);',
      '    } else {',
      '      vec3 pipCol = texture(uSceneTex, pipUv).rgb;',
      '      col = clamp(pipCol * 1.08 + brightPass(pipCol) * 0.35, 0.0, 1.0);',
      '    }',
      '  }',
      '  fragColor = vec4(col, 1.0);',
      '}'
    ].join('\n')
  })
);
postScene.add(postQuad);

function worldToGlPixel(worldVec) {
  const ndc = worldVec.clone().project(camera);
  return {
    x: Math.max(0, Math.min(WIDTH - 1, Math.round((ndc.x * 0.5 + 0.5) * (WIDTH - 1)))),
    y: Math.max(0, Math.min(HEIGHT - 1, Math.round((ndc.y * 0.5 + 0.5) * (HEIGHT - 1))))
  };
}

function readRtPixel(rt, x, y) {
  const px = new Uint8Array(4);
  renderer.readRenderTargetPixels(rt, x, y, 1, 1, px);
  return [px[0], px[1], px[2], px[3]];
}

function readScreenPixel(gl, x, y) {
  const px = new Uint8Array(4);
  gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
  return [px[0], px[1], px[2], px[3]];
}

function luma(rgba) {
  return 0.2126 * rgba[0] + 0.7152 * rgba[1] + 0.0722 * rgba[2];
}

function renderAndVerify() {
  scene.updateMatrixWorld(true);
  camera.updateMatrixWorld(true);
  skeleton.update();

  /* Pass 1: Render 3D PBR + Skinning + Morph + PCFSoftShadowMap into offscreen WebGLRenderTarget */
  renderer.setRenderTarget(offscreenRT);
  renderer.clear(true, true, true);
  renderer.render(scene, camera);
  const pass1Calls = renderer.info.render.calls;
  const pass1Tris = renderer.info.render.triangles;

  /* Pass 2: Fullscreen GLSL3 Bloom + Vignette + PIP Composite to default framebuffer */
  renderer.setRenderTarget(null);
  renderer.render(postScene, postCam);

  const gl = renderer.getContext();
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);

  /* 1. SkinnedMesh verification: bent tip world pos vs unbent straight-up rest pose */
  const bentTipWorld = bones[3].localToWorld(new THREE.Vector3(0.0, 0.30, 0.0));
  const restTipWorld = new THREE.Vector3(-2.15, 2.80, -0.20);
  const bentTipCoord = worldToGlPixel(bentTipWorld);
  const restTipCoord = worldToGlPixel(restTipWorld);

  /* 2. MorphTarget verification: extruded upper polar crown spire vs sky above crown */
  const morphCrownWorld = new THREE.Vector3(1.95, 2.22, 0.20);
  const morphSkyWorld = new THREE.Vector3(1.95, 2.92, 0.20);
  const morphCrownCoord = worldToGlPixel(morphCrownWorld);
  const morphSkyCoord = worldToGlPixel(morphSkyWorld);

  /* 3. MeshPhysicalMaterial clearcoat highlight on hero sphere */
  const toLight = dirLight.position.clone().sub(physicalSphere.position).normalize();
  const toCam = camera.position.clone().sub(physicalSphere.position).normalize();
  const halfVec = toLight.add(toCam).normalize();
  const clearcoatWorld = physicalSphere.position.clone().add(halfVec.multiplyScalar(0.78));
  const clearcoatCoord = worldToGlPixel(clearcoatWorld);

  /* 4. PCFSoftShadowMap umbra ray from (4.8, 6.0, 3.0) through sphere (0, 1.10, 0.60) -> (-1.08, 0, 0.06) */
  const shadowWorld = new THREE.Vector3(-1.08, 0.0, 0.06);
  const litFloorWorld = new THREE.Vector3(-0.35, 0.0, 2.15);
  const shadowCoord = worldToGlPixel(shadowWorld);
  const litFloorCoord = worldToGlPixel(litFloorWorld);

  /* Sample both offscreen RenderTarget (Pass 1) and composited screen (Pass 2) */
  const rtBentTipPx = readRtPixel(offscreenRT, bentTipCoord.x, bentTipCoord.y);
  const rtRestTipPx = readRtPixel(offscreenRT, restTipCoord.x, restTipCoord.y);
  const screenBentTipPx = readScreenPixel(gl, bentTipCoord.x, bentTipCoord.y);
  const screenRestTipPx = readScreenPixel(gl, restTipCoord.x, restTipCoord.y);
  const morphCrownPx = readScreenPixel(gl, morphCrownCoord.x, morphCrownCoord.y);
  const morphSkyPx = readScreenPixel(gl, morphSkyCoord.x, morphSkyCoord.y);
  const clearcoatPx = readScreenPixel(gl, clearcoatCoord.x, clearcoatCoord.y);
  const shadowPx = readScreenPixel(gl, shadowCoord.x, shadowCoord.y);
  const litFloorPx = readScreenPixel(gl, litFloorCoord.x, litFloorCoord.y);
  const pipBorderPx = readScreenPixel(gl, Math.round(WIDTH * 0.796), Math.round(HEIGHT * 0.12));

  const skinTipLuma = luma(screenBentTipPx);
  const restTipLuma = luma(screenRestTipPx);
  const morphCrownLuma = luma(morphCrownPx);
  const morphSkyLuma = luma(morphSkyPx);
  const clearcoatLuma = luma(clearcoatPx);
  const shadowLuma = luma(shadowPx);
  const litFloorLuma = luma(litFloorPx);

  const glErr = gl.getError();
  const dataUrl = canvas.toDataURL('image/png');
  const dataUrlOk = typeof dataUrl === 'string' && dataUrl.startsWith('data:image/png;base64,') && dataUrl.length > 2048;

  const subtests = [
    ['webgl2-and-r176', Boolean(renderer.capabilities.isWebGL2) && parseInt(THREE.REVISION, 10) >= 176],
    ['pmrem-envmap-generated', Boolean(pmremRT && pmremRT.texture)],
    ['skinned-mesh-4-bones-deformed', bones.length === 4 && skinTipLuma > 65.0 && skinTipLuma > restTipLuma + 40.0],
    ['skinned-mesh-rt-pass1-verified', luma(rtBentTipPx) > luma(rtRestTipPx) + 40.0],
    ['morph-targets-silhouette-displaced', morphCrownLuma > 50.0 && morphCrownLuma > morphSkyLuma + 30.0],
    ['mesh-physical-clearcoat-highlight', clearcoatLuma > 75.0],
    ['pcf-soft-shadow-contrast', litFloorLuma > 45.0 && shadowLuma < litFloorLuma * 0.86],
    ['postfx-rendertarget-composite', pass1Calls >= 4 && pass1Tris >= 1800 && luma(pipBorderPx) > 40.0],
    ['zero-gl-error', glErr === 0],
    ['canvas-todataurl-png', dataUrlOk]
  ];

  const subtestsPassed = subtests.filter((s) => s[1]).length;
  const subtestsTotal = subtests.length;
  const ok = subtestsPassed === subtestsTotal && glErr === 0 && dataUrlOk;

  document.getElementById('m-rev').textContent = 'r' + THREE.REVISION;
  document.getElementById('m-wgl2').textContent = String(Boolean(renderer.capabilities.isWebGL2));
  document.getElementById('m-calls').textContent = String(pass1Calls);
  document.getElementById('m-tris').textContent = String(pass1Tris);
  document.getElementById('m-skin-tip').textContent = skinTipLuma.toFixed(1);
  document.getElementById('m-skin-rest').textContent = restTipLuma.toFixed(1);
  document.getElementById('m-skin-ok').textContent = (skinTipLuma > restTipLuma + 40.0) ? 'OK' : 'ERR';
  document.getElementById('m-morph-tip').textContent = morphCrownLuma.toFixed(1);
  document.getElementById('m-morph-sky').textContent = morphSkyLuma.toFixed(1);
  document.getElementById('m-morph-ok').textContent = (morphCrownLuma > morphSkyLuma + 30.0) ? 'OK' : 'ERR';
  document.getElementById('m-coat').textContent = clearcoatLuma.toFixed(1);
  document.getElementById('m-shadow').textContent = (shadowLuma / Math.max(1.0, litFloorLuma)).toFixed(2);
  document.getElementById('m-post').textContent = '640x480';

  badge.textContent = ok ? 'PASS' : 'FAIL';
  badge.className = 'badge ' + (ok ? 'pass' : 'fail');
  footerStats.textContent =
    'r' + THREE.REVISION +
    ' · subtests=' + subtestsPassed + '/' + subtestsTotal +
    ' · skinΔ=' + (skinTipLuma - restTipLuma).toFixed(1) +
    ' · morphΔ=' + (morphCrownLuma - morphSkyLuma).toFixed(1) +
    ' · shadowRatio=' + (shadowLuma / Math.max(1.0, litFloorLuma)).toFixed(3);

  const gate = {
    gate: 'WEBGL_SUBGROUP_GATE',
    project: '02-threejs-physical-skinning',
    ok: ok,
    glError: glErr,
    subtestsPassed: subtestsPassed,
    subtestsTotal: subtestsTotal,
    metrics: {
      revision: THREE.REVISION,
      isWebGL2: Boolean(renderer.capabilities.isWebGL2),
      drawCalls: pass1Calls,
      triangles: pass1Tris,
      boneCount: bones.length,
      morphInfluences: morphMesh.morphTargetInfluences.slice(),
      skinTipLuma: +skinTipLuma.toFixed(2),
      restTipLuma: +restTipLuma.toFixed(2),
      morphCrownLuma: +morphCrownLuma.toFixed(2),
      morphSkyLuma: +morphSkyLuma.toFixed(2),
      clearcoatLuma: +clearcoatLuma.toFixed(2),
      shadowLuma: +shadowLuma.toFixed(2),
      litFloorLuma: +litFloorLuma.toFixed(2),
      shadowContrastRatio: +(shadowLuma / Math.max(1.0, litFloorLuma)).toFixed(4),
      sampleCoordsGl: {
        bentTip: bentTipCoord,
        restTip: restTipCoord,
        morphCrown: morphCrownCoord,
        clearcoat: clearcoatCoord,
        shadow: shadowCoord,
        litFloor: litFloorCoord
      },
      failedSubtests: subtests.filter((s) => !s[1]).map((s) => s[0])
    },
    dataUrlOk: dataUrlOk
  };

  window.__WEBGL_GATE__ = gate;
  console.log(JSON.stringify(gate));
}

let poseStep = 0;
document.getElementById('btn-pose').addEventListener('click', () => {
  poseStep = (poseStep + 1) % 4;
  applyArmPose(0.85 + poseStep * 0.10);
  morphMesh.morphTargetInfluences[0] = 0.65 + (poseStep % 2) * 0.20;
  renderAndVerify();
});

/* Two-tick shader warm-up avoids mid-regex GC stack overflow under 1 MiB host stack budget */
setTimeout(() => {
  renderer.setRenderTarget(offscreenRT);
  renderer.render(scene, camera);
  setTimeout(() => {
    scene.add(morphMesh);
    renderAndVerify();
  }, 0);
}, 0);
