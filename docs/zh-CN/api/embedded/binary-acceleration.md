# 二进制加速接入与工具链 API

[English](../../../api/embedded/binary-acceleration.md) | 简体中文

头文件：`include/aster/script.h`、`include/aster/slot_abi.h`、`src/text/static_font.h` · 工具：`tools/pack.py`、`tools/precompile_app.py`、`Playground/PBT/`

## 1. `.astp` 应用打包（`tools/pack.py`）

```sh
python3 tools/pack.py path/to/app_dir output/app.astp
```

- 字体文件（`TTF`/`OTF`/`WOFF2`）以 `ZIP_STORED` 存放，支持随机流式读取；其余文本与素材使用 `DEFLATE` 压缩。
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

### 接入 `AsterScriptConfig.lookup_classic`
```c
static AsterScriptBytecode lookup_trusted_bytecode(void *ctx, const char *name,
                                                   const uint8_t *source, size_t len) {
    /* 1. 拒绝路径穿越与非本地脚本
     * 2. 校验 ASBC 魔数、字节序、QuickJS 版本、精确长度与 SHA-256(source)
     * 3. 返回在 aster_script_destroy() 前始终有效的只读 Flash/mmap 指针
     * 任意校验不匹配返回 {0}，自动无感回退源码执行。 */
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

## 4. `.astf` 静态字体与 PBT（`CSSB` / `JSB` / `PBTB`）

- **`.astf`**（`src/text/static_font.h`，魔数 `ASTF` v1）：面向固定界面文字的预烘焙位图字形快速路径。
- **PBT**（[Playground/PBT/SPEC.md](../../../../Playground/PBT/SPEC.md)）：开启 `ASTER_BUILD_PLAYGROUNDS=ON` 构建 `pbt_cssb_bench` 与 `pbt_jsb_bench`，验证 `CSSB` 静态样式二进制与 `JSB` 多架构 `NATV` 容器（`arm32`、`thumb2`、`arm64`、`x86_64`、`riscv64`）。
