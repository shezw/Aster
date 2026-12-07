#!/usr/bin/env python3
# Aster | A S T E R | Audit EMB_ENABLE=OFF compile-time stripping | 2026-12-06
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify EMB_ENABLE=OFF leaves zero emb/ring runtime symbols and no global aster.emb."""
import subprocess
import sys
import tempfile
from pathlib import Path


def defined_symbols(archive: Path) -> set[str]:
    out = subprocess.check_output(["nm", "-g", "--defined-only", str(archive)], text=True)
    syms = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3:
            syms.add(parts[-1].lstrip("_"))
    return syms


def main() -> int:
    doc_bin = Path(sys.argv[1])
    core_lib = Path(sys.argv[2])
    script_lib = Path(sys.argv[3])

    allowed = {"aster_emb_compiled", "aster_emb_domain_compiled"}
    for lib in (core_lib, script_lib):
        leaked = {
            s for s in defined_symbols(lib)
            if (s.startswith("aster_emb_") or s.startswith("aster_ring_") or s.startswith("script_emb_"))
            and s not in allowed
        }
        if leaked:
            raise SystemExit(f"EMB_ENABLE=OFF leaked symbols in {lib.name}: {sorted(leaked)}")

    with tempfile.TemporaryDirectory() as td:
        app = Path(td)
        (app / "index.html").write_text(
            "<!doctype html><script>"
            "if (globalThis.aster && globalThis.aster.emb) throw new Error('aster.emb should be absent');"
            "console.log('EMB_OFF_OK');"
            "</script>",
            encoding="utf-8",
        )
        res = subprocess.run(
            [str(doc_bin), "--app", str(app)],
            capture_output=True, text=True, check=True,
        )
        if "EMB_OFF_OK" not in res.stdout + res.stderr:
            raise SystemExit(f"unexpected output:\n{res.stdout}\n{res.stderr}")
    print("PASS: EMB_ENABLE=OFF strips emb/ring symbols and hides globalThis.aster.emb")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
