# DOM / CSS / 布局速查

[English](../../../api/web/dom-css-layout.md) | 简体中文

## 已支持的布局与样式能力

| 类别 | 可用特性 | 注意事项 / 边界 |
| --- | --- | --- |
| **布局模式** | `block`、`inline`、`inline-block`、`flow-root`、`flex` / `inline-flex`、`grid` / `inline-grid`、`table` / `inline-table` / `table-*`（`table-layout: fixed`）、`contents`、`float` + `clear`、逻辑尺寸（`inline-size`/`block-size`）、`overflow: overlay` | 支持 `grid-template-columns/rows/areas`、`gap`、`order`、`aspect-ratio`。可选经典滚动条（`ASTER_SCROLLBAR_CLASSIC`）仅对元素滚动容器预留槽宽，根视口保持覆盖式滚动。 |
| **定位** | `static`、`relative`、`absolute`、`fixed`、`sticky`、`z-index` 与层叠上下文 | `position: sticky` 跟随滚动容器；`fixed` 自动接入 Layer Compositor。 |
| **现代 CSS** | `@layer`、`@container`、`@media`（含 `(pointer: coarse\|fine)` 与 `(hover: none\|hover)`）、`@supports`、`@font-face`、`@keyframes`、自定义属性（`--*`）、`calc()`/`min()`/`max()`/`clamp()`、CSS Color 4 数学函数、OKLab/OKLCH、`adoptedStyleSheets` | 所有属性值经过能力过滤，`CSS.supports()` 真实反映渲染支持度；底层采用精确 `RuleMap` 索引与祖先 Bloom 过滤。 |
| **视觉效果** | `box-shadow`（内外阴影、spread、多层、圆角）、`text-shadow`、`filter` 与 `backdrop-filter`（10 种标准函数：`blur`、`brightness`、`contrast`、`grayscale`、`hue-rotate`、`invert`、`opacity`、`saturate`、`sepia`、`drop-shadow`）、`clip-path`/`clip`、2D `transform` 与 CSS Transforms Level 2 独立属性 `rotate` / `scale` | `backdrop-filter` 需开启 `BACKDROP_FILTER_ENABLE=ON`；CSS 3D 变换归入远期。 |
| **动效** | CSS `transition` 与 `@keyframes`（含 `filter` 插值）、**Web Animations API**（`el.animate(...)`、`play`、`pause`、`cancel`、`finished`、`startTime` 写属性、`commitStyles()`） | `transform` / `opacity` 动画由合成层驱动，不触发整页重排。 |
| **选择器与伪元素** | `:is()`、`:where()`、`:not()`、`:scope`、`:nth-child()`、`:hover`、`:active`、`:focus`、`:focus-visible`、`:user-invalid`、`:target`、`::before`、`::after`、`::part()`、`::marker`、`::details-content` | 伪元素不进入 DOM 节点遍历。 |
| **DOM 与组件** | `attachShadow({ mode: 'open' | 'closed', delegatesFocus })`、`customElements.define()`、手动 `<slot>`（`slot.assign()`）、`<template>`、`<dialog>`、`<details>`、popover / 全屏顶层（`Escape` 关闭）、`insertAdjacentElement`/`Text`、HTMLElement 全局反射属性、Live `Range`、`TreeWalker`、`NodeIterator`、`Attr`/`NamedNodeMap` | 遵循 DOMString 语义（JS 索引为 UTF-16，内核存储为 UTF-8/WTF-8）；WebIDL DOM 原型成员可枚举。 |
| **表单、编辑与输入** | `<input>`（文本/数字/复选/单选/滑块/取色/日期/时间）、`<textarea>`、`<select>`、原生 `contenteditable` 与 IME 编辑、复选/单选框 `appearance: none`、`:user-invalid`、`dblclick`/`auxclick`/`contextmenu`/`oncontextmenu` | 复选/单选框默认 `appearance: auto`（`16×16` CSS px）；`appearance: none` 交由 CSS 自绘框体与勾选标记。焦点轮廓自动适配对比度，`caret-color: auto` 跟随 `currentColor`。 |
| **Observer 与调度** | `MutationObserver`、`ResizeObserver`、`IntersectionObserver`、`PerformanceObserver`、`requestIdleCallback()`、`MessageChannel`/`MessagePort`/`BroadcastChannel`、`getBoundingClientRect()`、`getClientRects()`、`scrollTo({ behavior: 'smooth' })`、`scrollend` | `scrollTo` 平滑滚动在完成或被打断时准确触发 `scrollend`。 |
| **文字与图片** | `@font-face`（`TTF`/`OTF`/`WOFF2`、`data:` 字体/CSS）、内嵌 8.9 KiB Noto Sans ASCII 回退字体与宿主 `AsterFontStream`、HarfBuzz 复杂脚本（拉丁/CJK/阿拉伯/天城文/希伯来）、ICU BiDi、`Intl`（`Collator`、`ListFormat`、`Locale`、`Segmenter`）、PNG/JPEG（含 EXIF）/WebP、`<picture>`/`srcset`、`img crossorigin`、`img.decode()` | 明确排除动态 GIF；`MCU_OPTIMIZE=ON` 启用 FreeType 快速排版档。 |
| **媒体与原生选择器** | `<audio controls>`、`<video controls poster="...">`（支持 poster 回退绘制、全屏顶层、缓冲动画，对接模块化媒体 ABI v1）、Porcelain 釉白 / Tenmoku 天目原生选择器（2D SV+Hue 取色器、7 列日历、月份网格、iOS 3D 滚轮时间选择器） | 按 `AsterFormFactor` 自适应停靠竖屏 Bottom Sheet / 横屏 Right Drawer。 |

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

### 5. 自定义复选/单选框（`appearance: none`）与表单控件
- `<input type="checkbox">` 与 `<input type="radio">` 默认保持 `appearance: auto`（`16×16` CSS px 原生外观）。
- 设置 `appearance: none`（或 `-webkit-appearance: none`）后，控件切换为 CSS 驱动的盒尺寸、`background`、`border`、`border-radius`、`padding` 与 `:checked` / `::before` / `::after` 自绘标记，同时保留原生命中、键盘切换、焦点环与表单提交。
- `<input type="number">` 支持数值范围校验、`:user-invalid` 及不遮挡输入的校验提示；`<input type="range">` 支持自绘样式、更高轨道对比度及禁用态悬停抑制。

### 6. 嵌入式终端关闭正文拖选
若希望在触摸屏上禁用正文误拖选、同时保留 `<input>` / `<textarea>` 的编辑选区：
- C 宿主配置：`config.disable_page_text_selection = true`
- 桌面宿主环境变量：`ASTER_DISABLE_PAGE_TEXT_SELECTION=1`
- 拖拽条带 CSS：`user-select: none;`
