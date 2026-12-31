<!--
    Aster
    tests/webgl/04-shadertoy-sdf-raymarch/README.md    2026-12-31
     ______     __  __     ______     ______     __     __
    /\  ___\   /\ \_\ \   /\  ___\   /\___  \   /\ \  _ \ \
    \ \___  \  \ \  __ \  \ \  __\   \/_/  /__  \ \ \/ ".\ \
     \/\_____\  \ \_\ \_\  \ \_____\   /\_____\  \ \__/".~\_\
      \/_____/   \/_/\/_/   \/_____/   \/_____/   \/_/   \/_/.com
    @link    : https://shezw.com
    @author  : shezw
    @email   : hello@shezw.com
-->

# `04-shadertoy-sdf-raymarch`

Shadertoy-compatible `#version 300 es` WebGL 2.0 validation benchmark testing complex procedural fragment compilation and execution on Aster + XJS + `xuper3d`:

- **Shadertoy Host Uniform Harness**: `iResolution`, `iTime`, `iMouse`, `iFrame`, `iChannel0` (`256×256` `RGBA8` procedural LUT), and `iChannel1` (`32×32×32` `TEXTURE_3D` volumetric Perlin-Worley FBM), driving standard `mainImage(out vec4 fragColor, in vec2 fragCoord)`.
- **CSG SDF Architecture & Optics**: Fluted four-column temple colonnade, smooth-boolean twisted torus monument, refractive/reflective metallic-glass orb, 24-step penumbra soft shadows, 5-tap SDF ambient occlusion, 2-bounce Fresnel reflections, analytical `dFdx`/`dFdy` box-filtered checkerboard floor, and ACES Filmic tone mapping.
