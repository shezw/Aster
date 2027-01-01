# `--aster-*` Policy CSS & Built-in `aster.ui` Quick Reference

English | [简体中文](../../zh-CN/api/web/aster-extensions.md)

> **For Developers & AI Agents:** Standard Web pages are already auto-accelerated by Aster's Layer Compositor. Use `--aster-*` only when you want **deterministic, native-like UI contracts**. Every `--aster-*` property is **strictly non-inheriting (`declared_only`)**—always declare it directly on the target element.

## 1. Decision Table (Standard CSS vs. `--aster-*`)

| UI Pattern | Recommended Markup / CSS | Engine Behavior |
| --- | --- | --- |
| Modal + Translucent Backdrop + Toast | **Standard CSS** (`position: fixed` + `z-index` + solid `rgba(...)` backdrop) | Auto-splits into `Base + SolidColorLayer (0 B VRAM) + Modal ContentLayer`. |
| Standard Long List (`overflow: auto/scroll`) | **Standard CSS** (solid background, integer size, no `border-radius`) | Auto-activates `ScrollWindowLayer` (pixel shift + narrow exposed-strip paint). |
| High-FPS Horizontal Carousel / Kiosk Strip | `--aster-container: viewport` + `--aster-xscroll: strict` + `--aster-element: card` | Deferred card layout + LRU hardware card pool + skips `:hover` & subtree walk during drag. |
| High-FPS Vertical Card Feed (`translateY`) | `--aster-container: viewport` + `--aster-yscroll: strict` + `--aster-element: card` | Same strip acceleration on vertical axis. |
| Frequently Updated Counter / Footer / Stepper | `--aster-isolation: strict` or `--aster-container: boundary` | Truncates layout & paint invalidation inside the boundary. |
| Heavy Static Gradient Backdrop | `--aster-element: static` | Persistently caches surface across DOM rebuilds. |
| Small Live Badge Without `z-index` | `--aster-layer: force` (or `--aster-element: layer`) | Forces independent compositor layer without repainting `BaseLayer`. |
| Many Static Positioned Decorations | `--aster-layer: none` | Keeps elements merged in `BaseLayer` to conserve VRAM. |

## 2. Valid Property Values

```css
/* Container properties (declare on the track / boundary element itself) */
--aster-xscroll: none | auto | strict | snap;       /* strict/snap defaults to skip-effects */
--aster-yscroll: none | auto | strict | snap;       /* strict/snap defaults to skip-effects */
--aster-container: none | viewport | strip-x | strip-y | xscroll | yscroll | boundary;
--aster-scroll-policy: auto | skip-effects | freeze-children;
--aster-overscan: auto | <0..2048>px | <0..16>card;
--aster-cache-budget: auto | <1..256> | <N>kb | <N>mb;
--aster-prefetch: sync | 1 | 2 | 3 | 4;

/* Element & isolation properties (declare on the element itself; never inherited) */
--aster-element: none | card | static | layer;      /* --aster-item is legacy alias for card/static */
--aster-layer: auto | force | none;
--aster-isolation: none | paint | layout | strict;
--aster-surface: auto | hw | cpu;
```

## 3. Copy-Paste Templates

### High-FPS Horizontal Card Strip
```css
.rail-viewport {
  overflow: hidden;
  --aster-container: viewport;
}
.rail-track {
  display: flex;
  gap: 16px;
  transform: translateX(0px);
  user-select: none;           /* Required: prevents drag from triggering text selection */
  --aster-xscroll: strict;     /* Auto-enables skip-effects */
  --aster-overscan: 1card;
  --aster-cache-budget: 10;
  --aster-prefetch: 2;
}
.rail-card {
  width: 220px;
  height: 300px;
  flex-shrink: 0;
  --aster-element: card;
  --aster-isolation: strict;
}
```

### Local Update Boundary & Forced Live Badge
```css
.footer-bar { --aster-container: boundary; }
.live-badge { position: absolute; top: 12px; right: 12px; --aster-layer: force; }
```

## 4. Strict DO / DON'T Checklist

- **DO** put `user-select: none` on every `--aster-xscroll` / `--aster-yscroll` track.
- **DO** pair `--aster-element: card` with `--aster-isolation: strict`, fixed dimensions (`flex-shrink: 0`), and a bounded `--aster-cache-budget` (e.g., `6`–`12` or `8mb`).
- **DO** use solid `rgba(...)` for modal backdrops so they hit zero-VRAM `SolidColorLayer`.
- **DON'T** expect `--aster-*` to inherit—placing `--aster-element: card` on a parent does nothing to children.
- **DON'T** combine `border-radius`, `backdrop-filter`, or `position: sticky` on an `overflow: auto` container if you expect `ScrollWindowLayer` strip-shifting (it safely falls back to full paint).
- **DON'T** drive `--aster-xscroll` with `scale`/`rotate`; only pure `translateX`/`translateY` uses the zero-repaint fast path.

## 5. Built-in `aster.ui` (Porcelain & Celadon Native UI) & `aster.fps`

Always available in graphical hosts (even when `EMB_ENABLE=OFF`). Standard HTML pages use compact neutral controls by default; set `<html data-aster-theme="celadon">` on the root element (paired with `color-scheme` for light/dark) to opt into Aster's **Porcelain Light** and **Tenmoku Dark** Native UI themes (with adaptive Bottom Sheet / Right Drawer touch pickers and opaque overlay partial-paint fast-path):

```js
// Async alert / confirm / prompt + semantic closable toast ('info' | 'success' | 'warning' | 'error')
await aster.ui.toast('Saved settings', { type: 'success', duration: 2000, closable: true });
const ok = await aster.ui.confirm('Factory reset device?');

// Cancellable native progress overlay
const job = aster.ui.progress({ title: 'Updating firmware', cancellable: true });
job.update({ value: 0.45, message: 'Verifying package...' });
job.close();

// Dynamic FPS (DFPS) control when permitted by host policy
aster.fps.set(30); // Valid tiers: 0, 1, 5, 10, 30, 60, 90, 120, 'max'
console.log(aster.fps.get(), aster.fps.getJsFps(), aster.fps.isJsFixed());
```

*Diagnostics:* Run with `ASTER_ACC2D_PROF=1` or open built-in DevTools (`--devtools` / `F12` / `--inspector`, see [Remote Inspector API](../graphics/remote-inspector.md)) to inspect live `[PROF:layer_comp]`, `[PROF:scroll_win]`, `[PROF:aster_cache]`, and `[PROF:inc_patch]` metrics.
