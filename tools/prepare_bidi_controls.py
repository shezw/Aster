# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Generate the nominal renderer's Cf ranges from the selected ICU UCD."""
from pathlib import Path
import sys

source, output = map(Path, sys.argv[1:])
ranges = []
for row in source.read_text().splitlines():
    code, _, category, *_ = row.split(';')
    if category == 'Cf':
        cp = int(code, 16)
        if ranges and ranges[-1][1] + 1 == cp:
            ranges[-1][1] = cp
        else:
            ranges.append([cp, cp])
output.parent.mkdir(parents=True, exist_ok=True)
output.write_text(''.join(f'    {{0x{a:X},0x{b:X}}},\n' for a, b in ranges))
