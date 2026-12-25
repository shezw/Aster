#!/usr/bin/env python3
# Aster | A S T E R | Isolate Private MbedTLS 4.1.2 Symbols on RTOS/ESP-IDF | 2026-12-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Rename defined symbols in Aster's private MbedTLS/PSA archives and update matching
references in libaster.a so Aster's MbedTLS 4.1.2 coexists with platform SDK MbedTLS 3.x."""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path


def collect_defined_symbols(nm_bin: str, archives: list[Path]) -> set[str]:
    syms: set[str] = set()
    for arc in archives:
        if not arc.exists():
            continue
        out = subprocess.check_output([nm_bin, "-g", "--defined-only", str(arc)], text=True)
        for line in out.splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[1] in ("T", "D", "B", "R", "W", "V", "C", "G", "S"):
                name = parts[2]
                if name.startswith("aster_"):
                    continue
                syms.add(name)
    return syms


def main() -> int:
    if len(sys.argv) < 8:
        sys.stderr.write("usage: namespace_tls.py <nm> <objcopy> <ranlib> <prefix> <map_out> <stamp_out> <libaster.a> <tls_arc...>\n")
        return 2

    nm_bin = sys.argv[1]
    objcopy_bin = sys.argv[2]
    ranlib_bin = sys.argv[3]
    prefix = sys.argv[4]
    map_path = Path(sys.argv[5])
    stamp_path = Path(sys.argv[6])
    aster_arc = Path(sys.argv[7])
    tls_arcs = [Path(p) for p in sys.argv[8:]]

    syms: set[str] = set()
    if map_path.exists():
        for line in map_path.read_text().splitlines():
            parts = line.split()
            if len(parts) == 2 and parts[1] == f"{prefix}{parts[0]}":
                syms.add(parts[0])

    syms |= collect_defined_symbols(nm_bin, tls_arcs)
    for hook in ("mbedtls_ms_time", "mbedtls_platform_gmtime_r", "mbedtls_psa_external_get_random"):
        syms.add(hook)

    unprefixed = sorted(s for s in syms if not s.startswith(prefix))
    if unprefixed:
        map_path.parent.mkdir(parents=True, exist_ok=True)
        map_path.write_text("".join(f"{s} {prefix}{s}\n" for s in unprefixed))
        for arc in [aster_arc, *tls_arcs]:
            if arc.exists():
                subprocess.check_call([objcopy_bin, f"--redefine-syms={map_path}", str(arc)])
                subprocess.check_call([ranlib_bin, str(arc)])

    stamp_path.write_text(f"prefixed {len(unprefixed)} symbols\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
