# Binary Acceleration Hooks & Toolchain API

English | [简体中文](../../zh-CN/api/embedded/binary-acceleration.md)

Headers: `include/aster/pbt.h`, `include/aster/astbc.h`, `include/aster/astf.h`, `include/aster/slot_abi.h`, `include/aster/script.h` · Tools: `tools/aster_accel.py`, `tools/compile_pbt.c`, `tools/compile_css.c`, `tools/compile_font.c`, `tools/precompile_app.py`, `tools/pack.py`

## 1. `.astp` App Packaging (`tools/pack.py`)

```sh
python3 tools/pack.py path/to/app_dir output/app.astp
```

- Stores fonts (`TTF`/`OTF`/`WOFF2`) and binary acceleration artifacts (`.pbt`, `.cssb`, `.jsb`, `.astbc`, `.astb`, `.astf`, `.astc`) as `ZIP_STORED` for zero-copy `mmap` and random-access streaming; compresses text sources via `DEFLATE`.
- Pass the `.astp` path directly to `aster_mount(aster, "app.astp")`. Supply `AsterPlatform.file_map` on ROM/XIP targets for zero-copy reads.

## 2. `.astbc` JS Bytecode Precompilation (`tools/precompile_app.py`)

Generate build-matched QuickJS ROM bytecode with a 64-byte `ASBC` verification header (endianness, QuickJS version, exact source byte length & SHA-256):

```sh
python3 tools/precompile_app.py \
  --compiler build/runtime/builtins/aster-compile-builtin \
  --profile LINES \
  path/to/app/dist
```

- Profiles: `LINES` *(recommended default)*, `FULL`, `NONE`.
- For MCU/Flash firmware, use the CMake helper `aster_precompile_classic(target source logical_name symbol "LINES")` to embed bytecode as a C `const uint8_t[]` array in Flash.

### Wiring `AsterScriptConfig.lookup_classic` with `include/aster/astbc.h`
```c
#include "aster/astbc.h"

static AsterScriptBytecode lookup_trusted_bytecode(void *ctx, const char *name,
                                                   const uint8_t *source, size_t len) {
    /* 1. Reject path traversal / non-local names and load sidecar bytes
     * 2. Validate ASBC magic, endianness, QuickJS version, len, and SHA-256(source):
     *      AsterAstbcInfo info;
     *      if (!aster_astbc_verify(buf, buf_len, source, len, &info)) return (AsterScriptBytecode){0};
     * 3. Return read-only Flash/mmap slice valid until aster_script_destroy() */
    return host_lookup_verified_astbc(ctx, name, source, len);
}

AsterScriptConfig scfg = { .lookup_classic = lookup_trusted_bytecode, .context = host_ctx };
```

> **Security rule:** Never return bytecode loaded from untrusted remote URLs or unverified writable app files.

## 3. Kernel SLOT ABI v1 (`include/aster/slot_abi.h`)

Compact C-level primitives for framework compilers to bypass Virtual DOM & JS wrapper overhead:

- **Blueprint header**: Magic `ASTB`, `ASTER_SLOT_ABI_VERSION = 1`, node kinds (`HTML`, `SVG`, `TEXT`, `COMMENT`).
- **Batch Commit Opcodes** (`4 × uint32_t`: `[hdr, slotId, a, b]`):
  - Text: `SET_TEXT`, `SET_TEXT_I32`, `SET_TEXT_FMT` (`%d` / `%.1f`)
  - Classes & attrs: `SET_CLASS`, `TOGGLE_CLASS`, `SET_ATTR`, `SET_VISIBLE`, `SET_CTRL_VAL`
  - Typed styles: `SET_STYLE_F32` (`OPACITY`, `WIDTH/HEIGHT/LEFT/TOP_PX`, `TRANSLATE_X/Y`, `ROTATE_DEG`, `TX_ROTATE`, `TX_TY`, `SCALE`), `SET_STYLE_VAR`, `SET_STYLE_STR`
  - SVG: `SET_SVG_F32` (`STROKE_DASHOFFSET`, `ROTATE_3`, `CX`/`CY`/`R`/`X`/`Y`/`WIDTH`/`HEIGHT`)
- **Action Bitmask**: `ASTER_SLOT_ACT_CLICK | POINTER_DOWN | POINTER_MOVE | POINTER_UP | INPUT | CHANGE | KEY_DOWN`.

## 4. Unified Offline Toolchain (`tools/aster_accel.py`, `aster-compile-pbt`, `aster-compile-font`)

Build all binary acceleration artifacts (`app.pbt` with `CSSB` + 5-arch `JSB`/`NATV`, `.astf` with `ASTF_FLAG_HAS_SHA256`, optional `.astbc`, and `.astp`) in a single command:

```sh
# Build PBTB (CSSB + JSB/NATV), static bitmap fonts (.astf), .astbc, and .astp:
python3 tools/aster_accel.py build path/to/app/dist \
  --arch arm32 \
  --astbc \
  --astp output/app.astp

# Validate & inspect any single artifact or app directory (PBTB/CSSB/JSB/ASBC/ASTB/ASTF):
python3 tools/aster_accel.py inspect path/to/app/dist
```

Supported `--arch` NATV targets: `host`, `arm64`, `arm32`, `x86_64`, `riscv64`, `riscv32`, `none`.

### Direct Native Host Compilers
- **`aster-compile-pbt`** (`tools/compile_pbt.c`): `compile-jsb`, `bundle`, and `inspect` (backed by public validators in `include/aster/pbt.h`, `include/aster/astbc.h`, `include/aster/astf.h`, `include/aster/slot_abi.h`).
- **`aster-compile-css`** (`tools/compile_css.c`): emits `CSSB` (`--cssb`) or legacy `styles.astc`.
- **`aster-compile-font`** (`tools/compile_font.c`): scans repeatable `--html` and `--css` inputs and writes `.astf` (`ASTF` v1) with trailing 32-byte source TTF/OTF SHA-256 (`ASTF_FLAG_HAS_SHA256`).
