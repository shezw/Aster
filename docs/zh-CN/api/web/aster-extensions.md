# `--aster-*` 策略 CSS 与内建 `aster.ui` 速查

[English](../../../api/web/aster-extensions.md) | 简体中文

> **面向开发者与 AI 代理**：标准 Web 页面已由 Aster Layer Compositor 自动加速；仅在需要**确定性原生级性能契约**时使用 `--aster-*`。所有 `--aster-*` 属性**严格不继承（`declared_only`）**，必须直接声明在目标元素自身。

## 1. 决策表：标准 CSS vs `--aster-*`

| UI 场景 | 推荐写法 | 引擎行为 |
| --- | --- | --- |
| 弹窗 + 半透明遮罩 + Toast | **标准 CSS**（`position: fixed` + `z-index` + 纯色 `rgba(...)` 遮罩） | 自动拆为 `Base + SolidColorLayer（0 显存）+ Modal ContentLayer`。 |
| 普通长列表（`overflow: auto/scroll`） | **标准 CSS**（实色背景、整数尺寸、无 `border-radius`） | 自动启用 `ScrollWindowLayer`（像素搬移 + 仅光栅化暴露窄带）。 |
| 高帧率横向卡片轨 / Kiosk 轮播 | `--aster-container: viewport` + `--aster-xscroll: strict` + `--aster-element: card` | 延迟布局 + 硬件卡片缓存池 + 拖拽期自动跳过 `:hover` 与子树遍历。 |
| 高帧率纵向卡片流（`translateY`） | `--aster-container: viewport` + `--aster-yscroll: strict` + `--aster-element: card` | 同上（纵向条带）。 |
| 高频局部更新区（页脚计数、步进器） | `--aster-isolation: strict` 或 `--aster-container: boundary` | 截断布局与绘制脏区向上传播。 |
| 复杂静态渐变外壳底板 | `--aster-element: static` | 持久缓存底板表面，跨 DOM 重建零重绘。 |
| 无 `z-index` 的高频小浮标 | `--aster-layer: force`（或 `--aster-element: layer`） | 强制提升独立合成层，更新不重绘 `BaseLayer`。 |
| 大量静态定位装饰块 | `--aster-layer: none` | 强制合入 `BaseLayer`，节省显存。 |

## 2. 合法属性速查

```css
/* 容器类（写在滚动轨 / 边界容器自身） */
--aster-xscroll: none | auto | strict | snap;       /* strict/snap 默认启用 skip-effects */
--aster-yscroll: none | auto | strict | snap;       /* strict/snap 默认启用 skip-effects */
--aster-container: none | viewport | strip-x | strip-y | xscroll | yscroll | boundary;
--aster-scroll-policy: auto | skip-effects | freeze-children;
--aster-overscan: auto | <0..2048>px | <0..16>card;
--aster-cache-budget: auto | <1..256> | <N>kb | <N>mb;
--aster-prefetch: sync | 1 | 2 | 3 | 4;

/* 元素与隔离类（写在目标元素自身，不继承） */
--aster-element: none | card | static | layer;      /* --aster-item 为 card/static 兼容别名 */
--aster-layer: auto | force | none;
--aster-isolation: none | paint | layout | strict;
--aster-surface: auto | hw | cpu;
```

## 3. 复制即用模板

### 高帧率横向拖拽卡片轨
```css
.rail-viewport {
  overflow: hidden;
  --aster-container: viewport;
}
.rail-track {
  display: flex;
  gap: 16px;
  transform: translateX(0px);
  user-select: none;           /* 必须：避免拖拽误触发正文文本选中 */
  --aster-xscroll: strict;     /* 自动开启 skip-effects */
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

### 局部隔离边界与强制独立浮标
```css
.footer-bar { --aster-container: boundary; }
.live-badge { position: absolute; top: 12px; right: 12px; --aster-layer: force; }
```

## 4. 严格 DO / DON'T 清单

- **DO**：在所有 `--aster-xscroll` / `--aster-yscroll` 轨道上加 `user-select: none`。
- **DO**：为每张卡片同时声明 `--aster-element: card`、`--aster-isolation: strict`、固定宽高（`flex-shrink: 0`）与合理的 `--aster-cache-budget`（如 `6`–`12` 或 `8mb`）。
- **DO**：弹窗遮罩使用纯色 `rgba(...)`，确保命中 0 显存 `SolidColorLayer`。
- **DON'T**：不要把 `--aster-element: card` 或 `--aster-isolation: strict` 写在父容器上指望继承——完全无效。
- **DON'T**：不要在期望走 `ScrollWindowLayer` 窄带滚动的 `overflow: auto` 容器上叠加 `border-radius`、`backdrop-filter` 或 `position: sticky`（会安全回退为整区重绘）。
- **DON'T**：不要用 `scale`/`rotate` 驱动 `--aster-xscroll` 轨道，仅纯平移 `translateX`/`translateY` 走零重绘快速路径。

## 5. 内建 `aster.ui`（釉白/天目 Native UI）与 `aster.fps`

在图形宿主中默认可用（即便关闭 `EMB_ENABLE=OFF`）。普通 HTML 页面默认采用紧凑通用控件样式；在根元素显式声明 `<html data-aster-theme="celadon">`（配合 `color-scheme` 切换亮暗）即可启用 **Porcelain 釉白 / Tenmoku 天目暗黑** 主题、自适应 Bottom Sheet / Right Drawer 触控选择器与不透明弹层局部重绘快路径：

```js
// 异步弹窗与语义化可关闭 Toast（'info' | 'success' | 'warning' | 'error'）
await aster.ui.toast('设置已保存', { type: 'success', duration: 2000, closable: true });
const ok = await aster.ui.confirm('确认恢复出厂设置？');

// 可取消的原生进度弹窗
const job = aster.ui.progress({ title: '正在升级固件', cancellable: true });
job.update({ value: 0.45, message: '正在校验升级包...' });
job.close();

// 动态帧率（DFPS）控制（受宿主 allow_script_fps_control 策略约束）
aster.fps.set(30); // 合法档位：0, 1, 5, 10, 30, 60, 90, 120, 'max'
console.log(aster.fps.get(), aster.fps.getJsFps(), aster.fps.isJsFixed());
```

*性能排查*：运行时设置 `ASTER_ACC2D_PROF=1` 或打开内置 DevTools（`--devtools` / `F12` / `--inspector`，见 [Remote Inspector API](../graphics/remote-inspector.md)）可实时查看 `[PROF:layer_comp]`、`[PROF:scroll_win]`、`[PROF:aster_cache]` 与 `[PROF:inc_patch]` 指标。
