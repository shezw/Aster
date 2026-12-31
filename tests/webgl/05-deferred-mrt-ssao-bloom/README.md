<!--
    Aster
    tests/webgl/05-deferred-mrt-ssao-bloom/README.md    2026-12-31
     ______     __  __     ______     ______     __     __
    /\  ___\   /\ \_\ \   /\  ___\   /\___  \   /\ \  _ \ \
    \ \___  \  \ \  __ \  \ \  __\   \/_/  /__  \ \ \/ ".\ \
     \/\_____\  \ \_\ \_\  \ \_____\   /\_____\  \ \__/".~\_\
      \/_____/   \/_/\/_/   \/_____/   \/_____/   \/_/   \/_/.com
    @link    : https://shezw.com
    @author  : shezw
    @email   : hello@shezw.com
-->

# `05-deferred-mrt-ssao-bloom`

Modern WebGL 2.0 multi-pass deferred shading and screen-space post-processing pipeline on Aster + XJS + `xuper3d`:

- **Pass 1 — 4-Target `RGBA16F` G-Buffer MRT**: Enables `EXT_color_buffer_float` and renders a multi-mesh architectural courtyard into `COLOR_ATTACHMENT0..3` (`viewPosition + linearDepth`, `viewNormal + roughness`, `albedo + metallic`, `hdrEmissive + matId`) plus a `DEPTH_COMPONENT24` depth texture.
- **Pass 2 — 16-Tap Hemisphere SSAO + Bilateral Blur**: Evaluates screen-space ambient occlusion from a `std140` Uniform Buffer Object (`SsaoKernelBlock`) and `4×4` tangent-space rotation noise texture, followed by a `5×5` depth/normal-aware bilateral filter.
- **Pass 3–5 — 16-Light Deferred HDR PBR + Separable Gaussian Bloom + ACES Composite**: Shades the G-Buffer with 16 dynamic point lights (`LightBlock` `std140` UBO), extracts unclamped HDR bright regions into half-resolution `RGBA16F` ping-pong framebuffers for 3-iteration 9-tap separable Gaussian blur, and composites with ACES Filmic tone mapping.
