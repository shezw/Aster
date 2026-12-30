#!/usr/bin/env python3
# Aster | A S T E R | Profile Pruning & Dependency Audit | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify that disabled compile-time features leave zero leaked symbols or shared libs."""
from __future__ import annotations
import json
from pathlib import Path
import platform
import re
import subprocess
import sys


def read_symbols(path: Path) -> set[str]:
    out = subprocess.check_output(["nm", "-g", str(path)], text=True, stderr=subprocess.DEVNULL)
    syms: set[str] = set()
    for line in out.splitlines():
        line = line.strip()
        if not line or line.endswith(":"):
            continue
        parts = line.split()
        if not parts:
            continue
        syms.add(parts[-1].split("@")[0].lstrip("_"))
    return syms


def read_dynamic_deps(path: Path) -> list[str]:
    if path.suffix == ".a":
        return []
    sys_name = platform.system()
    if sys_name == "Darwin":
        out = subprocess.check_output(["otool", "-L", str(path)], text=True, stderr=subprocess.DEVNULL)
        deps = []
        for line in out.splitlines()[1:]:
            tok = line.strip().split(" ", 1)[0]
            if tok:
                deps.append(tok)
        return deps
    if sys_name == "Linux":
        out = subprocess.check_output(["readelf", "-d", str(path)], text=True, stderr=subprocess.DEVNULL)
        return re.findall(r"\(NEEDED\)\s+Shared library:\s+\[([^\]]+)\]", out)
    return []


