#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Browser witness for late font swaps; native tests own exact Aster deadlines."""
import argparse
import http.server
import json
from pathlib import Path
import subprocess
import threading

ROOT = Path(__file__).resolve().parents[1]
MODES = ("auto", "block", "swap", "fallback", "optional")
CSS = "span{display:inline-block;font-size:40px}"
for mode in MODES:
    CSS += (f"@font-face{{font-family:{mode};src:url(/{mode}.ttf);font-display:{mode}}}"
            f"#{mode}{{font-family:{mode},serif}}")
HTML = ("<!doctype html><style>" + CSS + "</style>" +
        "".join(f"<span id={mode}>home</span>" for mode in MODES) + """
<script>
const measure=()=>Object.fromEntries([...document.querySelectorAll('span')]
  .map(n=>[n.id,n.getBoundingClientRect().width]));
const before=measure();
setTimeout(async()=>{
  const pending=measure();await fetch('/release');await document.fonts.ready;
  setTimeout(()=>{
    globalThis.__wptResults={before,pending,after:measure()};
    globalThis.__wptFinished=true;
  },100);
},4200);
</script>""").encode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--webkit", required=True, type=Path)
    parser.add_argument("--chrome", required=True, type=Path)
    args = parser.parse_args()
    font = (ROOT / "tests/assets/icon-fonts/AsterIcons.ttf").read_bytes()
    trace, released = [], threading.Event()

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_): pass

        def do_GET(self):
            trace.append(self.path)
            if self.path == "/":
                data, mime = HTML, "text/html; charset=utf-8"
            elif self.path == "/release":
                released.set()
                data, mime = b"OK", "text/plain"
            elif self.path in [f"/{mode}.ttf" for mode in MODES]:
                if not released.wait(20): return
                data, mime = font, "font/ttf"
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            try: self.wfile.write(data)
            except (BrokenPipeError, ConnectionResetError): pass

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    server.daemon_threads = True
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    url = f"http://127.0.0.1:{server.server_port}/"
    commands = [
        ("blink", ["node", str(ROOT / "tools/chromium_reference.mjs"),
                   str(args.chrome.resolve()), url]),
        ("webkit", [str(args.webkit.resolve()), url, "--window"]),
    ]
    try:
        for name, command in commands:
            trace.clear()
            released.clear()
            result = subprocess.run(command, text=True, capture_output=True, timeout=40)
            record = dict(browser=name, code=result.returncode, trace=list(trace),
                          stdout=result.stdout, stderr=result.stderr)
            print(json.dumps(record), flush=True)
            assert result.returncode == 0, record
            values = json.loads(result.stdout)["results"]
            for mode in MODES:
                assert values["before"][mode] > 40, (name, mode, values)
                assert values["pending"][mode] == values["before"][mode], (name, mode, values)
                expected = values["before"][mode] if mode in ("fallback", "optional") else 40
                assert values["after"][mode] == expected, (name, mode, values)
            for mode in ("block", "swap", "fallback"):
                assert trace.count(f"/{mode}.ttf") == 1, (name, trace)
    finally:
        released.set()
        server.shutdown()
        server.server_close()
        worker.join(timeout=2)
    print("PASS WebKit/Blink late swap and permanent fallback; no claim of identical UA auto timing")


if __name__ == "__main__":
    main()
