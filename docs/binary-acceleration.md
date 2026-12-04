# Binary Acceleration Stack

English | [简体中文](zh-CN/binary-acceleration.md)

Standard Web engines pay a heavy tax on embedded hardware: every boot re-parses HTML, CSS, JavaScript, and font tables from text on a slow CPU with tight RAM.

Aster's answer is a **transparent, fail-closed binary acceleration stack**. Your application stays 100% standard HTML, CSS, and JavaScript—never locked into a proprietary UI language—while optional build-time binary artifacts eliminate redundant parsing, reduce heap peaks, and push cold boot and interaction updates toward native speeds.

> **Core Safety Invariant:** Every binary artifact carries a magic header, schema/ABI version, and exact source SHA-256 hash. Any mismatch, corruption, or untrusted remote origin silently falls back to standard source execution.

## Overview of Aster Binary Formats

| Artifact | Magic / Format | What It Accelerates | Status in Core |
| --- | --- | --- | --- |
| **`.astp`** | Streaming ZIP (`STORE` fonts + `DEFLATE` assets) | Single-file app delivery with random-access font streaming and zero full-RAM unpack. | Stable (`tools/pack.py`) |
| **`.astbc`** | `ASBC` (QuickJS ROM bytecode + 64B verification header) | Eliminates JS lexing/parsing/bytecode-gen at cold boot; executes directly from Flash / read-only `mmap`. | Stable (`tools/precompile_app.py`) |
| **`.astb`** | `ASTB` (**Kernel SLOT ABI v1**) | Framework-agnostic static DOM blueprint + 16-byte packed batch commit opcodes + zero-wrapper action bitmask dispatch. | Landed (`include/aster/slot_abi.h`) |
| **`.astf`** | `ASTF` (Static Bitmap Font) | Pre-baked ASCII/UI bitmap glyph tables bypassing runtime FreeType/HarfBuzz shaping for fixed UI text. | Landed (`src/text/static_font.h`) |
| **`CSSB` / `JSB` / `PBTB`** | **PBT** (Prebuilt Binary Turbo) | Pre-expanded typed CSS cascade tables (`CSSB`) + QuickJS bytecode with optional 4 KB-aligned PIC native code sections (`NATV.<arch>`). | Core wire + ARM32/ARM64 emitters in `src/`; bench in `Playground/PBT/` |

---

## 1. `.astp` — Streaming Application Package

Built with `tools/pack.py`, an `.astp` archive is a standard ZIP container tailored for embedded RAM budgets:
- Fonts (`.ttf`, `.otf`, `.woff2`) are stored uncompressed (`ZIP_STORED`) so FreeType/HarfBuzz seek directly into the archive without ever loading a multi-megabyte CJK font into heap.
- HTML, CSS, JS, JSON, and SVG assets use `DEFLATE` and stream on demand through `AsterPlatform.file_read_at` (or zero-copy `AsterPlatform.file_map` for ROM/XIP storage).

## 2. `.astbc` — Precompiled QuickJS Bytecode (Strongly Recommended)

On single-core or low-clock embedded CPUs, parsing a 60–250 KiB bundled React/Vue `app.js` takes **75%–90%** of cold script load time and spikes heap usage while holding AST + source + bytecode buffers simultaneously.

With `.astbc` precompilation (`tools/precompile_app.py` or CMake `aster_precompile_classic`):
- The build host compiles trusted local classic scripts with the exact pinned QuickJS build.
- At runtime, Aster calls `AsterScriptConfig.lookup_classic()`. Once the host verifies magic, endianness, QuickJS build ID, and exact SHA-256 of the source, QuickJS executes directly via `JS_READ_OBJ_BYTECODE | JS_READ_OBJ_ROM_DATA`.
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

For fixed-size numeric readouts, labels, and compact MCU UIs, `.astf` (`src/text/static_font.h`) embeds pre-rasterized bitmap glyph tables so Aster can lay out and blit glyphs directly without invoking full outline rasterization or shaping.

## 5. PBT — Prebuilt Binary Turbo (`CSSB`, `JSB`, `PBTB`)

**PBT** pushes Web binary acceleration to its logical conclusion without sacrificing Web compatibility (full wire spec in [Playground/PBT/SPEC.md](../Playground/PBT/SPEC.md)):
- **`CSSB` (Compiled Stylesheet Binary)**: Pre-parses selectors, specificity, invalidation sets, and pre-expands ~80–90% of static declarations (shorthands, colors, `px` lengths, keywords) into fixed-width typed structs applied straight into `CssComputed`, while keeping dynamic declarations (`var()`, `calc()`, `%`) seamlessly evaluated on demand.
- **`JSB` (JS Accelerated Binary)**: Combines a portable QuickJS bytecode section (`SEC_JS_BC`) with lazy per-function indexing and optional 4 KB-aligned, zero-relocation Position-Independent Code sections (`SEC_JS_NATV` for `arm32`, `thumb2`, `arm64`, `x86_64`, `riscv64`) that `mmap` directly as `PROT_READ | PROT_EXEC` and call into QuickJS via a fixed `AsterJsAbiTable`.
- **`PBTB` Bundle**: Packages `CSSB` + `JSB` + optional `Ed25519` signature block into a single file or `ZIP_STORED` entry inside `.astp`.

Core wire helpers (`src/core/pbt_wire.c`) and ARM32/ARM64 native emitters (`aster_pbt_natv`) are already built into `main`, while benchmarks and validation scripts live in [Playground/PBT/](../Playground/PBT/README.md).

## Related API Reference

- [Binary Acceleration Hooks & Tools API](api/embedded/binary-acceleration.md)
- [Core & Platform API (`file_map`, `aster_mount`)](api/embedded/core-platform.md)
