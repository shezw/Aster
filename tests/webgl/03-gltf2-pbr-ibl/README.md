<!-- Aster | Spec-Compliant glTF 2.0 Loader & Khronos Split-Sum IBL WebGL2 Viewer | 2026-12-31
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->

# 03 — Spec-Compliant glTF 2.0 Loader & Khronos Split-Sum IBL Viewer

Standalone `800x600` WebGL 2.0 application embedding a valid **Khronos glTF 2.0** multi-node asset (`buffers`, `bufferViews`, `accessors`, `images`, `samplers`, `textures`, `materials`, `meshes`, `nodes`) and rendering it through a spec-compliant glTF 2.0 scene parser and Split-Sum Image-Based Lighting pipeline:

1. **Khronos glTF 2.0 Asset & Hierarchy**: Multi-node sci-fi core assembly exercising TRS (`translation`, `rotation` quaternion, `scale`) and 4x4 `matrix` node hierarchy transforms, `image/png` binary `bufferViews` decoded via `createImageBitmap(Blob)`, `pbrMetallicRoughness`, `normalTexture`, `emissiveFactor`, `alphaMode: "OPAQUE"`, `alphaMode: "MASK"` (`alphaCutoff: 0.5` `discard`), and sorted `alphaMode: "BLEND"` passes.
2. **GPU Hammersley BRDF Integration LUT (`128x128` `RGBA16F`)**: Baked at startup into an FBO via a GLSL ES 3.00 Van der Corput quasi-Monte-Carlo GGX shader (64 samples/texel) and verified via grazing vs. normal-incidence Fresnel readback.
3. **Mipmapped `TEXTURE_CUBE_MAP` Prefiltered Environment Map**: 7-level roughness-convolved studio sky-ground + softbox cubemap sampled via `textureLod(uEnvCube, R, roughness * uMaxMip)` for specular IBL and diffuse irradiance, followed by ACES Filmic tone mapping.
