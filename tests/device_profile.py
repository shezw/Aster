# Aster | A S T E R | 2026-11-21
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify the built archive, registered methods and binary transactions for this product."""
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from device_catalog import EVENTS, KINDS, METHODS

host, archive, header, mock = sys.argv[1:]
enabled = set(re.findall(r"^#define DEVICE_(\w+)_ENABLE 1$", Path(header).read_text(), re.M))
symbols = subprocess.check_output(["nm", "-g", archive], text=True)
functions = set(re.findall(r"\bT _?(aster_\w+)\b", symbols))
for method in METHODS:
    for suffix in ("", "_sync"):
        name = "aster_" + method.cname + suffix
        assert (name in functions) == (method.cname.upper() in enabled), name
expected = {k: [m.js for m in METHODS if m.kind == k and m.cname.upper() in enabled]
            for k in KINDS if k.upper() in enabled and mock == "yes"}
active_events = {k: [name for name in events if f"{k}_EVENT_{name}".upper() in enabled]
                 for k, events in EVENTS.items()}
all_names = {k: [m.js for m in METHODS if m.kind == k] for k in KINDS}

def run(app, marker):
    result = subprocess.run([host, "--app", str(app), "--stack-limit", "1048576", "--run-ms", "350"],
                            capture_output=True, text=True, timeout=15)
    rows = [json.loads(line) for line in result.stdout.splitlines()]
    assert result.returncode == 0 and rows and not rows[-1]["exceptions"], result.stdout + result.stderr
    assert any(marker in row.get("message", "") for row in rows), result.stdout
    assert rows[-1]["instance_live"] == rows[-1]["closed_live"], rows[-1]

with tempfile.TemporaryDirectory(prefix="aster-product-profile-") as temp:
    app = Path(temp)
    code = (root / "tests/device_transactions.js").read_text()
    (app / "index.html").write_text('<!doctype html><script>const expected=' + json.dumps(expected)
        + '; const eventNames=' + json.dumps({k: list(e) for k,e in EVENTS.items()})
        + '; const activeEvents=' + json.dumps(active_events) + '; const allNames=' + json.dumps(all_names) + ';\n' + code + '</script>')
    run(app, "PROFILE_PASS")
run(root / "examples/device-peripherals", "PERIPHERALS_READY")
print(f"PASS: {len(expected)} simulated device kinds, exports and transactions match product configuration")
