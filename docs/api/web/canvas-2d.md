# Canvas 2D Quick Reference

English | [简体中文](../../zh-CN/api/web/canvas-2d.md)

Aster's `<canvas>` 2D context runs identically on both **Cairo/Pixman** and **ThorVG** backends, participates in the instance memory budget, includes integer `fillRect`/`fillStyle` fast paths with optional `acc2d.h` solid-fill offload, and supports PNG export.

## Supported API Surface

| Area | Supported Methods & Properties | Notes / Limits |
| --- | --- | --- |
| **Context** | `canvas.getContext('2d', { alpha })`, `getContextAttributes()`, `save()`, `restore()`, `reset()` | `alpha: false` initializes an opaque black backing store. |
| **Rectangles & Paths** | `fillRect`, `strokeRect`, `clearRect`, `beginPath`, `closePath`, `moveTo`, `lineTo`, `quadraticCurveTo`, `bezierCurveTo`, `arc`, `arcTo`, `ellipse`, `rect`, `roundRect`, `fill`, `stroke`, `clip`, `Path2D` (incl. `addPath`), `isPointInPath`, `isPointInStroke` | Supports both `'nonzero'` and `'evenodd'` fill rules. |
| **Paint & Styles** | `fillStyle`, `strokeStyle`, `lineWidth`, `lineCap`, `lineJoin`, `miterLimit`, `setLineDash`, `getLineDash`, `lineDashOffset`, `createLinearGradient`, `createRadialGradient`, `createPattern` (with `setTransform`) | Conic gradients are not yet implemented. |
| **Transforms** | `translate`, `rotate`, `scale`, `transform`, `setTransform`, `resetTransform`, `getTransform` (`DOMMatrix` 2D subset) | All state stacks cleanly with `save()` / `restore()`. |
| **Compositing** | `globalAlpha`, `globalCompositeOperation` (standard Porter-Duff + core blend modes such as `multiply`, `screen`, `overlay`, `darken`, `lighten`) | Unsupported blend mode strings are ignored per spec (keep previous mode). |
| **Images & Pixels** | `drawImage` (3/5/9-arg forms from `<img>` or `<canvas>`), `imageSmoothingEnabled`, `createImageData`, `getImageData`, `putImageData` | Sources snapshot cleanly; self-copy works safely. |
| **Text** | `font`, `textAlign`, `textBaseline`, `direction`, `fillText`, `strokeText`, `measureText` | Shares Aster's FreeType / HarfBuzz / ICU BiDi pipeline (supports CJK, Arabic, RTL). |
| **Export** | `canvas.toDataURL('image/png')`, `canvas.toBlob(cb, 'image/png')` | Encodes real RGBA pixels as RFC 2083 PNG; unsupported MIME types fall back to PNG per HTML spec. |

> **Current Boundaries**: No `OffscreenCanvas`, no `createConicGradient()`, no WebGL context yet.

## Examples

### Drawing with `Path2D`, Gradients, Dashes & Text
```js
const canvas = document.getElementById('gauge');
const ctx = canvas.getContext('2d', { alpha: true });

// Linear gradient background bar
const grad = ctx.createLinearGradient(0, 0, canvas.width, 0);
grad.addColorStop(0, '#0ea5e9');
grad.addColorStop(1, '#22c55e');

const pill = new Path2D();
pill.roundRect(16, 20, 240, 44, 12);
ctx.fillStyle = grad;
ctx.fill(pill);

// Dashed accent ring
ctx.save();
ctx.setLineDash([8, 4]);
ctx.lineWidth = 3;
ctx.strokeStyle = '#ffffff';
ctx.beginPath();
ctx.arc(300, 42, 20, 0, Math.PI * 2);
ctx.stroke();
ctx.restore();

// Multilingual text via shared HarfBuzz/BiDi pipeline
ctx.font = '600 18px sans-serif';
ctx.fillStyle = '#0f172a';
ctx.fillText('Aster 2D · 温度 24.5°C', 28, 48);
```

### Exporting a Canvas to PNG
```js
const dataUrl = canvas.toDataURL('image/png');
canvas.toBlob(blob => {
  if (blob) console.log('PNG bytes:', blob.size, blob.type);
}, 'image/png');
```
