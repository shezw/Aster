# SVG Quick Reference

English | [简体中文](../../zh-CN/api/web/svg.md)

SVG rendering is gated by CMake `-DSVG_ENABLE=ON` (default `ON`). External static `.svg` images via `<img>` or CSS `url()` additionally require `-DXML_ENABLE=ON`.

## Supported SVG Surface

| Area | Supported Features | Notes / Limits |
| --- | --- | --- |
| **Inline Elements** | `<svg>`, `<g>`, `<defs>`, `<symbol>`, `<use>`, `<path>`, `<rect>`, `<circle>`, `<ellipse>`, `<line>`, `<polyline>`, `<polygon>`, `<linearGradient>`, `<radialGradient>`, `<stop>`, `<clipPath>` | Same-document `<use href="#id">`, nested `viewBox`, `preserveAspectRatio`. |
| **Styling & Paint** | `fill`, `stroke`, `stroke-width`, `stroke-linecap`, `stroke-linejoin`, `stroke-dasharray`, `stroke-dashoffset`, `opacity`, `fill-opacity`, `stroke-opacity`, `currentColor`, CSS cascade & presentation attributes, 2D `transform`, referenced gradients & clips | Inline SVG inherits CSS `color` (`currentColor`) cleanly for icon theming. |
| **External Static SVG** | `<img src="icon.svg">`, CSS `background-image: url(...)` | Runs isolated & static (no scripts, no external sub-resources, no CSS leakage from host document). |
| **Geometry Queries** | `getBBox()`, `getCTM()`, `getScreenCTM()`, `getBoundingClientRect()`, `isPointInFill()`, `isPointInStroke()` | Works even on detached SVG nodes and headless documents. |
| **Input & Hit Testing** | Pointer hit-testing on basic shapes & paths, pointer capture (`setPointerCapture`), keyboard focus (`tabindex`), multi-touch drag | Use inverse `getScreenCTM()` to map `clientX`/`clientY` into SVG `viewBox` user coordinates. |

> **Current Boundaries**: `<text>`, `<foreignObject>`, SMIL animations, and SVG `<filter>` primitives are not yet implemented. Use HTML overlays for text labels and CSS `filter` for visual effects.
>
> **v0.2.0 Stability**: Dynamic SVG mutations reclaim unreferenced clip DAG nodes cleanly, invalidate cross-SVG `<clipPath>` dependencies accurately, and guard attribute/tree updates against stale geometry or leaks.

## Examples

### Themed Icon Sprite (`<symbol>` + `<use>` + `currentColor`)
```html
<svg style="display:none">
  <defs>
    <symbol id="icon-bolt" viewBox="0 0 24 24">
      <path d="M13 2L4 14h7l-1 8 9-12h-7l1-8z" fill="currentColor" />
    </symbol>
  </defs>
</svg>

<button style="color:#f59e0b">
  <svg width="20" height="20"><use href="#icon-bolt" /></svg>
</button>
```

### Converting Pointer Coordinates into SVG User Space
```js
knob.addEventListener('pointerdown', e => {
  knob.setPointerCapture(e.pointerId);
});

knob.addEventListener('pointermove', e => {
  if (!knob.hasPointerCapture(e.pointerId)) return;
  const inv = svg.getScreenCTM().inverse();
  const pt = new DOMPoint(e.clientX, e.clientY).matrixTransform(inv);
  knob.setAttribute('cx', pt.x.toFixed(1));
  knob.setAttribute('cy', pt.y.toFixed(1));
});
```
