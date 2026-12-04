# Aster PBT (Prebuilt Binary Turbo) Specification v1

> Status: Experimental Specification (`pbt-playground` branch)
> Scope: `cssb` (1-to-1 CSS binary), `jsb` (1-to-1 JS binary), `pbt` (Single-File Bundle), multi-architecture execution, delivery & security contract.

## 1. Design Principles

1. **Standard Web Compatibility First**: HTML/JS/CSS source stays 100% standard. PBT is a transparent acceleration sidecar/container; any version, ABI, hash, or signature mismatch fails closed and silently falls back to standard source execution.
2. **Cold-Boot & Steady-State Together**: No runtime warmup profiling required. Cold-boot initialization executes accelerated paths on `call_count == 1`.
3. **Multi-Architecture by Construction**: Target architectures (`arm32`, `thumb2`, `arm64`, `x86_64`, `riscv64`) are isolated in optional `NATV.<arch>` sections derived from the single portable `BC` section.
4. **Compact + Demand-Paged (`mmap`)**: Binary artifacts must stay tight (target `cssb <= 1.5x` raw CSS; `jsb` code pages `PROT_READ|PROT_EXEC` demand-paged on 4 KB boundaries) so flash/eMMC cold I/O never offsets CPU gains.
5. **Dual Packaging**: Supports both **1-to-1 atomic files** (`app.js -> app.jsb`, `style.css -> style.cssb`) and **single-file aggregated bundles** (`app.pbt`, or embedded `ZIP_STORED` inside `.astp`). Both share the exact same inner `CSSB`/`JSB` payload format.

---

## 2. Common Wire Rules

