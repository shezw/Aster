# Aster Documentation

English | [简体中文](zh-CN/README.md)

Aster documentation is intentionally split into two tracks:

1. **Guides & Architecture (`docs/`)** — Explain *why* Aster is designed the way it is, what makes it distinctive, what Web capabilities are implemented today, and where the project is heading.
2. **API Quick Reference (`docs/api/`)** — Structured `N × M` cheat sheets organized by role (**Web**, **Embedded**, **Graphics**) with signatures, patterns, constraints, and minimal examples optimized for both human developers and AI agents.

## Guides & Architecture

| Document | Focus |
| --- | --- |
| [Architecture & Memory Model](architecture.md) | Layered C11 module graph, single-owner-thread event loop, strict explicit memory budgets, and dual CPU backends. |
| [Binary Acceleration](binary-acceleration.md) | Aster's signature acceleration stack: `.astp`, `.astbc`, Kernel SLOT ABI v1 (`.astb`), `.astf` static bitmap fonts, and PBT (`CSSB`/`JSB`/`PBTB`). |
| [Embedded-First Design](embedded-first.md) | Zero-OS `AsterPlatform` contract, compile-time stripping, `aster.emb` + `AsterRing`, `MCU_OPTIMIZE`, and headless `Meditation`. |
| [Compositor & `--aster-*` Extensions](compositor-and-extensions.md) | Core Layer Compositor (`SolidColorLayer` / `ContentLayer` / `DirectTextureLayer` / `ScrollWindowLayer`) and policy-enforced `--aster-*` alignment. |
| [Modern Web Coverage & Benchmarks](web-coverage.md) | Source-verified HTML/CSS/DOM/JS/Canvas/SVG/Network/Intl coverage, startup & RSS comparisons vs Blink/WebKit, and explicit boundaries. |
| [Dependencies & Trimming](dependencies.md) | Pinned third-party runtime dependencies, upstream trimming policies, and `licenses/{lib}/LICENSE` compliance map. |
| [Roadmap & Delivered Milestones](roadmap.md) | Historical delivered milestones with implemented specifications & verification results, plus Short / Mid / Long-term roadmap and non-goals. |

## API Quick Reference (`N × M`)

Go to the [API Reference Index](api/README.md) or jump straight to your domain:

- **Web Developers**: [DOM/CSS/Layout](api/web/dom-css-layout.md) · [Canvas 2D](api/web/canvas-2d.md) · [SVG](api/web/svg.md) · [Network & Storage](api/web/network-storage.md) · [`aster.emb` JS & `AsterRing`](api/web/emb-js.md) · [`--aster-*` & LLM Cheat Sheet](api/web/aster-extensions.md)
- **Embedded & Host Integration**: [Core & Platform](api/embedded/core-platform.md) · [Dynamic FPS (DFPS)](api/embedded/dynamic-fps.md) · [Document, Script, View & Input](api/embedded/document-script-view.md) · [`aster.emb` & `AsterRing` C Providers](api/embedded/emb-provider.md) · [Modular Media ABI v1](api/embedded/media-abi.md) · [Network & Storage Providers](api/embedded/network-storage-providers.md) · [Binary Acceleration Hooks](api/embedded/binary-acceleration.md) · [CMake Build Profiles](api/embedded/cmake-profiles.md)
- **Graphics Adapters**: [GPU Backend (`gpu.h`)](api/graphics/gpu-backend.md) · [2D Hardware Acceleration (`acc2d.h`)](api/graphics/acc2d-abi.md) · [Unified Scene & Backends](api/graphics/scene-backends.md) · [Meditation Capture & Console](api/graphics/meditation-capture.md) · [Remote Inspector & DevTools](api/graphics/remote-inspector.md)
