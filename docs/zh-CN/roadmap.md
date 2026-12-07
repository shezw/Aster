# 开发蓝图（工作草案）

[English](../roadmap.md) | 简体中文

> **说明**：本页为持续演进的 L1 路线草案。所有条目均聚焦于 **Aster 运行时内核层**——具体芯片驱动与操作系统移植属于下游宿主/卫星层职责，Aster 负责提供厂商无关的 C11 接入契约与核心加速能力。

## Short-term（近期）

- **嵌入式能力桥接生态与实机验证**：基于已落地的 `aster.emb` + `AsterRing` 标准化桥接协议，持续补齐 RTOS 与嵌入式 Linux 卫星仓的真实板级 Provider、硬件在环验证与开发工具链。
- **音视频媒体管线**：补齐标准 `<audio>` / `<video>` DOM、播放状态机与 `TextTrack`，通过厂商无关的 C11 解码器/音频输出 Provider 契约对接软解或硬件 VPU，解码帧直连合成器 `DirectTextureLayer` 零拷贝上屏。
- **二进制加速体系收敛**：将 `PBT`（`CSSB`、`JSB`、`PBTB`，并将 `NATV` 发射器从 ARM32/ARM64 扩展至 RISC-V 与 x86_64）、Kernel **SLOT ABI v1**（`.astb`）、`.astbc` 字节码与 `.astf` 静态位图字体收敛为统一稳定的构建工具链与接口规范。
- **2D 渲染与增量管线深化**：完善 `acc2d.h` 的异步 Command-List 批处理与 `A8` 遮罩卸载；补齐多矩形脏区提交（Multi-rect Damage），避免屏幕远距离局部更新被合并成整屏重绘。
- **嵌入式交互与工程集成体验**：加固宿主 IME/剪贴板契约，补齐面向旋钮、遥控器与实体按键的空间焦点导航（D-Pad / Spatial Focus），并提供标准 CMake `install()` / `find_package(Aster)` 分发与预置裁剪 Profile。

## Mid-term（中期）

- **GPU 硬件加速后端接入**：在 Layer Compositor 抽象下引入统一的 GPU 2D 合成与光栅通道（GLES / Vulkan），优先卸载多层合成、高斯模糊、`backdrop-filter`、阴影与圆角裁切等瓶颈。
- **DFPS（动态帧率分级与统一节拍器）**：合入按场景自适应的动态帧率分级与统一 Pacer，在静息画面、常规交互与高帧动效之间平衡流畅度与功耗。
- **Native 组件补齐**：补全内建原生表单控件与 `aster.ui` 标准组件能力（更丰富的选择器、可定制主题与嵌入式常用交互控件），降低设备应用对重型前端 UI 框架的依赖。
- **轻量远程调试与剖析协议（Remote Inspector）**：在 `Meditation` 基础上提供面向无屏/远端设备的远程调试协议，实时查看 DOM/样式、合成器分层、显存/堆预算与逐帧性能探针（`ASTER_ACC2D_PROF`），兼顾开发者与 AI 辅助调优。
- **现代 Web 补充**：补齐 `SubtleCrypto` / `crypto.randomUUID()` 以及结构化无障碍语义树导出接口。

## Long-term（远期）

- **3D 变换与 3D 合成管线**：在中期 GPU 后端与合成器已预留的 4×4 变换属性树边界之上，落地 CSS 3D（`perspective`、`preserve-3d`）与空间图层排序合成。
- **二进制签名与差分热更新**：完善 PBT 规范已预留的 `Ed25519` 签名校验，以及面向 `.astp` / `.pbt` 的差分增量更新与可回滚热重载机制。
- **GPU 矢量与轻量化 WebGL 探索**：面向复杂仪表盘、地图与空间 HMI 场景，探索 GPU 路径光栅化与受控 WebGL 子集。
- **跨框架开放静态化生态**：将 SLOT ABI、`--aster-*` 与 PBT 演进为面向主流前端框架及 AI 代码生成工具的开放中间契约。

## 未决事项（Undecided）

- **Web Workers**：目前尚未形成明确态度（未决）。多核嵌入式 Linux 场景下可选编译开关（`WORKER_ENABLE`）有一定生态与防阻塞价值，但单核/极小内存 MCU 更适合通过 C 层异步 Provider 承担重计算。

## 暂未规划与明确非目标

- **暂未规划（不永久排除）**：**WebAssembly（Wasm）** 当前没有开发计划。
- **明确非目标（Non-Goals）**：
  - 完整的桌面/移动多标签浏览器壳（浏览器 UI、插件体系、多进程标签隔离）。
  - 历史 Quirks 兼容包袱与旧非 UTF-8 编码嗅探。
  - 将特定操作系统 API 或具体芯片厂商 SDK 硬编码进 Aster 内核。
