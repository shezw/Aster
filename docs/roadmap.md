# Roadmap (Working Draft)

English | [简体中文](zh-CN/roadmap.md)

> **Status:** Living L1 working draft. Items below describe architectural direction at the **Aster core runtime** layer—board/SoC drivers and OS ports belong in downstream host/satellite repositories, while Aster provides the clean C11 contracts and acceleration primitives they plug into.

## Short-Term

- **Embedded Bridge Ecosystem & Hardware Verification**: Expand real-board provider coverage, hardware-in-the-loop verification, and tooling atop the newly landed `aster.emb` + `AsterRing` standardized bridge across RTOS and embedded Linux satellites.
- **Audio & Video Media Pipeline**: Standard `<audio>` / `<video>` DOM, playback state machine, and `TextTrack` backed by vendor-neutral C11 decoder/audio-output provider hooks, routing decoded frames straight into Compositor `DirectTextureLayer` for zero-copy presentation.
- **Binary Acceleration Convergence**: Unify and stabilize the end-to-end toolchain for `PBT` (`CSSB`, `JSB`, `PBTB`, expanding `NATV` beyond ARM32/ARM64 to RISC-V & x86_64), Kernel **SLOT ABI v1** (`.astb`), `.astbc` bytecode, and `.astf` static bitmap fonts.
- **2D Rendering & Incremental Pipeline Polish**: Expand `acc2d.h` async Command-List batching and `A8` mask offload; add multi-rectangle damage submission to avoid merging distant dirty areas into full-frame repaints.
- **Embedded Interaction & Packaging Ergonomics**: Harden host IME/clipboard contracts, add hardware-friendly spatial/D-pad focus navigation (for rotary encoders, keypads, and remotes), and ship clean CMake `install()` / `find_package(Aster)` profiles.

## Mid-Term

- **GPU Hardware Acceleration Backend**: Add a unified GPU 2D compositing and rasterization backend (GLES / Vulkan) behind the Layer Compositor to offload layer blending, Gaussian blurs, `backdrop-filter`, shadows, and rounded clipping on GPU-equipped platforms.
- **DFPS (Dynamic FPS Tiers & Unified Pacer)**: Integrate adaptive frame-rate pacing that scales refresh cadence cleanly across idle, interactive, and animated states to balance fluidity and power draw.
- **Native UI Component Completion**: Expand built-in native controls and `aster.ui` components (richer pickers, theming hooks, and embedded-ready standard widgets) so device apps need less heavy UI framework boilerplate.
- **Remote Inspector & Profiling Protocol**: Extend `Meditation` with a lightweight remote inspection protocol exposing DOM/style trees, compositor layers, VRAM/heap budgets, and per-frame timing probes (`ASTER_ACC2D_PROF`) for both developers and AI-assisted tuning.
- **Web Platform Additions**: `SubtleCrypto` / `crypto.randomUUID()` and structured accessibility-tree export.

## Long-Term

- **3D Transforms & 3D Compositor Pipeline**: Activate CSS 3D (`perspective`, `preserve-3d`) and 3D layer sorting atop the GPU backend and the 4×4 transform property-tree boundaries already reserved in the compositor architecture.
- **Signed Binary Delivery & Delta Hot-Reload**: Complete `Ed25519` binary verification (reserved in the PBT format) and transactional delta updates / rollback-safe hot-reload for `.astp` / `.pbt` packages.
- **GPU Vector & Lightweight WebGL Exploration**: Explore GPU-accelerated vector paths and a constrained WebGL subset for advanced dashboards and spatial HMIs.
- **Open Cross-Framework Staticization Ecosystem**: Stabilize SLOT ABI, `--aster-*`, and PBT into an open intermediate contract consumable by arbitrary Web frameworks and AI code generators.

## Undecided / Open Items

- **Web Workers**: Currently undecided—no commitment either way. Multi-core Linux workloads could benefit from an optional compile-time `WORKER_ENABLE` switch, whereas single-core/low-RAM MCUs are better served by C-side async providers.

## Explicitly Unplanned / Non-Goals

- **Not Planned (Not Ruled Out Permanently)**: **WebAssembly (Wasm)** has no active schedule at this time.
- **Explicit Non-Goals**:
  - A full multi-tab desktop/mobile browser shell (browser chrome, extensions, multi-process tab isolation).
  - Legacy quirks-mode baggage and pre-UTF-8 encoding sniffers.
  - Hard-coding OS APIs or vendor-specific chip SDKs into Aster core.
