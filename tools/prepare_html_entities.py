# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Generate read-only HTML named-reference data from the locked WHATWG JSON."""
import hashlib
import json
from pathlib import Path
import sys
import urllib.request

digest = "d741d877ac77c4194c4ad526b5b4a19aef8dfe411ab840a466891cdbb9f362e6"
source, target = map(Path, sys.argv[1:])
if not source.exists():
    source.parent.mkdir(parents=True, exist_ok=True)
    urllib.request.urlretrieve("https://html.spec.whatwg.org/entities.json", source)
data = source.read_bytes()
if hashlib.sha256(data).hexdigest() != digest:
    raise RuntimeError("WHATWG entities checksum mismatch; update lock deliberately")
lines = ["/* Aster | A S T E R | generated WHATWG named-character-reference data",
         " * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com",
         " * Source: https://html.spec.whatwg.org/entities.json SHA256 " + digest + " */",
         "static const HtmlEntity entities[] = {"]
for name, spec in sorted(json.loads(data).items()):
    points = spec["codepoints"] + [0]
    lines.append('    {"%s",0x%x,0x%x},' % (name[1:], points[0], points[1]))
lines.append("};\n")
target.parent.mkdir(parents=True, exist_ok=True)
target.write_text("\n".join(lines))
