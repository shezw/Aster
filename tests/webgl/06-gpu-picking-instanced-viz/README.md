<!--
    Aster
    tests/webgl/06-gpu-picking-instanced-viz/README.md    2026-12-31
     ______     __  __     ______     ______     __     __
    /\  ___\   /\ \_\ \   /\  ___\   /\___  \   /\ \  _ \ \
    \ \___  \  \ \  __ \  \ \  __\   \/_/  /__  \ \ \/ ".\ \
     \/\_____\  \ \_\ \_\  \ \_____\   /\_____\  \ \__/".~\_\
      \/_____/   \/_/\/_/   \/_____/   \/_____/   \/_/   \/_/.com
    @link    : https://shezw.com
    @author  : shezw
    @email   : hello@shezw.com
-->

# `06-gpu-picking-instanced-viz`

Deck.gl / Mapbox GL / CesiumJS-style massive instanced 3D geospatial visualization and GPU color-ID picking validation on Aster + XJS + `xuper3d`:

- **Massive Hardware Instancing (`8,192` Hexagonal Prisms)**: Renders a `128×64` honeycomb digital elevation & density field (`147,456` triangles per pass) in a single `gl.drawElementsInstanced` call using float + integer (`gl.vertexAttribIPointer`) per-instance divisors and `gl_InstanceID`.
- **`std140` Uniform Buffer Object & 2D `<canvas>` Overlay**: Drives camera projection and 8-stop scientific Viridis/Plasma color ramps from `CameraAndPaletteBlock`, and composites a dynamic HTML5 2D `<canvas>` legend uploaded via `gl.texImage2D(..., hudCanvas)`.
- **Offscreen 24-Bit RGBA8 GPU Object-ID Picking**: Encodes `id = gl_InstanceID + 1` into 24-bit RGB (`NEAREST`, blending & dithering disabled), projects 5 known world centroids through `viewProjMatrix`, verifies 5/5 exact `gl.readPixels` decoded ID matches, and highlights the picked columns in gold.
