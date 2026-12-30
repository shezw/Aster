#!/usr/bin/env python3
# Aster | A S T E R | 2026-12-30
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check the text archive and a linked consumer for pure-C11 XFont shaping vs nominal MCU mode."""
import subprocess
import sys

nm, profile, *artifacts = sys.argv[1:]
for path in artifacts:
    listing = subprocess.check_output([nm, "-g", path], text=True)
    symbols = {line.split()[-1].lstrip("_") for line in listing.splitlines() if line.strip()}
    legacy = sorted(s for s in symbols if s.startswith(("FT_", "hb_")))
    if legacy:
        sys.exit(f"{path}: forbidden legacy FreeType/HarfBuzz symbols {legacy[:8]}")
    if profile == "nominal":
        shaper = sorted(s for s in symbols if s.startswith(("xf_sfnt_shape", "xf_sfnt_ligature_carets")))
        if shaper or "text_nominal_glyph" not in symbols:
            sys.exit(f"{path}: unexpected nominal build, OpenType shaper symbols {shaper}")
    elif "xf_sfnt_shape32" not in symbols or "text_nominal_glyph" in symbols:
        sys.exit(f"{path}: expected XFont OpenType shaping (xf_sfnt_shape32)")

    forbidden_bidi = sorted(s for s in symbols if s.startswith(("fribidi_", "icudt")))
    if forbidden_bidi or not any(s.startswith("ubidi_setPara_") for s in symbols):
        sys.exit(f"{path}: expected minimal ICU BiDi, forbidden symbols {forbidden_bidi}")
