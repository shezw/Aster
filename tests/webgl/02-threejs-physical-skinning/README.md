<!-- Aster | Three.js r176 MeshPhysicalMaterial, SkinnedMesh, MorphTargets & Post-FX RenderTarget | 2026-12-31
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->

# 02 — Three.js `r176` Physical Materials, Skeletal Skinning, Morph Targets & Post-FX

Self-contained `800x600` Three.js `r176` WebGL 2.0 application validating production features beyond basic `MeshStandardMaterial`:

1. **`SkinnedMesh` + `Skeleton` + 4-`Bone` Hierarchy**: Articulated multi-segment cybernetic spire deformed on the GPU via WebGL 2.0 bone matrices/textures, verified by comparing `readPixels` at the projected bent tip against the straight-up rest-pose coordinate.
2. **`MorphTarget` Geometry (`geometry.morphAttributes.position`)**: Dual-target morph-blended crystal (`morphTargetInfluences = [0.75, 0.35]`) verified via projected silhouette displacement outside the unmorphed sphere radius.
3. **`MeshPhysicalMaterial` + `PMREMGenerator` + `PCFSoftShadowMap`**: Clearcoat (`clearcoat: 1.0`, `clearcoatRoughness: 0.08`), `ior: 1.6`, `sheen: 0.6`, tangent-space microfacet normal mapping, equirectangular `PMREMGenerator` environment lighting, and soft PCF shadow mapping.
4. **2-Pass Offscreen `THREE.WebGLRenderTarget(640, 480)` Composite**: Renders the 3D scene to an offscreen render target (`readRenderTargetPixels` verified) followed by a GLSL ES 3.00 bright-pass bloom, radial vignette, and PIP composite pass.
