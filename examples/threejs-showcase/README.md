<!-- Aster | Three.js r176 WebGL2 Production Showcase | 2026-12-31
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->

# Three.js WebGL2 Production Showcase

Deterministic 640x480 WebGL2 3D scene built on unmodified production **Three.js r176** (`0.176.0`, MIT License in `vendor/LICENSE`).

## Scene Capabilities Exercised

- **Renderer & Shadows**: `THREE.WebGLRenderer({ canvas, antialias: true, preserveDrawingBuffer: true })`, ACES Filmic tone mapping, and 1024x1024 `PCFShadowMap` driven by `DirectionalLight`, `AmbientLight`, `HemisphereLight`, `PointLight`, and `FogExp2`.
- **PBR Materials & Textures**:
  - Metallic/roughness `MeshStandardMaterial` gold `TorusKnotGeometry` and cyan `SphereGeometry` casting shadows onto a `PlaneGeometry` floor textured with both a 2D-`<canvas>` procedural checkerboard `CanvasTexture` and a `DataTexture` roughness map.
  - Beveled `BoxGeometry` with a procedural tangent-space normal map `DataTexture`.
  - 12-pillar `InstancedMesh` ring with per-instance 4x4 matrices and HSL colors.
  - Semi-transparent alpha-blended `IcosahedronGeometry` glass crystal.
  - Custom WebGL2 GLSL ES 3.00 `RawShaderMaterial` (`THREE.GLSL3`) additive energy halo.

## Running

```sh
./build-web3d/runtime/aster_view_demo \
  --meditation \
  --app examples/threejs-showcase \
  --backend roman \
  --viewport 640x530 \
  --budget-mib unlimited \
  --system-fonts \
  --run-ms 1200 \
  --dump /tmp/threejs-roman.argb
```

## Verification Contract (`window.__THREE_GATE__`)

After rendering, `app.js` reads back key WebGL2 pixels via `gl.readPixels`, exports `canvas.toDataURL('image/png')`, exposes `window.__THREE_GATE__`, and logs `JSON.stringify(window.__THREE_GATE__)` with `{ ok, revision, isWebGL2, drawCalls, triangles, centerPixel, shadowPixel, litSpherePixel, dataUrlPrefix }`.
