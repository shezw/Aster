# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""HTTP completion gates + native virtual clock; no timing races with downloads."""
import http.server
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse

binary, fixtures, backend = sys.argv[1:]
asset_root = Path(fixtures) if Path(fixtures).is_dir() else Path(fixtures).parent / "app"
font = (asset_root / "AsterIcons.ttf").read_bytes()
trace, stopping = [], threading.Event()
with tempfile.TemporaryDirectory(prefix="aster-font-display-") as temporary:
    gates = Path(temporary)

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_): pass
        def handle(self):
            try: super().handle()
            except (BrokenPipeError, ConnectionResetError): pass
        def do_GET(self):
            url = urllib.parse.urlsplit(self.path)
            token = url.query
            if not token or any(c not in "abcdefghijklmnopqrstuvwxyz0123456789_-" for c in token):
                self.send_error(400)
                return
            trace.append(token)
            (gates / ("seen-" + token)).touch()
            deadline = time.monotonic() + 20
            while not (gates / ("release-" + token)).exists():
                if stopping.is_set() or time.monotonic() >= deadline: return
                time.sleep(.001)
            data = b"not a font" if url.path == "/bad.ttf" else font
            self.send_response(200)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Content-Type", "font/ttf")
            self.end_headers()
            self.wfile.write(data)

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    # server_close joins handlers before their gate directory is removed.
    server.daemon_threads = False
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        result = subprocess.run([binary, fixtures, backend,
                                 f"http://127.0.0.1:{server.server_port}", str(gates)],
                                text=True, capture_output=True, timeout=120)
        print(result.stdout, end="")
        print(result.stderr, file=sys.stderr, end="")
        print(json.dumps(dict(requests=trace)), flush=True)
        assert result.returncode == 0, result.returncode
        assert not any(token in trace for token in ("optional", "optional-local", "unused")), trace
        for token in ("block", "auto", "swap", "fallback", "expired", "chain1", "chain2", "early", "removed", "pair-a", "pair-b"):
            assert trace.count(token) == 1, (token, trace)
    finally:
        stopping.set()
        server.shutdown()
        server.server_close()
        thread.join(timeout=2)
