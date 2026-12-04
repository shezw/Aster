# 合成器与 `--aster-*` 策略强制对齐

[English](../compositor-and-extensions.md) | 简体中文

要在低功耗 CPU 上稳定跑到 30–60 FPS，关键是消灭日常交互中的整树重建与整屏重绘。Aster 在同一套内核 **Layer Compositor** 之上构建了两条互补路径：

1. **标准 Web 自动合成（零私有属性）**：任何标准 HTML/CSS 页面都能自动获得分层合成、遮挡剔除、持久化 ViewTree 局部修补与显存硬预算保护。
2. **`--aster-*` 策略强制对齐**：一套符合标准 CSS 语法的可选扩展属性，让嵌入式 HMI 开发者与 AI 工具能够显式声明 UI 加速契约（类比 Flexbox 取代 `float` 启发式），换取接近原生框架的确定性帧耗时。

## 内核 Layer Compositor

`AsterView` 与图形/2D 硬件后端之间建立了显式的 `ViewLayerList`，包含四类原生图层：

| 图层类型 | 显存占用 | 典型场景 |
| --- | --- | --- |
| **`SolidColorLayer`** | **0 字节** | 全屏弹窗半透明遮罩（`rgba(...)`）与纯色底板——直接提交单条常量色硬件混合指令，不分配位图。 |
| **`ContentLayer`** | 紧包边界 | 基础界面（`BaseLayer`）、弹窗、Toast、活跃 `transform`/`opacity` 动画层与显式升层元素，维护逐层局部脏区。 |
| **`DirectTextureLayer`** | 复用现有缓冲 | `<canvas>`、已解码 `<img>` 及未来硬解视频帧——直出合成，消除中间拷贝。 |
| **`ScrollWindowLayer`** | 1× 视口 | 标准 `overflow: auto/scroll` 容器——连续滚动时像素搬移，仅对新暴露的 1–2 条窄带做局部光栅化。 |

**持久化 ViewTree + 脏位局部修补**：局部文本、样式与 DOM 变更只修补脏子树，不再推倒整棵渲染树。全部缓存表面受 `AsterViewConfig.compositor_cache_bytes` 严格约束，内存不足时安全淘汰并回退单缓冲渲染。

## 为什么设计 `--aster-*`（策略强制对齐）

传统浏览器的升层合成是内核“黑盒启发式”——开发者和 LLM 都很难预判一个横滑轮播到底会不会升层、拖动时是否会因为 `:hover` 触发全页重排。

`--aster-*` 用显式、不继承的 CSS 契约替代猜测：
- **100% 标准 CSS 语法**：以标准自定义属性承载（如 `--aster-xscroll`、`--aster-element`、`--aster-isolation`），在普通浏览器中安全忽略，且可通过 `getComputedStyle()` 读取。
- **严格不继承（`declared_only`）**：仅读取直接声明在当前元素上的属性，子元素不会误继承父级的卡片缓存或升层策略。
- **Fail-Closed 且像素一致**：非法值、超出显存预算或遇到不兼容特效（`filter`、`backdrop-filter`、非平移变换）时自动无缝降级到标准路径，视觉输出完全一致。

### 核心能力速览

- **高帧率卡片条带（`--aster-xscroll` / `--aster-yscroll` + `--aster-element: card`）**：离屏卡片延迟布局、LRU 卡片纹理池（`--aster-cache-budget`）、分帧限流预取（`--aster-prefetch: 1..4`）与拖拽期效果跳过（`--aster-scroll-policy: skip-effects | freeze-children`）。
- **局部更新隔离（`--aster-isolation: strict` / `--aster-container: boundary`）**：截断页头、页脚、状态徽章或计数器的重排/重绘向上传播。
- **显式升层控制（`--aster-layer: force | none`）**：无 `z-index` 的高频小浮标可强制独立成层；大量静态定位装饰块可强制禁升层省显存。
- **静态底板缓存（`--aster-element: static`）**：将复杂静态渐变或大面积背景外壳持久缓存，跨场景重建零重绘。

## 厂商无关 2D 硬件卸载（`acc2d.h`）

Layer Compositor 通过 `include/aster/acc2d.h` 将纯色填充、位图拷贝、预乘 Alpha 混合、缩放混合、A8 遮罩填充、模糊与显示翻页卸载给 2D 硬件加速驱动。任意硬件不支持的边缘情况或小于面积阈值的微操作都会自动同步 Cache 域并回退 Cairo/ThorVG，驱动侧零软件模拟负担。

运行时设置环境变量 `ASTER_ACC2D_PROF=1` 即可在 `stderr` 输出逐帧管线探针（`[PROF:layer_comp]`、`[PROF:scroll_win]`、`[PROF:aster_cache]`、`[PROF:inc_patch]`、`[PROF:rebuild]`）。

## 相关 API 速查

- [`--aster-*` 属性速查与 LLM 专用模板](api/web/aster-extensions.md)
- [2D 硬件加速 ABI（`acc2d.h`）](api/graphics/acc2d-abi.md)
