# Canvas 2D 速查

[English](../../../api/web/canvas-2d.md) | 简体中文

Aster 的 `<canvas>` 2D 上下文在 **Cairo/Pixman** 与 **ThorVG** 双后端上行为一致，全部像素缓冲计入实例内存预算，内置整数 `fillRect`/`fillStyle` 快速路径与可选 `acc2d.h` 实色填充卸载，并支持标准 PNG 导出。

## 已支持接口总览

| 分类 | 已支持的方法与属性 | 说明 / 边界 |
| --- | --- | --- |
| **上下文** | `canvas.getContext('2d', { alpha })`、`getContextAttributes()`、`save()`、`restore()`、`reset()` | `alpha: false` 初始化不透明黑色底图。 |
| **矩形与路径** | `fillRect`、`strokeRect`、`clearRect`、`beginPath`、`closePath`、`moveTo`、`lineTo`、`quadraticCurveTo`、`bezierCurveTo`、`arc`、`arcTo`、`ellipse`、`rect`、`roundRect`、`fill`、`stroke`、`clip`、`Path2D`（含 `addPath`）、`isPointInPath`、`isPointInStroke` | 支持 `'nonzero'` 与 `'evenodd'` 填充规则。 |
| **画笔与样式** | `fillStyle`、`strokeStyle`、`lineWidth`、`lineCap`、`lineJoin`、`miterLimit`、`setLineDash`、`getLineDash`、`lineDashOffset`、`createLinearGradient`、`createRadialGradient`、`createPattern`（含 `setTransform`） | 暂不支持圆锥渐变。 |
| **变换** | `translate`、`rotate`、`scale`、`transform`、`setTransform`、`resetTransform`、`getTransform`（2D `DOMMatrix` 子集） | 随 `save()` / `restore()` 完整入栈出栈。 |
| **合成** | `globalAlpha`、`globalCompositeOperation`（标准 Porter-Duff 与 `multiply`/`screen`/`overlay`/`darken`/`lighten` 等核心混色模式） | 按规范忽略未支持的混合模式字符串，保留当前值。 |
| **图像与像素** | `drawImage`（支持 `<img>` / `<canvas>` 的 3/5/9 参形式）、`imageSmoothingEnabled`、`createImageData`、`getImageData`、`putImageData` | 支持快照采样与安全自复制。 |
| **文字** | `font`、`textAlign`、`textBaseline`、`direction`、`fillText`、`strokeText`、`measureText` | 复用共享 FreeType / HarfBuzz / ICU BiDi 链路（支持中/英/阿等复杂文字）。 |
| **导出** | `canvas.toDataURL('image/png')`、`canvas.toBlob(cb, 'image/png')` | 真实 RGBA 像素按 RFC 2083 编码为 PNG；不支持格式按 HTML 规范回退 PNG。 |

> **当前边界**：暂不支持 `OffscreenCanvas`、`createConicGradient()` 与 WebGL 上下文。

## 代码示例

### 使用 `Path2D`、渐变、虚线与多语言文字
```js
const canvas = document.getElementById('gauge');
const ctx = canvas.getContext('2d', { alpha: true });

// 线性渐变底条
const grad = ctx.createLinearGradient(0, 0, canvas.width, 0);
grad.addColorStop(0, '#0ea5e9');
grad.addColorStop(1, '#22c55e');

const pill = new Path2D();
pill.roundRect(16, 20, 240, 44, 12);
ctx.fillStyle = grad;
ctx.fill(pill);

// 虚线圆环
ctx.save();
ctx.setLineDash([8, 4]);
ctx.lineWidth = 3;
ctx.strokeStyle = '#ffffff';
ctx.beginPath();
ctx.arc(300, 42, 20, 0, Math.PI * 2);
ctx.stroke();
ctx.restore();

// 复用共享 HarfBuzz/BiDi 链路绘制文字
ctx.font = '600 18px sans-serif';
ctx.fillStyle = '#0f172a';
ctx.fillText('Aster 2D · 温度 24.5°C', 28, 48);
```

### 导出 PNG
```js
const dataUrl = canvas.toDataURL('image/png');
canvas.toBlob(blob => {
  if (blob) console.log('PNG bytes:', blob.size, blob.type);
}, 'image/png');
```
