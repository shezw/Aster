# PBT Playground

Experimental workbench for **Aster PBT (Prebuilt Binary Turbo)** on branch `pbt-playground`.
See [SPEC.md](SPEC.md) for the complete `cssb`, `jsb`, and `pbt` single-file bundle specification.

## Goals

1. Validate `cssb` (typed static declarations + compact rule index) size, static-typing coverage %, and cascade speedup with bit-exact equivalence against Aster's standard CSS parser/cascade.
2. Validate `jsb` (Option A: QuickJS bytecode container + multi-arch `NATV.<arch>` sections) opcode/function coverage, lazy-function savings, and `PBTB` single-file bundle / 1-to-1 packaging on real apps (`coffee-machine` + React).
3. Prototype pluggable multi-arch `NATV` emitters (`arm64` on macOS host, `arm32`/`thumb2` on RK3506) before touching stable `main`.

## Targets

- `pbt_cssb_bench`: Compiles CSS or HTML `<style>` into `CSSB`, verifies bit-exact computed styles, measures size & cascade speedup vs raw CSS and legacy `.astc`.
- `pbt_jsb_bench`: Compiles JS into `JSB` (`BC` + function directory), audits static & dynamic opcode/function coverage across Tier-1 native / helper / fallback buckets, tests `PBTB` bundle + 1-to-1 roundtrip.
