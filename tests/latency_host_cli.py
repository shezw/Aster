#!/usr/bin/env python3
# Aster | View host turn-budget & latency CLI regression | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify aster_view_demo meditation turn-budget integration, --latency-report,
input responsiveness, zero task dropping, and clean teardown across backends."""
import json
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def encode_ain1(ev_type, ts_ns, x=0.0, y=0.0, dy=0.0, buttons=0, button=-1, pressure=0.0):
    buf = bytearray(156)
    buf[0:4] = b"AIN1"
    struct.pack_into("<IIIQQIIifffff", buf, 4, 156, ev_type, 0, ts_ns, 1, 0, buttons, button, x, y, 0.0, dy, pressure)
    return bytes(buf)


def main():
    if len(sys.argv) < 3:
        sys.exit("usage: latency_host_cli.py <aster_view_demo> <backend>")
    binary = sys.argv[1]
    backend = sys.argv[2]

    with tempfile.TemporaryDirectory(prefix="aster-latency-cli-") as td:
        app = Path(td) / "app"
        app.mkdir()
        (app / "index.html").write_text("""<!doctype html><html><head><meta charset="utf-8"><style>
body{margin:0}#btn{position:fixed;top:0;left:0;width:160px;height:48px;z-index:10}.r{height:40px}
</style></head><body>
<button id="btn">Go</button>
""" + "".join(f'<div class="r">Row {i}</div>' for i in range(60)) + """
<script>
let clicks = 0, wheels = 0, mcDone = 0, idleDone = 0;
document.getElementById('btn').addEventListener('click', () => { clicks++; });
window.addEventListener('wheel', () => { wheels++; });
const mc = new MessageChannel();
mc.port1.onmessage = () => {
  mcDone++;
  if (mcDone < 25) mc.port2.postMessage(mcDone);
};
requestIdleCallback(function step(d) {
  while (idleDone < 10 && d.timeRemaining() >= 0) { idleDone++; break; }
  if (idleDone < 10) requestIdleCallback(step, { timeout: 200 });
}, { timeout: 200 });
setTimeout(() => mc.port2.postMessage(0), 10);
setTimeout(() => {
  console.log('LAT_CLI:' + JSON.stringify({ clicks, wheels, mcDone, idleDone, sy: Math.round(window.scrollY) }));
}, 240);
</script></body></html>""")

        ainp = Path(td) / "in.ainp"
        recs = [
            encode_ain1(1, 10_000_000, x=80.0, y=24.0),
            encode_ain1(4, 25_000_000, x=200.0, y=200.0, dy=120.0),
            encode_ain1(0, 45_000_000, x=80.0, y=24.0, buttons=1, button=0, pressure=0.5),
            encode_ain1(2, 48_000_000, x=80.0, y=24.0, buttons=0, button=0, pressure=0.0),
            encode_ain1(4, 70_000_000, x=200.0, y=200.0, dy=120.0),
        ]
        ainp.write_bytes(b"".join(recs))

        cmd = [
            binary, "--meditation", "--backend", backend, "--viewport", "640x480",
            "--app", str(app), "--timed-replay", str(ainp),
            "--turn-budget-ms", "4", "--latency-report", "--run-ms", "300",
        ]
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
        if proc.returncode != 0:
            sys.exit(f"aster_view_demo failed ({proc.returncode}):\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}")

        combined = proc.stdout + "\n" + proc.stderr
        assert "video=meditation" in proc.stdout, f"missing video=meditation: {proc.stdout}"
        assert "exceptions=0" in proc.stdout, f"unexpected exceptions: {proc.stdout}"
        assert "closed_blocks=1" in proc.stdout, f"memory leak detected: {proc.stdout}"
        assert "latency turn_budget=1" in proc.stdout, f"missing latency report: {proc.stdout}"

        m = re.search(r"LAT_CLI:(\{.*\})", combined)
        assert m, f"missing LAT_CLI output:\n{combined}"
        data = json.loads(m.group(1))
        assert data["mcDone"] == 25, f"MessageChannel tasks dropped: {data}"
        assert data["idleDone"] == 10, f"Idle callbacks dropped: {data}"
        assert data["clicks"] >= 1, f"Click missed: {data}"
        assert data["wheels"] >= 2 and data["sy"] > 0, f"Wheel scroll missed: {data}"

        # Also verify explicit --no-turn-budget opt-out flag works cleanly.
        cmd_off = [
            binary, "--meditation", "--backend", backend, "--viewport", "640x480",
            "--app", str(app), "--timed-replay", str(ainp),
            "--no-turn-budget", "--latency-report", "--run-ms", "300",
        ]
        proc_off = subprocess.run(cmd_off, capture_output=True, text=True, timeout=30)
        assert proc_off.returncode == 0 and "latency turn_budget=0" in proc_off.stdout, proc_off.stdout

    print(f"[PASS] latency_host_cli ({backend}): {data}")


if __name__ == "__main__":
    main()
