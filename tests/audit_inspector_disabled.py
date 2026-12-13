#!/usr/bin/env python3
# Aster | A S T E R | Remote Inspector OFF build audit | 2026-12-12
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify ASTER_INSPECTOR_ENABLE=OFF removes all inspector sources, symbols, and CLI flags."""
from pathlib import Path
import re
import subprocess
import sys


def main():
    manifest = Path(sys.argv[1]).read_text()
    demo_binary = sys.argv[2]
    fixture_app = sys.argv[3]
    binaries = sys.argv[4:]

    assert manifest.startswith("ASTER_INSPECTOR_ENABLE=OFF\n"), "not an inspector-disabled manifest"
    for line in manifest.splitlines()[1:]:
        assert not re.search(
            r"(^aster_inspector|/src/inspector/|inspector_posix[.]c|inspector_ui_data[.]c)", line
        ), f"inspector source leaked when OFF: {line}"

    for binary in binaries:
        output = subprocess.check_output(["nm", "-g", binary], text=True)
        symbols = {
            line.split()[-1].split("@")[0].lstrip("_")
            for line in output.splitlines()
            if line.strip() and not line.endswith(":")
        }
        forbidden = sorted(
            s for s in symbols
            if s.startswith("aster_inspector_") or s.startswith("aster_prof_")
        )
        assert not forbidden, (binary, forbidden)

    if demo_binary != "-":
        proc = subprocess.run(
            [demo_binary, "--app", fixture_app, "--headless", "--frames", "1",
             "--inspector", "tcp://127.0.0.1:0"],
            capture_output=True, text=True, timeout=10,
        )
        assert proc.returncode == 2, f"expected CLI error 2 when OFF, got {proc.returncode}: {proc.stderr}"

    print("PASS: ASTER_INSPECTOR_ENABLE=OFF excludes all inspector sources, symbols, and CLI flags")


if __name__ == "__main__":
    main()
