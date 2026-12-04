# Aster API 速查手册（`N × M`）

[English](../../api/README.md) | 简体中文

按 **角色（`N = 3`）× 独立主题（`M`）** 拆分的精炼参考卡片。每篇专注模式、签名、配置项、边界与最小可运行示例，方便人类开发者与 AI 代理快速定位精确用法。

## 速查总表

| 领域 | 速查卡片 | 适用对象 | 核心头文件 / 接口表面 |
| --- | --- | --- | --- |
| **Web 开发** | [DOM / CSS / 布局](web/dom-css-layout.md) | Web / HMI 开发者与 AI | DOM、Shadow DOM、Grid/Flex/Table、滤镜、阴影、WAAPI、Observers |
| **Web 开发** | [Canvas 2D](web/canvas-2d.md) | Web / HMI 开发者与 AI | `getContext('2d')`、`Path2D`、渐变、图案、文字、`toDataURL`/`toBlob` |
| **Web 开发** | [SVG](web/svg.md) | Web / HMI 开发者与 AI | 内联 SVG、`use`/`symbol`、外部 SVG `<img>`、`getBBox`/`getScreenCTM`、输入 |
| **Web 开发** | [网络与存储](web/network-storage.md) | Web / HMI 开发者与 AI | `fetch`、Streams、`WebSocket`、`URL`、`localStorage`、`IndexedDB`、UA |
| **Web 开发** | [Device Access JS](web/device-js.md) | 嵌入式 Web 应用与 AI | `aster.device` v3、能力探测、异步/同步方法、14 类外设速查 |
| **Web 开发** | [`--aster-*` 与内建 UI](web/aster-extensions.md) | HMI 开发者与 AI 代理 | `--aster-*` 策略 CSS、LLM 模板与 DO/DON'T、`aster.ui` 弹窗/Toast |
| **嵌入式集成** | [核心与平台契约](embedded/core-platform.md) | 固件 / 宿主工程师 | `aster.h`（`AsterPlatform`、`AsterConfig`、`aster_pump`、`.astp` 挂载） |
| **嵌入式集成** | [文档 / 脚本 / 视图与输入](embedded/document-script-view.md) | 固件 / 宿主工程师 | `document.h`、`script.h`、`view.h`、`input.h`、`present_regions`、evdev |
| **嵌入式集成** | [Device Provider v3](embedded/device-provider.md) | 外设驱动开发者 | `device.h`、`device_methods.h`、`aster_device_register_driver`、`publish` |
| **嵌入式集成** | [网络与存储 Provider](embedded/network-storage-providers.md) | 系统 / 网络工程师 | `net.h`、`websocket.h`、`storage.h`、`indexed_db.h`、`aster_tls_configure` |
| **嵌入式集成** | [二进制加速接入](embedded/binary-acceleration.md) | 工具链 / 性能工程师 | `.astp`、`.astbc`（`lookup_classic`）、`slot_abi.h`（`.astb`）、`.astf`、`PBT` |
| **嵌入式集成** | [CMake 裁剪配置](embedded/cmake-profiles.md) | 构建与发布工程师 | 能力开关、`DEVICE_*` 方法级裁剪、`MCU_OPTIMIZE`、系统外部库 |
| **图形适配** | [2D 硬件加速 ABI（`acc2d.h`）](graphics/acc2d-abi.md) | 2D / 图形驱动开发者 | `Aster2DAccelerator`、`Aster2DSurface`、Cache 域、能力表、`ASTER_ACC2D_PROF` |
| **图形适配** | [统一场景与双后端](graphics/scene-backends.md) | 图形工程师 | `graphics.h`、`AsterGraphics`、离屏场景、Cairo vs ThorVG、HiDPI |
| **图形适配** | [Meditation 截图与控制台](graphics/meditation-capture.md) | QA / CI / 无屏宿主 | `--console`、`aster.capture`、`--frame-trace`、`platform/meditation` C API |

需要了解设计哲学、基准测试或演进路线，请返回 [设计与能力指南](../README.md)。
