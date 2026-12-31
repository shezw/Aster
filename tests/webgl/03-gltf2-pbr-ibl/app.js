/* Aster | glTF 2.0 Metallic-Roughness & Split-Sum IBL Validation Entry | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import { buildSciFiCoreGltf2Asset } from './gltf_asset.js';
import {
  precomputeBrdfLutGpu,
  createPrefilteredEnvCubemap,
  createGltf2PbrRenderer,
  mat4Identity,
  mat4Mul,
  mat4Perspective,
  mat4LookAt,
  mat4FromTrs
} from './gltf_pbr_renderer.js';

let WIDTH = 640;
let HEIGHT = 480;
let CURRENT_DPR = 1;

function syncCanvasBacking(canvas) {
  CURRENT_DPR = Math.min(Math.max(window.devicePixelRatio || 1, 1), 2.5);
  const rect = canvas.getBoundingClientRect();
  const cssW = Math.max(320, Math.round(rect.width || 640));
  const cssH = Math.max(240, Math.round(rect.height || 480));
  WIDTH = Math.round(cssW * CURRENT_DPR);
  HEIGHT = Math.round(cssH * CURRENT_DPR);
  if (canvas.width !== WIDTH || canvas.height !== HEIGHT) {
    canvas.width = WIDTH;
    canvas.height = HEIGHT;
  }
}

function projectWorldToGl(worldPt, viewProj) {
  const x = worldPt[0], y = worldPt[1], z = worldPt[2];
  const cx = viewProj[0] * x + viewProj[4] * y + viewProj[8] * z + viewProj[12];
  const cy = viewProj[1] * x + viewProj[5] * y + viewProj[9] * z + viewProj[13];
  const cw = viewProj[3] * x + viewProj[7] * y + viewProj[11] * z + viewProj[15];
  const ndcX = cx / cw;
  const ndcY = cy / cw;
  return {
    x: Math.max(0, Math.min(WIDTH - 1, Math.round((ndcX * 0.5 + 0.5) * (WIDTH - 1)))),
    y: Math.max(0, Math.min(HEIGHT - 1, Math.round((ndcY * 0.5 + 0.5) * (HEIGHT - 1))))
  };
}

function readGlPixel(gl, x, y) {
  const px = new Uint8Array(4);
  gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
  return [px[0], px[1], px[2], px[3]];
}

function luma(rgba) {
  return 0.2126 * rgba[0] + 0.7152 * rgba[1] + 0.0722 * rgba[2];
}

async function main() {
  const canvas = document.getElementById('webgl-canvas');
  const badge = document.getElementById('gate-badge');
  const footerStats = document.getElementById('footer-stats');

  syncCanvasBacking(canvas);

  const gl = canvas.getContext('webgl2', {
    alpha: false,
    depth: true,
    stencil: false,
    antialias: true,
    preserveDrawingBuffer: true
  });

  /* 1. Build real spec-compliant glTF 2.0 JSON asset (base64 binary buffer + PNG bufferViews) */
  const gltfJson = buildSciFiCoreGltf2Asset();

  /* 2. GPU Precompute: 128x128 Hammersley Split-Sum BRDF Integration LUT & Mipmapped HDR Env Cube */
  const brdfInfo = precomputeBrdfLutGpu(gl, 128);
  const envInfo = createPrefilteredEnvCubemap(gl, 32);

  /* 3. Parse glTF 2.0 hierarchy, buffers, accessors, textures, materials & build WebGL2 renderer */
  const viewer = await createGltf2PbrRenderer(gl, gltfJson, {
    brdfLut: brdfInfo.texture,
    envCube: envInfo.texture,
    maxMip: envInfo.maxMip
  });

  let camYaw = 0.0;
  let camPitch = 0.068;
  let yawDeg = 0;
  let pitchDeg = 0;

  function computeCamera() {
    const dist = 4.95;
    const cp = Math.cos(camPitch);
    const camPos = [
      Math.sin(camYaw) * cp * dist,
      0.04 + Math.sin(camPitch) * dist,
      Math.cos(camYaw) * cp * dist
    ];
    const target = [0.0, 0.04, 0.0];
    const proj = mat4Perspective((40 * Math.PI) / 180, WIDTH / Math.max(1, HEIGHT), 0.1, 40.0);
    const view = mat4LookAt(camPos, target, [0.0, 1.0, 0.0]);
    return { camPos, viewProj: mat4Mul(proj, view) };
  }

  function buildRootMatrix() {
    if (yawDeg === 0 && pitchDeg === 0) return mat4Identity();
    const hy = ((yawDeg * Math.PI) / 180.0) * 0.5;
    const hp = ((pitchDeg * Math.PI) / 180.0) * 0.5;
    const cy = Math.cos(hy), sy = Math.sin(hy);
    const cp = Math.cos(hp), sp = Math.sin(hp);
    const qx = sp * cy;
    const qy = cp * sy;
    const qz = -sp * sy;
    const qw = cp * cy;
    return mat4FromTrs([0, 0, 0], [qx, qy, qz, qw], [1, 1, 1]);
  }

  function renderFrameOnly() {
    syncCanvasBacking(canvas);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, WIDTH, HEIGHT);
    gl.clearColor(0.035, 0.063, 0.118, 1.0);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    const { camPos, viewProj } = computeCamera();
    const drawCount = viewer.renderScene(viewProj, camPos, buildRootMatrix());
    return { drawCount, viewProj };
  }

  function renderAndVerify() {
    const { drawCount, viewProj } = renderFrameOnly();

    /* Verification Sample Coordinates in World Space:
     * 1. Emissive Core seen THROUGH the OuterLatticeCage central alpha-masked window (0, 0.16, 0.54)
     * 2. Lateral alpha-masked cutout hole at u=0.336, v=0.50 -> theta = -0.328*PI (-1.030 rad):
     *    (-1.12 * sin(1.030), 0.16, 1.12 * cos(1.030)) = (-0.960, 0.16, 0.576) -> outside core (r=0.54), sees straight to dark background!
     * 3. Solid metallic gold lattice crown rib above core (u=0.50, v=0.28 -> phi=0.22*PI=0.691 rad):
     *    (0.0, 0.16 + 1.12 * sin(0.691), 1.12 * cos(0.691)) = (0.0, 0.874, 0.863) -> solid metallic rib!
     * 4. Mirror Chrome IBL Probe (-1.72, 0.18, 0.35, r=0.52):
     *    Upper sky-reflecting hemisphere (-1.62, 0.48, 0.76) vs lower ground-reflecting hemisphere (-1.72, -0.22, 0.76)
     * 5. Translucent Energy Shield (alphaMode: BLEND) at (+1.68, 0.18, 1.00)
     * 6. Glossy Obsidian Dielectric Pedestal top lip at (0.0, -0.88, 1.12) */
    const coreCoord = projectWorldToGl([0.0, 0.16, 0.54], viewProj);
    const maskCutoutCoord = projectWorldToGl([-0.75, 0.16, 0.54], viewProj);
    const solidRibCoord = projectWorldToGl([0.0, 0.88, 0.72], viewProj);
    const chromeSkyCoord = projectWorldToGl([-1.42, 0.44, 0.72], viewProj);
    const chromeGroundCoord = projectWorldToGl([-1.48, -0.20, 0.72], viewProj);
    const blendShieldCoord = projectWorldToGl([1.46, 0.18, 0.90], viewProj);
    const bgSkyCoord = { x: Math.round(24 * CURRENT_DPR), y: HEIGHT - Math.round(24 * CURRENT_DPR) };

    const corePx = readGlPixel(gl, coreCoord.x, coreCoord.y);
    const maskCutoutPx = readGlPixel(gl, maskCutoutCoord.x, maskCutoutCoord.y);
    const solidRibPx = readGlPixel(gl, solidRibCoord.x, solidRibCoord.y);
    const chromeSkyPx = readGlPixel(gl, chromeSkyCoord.x, chromeSkyCoord.y);
    const chromeGroundPx = readGlPixel(gl, chromeGroundCoord.x, chromeGroundCoord.y);
    const blendShieldPx = readGlPixel(gl, blendShieldCoord.x, blendShieldCoord.y);
    const bgSkyPx = readGlPixel(gl, bgSkyCoord.x, bgSkyCoord.y);

    const coreLuma = luma(corePx);
    const maskCutoutLuma = luma(maskCutoutPx);
    const solidRibLuma = luma(solidRibPx);
    const chromeSkyLuma = luma(chromeSkyPx);
    const chromeGroundLuma = luma(chromeGroundPx);
    const blendShieldLuma = luma(blendShieldPx);
    const bgLuma = luma(bgSkyPx);

    const glErr = gl.getError();
    const dataUrl = canvas.toDataURL('image/png');
    const dataUrlOk = typeof dataUrl === 'string' && dataUrl.startsWith('data:image/png;base64,') && dataUrl.length > 2048;

    const subtests = [
      ['gltf2-spec-header-and-hierarchy',
        gltfJson.asset.version === '2.0' && viewer.nodeCount === 7 && viewer.meshCount === 6 && viewer.materialCount === 5],
      ['gpu-hammersley-brdf-lut-baked',
        brdfInfo.normalInc[0] > 0.55 && brdfInfo.grazing[1] > brdfInfo.normalInc[1] + 0.05],
      ['mipmapped-env-cubemap-created', envInfo.maxMip >= 5],
      ['emissive-core-visible-through-mask-window', coreLuma > 140.0 && corePx[0] > 180],
      ['alpha-mask-discard-cutout-transparency', Math.abs(maskCutoutLuma - bgLuma) < 22.0 && solidRibLuma > maskCutoutLuma + 50.0],
      ['metallic-rib-pbr-shading', solidRibLuma > 75.0 && solidRibLuma > maskCutoutLuma + 55.0],
      ['chrome-split-sum-ibl-sky-vs-ground-reflection', chromeSkyLuma > 95.0 && chromeSkyLuma > chromeGroundLuma + 28.0],
      ['alpha-blend-energy-shield-translucent', blendShieldLuma > bgLuma + 22.0 && blendShieldPx[2] > blendShieldPx[0] + 35],
      ['zero-gl-error', glErr === 0],
      ['canvas-todataurl-png', dataUrlOk]
    ];

    const subtestsPassed = subtests.filter((s) => s[1]).length;
    const subtestsTotal = subtests.length;
    const ok = subtestsPassed === subtestsTotal && glErr === 0 && dataUrlOk;

    document.getElementById('m-spec').textContent = 'glTF ' + gltfJson.asset.version;
    document.getElementById('m-nodes').textContent = String(viewer.nodeCount);
    document.getElementById('m-meshes').textContent = String(viewer.meshCount);
    document.getElementById('m-mats').textContent = String(viewer.materialCount);
    document.getElementById('m-lut').textContent = brdfInfo.size + (brdfInfo.isFloat ? ' F16' : ' U8');
    document.getElementById('m-mips').textContent = String(envInfo.maxMip + 1);
    document.getElementById('m-chrome').textContent = chromeSkyLuma.toFixed(1);
    document.getElementById('m-core').textContent = coreLuma.toFixed(1);
    document.getElementById('m-mask').textContent = maskCutoutLuma.toFixed(1);
    document.getElementById('m-rib').textContent = solidRibLuma.toFixed(1);
    document.getElementById('m-blend').textContent = blendShieldLuma.toFixed(1);

    badge.textContent = ok ? 'PASS' : 'FAIL';
    badge.className = 'badge ' + (ok ? 'pass' : 'fail');
    footerStats.textContent =
      'glTF 2.0 · draws=' + drawCount +
      ' · subtests=' + subtestsPassed + '/' + subtestsTotal +
      ' · core=' + coreLuma.toFixed(1) +
      ' · maskCut=' + maskCutoutLuma.toFixed(1) +
      ' · chromeIBL=' + chromeSkyLuma.toFixed(1);

    const gate = {
      gate: 'WEBGL_SUBGROUP_GATE',
      project: '03-gltf2-pbr-ibl',
      ok: ok,
      glError: glErr,
      subtestsPassed: subtestsPassed,
      subtestsTotal: subtestsTotal,
      metrics: {
        gltfVersion: gltfJson.asset.version,
        nodes: viewer.nodeCount,
        meshes: viewer.meshCount,
        materials: viewer.materialCount,
        textures: viewer.textureCount,
        draws: drawCount,
        brdfLutFloat: brdfInfo.isFloat,
        brdfNormalInc: brdfInfo.normalInc.map((v) => +v.toFixed(4)),
        brdfGrazing: brdfInfo.grazing.map((v) => +v.toFixed(4)),
        envCubeMips: envInfo.maxMip + 1,
        emissiveCoreLuma: +coreLuma.toFixed(2),
        maskCutoutLuma: +maskCutoutLuma.toFixed(2),
        solidRibLuma: +solidRibLuma.toFixed(2),
        chromeSkyLuma: +chromeSkyLuma.toFixed(2),
        chromeGroundLuma: +chromeGroundLuma.toFixed(2),
        blendShieldLuma: +blendShieldLuma.toFixed(2),
        sampleCoordsGl: {
          core: coreCoord,
          maskCutout: maskCutoutCoord,
          solidRib: solidRibCoord,
          chromeSky: chromeSkyCoord,
          chromeGround: chromeGroundCoord,
          blendShield: blendShieldCoord
        },
        failedSubtests: subtests.filter((s) => !s[1]).map((s) => s[0])
      },
      dataUrlOk: dataUrlOk
    };

    window.__WEBGL_GATE__ = gate;
    console.log(JSON.stringify(gate));
  }

  let paused = false;
  let dragging = false;
  let lastMx = 0;
  let lastMy = 0;

  canvas.addEventListener('mousedown', (ev) => {
    dragging = true;
    lastMx = ev.clientX;
    lastMy = ev.clientY;
  });
  window.addEventListener('mouseup', () => { dragging = false; });
  window.addEventListener('mousemove', (ev) => {
    if (!dragging) return;
    const dx = ev.clientX - lastMx;
    const dy = ev.clientY - lastMy;
    lastMx = ev.clientX;
    lastMy = ev.clientY;
    camYaw -= dx * 0.007;
    camPitch = Math.max(-0.55, Math.min(0.85, camPitch + dy * 0.006));
  });

  const btnToggle = document.getElementById('btn-toggle');
  if (btnToggle) {
    btnToggle.addEventListener('click', () => {
      paused = !paused;
      btnToggle.textContent = paused ? 'Resume' : 'Pause';
    });
  }

  document.getElementById('btn-orbit').addEventListener('click', () => {
    yawDeg = (yawDeg + 18) % 360;
    renderFrameOnly();
  });

  renderAndVerify();

  let prevTs = performance.now();
  let animSec = 0;
  function animate(now) {
    const dt = Math.min(0.05, Math.max(0, (now - prevTs) * 0.001));
    prevTs = now;
    if (!paused) {
      animSec += dt;
      yawDeg = (yawDeg + dt * 34.0) % 360;
      pitchDeg = Math.sin(animSec * 1.15) * 9.5;
    }
    const { drawCount } = renderFrameOnly();
    footerStats.textContent =
      'glTF 2.0 · 4x MSAA · DPR=' + CURRENT_DPR.toFixed(2) + ' (' + WIDTH + 'x' + HEIGHT + ')' +
      ' · draws=' + drawCount + ' · yaw=' + yawDeg.toFixed(1) + 'deg · drag to orbit';
    requestAnimationFrame(animate);
  }
  requestAnimationFrame(animate);
}

main().catch((err) => {
  const badge = document.getElementById('gate-badge');
  if (badge) {
    badge.textContent = 'FAIL';
    badge.className = 'badge fail';
  }
  const failGate = {
    gate: 'WEBGL_SUBGROUP_GATE',
    project: '03-gltf2-pbr-ibl',
    ok: false,
    glError: -1,
    subtestsPassed: 0,
    subtestsTotal: 10,
    metrics: { error: String((err && err.stack) || err) },
    dataUrlOk: false
  };
  window.__WEBGL_GATE__ = failGate;
  console.log(JSON.stringify(failGate));
});
