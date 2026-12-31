# Binary Acceleration Stack

English | [简体中文](zh-CN/binary-acceleration.md)

Standard Web engines pay a heavy tax on embedded hardware: every boot re-parses HTML, CSS, JavaScript, and font tables from text on a slow CPU with tight RAM.

Aster's answer is a **transparent, fail-closed binary acceleration stack**. Your application stays 100% standard HTML, CSS, and JavaScript—never locked into a proprietary UI language—while optional build-time binary artifacts eliminate redundant parsing, reduce heap peaks, and push cold boot and interaction updates toward native speeds.

> **Core Safety Invariant:** Every binary artifact carries a magic header, schema/ABI version, and exact source SHA-256 hash. Any mismatch, corruption, or untrusted remote origin silently falls back to standard source execution.

## Overview of Aster Binary Formats

| Artifact | Magic / Format | What It Accelerates | Status in Core |
| --- | --- | --- | --- |
| **`.astp`** | Streaming ZIP (`STORE` fonts & binary accel + `DEFLATE` text) | Single-file app delivery with random-access font streaming and zero-copy `mmap` for `.pbt`/`.astbc`/`.astf`/`.astb`. | Stable (`tools/pack.py`) |
| **`.astbc`** | `ASBC` (XJS `.xjb` / QuickJS ROM bytecode + 64B verification header) | Eliminates JS lexing/parsing/bytecode-gen at cold boot; executes directly from Flash / read-only `mmap`. | Stable (`include/aster/astbc.h`, `tools/precompile_app.py`) |
| **`.astb`** | `ASTB` (**Kernel SLOT ABI v1**) | Framework-agnostic static DOM blueprint + 16-byte packed batch commit opcodes + zero-wrapper action bitmask dispatch + wire validator. | Stable (`include/aster/slot_abi.h`, `src/core/pbt_wire.c`) |
| **`.astf`** | `ASTF` (Static Bitmap Font + trailing SHA-256) | Pre-baked ASCII/UI bitmap glyph tables with source TTF/OTF SHA-256 verification (`ASTF_FLAG_HAS_SHA256`), bypassing runtime FreeType/HarfBuzz shaping. | Stable (`include/aster/astf.h`, `tools/compile_font.c`) |
| **`CSSB` / `JSB` / `PBTB`** | **PBT** (Prebuilt Binary Turbo) | Pre-expanded typed CSS cascade tables (`CSSB`) + QuickJS bytecode with 4 KB-aligned PIC native code (`NATV.<arch>` for `arm64`, `arm32`, `x86_64`, `riscv64`, `riscv32`) bundled in `app.pbt`. | Stable (`include/aster/pbt.h`, `tools/compile_pbt.c`, `tools/aster_accel.py`) |

---

## 1. `.astp` — Streaming Application Package

Built with `tools/pack.py`, an `.astp` archive is a standard ZIP container tailored for embedded RAM budgets:
- Fonts (`.ttf`, `.otf`, `.woff2`) and binary acceleration artifacts (`.pbt`, `.cssb`, `.jsb`, `.astbc`, `.astb`, `.astf`, `.astc`) are stored uncompressed (`ZIP_STORED`) so XFont and the PBT/bytecode loaders map or seek directly into the archive without heap decompression.
- HTML, CSS, JS, JSON, and SVG assets use `DEFLATE` and stream on demand through `AsterPlatform.file_read_at` (or zero-copy `AsterPlatform.file_map` for ROM/XIP storage).

## 2. `.astbc` — Precompiled JS ROM Bytecode (Strongly Recommended)

On single-core or low-clock embedded CPUs, parsing a 60–250 KiB bundled React/Vue `app.js` takes **75%–90%** of cold script load time and spikes heap usage while holding AST + source + bytecode buffers simultaneously.

With `.astbc` precompilation (`tools/precompile_app.py` or CMake `aster_precompile_classic`):
- The build host compiles trusted local classic scripts with the exact target-matched XJS (or opt-in QuickJS) bytecode compiler (`aster-compile-builtin`).
- At runtime, Aster calls `AsterScriptConfig.lookup_classic()`. Once the host verifies magic, endianness, engine build ID, and exact SHA-256 of the source, the engine executes directly via `JS_READ_OBJ_BYTECODE | JS_READ_OBJ_ROM_DATA` (zero-copy `.xjb` ROM modules on XJS).
- Measured impact on embedded Linux (`191 KiB` React app, `LINES` profile):
  - `app.js` load & top-level eval: **`328.4 ms → 43.1 ms` (7.6× faster)**
  - Total document load: **`363.0 ms → 84.1 ms` (-76.8%)**
  - First-frame heap peak: **`-352 KiB`**
