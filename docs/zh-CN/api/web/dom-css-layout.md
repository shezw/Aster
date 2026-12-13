# DOM / CSS / 布局速查

[English](../../../api/web/dom-css-layout.md) | 简体中文

## 已支持的布局与样式能力

| 类别 | 可用特性 | 注意事项 / 边界 |
| --- | --- | --- |
| **布局模式** | `block`、`inline`、`inline-block`、`flow-root`、`flex` / `inline-flex`、`grid` / `inline-grid`、`table` / `inline-table` / `table-*`、`contents`、`float` + `clear` | 支持 `grid-template-columns/rows/areas`、`gap`、`order`、`aspect-ratio`。 |
| **定位** | `static`、`relative`、`absolute`、`fixed`、`sticky`、`z-index` 与层叠上下文 | `position: sticky` 跟随滚动容器；`fixed` 自动接入 Layer Compositor。 |
| **现代 CSS** | `@layer`、`@container`、`@media`（含 `(pointer: coarse\|fine)` 与 `(hover: none\|hover)`）、`@supports`、`@font-face`、`@keyframes`、自定义属性（`--*`）、`calc()`/`min()`/`max()`/`clamp()`、OKLab/OKLCH、`adoptedStyleSheets` | 所有属性值经过能力过滤，`CSS.supports()` 真实反映渲染支持度；底层采用精确 `RuleMap` 索引与祖先 Bloom 过滤。 |
| **视觉效果** | `box-shadow`（内外阴影、spread、多层、圆角）、`text-shadow`、`filter` 与 `backdrop-filter`（10 种标准函数：`blur`、`brightness`、`contrast`、`grayscale`、`hue-rotate`、`invert`、`opacity`、`saturate`、`sepia`、`drop-shadow`）、2D `transform` 与 CSS Transforms Level 2 独立属性 `rotate` / `scale` | `backdrop-filter` 需开启 `BACKDROP_FILTER_ENABLE=ON`；CSS 3D 变换归入远期。 |
| **动效** | CSS `transition`、`@keyframes` 与 **Web Animations API**（`el.animate(...)`、`play`、`pause`、`cancel`、`finished`） | `transform` / `opacity` 动画由合成层驱动，不触发整页重排。 |
| **选择器与伪元素** | `:is()`、`:where()`、`:not()`、`:scope`、`:nth-child()`、`:hover`、`:active`、`:focus`、`:target`、`::before`、`::after`、`::part()`、`::marker`、`::details-content` | 伪元素不进入 DOM 节点遍历。 |
| **DOM 与组件** | `attachShadow({ mode: 'open' | 'closed' })`、`customElements.define()`、手动 `<slot>`（`slot.assign()`）、`<template>`、`<dialog>`、`<details>`、Live `Range`、`TreeWalker`、`NodeIterator`、`Attr`/`NamedNodeMap` | 遵循 DOMString 语义（JS 索引为 UTF-16，内核存储为 UTF-8/WTF-8）。 |
| **Observer 与几何** | `MutationObserver`、`ResizeObserver`、`IntersectionObserver`、`PerformanceObserver`、`getBoundingClientRect()`、`getClientRects()`、`scrollTo({ behavior: 'smooth' })`、`scrollend` | `scrollTo` 平滑滚动在完成或被打断时准确触发 `scrollend`。 |
| **文字与图片** | `@font-face`（`TTF`/`OTF`/`WOFF2`）、内嵌 8.9 KiB Noto Sans ASCII 回退字体与宿主 `AsterFontStream`、HarfBuzz 复杂脚本（拉丁/CJK/阿拉伯/天城文/希伯来）、ICU BiDi、`Intl`（`Collator`、`ListFormat`、`Locale`、`Segmenter`）、PNG/JPEG（含 EXIF）/WebP、`<picture>`/`srcset`、`img.decode()` | 明确排除动态 GIF；`MCU_OPTIMIZE=ON` 启用 FreeType 快速排版档。 |
| **媒体与原生选择器** | `<audio controls>`、`<video controls>`（全屏顶层、缓冲动画，对接模块化媒体 ABI v1）、Porcelain 釉白 / Tenmoku 天目原生选择器（2D SV+Hue 取色器、7 列日历、月份网格、iOS 3D 滚轮时间选择器） | 按 `AsterFormFactor` 自适应停靠竖屏 Bottom Sheet / 横屏 Right Drawer。 |

## 推荐模式与示例

### 1. 能力探测（`CSS.supports`）
Aster 不会静默接受未实现的属性值，可直接用 `CSS.supports()` 做分支降级：

```js
const hasBackdrop = CSS.supports('backdrop-filter', 'blur(8px)');
panel.classList.toggle('frosted', hasBackdrop);
```

### 2. 平滑编程滚动与 `scrollend`
```js
list.addEventListener('scrollend', () => console.log('settled at', list.scrollTop));
list.scrollTo({ top: 480, behavior: 'smooth' });
```

### 3. Shadow DOM 组件与 `::part`
```js
class StatusPill extends HTMLElement {
  constructor() {
    super();
    const root = this.attachShadow({ mode: 'open' });
    root.innerHTML = `<style>:host{display:inline-flex}</style><span part="dot"></span><slot></slot>`;
  }
}
customElements.define('status-pill', StatusPill);
```

### 4. 合成友好型 Web 动画
```js
const anim = toast.animate(
  [{ opacity: 0, transform: 'translateY(12px)' }, { opacity: 1, transform: 'translateY(0)' }],
  { duration: 180, easing: 'ease-out', fill: 'forwards' }
);
await anim.finished;
```

### 5. 嵌入式终端关闭正文拖选
若希望在触摸屏上禁用正文误拖选、同时保留 `<input>` / `<textarea>` 的编辑选区：
- C 宿主配置：`config.disable_page_text_selection = true`
- 桌面宿主环境变量：`ASTER_DISABLE_PAGE_TEXT_SELECTION=1`
- 拖拽条带 CSS：`user-select: none;`
