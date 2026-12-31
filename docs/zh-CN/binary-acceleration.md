# 二进制加速体系

[English](../binary-acceleration.md) | 简体中文

传统 Web 引擎在嵌入式硬件上有一笔极重的隐性税：每次开机都要在低主频 CPU 和紧张的内存里重新词法分析、语法解析 HTML、CSS、JavaScript 与字体表。

Aster 给出的解法是一套**透明、安全（fail-closed）的二进制加速体系**。应用源码保持 100% 标准 HTML / CSS / JS——绝不绑定私有 UI 语言——同时通过可选的构建期二进制产物消除重复解析、压低堆峰值，把冷启动与交互更新拉向原生应用水准。

> **核心安全不变量**：所有二进制加速产物均携带魔数、ABI/格式版本与精确的源码 SHA-256 摘要。任何版本不匹配、文件损坏或不受信任的远端来源，都会静默、无感地回退到标准源码执行路径。

## 二进制格式总览

| 产物 | 魔数 / 形态 | 加速环节 | 当前内核状态 |
| --- | --- | --- | --- |
| **`.astp`** | 流式 ZIP（字体与二进制加速产物 `STORE` + 文本 `DEFLATE`） | 单文件应用交付，字体随机读与 `.pbt`/`.astbc`/`.astf`/`.astb` 零拷贝 `mmap`。 | 已稳定（`tools/pack.py`） |
| **`.astbc`** | `ASBC`（XJS `.xjb` / QuickJS ROM 字节码 + 64B 校验头） | 跳过冷启动 JS 解析与字节码生成，从 Flash 或只读 `mmap` 直接执行。 | 已稳定（`include/aster/astbc.h`、`tools/precompile_app.py`） |
| **`.astb`** | `ASTB`（**Kernel SLOT ABI v1**） | 框架无关的静态 DOM 蓝图 + 16 字节紧凑批量提交指令 + 零包装事件派发 + 线缆校验器。 | 已稳定（`include/aster/slot_abi.h`、`src/core/pbt_wire.c`） |
| **`.astf`** | `ASTF`（静态位图字体 + 尾部 SHA-256） | 预烘焙 UI 位图字形表并附带源 TTF/OTF SHA-256 校验（`ASTF_FLAG_HAS_SHA256`），跳过运行时轮廓光栅化与整形开销。 | 已稳定（`include/aster/astf.h`、`tools/compile_font.c`） |
| **`CSSB` / `JSB` / `PBTB`** | **PBT**（Prebuilt Binary Turbo） | 预展开类型化静态 CSS 层叠表（`CSSB`）+ 4 KB 对齐 5 架构 PIC 原生代码段（`NATV.<arch>`：`arm64` / `arm32` / `x86_64` / `riscv64` / `riscv32`）并聚合至 `app.pbt`。 | 已稳定（`include/aster/pbt.h`、`tools/compile_pbt.c`、`tools/aster_accel.py`） |

---

## 1. `.astp` —— 流式免解压应用包

通过 `tools/pack.py` 打包的 `.astp` 是面向嵌入式内存预算定制的标准 ZIP 容器：
- 字体文件（`.ttf` / `.otf` / `.woff2`）与二进制加速产物（`.pbt` / `.cssb` / `.jsb` / `.astbc` / `.astb` / `.astf` / `.astc`）默认以无压缩 `ZIP_STORED` 存放，支持 XFont 与 PBT/字节码加载器直接定位或零拷贝 `mmap`。
- HTML、CSS、JS、JSON、SVG 等文本资源采用 `DEFLATE` 压缩，经 `AsterPlatform.file_read_at`（或 ROM/XIP 零拷贝 `AsterPlatform.file_map`）按需流式读取。

## 2. `.astbc` —— 本地 JS 字节码预编译（强烈推荐）

在低主频嵌入式 CPU 上，打包后的 60–250 KiB React/Vue `app.js` 在设备端做词法、语法与字节码编译通常占掉脚本冷加载 **75%–90%** 的耗时，并在编译瞬间推高堆峰值。

