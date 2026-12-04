# Binary Acceleration Hooks & Toolchain API

English | [简体中文](../../zh-CN/api/embedded/binary-acceleration.md)

Headers: `include/aster/script.h`, `include/aster/slot_abi.h`, `src/text/static_font.h` · Tools: `tools/pack.py`, `tools/precompile_app.py`, `Playground/PBT/`

## 1. `.astp` App Packaging (`tools/pack.py`)

```sh
python3 tools/pack.py path/to/app_dir output/app.astp
```

- Stores font files (`TTF`/`OTF`/`WOFF2`) as `ZIP_STORED` for random-access streaming; compresses app sources via `DEFLATE`.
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

### Wiring `AsterScriptConfig.lookup_classic`
```c
static AsterScriptBytecode lookup_trusted_bytecode(void *ctx, const char *name,
                                                   const uint8_t *source, size_t len) {
    /* 1. Reject path traversal / non-local names
     * 2. Verify ASBC magic, endianness, QuickJS build ID, len, and SHA-256(source)
     * 3. Return read-only Flash/mmap slice valid until aster_script_destroy()
     * Return {0} on any mismatch to fall back silently to source evaluation. */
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

## 4. `.astf` Static Font & PBT (`CSSB` / `JSB` / `PBTB`)

- **`.astf`** (`src/text/static_font.h`, magic `ASTF` v1): Pre-baked bitmap glyphs for fixed embedded UI typography.
- **PBT** ([Playground/PBT/SPEC.md](../../../Playground/PBT/SPEC.md)): Build `pbt_cssb_bench` and `pbt_jsb_bench` (enabled with `ASTER_BUILD_PLAYGROUNDS=ON`) to compile and benchmark `CSSB` typed static cascades and `JSB` multi-arch `NATV` containers (`arm32`, `thumb2`, `arm64`, `x86_64`, `riscv64`).
