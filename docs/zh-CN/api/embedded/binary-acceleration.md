# 二进制加速接入与工具链 API

[English](../../../api/embedded/binary-acceleration.md) | 简体中文

头文件：`include/aster/pbt.h`、`include/aster/astbc.h`、`include/aster/astf.h`、`include/aster/slot_abi.h`、`include/aster/script.h` · 工具：`tools/aster_accel.py`、`tools/compile_pbt.c`、`tools/compile_css.c`、`tools/compile_font.c`、`tools/precompile_app.py`、`tools/pack.py`

## 1. `.astp` 应用打包（`tools/pack.py`）

```sh
python3 tools/pack.py path/to/app_dir output/app.astp
```

- 字体文件（`TTF`/`OTF`/`WOFF2`）与二进制加速产物（`.pbt` / `.cssb` / `.jsb` / `.astbc` / `.astb` / `.astf` / `.astc`）以 `ZIP_STORED` 存放，支持随机流式读取与零拷贝 `mmap`；其余文本与素材使用 `DEFLATE` 压缩。
- 直接传给 `aster_mount(aster, "app.astp")`；若在 Flash/ROM 上运行，实现 `AsterPlatform.file_map` 即可零拷贝直读。

## 2. `.astbc` JS 字节码预编译（`tools/precompile_app.py`）

使用与目标运行时同源构建的宿主机编译器生成带 64 字节 `ASBC` 校验头（字节序、QuickJS 版本、源码字节数与 SHA-256）的预编译文件：

```sh
python3 tools/precompile_app.py \
  --compiler build/runtime/builtins/aster-compile-builtin \
  --profile LINES \
  path/to/app/dist
```

- 档位：`LINES` *（推荐默认）*、`FULL`、`NONE`。
- MCU/固件场景可使用 CMake 函数 `aster_precompile_classic(target source logical_name symbol "LINES")` 直接生成 C 字节码常量数组编入 Flash。

### 通过 `include/aster/astbc.h` 接入 `AsterScriptConfig.lookup_classic`
```c
#include "aster/astbc.h"

static AsterScriptBytecode lookup_trusted_bytecode(void *ctx, const char *name,
                                                   const uint8_t *source, size_t len) {
    /* 1. 拒绝路径穿越与非本地脚本并读取 sidecar 字节
     * 2. 使用公共校验器校验 ASBC 魔数、字节序、QuickJS 版本、长度与 SHA-256(source)：
     *      AsterAstbcInfo info;
     *      if (!aster_astbc_verify(buf, buf_len, source, len, &info)) return (AsterScriptBytecode){0};
     * 3. 返回在 aster_script_destroy() 前始终有效的只读 Flash/mmap 指针 */
    return host_lookup_verified_astbc(ctx, name, source, len);
}

AsterScriptConfig scfg = { .lookup_classic = lookup_trusted_bytecode, .context = host_ctx };
```

> **安全边界**：绝不加载来自远端 URL 或未经摘要校验的可写目录中的字节码。

## 3. Kernel SLOT ABI v1（`include/aster/slot_abi.h`）

面向前端编译器的紧凑 C 静态化原语，绕过虚拟 DOM 与 JS 包装对象开销：

- **蓝图格式**：魔数 `ASTB`、`ASTER_SLOT_ABI_VERSION = 1`，节点类型 `HTML` / `SVG` / `TEXT` / `COMMENT`。
- **批量提交指令**（每条 `4 × uint32_t`：`[hdr, slotId, a, b]`）：
  - 文本：`SET_TEXT`、`SET_TEXT_I32`、`SET_TEXT_FMT`（`%d` / `%.1f`）
  - 类名与属性：`SET_CLASS`、`TOGGLE_CLASS`、`SET_ATTR`、`SET_VISIBLE`、`SET_CTRL_VAL`
  - 类型化数值样式：`SET_STYLE_F32`（`OPACITY`、`WIDTH/HEIGHT/LEFT/TOP_PX`、`TRANSLATE_X/Y`、`ROTATE_DEG`、`TX_ROTATE`、`TX_TY`、`SCALE`）、`SET_STYLE_VAR`、`SET_STYLE_STR`
  - SVG：`SET_SVG_F32`（`STROKE_DASHOFFSET`、`ROTATE_3`、`CX`/`CY`/`R`/`X`/`Y`/`WIDTH`/`HEIGHT`）
- **零包装事件掩码**：`ASTER_SLOT_ACT_CLICK | POINTER_DOWN | POINTER_MOVE | POINTER_UP | INPUT | CHANGE | KEY_DOWN`。

## 4. 统一离线构建与校验工具链（`tools/aster_accel.py`、`aster-compile-pbt`、`aster-compile-font`）

一条命令完成全部二进制加速产物构建（`app.pbt` 含 `CSSB` + 5 架构 `JSB`/`NATV`、带 `ASTF_FLAG_HAS_SHA256` 的 `.astf`、可选 `.astbc` 与 `.astp`）：

```sh
# 统一构建 PBTB（CSSB + JSB/NATV）、静态位图字体（.astf）、.astbc 与 .astp：
python3 tools/aster_accel.py build path/to/app/dist \
  --arch arm32 \
  --astbc \
  --astp output/app.astp

# 校验并检查单个产物或整个应用目录（PBTB/CSSB/JSB/ASBC/ASTB/ASTF）：
python3 tools/aster_accel.py inspect path/to/app/dist
```

`--arch` 支持的目标 NATV 架构：`host`、`arm64`、`arm32`、`x86_64`、`riscv64`、`riscv32`、`none`。

### 底层宿主机原生编译器
- **`aster-compile-pbt`**（`tools/compile_pbt.c`）：提供 `compile-jsb`、`bundle` 与 `inspect` 子命令（复用 `include/aster/pbt.h`、`astbc.h`、`astf.h`、`slot_abi.h` 公共校验器）。
- **`aster-compile-css`**（`tools/compile_css.c`）：输出 `CSSB`（`--cssb`）或兼容 `styles.astc`。
- **`aster-compile-font`**（`tools/compile_font.c`）：支持多个 `--html` 与 `--css` 扫描，并写入尾部 32 字节源 TTF/OTF SHA-256（`ASTF_FLAG_HAS_SHA256`）。
