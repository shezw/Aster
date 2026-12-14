# Aster 文档中心

[English](../README.md) | 简体中文

Aster 文档明确分为两条主线：

1. **设计与能力指南（`docs/zh-CN/`）**——阐述 Aster 的架构取舍、特有二进制加速与合成设计、当前现代 Web 覆盖成果，以及演进方向。
2. **API 速查手册（`docs/zh-CN/api/`）**——按角色（**Web 开发**、**嵌入式集成**、**图形适配**）× 独立主题拆分的 `N × M` 速查卡片，直接给出模式、签名、约束与最小示例，兼顾人类开发者与 AI 上下文的高效读取。

## 设计与能力指南

| 文档 | 核心内容 |
| --- | --- |
| [核心架构与内存预算模型](architecture.md) | C11 模块分层、单所属线程事件循环、显式预算分配器与双 CPU 后端。 |
| [二进制加速体系](binary-acceleration.md) | Aster 特色加速栈：`.astp`、`.astbc`、Kernel SLOT ABI v1（`.astb`）、`.astf` 静态位图字体与 PBT（`CSSB`/`JSB`/`PBTB`）。 |
| [嵌入式优先设计](embedded-first.md) | 零 OS `AsterPlatform` 契约、编译期裁剪、`aster.emb` + `AsterRing`、`MCU_OPTIMIZE` 与无屏 `Meditation`。 |
| [合成器与 `--aster-*` 策略强制对齐](compositor-and-extensions.md) | 内核 Layer Compositor（四类原生层）与 `--aster-*` 确定性显式加速契约。 |
| [现代 Web 覆盖与实测基准](web-coverage.md) | 经源码核实的能力矩阵、与 Blink/WebKit 的冷热启动与 RSS 对比、100 站实测与边界说明。 |
| [锁定依赖与裁剪策略](dependencies.md) | 全部锁定运行时依赖、裁剪原则与 `licenses/{lib}/LICENSE` 合规映射。 |
| [开发蓝图与已交付里程碑](roadmap.md) | 历史已交付重要里程碑（含实现规格与验证结果）及 Short / Mid / Long-term 后续规划与非目标。 |

## API 速查手册（`N × M`）

前往 [API 速查总索引](api/README.md)，或按角色直达：

- **Web 开发者**：[DOM / CSS / 布局](api/web/dom-css-layout.md) · [Canvas 2D](api/web/canvas-2d.md) · [SVG](api/web/svg.md) · [网络与存储](api/web/network-storage.md) · [`aster.emb` JS 与 `AsterRing`](api/web/emb-js.md) · [`--aster-*` 与 LLM 速查](api/web/aster-extensions.md)
- **嵌入式与宿主集成**：[核心与平台契约](api/embedded/core-platform.md) · [动态帧率 DFPS](api/embedded/dynamic-fps.md) · [文档 / 脚本 / 视图与输入](api/embedded/document-script-view.md) · [`aster.emb` 与 `AsterRing` Provider](api/embedded/emb-provider.md) · [模块化媒体 ABI v1](api/embedded/media-abi.md) · [网络与存储 Provider](api/embedded/network-storage-providers.md) · [二进制加速接入](api/embedded/binary-acceleration.md) · [CMake 裁剪配置](api/embedded/cmake-profiles.md)
- **图形与加速适配**：[GPU 后端 ABI（`gpu.h`）](api/graphics/gpu-backend.md) · [2D 硬件加速 ABI（`acc2d.h`）](api/graphics/acc2d-abi.md) · [统一场景与图形后端](api/graphics/scene-backends.md) · [Meditation 无屏截图与控制台](api/graphics/meditation-capture.md) · [Remote Inspector 与 DevTools](api/graphics/remote-inspector.md)