def main() -> int:
    if len(sys.argv) < 3:
        sys.stderr.write("usage: audit_profile_pruning.py <manifest.json> <name=path> ...\n")
        return 2

    manifest = json.loads(Path(sys.argv[1]).read_text())
    profile = manifest["profile"]
    opts = manifest["options"]

    targets: dict[str, Path] = {}
    for arg in sys.argv[2:]:
        if "=" not in arg:
            continue
        name, raw_path = arg.split("=", 1)
        p = Path(raw_path)
        if p.exists():
            targets[name] = p

    errors: list[str] = []

    if opts.get("MCU_OPTIMIZE") and opts.get("ASTER_DESKTOP_ENABLE"):
        errors.append("MCU_OPTIMIZE and ASTER_DESKTOP_ENABLE are both ON (must be mutually exclusive)")
    if opts.get("MCU_OPTIMIZE") and opts.get("ENABLE_IFRAME"):
        errors.append("MCU_OPTIMIZE and ENABLE_IFRAME are both ON (MCU_OPTIMIZE must force ENABLE_IFRAME=OFF)")

    # Collect symbols & dynamic deps per built artifact.
    sym_cache: dict[str, set[str]] = {}
    dep_cache: dict[str, list[str]] = {}
    for name, path in targets.items():
        sym_cache[name] = read_symbols(path)
        dep_cache[name] = read_dynamic_deps(path)

    def check_no_symbols(target_names: list[str], prefix_or_re: str, reason: str, use_regex: bool = False) -> None:
        rx = re.compile(prefix_or_re) if use_regex else None
        for t in target_names:
            if t not in sym_cache:
                continue
            hits = sorted(
                s for s in sym_cache[t]
                if (rx.search(s) if rx else s.startswith(prefix_or_re))
            )
            if hits:
                errors.append(f"{t} ({reason}): leaked symbols {hits[:8]} (total {len(hits)})")

    def check_no_deps(target_names: list[str], pattern: str, reason: str) -> None:
        rx = re.compile(pattern, re.IGNORECASE)
        for t in target_names:
            if t not in dep_cache:
                continue
            hits = [d for d in dep_cache[t] if rx.search(d)]
            if hits:
                errors.append(f"{t} ({reason}): leaked shared libs {hits}")

    runtime_all = [t for t in targets if t != "aster_host"]
    linked_bins = [t for t in ("aster_host", "aster_view_demo") if t in targets]

    if not opts.get("ASTER_DESKTOP_ENABLE"):
        check_no_deps(linked_bins, r"(JavaScriptCore\.framework|libJavaScriptCore|libv8)", "ASTER_DESKTOP_ENABLE=OFF must not link optional desktop JS engines")

    check_no_symbols(runtime_all, r"^(FT_|hb_)", "FreeType and HarfBuzz must never be linked", use_regex=True)
    check_no_deps(linked_bins, r"(libfreetype|libharfbuzz)", "FreeType and HarfBuzz must never be linked")

    if opts.get("MCU_OPTIMIZE"):
        check_no_symbols(["aster_text", "aster_view_demo"], r"^(xf_sfnt_shape|xf_sfnt_ligature_carets)",
                         "MCU_OPTIMIZE=ON must prune XFont OpenType shaper", use_regex=True)

    if not opts.get("ASTER_BACKEND_CAIRO"):
        check_no_symbols(["aster_graphics", "aster_view", "aster_view_demo"], "cairo_", "ASTER_BACKEND_CAIRO=OFF")

    if not opts.get("ASTER_BACKEND_THORVG"):
        check_no_symbols(["aster_graphics", "aster_view", "aster_view_demo"], "tvg_", "ASTER_BACKEND_THORVG=OFF")

    if not opts.get("ASTER_BACKEND_GPU"):
        check_no_symbols(["aster_graphics", "aster_view_demo"], r"^(aster_gpu_metal|aster_gpu_gl|aster_gpu_vk)_", "ASTER_BACKEND_GPU=OFF", use_regex=True)
        check_no_deps(linked_bins, r"(Metal\.framework|OpenGL\.framework|QuartzCore\.framework|IOSurface\.framework|libvulkan)", "ASTER_BACKEND_GPU=OFF")

    if not opts.get("SVG_ENABLE"):
        check_no_symbols(["aster_graphics", "aster_css", "aster_script", "aster_view", "aster_view_demo"],
                         r"^(svg_|aster_svg_|script_svg_|view_svg_)", "SVG_ENABLE=OFF", use_regex=True)

    if not opts.get("ENABLE_IFRAME"):
        check_no_symbols(["aster_html", "aster_script", "aster_view", "aster_view_demo"],
                         r"^(dom_iframe_|script_iframe_|view_iframe_)", "ENABLE_IFRAME=OFF", use_regex=True)

    if not opts.get("XML_ENABLE"):
        check_no_symbols(["aster_html", "aster_script", "aster_view_demo"], "XML_ParserCreate", "XML_ENABLE=OFF")

    if not opts.get("NET_ENABLE"):
        check_no_symbols(["aster", "aster_host", "aster_view_demo"], r"^(llhttp_|mbedtls_|psa_crypto_)", "NET_ENABLE=OFF", use_regex=True)

    if not opts.get("TLS_ENABLE"):
        check_no_symbols(["aster", "aster_host", "aster_view_demo"], r"^(mbedtls_|psa_crypto_)", "TLS_ENABLE=OFF", use_regex=True)

    if not opts.get("WOFF2_ENABLE"):
        check_no_symbols(["aster_text", "aster_view_demo"], "BrotliDecoder", "WOFF2_ENABLE=OFF")

    if not opts.get("WEBP_ENABLE"):
        check_no_symbols(["aster_graphics", "aster_html", "aster_view_demo"], "WebPDecode", "WEBP_ENABLE=OFF")

    if not opts.get("ASTER_SYSTEM_INTL"):
        check_no_symbols(["aster_script", "aster_view_demo"], "script_intl_", "ASTER_SYSTEM_INTL=OFF")
        check_no_deps(linked_bins, r"(libicuuc|libicui18n)", "ASTER_SYSTEM_INTL=OFF")

    if not opts.get("ASTER_POSIX_STORAGE"):
        if not (opts.get("NET_ENABLE") and opts.get("HTTP_ENABLE")):
            check_no_deps(linked_bins, r"libsqlite3", "ASTER_POSIX_STORAGE=OFF and HTTP_ENABLE=OFF")

    if not opts.get("ASTER_PBT_JIT_ENABLE"):
        check_no_symbols(["aster_pbt_natv", "aster_script", "aster_view_demo"],
                         r"^pbt_backend_(arm64|arm32|x86_64|riscv64|riscv32)$",
                         "ASTER_PBT_JIT_ENABLE=OFF must prune cross-arch PBT JIT emitters", use_regex=True)

    if opts.get("ASTER_HEADLESS_ONLY"):
        check_no_symbols(linked_bins, "SDL_", "ASTER_HEADLESS_ONLY=ON")
        check_no_deps(linked_bins, r"libSDL2", "ASTER_HEADLESS_ONLY=ON")

    if not opts.get("ASTER_INSPECTOR_ENABLE"):
        check_no_symbols(runtime_all, r"^(aster_inspector_|aster_prof_)", "ASTER_INSPECTOR_ENABLE=OFF", use_regex=True)

    if not opts.get("ASTER_RTC_ENABLE"):
        check_no_symbols(runtime_all, r"^(aster_rtc_|script_rtc_)", "ASTER_RTC_ENABLE=OFF", use_regex=True)

    if errors:
        sys.stderr.write(f"FAIL: profile pruning audit ({profile}):\n")
        for e in errors:
            sys.stderr.write(f"  - {e}\n")
        return 1

    print(f"PASS: profile pruning audit ({profile}; checked {len(targets)} artifacts, zero symbol/shared-lib leaks)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
