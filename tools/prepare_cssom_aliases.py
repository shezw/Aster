# Aster | A S T E R | CSSOM property aliases | 2026-11-21
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Generate the camel-case aliases, retaining the registry's target feature guards."""
from pathlib import Path
import re
import sys

longhands, shorthands, output = map(Path, sys.argv[1:])
lines = ["/* Aster | generated from the CSS property registries */"]
for registry in (longhands, shorthands):
    for line in registry.read_text().splitlines():
        if line.startswith("#"):
            lines.append(line)
        elif line.startswith(("P(", "S(")):
            entry = re.match(r'[PS]\(\s*(\w+)\s*,\s*"([-a-z0-9]+)"', line)
            if not entry:
                raise ValueError(f"Invalid property entry in {registry}: {line}")
            symbol, name = entry.groups()
            alias = re.sub(r"-([a-z])", lambda match: match[1].upper(), name)
            if alias != name:
                lines.append(f'    [CSS_{symbol}] = "{alias}",')
output.write_text("\n".join(lines) + "\n")
