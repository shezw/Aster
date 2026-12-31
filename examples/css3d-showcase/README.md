<!-- Aster | CSS Transforms Level 2 3D Architectural Showcase | 2026-12-31
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->

# CSS 3D Architectural Showcase

Interactive CSS Transforms Level 2 (`transform-style: preserve-3d`, `perspective: 800px`, `backface-visibility: hidden`) and W3C 4x4 `DOMMatrix` showcase featuring a 6-face architectural cube, a 6-panel 3D ring carousel, live 4x4 matrix telemetry, and automated `document.elementFromPoint` 3D ray-plane hit-test verification.

## Running

```sh
./build-web3d/runtime/aster_view_demo \
  --meditation \
  --app examples/css3d-showcase \
  --backend roman \
  --viewport 800x600 \
  --budget-mib unlimited \
  --frames 4 \
  --dump /tmp/css3d-roman.argb
```

Replace `--backend roman` with `--backend gpu` to verify the hardware GPU compositor path, or omit `--meditation --frames --dump` to interact in a desktop window.

## Verification Contract (`window.__CSS3D_GATE__`)

On startup, `app.js` verifies and logs `JSON.stringify(window.__CSS3D_GATE__)`:

- `perspective === "800px"`, `preserve3d === true`, and `backfaceHidden === true`.
- 4x4 `DOMMatrix` computed from `getComputedStyle(cube).transform` reports `is2D === false`, unit determinant (`1.0`), and `M * M.inverse()` residual `< 1e-6`.
- Homogeneous 3D projection via `DOMMatrix` + `DOMPoint` and `document.elementFromPoint(x, y)` matches all 3 visible front-pose cube faces (`#face-front`, `#face-left`, `#face-top`), all 3 rear-pose cube faces (`#face-back`, `#face-right`, `#face-bottom`) after a 180-degree rotation, and the front carousel bay (`#panel-0`) while back-facing panels (`#panel-2`, `#panel-3`, `#panel-4`) are culled.
