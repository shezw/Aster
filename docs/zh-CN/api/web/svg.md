# SVG 速查

[English](../../../api/web/svg.md) | 简体中文

SVG 渲染由 CMake `-DSVG_ENABLE=ON`（默认开启）控制；通过 `<img>` 或 CSS `url()` 加载外部静态 `.svg` 图片还需启用 `-DXML_ENABLE=ON`。

## 已支持能力总览

| 分类 | 已支持特性 | 说明 / 边界 |
| --- | --- | --- |
| **内联元素** | `<svg>`、`<g>`、`<defs>`、`<symbol>`、`<use>`、`<path>`、`<rect>`、`<circle>`、`<ellipse>`、`<line>`、`<polyline>`、`<polygon>`、`<linearGradient>`、`<radialGradient>`、`<stop>`、`<clipPath>` | 支持同文档 `<use href="#id">`、嵌套 `viewBox` 与 `preserveAspectRatio`。 |
| **样式与绘制** | `fill`、`stroke`、`stroke-width`、`stroke-linecap`、`stroke-linejoin`、`stroke-dasharray`、`stroke-dashoffset`、`opacity`、`fill-opacity`、`stroke-opacity`、`currentColor`、CSS 层叠与呈现属性、2D `transform`、渐变与引用裁剪 | 内联 SVG 继承页面 `color`（`currentColor`），适合主题图标变色。 |
| **外部静态 SVG** | `<img src="icon.svg">`、CSS `background-image: url(...)` | 严格静态隔离：不执行脚本、不拉取外部子资源、不继承宿主样式。 |
| **几何查询** | `getBBox()`、`getCTM()`、`getScreenCTM()`、`getBoundingClientRect()`、`isPointInFill()`、`isPointInStroke()` | 支持脱离文档树的节点与无视图文档查询。 |
| **输入与命中** | 基本形状与路径命中、指针捕获（`setPointerCapture`）、键盘焦点（`tabindex`）、多指独立拖动 | 使用 `getScreenCTM().inverse()` 将客户端坐标转为 SVG `viewBox` 用户坐标。 |

> **当前边界**：暂不支持 SVG `<text>`、`<foreignObject>`、SMIL 动画与 SVG `<filter>`。文字标签建议使用 HTML 叠加，滤镜请使用 CSS `filter`。
>
> **v0.2.0 稳定性**：动态修改 SVG 时会及时回收无引用的裁剪 DAG 节点，准确失效跨 SVG 的 `<clipPath>` 依赖，并保护属性与子树变更不残留旧几何或内存泄漏。

## 代码示例

### 主题图标复用（`<symbol>` + `<use>` + `currentColor`）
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

### 将指针坐标转换到 SVG 用户坐标系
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