启用 `.astbc` 预编译（`tools/precompile_app.py` 或 CMake `aster_precompile_classic`）后：
- 开发机/CI 使用与目标运行时同源构建的 XJS（或可选 QuickJS）字节码编译器（`aster-compile-builtin`）生成 `.astbc`。
- 运行时 Aster 调用 `AsterScriptConfig.lookup_classic()`；宿主校验魔数、字节序、引擎构建标识与源码 SHA-256 全部一致后，直接通过 `JS_READ_OBJ_BYTECODE | JS_READ_OBJ_ROM_DATA`（在 XJS 上为零拷贝 `.xjb` ROM 模块）从 Flash 或只读 `mmap` 执行。
- 嵌入式 Linux 实测收益（`191 KiB` React 应用，`LINES` 档）：
  - `app.js` 加载与顶层执行：**`328.4 ms → 43.1 ms`（提速 7.6×）**
  - 文档加载总耗时：**`363.0 ms → 84.1 ms`（下降 76.8%）**
  - 首帧堆峰值：**下降 `352 KiB`**
- 调试信息档位：`LINES` *（推荐默认：保留报错行列号、裁去函数源码）*、`FULL`、`NONE`、`SOURCE`。

## 3. `.astb` —— Kernel SLOT ABI v1（框架无关静态化原语）

现代前端框架在高频交互中大量消耗 CPU 于虚拟 DOM 协调、JS DOM 包装对象分配以及逐个属性写入。

**Kernel SLOT ABI v1**（`include/aster/slot_abi.h`、`src/script/slot.c`）在内核提供框架无关的静态化底座：
- **静态蓝图（`ASTB`）**：在 C 层一次性实例化固定 HTML/SVG/Text 子树，无需为静态节点创建 JS 包装对象。
- **紧凑批量提交指令**：每条指令仅 4 × `uint32_t`，批量写入文本、整数/格式化数字（`SET_TEXT_I32`、`SET_TEXT_FMT`）、类名切换、属性、数值样式（`OPACITY`、`TRANSLATE_X/Y`、`ROTATE_DEG`、`SCALE`）、CSS 变量、SVG 属性与控件值。
- **零包装事件直达**：通过事件位掩码（`AsterSlotActionMask`）将点击、指针、输入与按键事件直投 JS，大幅减少高频 HMI 界面的对象周转。

## 4. `.astf` —— 静态位图字体快速路径

面向仪表盘数字、固定字号标签与极低资源 MCU 界面，`.astf`（`include/aster/astf.h`，由 `aster-compile-font` 生成）提供预光栅化位图字形表与尾部 32 字节源 TTF/OTF SHA-256 校验（`ASTF_FLAG_HAS_SHA256`），加载校验通过后直接跳过运行时 FreeType 轮廓光栅化。

## 5. PBT —— Prebuilt Binary Turbo（`CSSB` / `JSB` / `PBTB`）

**PBT**（`include/aster/pbt.h`）在不牺牲 Web 兼容性的前提下，将 CSS 与 JS 推进到二进制直达执行：
- **`CSSB`（编译样式表二进制）**：构建期预解析选择器、特异度与失效索引，并将约 80%–90% 静态声明（简写展开、颜色、`px` 长度、关键字）预求值为定宽类型结构直接写入 `CssComputed`；`var()`、`calc()`、`%` 等动态声明按需无缝求值。
- **`JSB`（JS 加速二进制）**：在可移植 QuickJS 字节码段（`SEC_JS_BC`）与按架构函数索引（`SEC_JS_FUNC_DIR`）之外，支持 4 KB 对齐的零重定位 PIC 原生机器码段（`SEC_JS_NATV`，完整覆盖 **`arm64` / `arm32` / `x86_64` / `riscv64` / `riscv32`**），直接 `PROT_READ | PROT_EXEC` 映射执行并通过固定 `AsterJsAbiTable` 与 QuickJS 共享栈帧与安全点；支持 LP64/ILP32 双向交叉编译。
- **`PBTB` 单文件包（`app.pbt`）**：将 4 KB 页对齐的 `CSSB` 与 `JSB` 聚合打包为单文件，由 `aster-compile-pbt` 与统一构建驱动 `tools/aster_accel.py` 生成与校验。

核心统一校验层（`src/core/pbt_wire.c`）在启用时始终可用，5 架构片上原生发射器（`aster_pbt_natv`）由 `-DASTER_PBT_JIT_ENABLE=ON|OFF` 控制（`MCU_OPTIMIZE=ON`、`MCU_MINIMAL` 与 `EMBEDDED_LITE` 下默认 `OFF`）。基准工具保留在 [Playground/PBT/](../../Playground/PBT/README.md)。

## 相关 API 速查

- [二进制加速接入 API](api/embedded/binary-acceleration.md)
- [核心与平台契约（`file_map`、`aster_mount`）](api/embedded/core-platform.md)
