# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise native SDL text controls in a development-only Xvfb window.

Development harness only: Aster core and target Linux do not require X11.
This is virtual-display GUI validation, not a physical Linux display/IME test.
"""
from pathlib import Path
import argparse
import json
import os
import struct
import subprocess
import time

parser = argparse.ArgumentParser()
parser.add_argument("build", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("app",type=Path)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
reader, writer = os.pipe()
server = subprocess.Popen(["Xvfb", "-displayfd", str(writer), "-screen", "0", "1024x768x24", "-nolisten", "tcp"],
                          pass_fds=(writer,), stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
os.close(writer)
try:
    with os.fdopen(reader) as stream:
        display = stream.readline().strip()
    if not display:
        raise RuntimeError("Xvfb did not start: " + server.stderr.read().decode())
    env = dict(os.environ, DISPLAY=":" + display, SDL_VIDEODRIVER="x11",SDL_FRAMEBUFFER_ACCELERATION="0",SDL_SHUTDOWN_DBUS_ON_QUIT="1")
    results = []

    def run(*command):
        return subprocess.check_output(command, env=env, text=True).strip()

    for backend in ("cairo", "thorvg"):
        record = args.output / (backend + ".ainp")
        command = [str(args.build / "runtime/aster_view_demo"), "--app",
                   str(args.app), "--backend", backend,
                   "--record", str(record), "--escape-quit"]
        process = subprocess.Popen(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            window = ""
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline and process.poll() is None:
                found = subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "Aster"], env=env,
                                       capture_output=True, text=True)
                if found.returncode == 0:
                    window = found.stdout.splitlines()[-1]
                    break
                time.sleep(.05)
            if not window:
                raise RuntimeError("No visible Aster X11 window: "+repr(process.communicate(timeout=2)))
            run("xdotool", "windowfocus", "--sync", window)
            time.sleep(.1)  # Let SDL process the X11 focus notification.
            run("xdotool", "mousemove", "--window", window, "80", "150")
            run("xdotool", "click", "1")
            run("xdotool", "key", "End")
            run("xdotool", "type", "--delay", "30", " local")
            run("xdotool", "key", "Tab")
            run("xdotool", "key", "ctrl+End")
            run("xdotool", "key", "Return")
            run("xdotool", "type", "--delay", "30", "Saved locally.")
            run("xdotool", "key", "BackSpace")
            time.sleep(.2)
            run("xwd", "-id", window, "-out", str(args.output / (backend + ".xwd")))
            run("xdotool", "key", "Escape")
            stdout, stderr = process.communicate(timeout=10)
            (args.output / (backend + ".log")).write_text(stdout + stderr)
            if process.returncode != 0 or "video=x11" not in stdout or "status=ok" not in stdout:
                raise RuntimeError(stdout + stderr)
            states=[json.loads(line.split('=',1)[1]) for line in stderr.splitlines() if line.startswith('ASTER_CONTROL_STATE=')]
            if not states or states[-1]!={'name':'Aster local','notes':'Local first.\n你好 · مرحبا · á\nSaved locally'}:raise RuntimeError('Wrong interaction state: '+repr(states))
            data = record.read_bytes()
            events = []
            offset = 0
            while offset < len(data):
                if data[offset:offset+4] != b"AIN1":
                    raise RuntimeError("Invalid recorded input")
                size, event = struct.unpack_from("<II", data, offset + 4)
                if size < 156 or offset + size > len(data):
                    raise RuntimeError("Truncated recorded input")
                events.append(event)
                offset += size
            # Mouse, keyboard and actual SDL_TEXTINPUT translation.
            if not {0, 1, 2, 5, 6, 7}.issubset(events):
                raise RuntimeError("Missing X11 input event types: " + repr(events))
            results.append({"backend": backend, "result": stdout.strip(), "event_count": len(events),
                            "event_types": sorted(set(events)), "display": "X11 window on Xvfb"})
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=5)
    (args.output / "results.json").write_text(json.dumps(results, indent=2) + "\n")
    print(json.dumps(results, indent=2))
finally:
    server.terminate()
    server.wait(timeout=5)
