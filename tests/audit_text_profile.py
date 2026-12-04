#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-23
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check the text archive and a linked consumer for the configured shaper."""
import subprocess
import sys

nm, profile, *artifacts = sys.argv[1:]
for path in artifacts:
    listing = subprocess.check_output([nm, "-g", path], text=True)
    symbols = {line.split()[-1].lstrip("_") for line in listing.splitlines() if line.strip()}
    if profile == "nominal":
        forbidden = sorted(s for s in symbols if s.startswith("hb_"))
        if forbidden or "text_nominal_glyph" not in symbols:
            sys.exit(f"{path}: unexpected nominal build, HarfBuzz symbols {forbidden}")
    elif "hb_shape" not in symbols or "text_nominal_glyph" in symbols:
        sys.exit(f"{path}: expected HarfBuzz shaping")

    forbidden_bidi = sorted(s for s in symbols if s.startswith(("fribidi_", "icudt")))
    if forbidden_bidi or not any(s.startswith("ubidi_setPara_") for s in symbols):
        sys.exit(f"{path}: expected minimal ICU BiDi, forbidden symbols {forbidden_bidi}")
