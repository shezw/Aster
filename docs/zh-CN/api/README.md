# Aster API 速查手册（`N × M`）

[English](../../api/README.md) | 简体中文

按 **角色（`N = 3`）× 独立主题（`M`）** 拆分的精炼参考卡片。每篇专注模式、签名、配置项、边界与最小可运行示例，方便人类开发者与 AI 代理快速定位精确用法。

## 速查总表

| 领域 | 速查卡片 | 适用对象 | 核心头文件 / 接口表面 |
| --- | --- | --- | --- |
| **Web 开发** | [DOM / CSS / 布局](web/dom-css-layout.md) | Web / HMI 开发者与 AI | DOM、Shadow DOM、Grid/Flex/Table、滤镜、阴影、WAAPI、Observers |
| **Web 开发** | [Canvas 2D](web/canvas-2d.md) | Web / HMI 开发者与 AI | `getContext('2d')`、`Path2D`、渐变、图案、文字、`toDataURL`/`toBlob` |
| **Web 开发** | [SVG](web/svg.md) | Web / HMI 开发者与 AI | 内联 SVG、`use`/`symbol`、外部 SVG `<img>`、`getBBox`/`getScreenCTM`、输入 |
| **Web 开发** | [网络与存储](web/network-storage.md) | Web / HMI 开发者与 AI | `fetch`、Streams、`WebSocket`、`URL`/`blob:`、JSON 模块、`crypto.subtle.digest`、`localStorage`、`IndexedDB`、UA |
| **Web 开发** | [嵌入式能力桥接 JS（`aster.emb`）](web/emb-js.md) | 嵌入式 Web 应用与 AI | `aster.emb`、`AsterRing`、强枚举规范、15 域 + `custom(ns)`、[`aster-emb.d.ts`](../../api/aster-emb.d.ts) |
| **Web 开发** | [`--aster-*` 与内建 UI](web/aster-extensions.md) | HMI 开发者与 AI 代理 | `--aster-*` 策略 CSS、LLM 模板与 DO/DON'T、`aster.ui` 弹窗/Toast |
| **嵌入式集成** | [核心与平台契约](embedded/core-platform.md) | 固件 / 宿主工程师 | `aster.h`（`AsterPlatform`、`AsterSyncOps`、`AsterConfig`、预算档位、`aster_pump_turn`、经典滚动条、`.astp` 挂载） |
| **嵌入式集成** | [动态帧率 DFPS 与统一节拍器](embedded/dynamic-fps.md) | 系统 / 功耗工程师 | `AsterFpsTier`（`0..120/MAX`）、`ASTER_FIXED_JS_FRAMES`、`AsterFrameMetrics`、`aster.fps` |
| **嵌入式集成** | [文档 / 脚本 / 视图与输入](embedded/document-script-view.md) | 固件 / 宿主工程师 | `document.h`、`script.h`、`view.h`、`text.h`、`input.h`、宿主 IME、空间焦点、`AsterFontStream` |
| **嵌入式集成** | [`aster.emb` 与 `AsterRing` Provider](embedded/emb-provider.md) | 外设驱动开发者 | `emb.h`、`ring.h`、`emb_mock.h`、`aster_emb_register`、同步快路径、零 RMW SPSC 环 |
| **嵌入式集成** | [模块化媒体 ABI v1 与混音器](embedded/media-abi.md) | 音视频 / 语音工程师 | `media.h`（7 模块、`USE_{AUDIO,VIDEO}_SOLUTION`）、`audio_mixer.h`（零分配整数混音器） |
| **嵌入式集成** | [网络与存储 Provider](embedded/network-storage-providers.md) | 系统 / 网络工程师 | `net.h`、`websocket.h`、`storage.h`、`indexed_db.h`、`aster_tls_configure`、DNS Profile |
| **嵌入式集成** | [二进制加速接入](embedded/binary-acceleration.md) | 工具链 / 性能工程师 | `.astp`、`.astbc`（`lookup_classic`）、`slot_abi.h`（`.astb`）、`.astf`、`PBT`（五架构 `NATV`） |
| **嵌入式集成** | [CMake 裁剪配置与 `find_package`](embedded/cmake-profiles.md) | 构建与发布工程师 | `ASTER_PROFILE` 预置档位、`install()` / `Aster::*` 目标、`EMB_*` 按域裁剪、`MCU_OPTIMIZE` |
| **图形适配** | [厂商无关 GPU 后端 ABI（`gpu.h`）](graphics/gpu-backend.md) | GPU / HMI 工程师 | `ASTER_GPU`（`Metal`/`GLES`/`GL`/`Vulkan`）、6 类统一着色器、R8 字形图集、YUV/NV12 视频、零回读直呈 |
| **图形适配** | [2D 硬件加速 ABI（`acc2d.h`）](graphics/acc2d-abi.md) | 2D / 图形驱动开发者 | `Aster2DAccelerator`、`Aster2DSurface`、Cache 域、能力表、`ASTER_ACC2D_PROF` |
| **图形适配** | [统一场景与图形后端](graphics/scene-backends.md) | 图形工程师 | `graphics.h`、`AsterGraphics`、离屏场景、Cairo vs ThorVG vs GPU、HiDPI |
| **图形适配** | [Meditation 截图与控制台](graphics/meditation-capture.md) | QA / CI / 无屏宿主 | `--console`、`aster.capture`、`--frame-trace`、`platform/meditation` C API |
| **图形适配** | [Remote Inspector 与内置 DevTools](graphics/remote-inspector.md) | 开发者与 AI 调优 | `inspector.h`（`ASTER_INSPECTOR_ENABLE`）、双窗口本地 SDL DevTools、Web DevTools、`aster_inspect.py` |

需要了解设计哲学、基准测试或演进路线，请返回 [设计与能力指南](../README.md)。
