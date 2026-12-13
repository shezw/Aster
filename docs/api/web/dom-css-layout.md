# DOM, CSS & Layout Quick Reference

English | [简体中文](../../zh-CN/api/web/dom-css-layout.md)

## Supported Layout & Styling Patterns

| Category | Supported Features | Notes / Limits |
| --- | --- | --- |
| **Layout Modes** | `block`, `inline`, `inline-block`, `flow-root`, `flex` / `inline-flex`, `grid` / `inline-grid`, `table` / `inline-table` / `table-*`, `contents`, `float` + `clear` | Use `grid-template-columns/rows/areas`, `gap`, `order`, `aspect-ratio`. |
| **Positioning** | `static`, `relative`, `absolute`, `fixed`, `sticky`, `z-index`, stacking contexts | `position: sticky` tracks scroll containers; `fixed` promotes cleanly in Layer Compositor. |
| **Modern CSS** | `@layer`, `@container`, `@media` (including `(pointer: coarse\|fine)` & `(hover: none\|hover)`), `@supports`, `@font-face`, `@keyframes`, Custom Properties (`--*`), `calc()`/`min()`/`max()`/`clamp()`, OKLab/OKLCH, `adoptedStyleSheets` | Feature-gated via `CSS.supports()` so unsupported values never silently fake rendering; backed by exact `RuleMap` indexing + ancestor Bloom filtering. |
| **Visual Effects** | `box-shadow` (inset/outset, spread, multi-layer, rounded), `text-shadow`, `filter` & `backdrop-filter` (10 standard functions: `blur`, `brightness`, `contrast`, `grayscale`, `hue-rotate`, `invert`, `opacity`, `saturate`, `sepia`, `drop-shadow`), 2D `transform` + CSS Transforms Level 2 `rotate` / `scale` | `backdrop-filter` requires `BACKDROP_FILTER_ENABLE=ON`; CSS 3D transforms are deferred. |
| **Animations** | CSS `transition`, `@keyframes`, and **Web Animations API** (`el.animate(...)`, `play`, `pause`, `cancel`, `finished`) | Smooth animations on `transform` and `opacity` run via compositor layers without layout. |
| **Selectors & Pseudos** | `:is()`, `:where()`, `:not()`, `:scope`, `:nth-child()`, `:hover`, `:active`, `:focus`, `:target`, `::before`, `::after`, `::part()`, `::marker`, `::details-content` | Pseudo-elements do not appear in DOM traversal. |
| **DOM & Components** | `attachShadow({ mode: 'open' | 'closed' })`, `customElements.define()`, manual `<slot>` (`slot.assign()`), `<template>`, `<dialog>`, `<details>`, Live `Range`, `TreeWalker`, `NodeIterator`, `Attr`/`NamedNodeMap` | Strings follow DOMString semantics (UTF-16 JS indices, UTF-8/WTF-8 internal storage). |
| **Observers & Geometry** | `MutationObserver`, `ResizeObserver`, `IntersectionObserver`, `PerformanceObserver`, `getBoundingClientRect()`, `getClientRects()`, `scrollTo({ behavior: 'smooth' })`, `scrollend` | `scrollTo` smooth animations resolve cleanly on completion or interruption. |
| **Typography & Images** | `@font-face` (`TTF`/`OTF`/`WOFF2`), embedded 8.9 KiB Noto Sans ASCII fallback + host `AsterFontStream`, HarfBuzz complex scripts (Latin/CJK/Arabic/Indic/Hebrew), ICU BiDi, `Intl` (`Collator`, `ListFormat`, `Locale`, `Segmenter`), PNG/JPEG (EXIF)/WebP, `<picture>`/`srcset`, `img.decode()` | Animated GIF is excluded; `MCU_OPTIMIZE=ON` uses FreeType layout fast path. |
| **Media & Native Pickers** | `<audio controls>`, `<video controls>` (fullscreen top-layer, buffering spinner, backed by Modular Media ABI v1), Porcelain & Celadon native pickers (2D SV+Hue color, 7-column calendar, month grid, iOS 3D cylindrical time wheel) | Adaptive portrait Bottom Sheet / landscape Right Drawer driven by `AsterFormFactor`. |

## Recommended Patterns

### 1. Feature Probing (`CSS.supports`)
Aster rejects unsupported property values at parse/capability time, so `CSS.supports()` reflects actual engine behavior:

```js
const hasBackdrop = CSS.supports('backdrop-filter', 'blur(8px)');
panel.classList.toggle('frosted', hasBackdrop);
```

### 2. Smooth Programmatic Scroll + `scrollend`
```js
list.addEventListener('scrollend', () => console.log('settled at', list.scrollTop));
list.scrollTo({ top: 480, behavior: 'smooth' });
```

### 3. Shadow DOM Component with `::part`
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

### 4. Web Animation on Compositor-Friendly Properties
```js
const anim = toast.animate(
  [{ opacity: 0, transform: 'translateY(12px)' }, { opacity: 1, transform: 'translateY(0)' }],
  { duration: 180, easing: 'ease-out', fill: 'forwards' }
);
await anim.finished;
```

### 5. Embedded Kiosk Text Selection Control
To disable accidental drag-selection on body text while keeping `<input>` / `<textarea>` editing intact:
- Host C config: `config.disable_page_text_selection = true`
- Desktop host env: `ASTER_DISABLE_PAGE_TEXT_SELECTION=1`
- CSS on draggable strips: `user-select: none;`