- Debug profiles: `LINES` *(recommended default: file/line stacks without source text)*, `FULL`, `NONE`, or `SOURCE`.

## 3. `.astb` — Kernel SLOT ABI v1 (Framework-Agnostic Staticization)

Modern component frameworks spend substantial CPU building Virtual DOM trees, creating JS DOM wrappers, and issuing dozens of fine-grained property setters per interaction.

**Kernel SLOT ABI v1** (`include/aster/slot_abi.h`, `src/script/slot.c`) provides a low-level, framework-agnostic primitive inside Aster:
- **Static Blueprints (`ASTB`)**: Instantiates fixed HTML/SVG/Text DOM subtrees directly in C without per-node JS wrapper allocations.
- **Packed Batch Commit Opcodes**: Commits text, `int32` / formatted numbers (`SET_TEXT_I32`, `SET_TEXT_FMT`), class toggles, attributes, typed numeric CSS properties (`OPACITY`, `TRANSLATE_X/Y`, `ROTATE_DEG`, `SCALE`), CSS variables, SVG attributes, and control values in compact 4 × `uint32_t` commands.
- **Zero-Wrapper Action Dispatch**: Routes pointer/click/input/key events back to JS via compact action bitmasks (`AsterSlotActionMask`), eliminating wrapper churn on high-frequency HMI panels.

## 4. `.astf` — Static Bitmap Font Fast Path

For fixed-size numeric readouts, labels, and compact MCU UIs, `.astf` (`include/aster/astf.h`, compiled with `aster-compile-font`) embeds pre-rasterized bitmap glyph tables and a trailing 32-byte source TTF/OTF SHA-256 (`ASTF_FLAG_HAS_SHA256`), verified at load time before bypassing FreeType outline rasterization.

## 5. PBT — Prebuilt Binary Turbo (`CSSB`, `JSB`, `PBTB`)

**PBT** (`include/aster/pbt.h`) pushes Web binary acceleration to its logical conclusion without sacrificing Web compatibility:
- **`CSSB` (Compiled Stylesheet Binary)**: Pre-parses selectors, specificity, invalidation sets, and pre-expands ~80–90% of static declarations (shorthands, colors, `px` lengths, keywords) into fixed-width typed structs applied straight into `CssComputed`, while keeping dynamic declarations (`var()`, `calc()`, `%`) seamlessly evaluated on demand.
- **`JSB` (JS Accelerated Binary)**: Combines a portable QuickJS bytecode section (`SEC_JS_BC`) with per-arch function directories (`SEC_JS_FUNC_DIR`) and 4 KB-aligned, zero-relocation PIC native code sections (`SEC_JS_NATV` for **`arm64`**, **`arm32`**, **`x86_64`**, **`riscv64`**, and **`riscv32`**) that `mmap` directly as `PROT_READ | PROT_EXEC` and call into QuickJS via a fixed `AsterJsAbiTable`. Bidirectional LP64/ILP32 layout resolution enables cross-compiling any of the 5 target ISAs from any host.
- **`PBTB` Bundle (`app.pbt`)**: Packages page-aligned `CSSB` + `JSB` entries into a single zero-copy bundle, built and validated via `aster-compile-pbt` and the unified `tools/aster_accel.py` driver.

Core wire validators (`src/core/pbt_wire.c`) are always available when enabled, while the 5 native emitters (`aster_pbt_natv`) are gated by `-DASTER_PBT_JIT_ENABLE=ON|OFF` (default `OFF` under `MCU_OPTIMIZE=ON`, `MCU_MINIMAL`, and `EMBEDDED_LITE`). Benchmarks remain in [Playground/PBT/](../Playground/PBT/README.md).

## Related API Reference

- [Binary Acceleration Hooks & Tools API](api/embedded/binary-acceleration.md)
- [Core & Platform API (`file_map`, `aster_mount`)](api/embedded/core-platform.md)