- Endianness: Little-endian (`LE`), explicit fixed-width integer types (`uint16_t`, `uint32_t`, `uint64_t`).
- No host pointers in any section; all references are section-relative byte offsets or table indices.
- Content Identity: 32-byte `source_sha256` computed over the exact UTF-8 source bytes (for `<style>` / inline `<script>`, over the element's text content).
- Page Alignment: Any `NATV.<arch>` section inside a `JSB` or `PBTB` bundle MUST start at a `4096`-byte file offset so the runtime can `mmap` executable pages directly without copying.

### Architecture Identifiers (`PbtArch`)

| ID | Name | Target |
| --- | --- | --- |
| `0` | `PBT_ARCH_NONE` | Portable / arch-independent data |
| `1` | `PBT_ARCH_ARM32` | ARMv7-A hard-float (ARM32) |
| `2` | `PBT_ARCH_THUMB2` | ARMv7-A hard-float (Thumb-2) |
| `3` | `PBT_ARCH_ARM64` | AArch64 (macOS / Linux ARM64) |
| `4` | `PBT_ARCH_X86_64` | x86-64 System V ABI |
| `5` | `PBT_ARCH_RISCV64` | RISC-V 64 GC |

---

## 3. `cssb` Format (Compiled Stylesheet Binary, 1-to-1)

`cssb` is an architecture-independent compiled cascade artifact. Unlike raw token dumps, static environment-independent declarations are expanded and pre-evaluated at compile time into typed binary values.

### Layout

```text
+---------------------------------------------------------------+
| PbtCssbHeader (80 bytes)                                      |
|   magic="CSSB", version=1, flags, schema_hash, source_sha256  |
|   section_count, total_size                                   |
+---------------------------------------------------------------+
| PbtSectionEntry[section_count]                                |
+---------------------------------------------------------------+
| SEC_CSS_STRINGS       Deduplicated UTF-8 string pool          |
| SEC_CSS_SELECTORS     Compiled AsterSelector nodes + features |
| SEC_CSS_RULES         Rule table + specificity + right-key    |
| SEC_CSS_INVALIDATION  Pre-built CssInvalidationSet tables     |
| SEC_CSS_CONDITIONS    @media / @supports / @layer / @container|
| SEC_CSS_DECL_STATIC   Typed static (prop_id, flags, value)    |
| SEC_CSS_DECL_DYNAMIC  Compact slices for var/em/%/calc/cc     |
| SEC_CSS_ATRULES       @font-face / @keyframes descriptors     |
+---------------------------------------------------------------+
```

### Static vs Dynamic Declaration Split

- **Static Typed (`SEC_CSS_DECL_STATIC`, ~80–90% of real CSS)**:
  - Shorthands already expanded (`margin`, `padding`, `border`, `border-radius`, `background`, `flex`, `gap`, `inset`, `overflow`, `transition`, etc.).
  - Concrete values stored directly as fixed-width `PbtCssStaticDecl` (keyword ordinal, `px` float, unitless number, packed RGBA color, length-auto/none, cubic-bezier, etc.).
  - At cascade time: direct slot assignment into `CssComputed`, zero lexing/expansion/number parsing.
- **Dynamic (`SEC_CSS_DECL_DYNAMIC`, ~10–20% of real CSS)**:
  - Declarations containing `var()`, `em`/`rem`/`vw`/`vh`/`%`, `calc()`/`min()`/`max()`/`clamp()`, `currentColor`, `url()`, complex gradients/shadows, or custom properties (`--*`).
  - Stored as compact UTF-8 value text (or lightweight token slice) evaluated on demand at cascade time without breaking `cssb` loading.

### Coverage & Fallback

- **Format coverage**: ~100% of Aster-supported CSS.
- **Static fast-path coverage**: ~80–90% of declarations.
- **CSSOM writes**: `insertRule`/`deleteRule`/`style.setProperty` trigger rule-level COW onto heap; unmodified `cssb` pages remain shared read-only `mmap`.
- **Fallback**: `schema_hash` or `source_sha256` mismatch -> silent fallback to `css_sheet_parse()`.

---

## 4. `jsb` Format (JS Accelerated Binary, 1-to-1)

`jsb` uses **Option A**: QuickJS bytecode extended with static metadata and optional multi-architecture native sections.

### Layout

```text
+---------------------------------------------------------------+
| PbtJsbHeader (88 bytes)                                       |
|   magic="JSB\0", version=1, flags, js_abi_hash, source_sha256 |
|   module_kind, func_count, section_count, total_size          |
+---------------------------------------------------------------+
| PbtSectionEntry[section_count]                                |
+---------------------------------------------------------------+
| SEC_JS_ATOMS          Contiguous pre-interned atom pool       |
| SEC_JS_BC             QuickJS bytecode + function offset dir  |
| SEC_JS_HINTS          (Optional) Shape templates / PGO hints  |
| SEC_JS_NATV (arch=1)  (Optional, 4KB-aligned) ARM32 PIC code  |
| SEC_JS_NATV (arch=3)  (Optional, 4KB-aligned) ARM64 PIC code  |
| ...                   Additional architectures as needed      |
| SEC_SIG_ED25519       (Optional) Ed25519 signature block      |
+---------------------------------------------------------------+
```

### Multi-Architecture Execution Model

- **Single Frontend, Pluggable Backends**:
  `JS Source -> QuickJS Bytecode + Static Analysis (BC + HINTS) -> Arch Emitter(s) (NATV.<arch>)`.
- **Zero-Relocation PIC Contract**:
  - `NATV.<arch>` contains NO libc calls, NO ELF dynamic symbols, NO writable code pages (`PROT_READ | PROT_EXEC`).
  - All runtime calls go through a fixed-slot `AsterJsAbiTable` pointer held in `JSContext` / dedicated register.
  - Shares QuickJS `JSStackFrame`, 64-bit NaN-boxed `JSValue`, GC safepoints (`sf->cur_pc`, `sf->cur_sp`), and `JSPropIC` (including prototype C getter/setter `flags=6/7`).
- **3-Tier Opcode/Function Coverage**:
  1. **Native direct (~80–85% dynamic ops)**: locals/args/closures, int32/f64 math & compare, branches/loops (with interrupt check), `JSPropIC` field get/put, fast array access, calls/returns.
  2. **Native + AbiTable single-op helper (~10–15%)**: `new`, `for_in`, `delete`, object/array literal creation, `throw`, regex — remains inside native function.
  3. **Per-function interpreter fallback (~1–5%)**: direct `eval`, `with`, generator/async suspend, giant 1-shot static data initializers (`jit_entry = NULL`, runs `BC` seamlessly).
- **Lazy Function Instantiation**: `SEC_JS_BC` indexes functions by `fn_id -> (bc_offset, bc_len, natv_offset, natv_len)` so unexecuted functions are never deserialized during cold boot.

---

## 5. `pbt` Single-File Bundle Format (`PBTB`)

Allows packing an entire local app's `cssb` and `jsb` assets (both external files and inline `<style>`/`<script>` blocks) into one `app.pbt` file (or storing it uncompressed inside `.astp`), reducing `open()`/`mmap()` syscalls to **1**.

```text
+---------------------------------------------------------------+
| PbtBundleHeader (80 bytes)                                    |
|   magic="PBTB", version=1, flags, entry_count, total_size     |
|   css_schema_hash, js_abi_hash, sig_offset, sig_size          |
+---------------------------------------------------------------+
| PbtBundleEntry[entry_count]                                   |
|   kind (CSSB|JSB), arch_mask, key_hash, source_sha256         |
|   key_offset/len (URL or "inline:style:0"), payload_off/size  |
+---------------------------------------------------------------+
| Key String Pool                                               |
+---------------------------------------------------------------+
| [4KB-aligned payload 0: complete CSSB or JSB image]           |
| [4KB-aligned payload 1: complete CSSB or JSB image]           |
| ...                                                           |
| [Optional Ed25519 Bundle Signature]                           |
+---------------------------------------------------------------+
```

Because each bundle entry payload is a **byte-for-byte valid standalone `CSSB` or `JSB`** aligned to 4 KB, Aster's loader uses the exact same parser/mapper for 1-to-1 files and bundled images.

---

## 6. Delivery, Negotiation & Security Contract

### Local Apps (Directory / `app.pbt` / `.astp`)
1. HTML loads standard `<script src>` / `<link rel="stylesheet">` / `<style>`.
2. Aster checks `app.pbt` manifest first, then 1-to-1 sidecar (`foo.jsb` / `foo.cssb`).
3. Verifies `magic + version + abi/schema_hash + source_sha256` (+ Ed25519 signature if enforced).
4. Any modified source file whose `source_sha256` changed transparently falls back to source while untouched files still use PBT.

### Network / Online Resources
- **Request header**:
  `X-Aster-PBT: v=1; css=<8hex>; js=<8hex>; arch=<name>; cap=cssb,jsb-bc,jsb-natv-signed`
- **Response modes**:
  - **Sidecar (default, CDN/browser safe)**: standard `.js`/`.css` response with `X-Aster-PBT-Link: <url>; sha256=<hex>; kind=cssb|jsb; tier=bc|natv`.
  - **Direct negotiation (Aster gateway)**: `Content-Type: application/vnd.aster.pbt` + `Vary: X-Aster-PBT` + `X-Aster-Source-SHA256`.
- **Trust Gate (Hard Security Boundary)**:
  - `CSSB` & `JSB (BC-only)`: pure data -> accepted after strict bounds/structure validation.
  - `JSB (NATV.<arch>)` from remote origins: **ONLY** accepted when `SEC_SIG_ED25519` validates against the device's built-in Trust Root (first-party/managed cloud). Unsigned remote `NATV` sections are **unconditionally stripped**; Aster runs `BC` (or source) and optionally compiles `NATV.<local_arch>` on-device into the trusted local LRU cache for subsequent cold boots.
