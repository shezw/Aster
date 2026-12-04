# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the same JS device app from a directory and package; require clean exit."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

host, app, pack = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix="aster-device-") as temporary:
    package = Path(temporary) / "devices.astp"
    subprocess.run([sys.executable, pack, app, str(package)], check=True)
    logs = []
    for source in (app, str(package)):
        run = subprocess.run([host, "--app", source, "--stack-limit", "1048576", "--run-ms", "1000"],
                             text=True, capture_output=True, timeout=30)
        print(run.stdout, end="")
        if run.returncode:
            raise SystemExit(run.stderr or f"host exit {run.returncode}")
        records = [json.loads(line) for line in run.stdout.splitlines()]
        results = [r for r in records if r.get("kind") == "result"]
        messages = [r["message"] for r in records if r.get("kind") == "console"]
        assert len(results) == 1 and results[0]["status"] == "ok" and not results[0]["exceptions"]
        assert "DEVICE_DEMO_PASS" in messages
        assert results[0]["closed_live"] == results[0]["instance_live"], results[0]
        logs.append(messages)
    assert logs[0] == logs[1], "directory and package device outputs differ"
print("PASS: directory/package device demo, identical operation records and clean shutdown")
