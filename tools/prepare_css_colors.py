# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Extract the 148 normative named-color constants from the pinned W3C table."""
import hashlib
from pathlib import Path
import re
import sys

source, output = map(Path, sys.argv[1:])
data = source.read_bytes()
assert hashlib.sha256(data).hexdigest() == '310632858f2b50ceea86f020e2a0f23cd744dd48142d6d9e447b57b5075b0987'
colors = re.findall(r'id="valdef-color-([a-z]+)"[^>]*>[^<]+</dfn>\s*<td>(#[0-9a-fA-F]{6})', data.decode())
assert len(colors) == 148 and len(dict(colors)) == 148
output.write_text('''/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 * Generated normative data: CSS Color 4, 2026-11-12, named-colors table.
 * https://www.w3.org/TR/2026/CRD-css-color-4-20261112/#named-colors
 * Source SHA-256: 310632858f2b50ceea86f020e2a0f23cd744dd48142d6d9e447b57b5075b0987 */
''' + '\n'.join('{"%s",0x%s},' % (name, value[1:]) for name, value in sorted(colors)) + '\n')
