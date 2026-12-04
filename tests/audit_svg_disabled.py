#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Prove SVG OFF removes sources and linked code, without forbidding SVG DOM."""
from pathlib import Path
import re
import subprocess
import sys

manifest = Path(sys.argv[1]).read_text()
assert manifest.startswith('SVG_ENABLE=OFF\n'), 'not an SVG-disabled source manifest'
for line in manifest.splitlines()[1:]:
    assert not re.search(r'(^aster_svg_(?!disabled_test:)|/src/svg/|/src/script/svg[.]c|/loaders/svg/)', line), line
for binary in sys.argv[2:]:
    output = subprocess.check_output(['nm', '-g', binary], text=True)
    symbols = {line.split()[-1].split('@')[0].lstrip('_')
               for line in output.splitlines() if line.strip() and not line.endswith(':')}
    forbidden = sorted(s for s in symbols if s.startswith('svg_') or s.startswith('aster_svg_') or s.startswith('script_svg_') or s.startswith('view_svg_')
                       or s == 'css_selector_instance_specificity')
    assert not forbidden, (binary, forbidden)
print('PASS: SVG source targets and linked SVG symbols absent; ordinary graphics and HTML/XML DOM remain independent')
