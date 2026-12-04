# Aster | A S T E R
# Playground/Cairo/tools/refresh_report.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Rebuild tables from preserved raw data after optional window/image/reference checks."""
import json
import pathlib
import sys
from report import write_report

output = pathlib.Path(sys.argv[1]).resolve()
metadata = json.loads((output / "metadata.json").read_text())
raw, specs = {}, {}
for path in sorted((output / "raw").glob("*.json")):
    data = json.loads(path.read_text())
    key = "{}-{}x{}".format(data["scene"], data["width"], data["height"])
    raw.setdefault(key, {"native": [], "profiled": []})[data["variant"]].append(data)
    specs[data["scene"]] = data["description"]
# Preserve the original case ordering, instead of alphabetically mixing sizes.
previous = json.loads((output / "summary.json").read_text())
ordered = {"{}-{}x{}".format(r["scene"], r["width"], r["height"]): None for r in previous["rows"]}
ordered.update({k: raw[k] for k in ordered})
write_report(output, metadata, ordered, specs)
