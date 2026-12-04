# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Deterministic HTTP font resource tests; no public network service is used."""
import http.server
import json
from pathlib import Path
import subprocess
import sys
import threading
import time
import urllib.parse
binary, fixtures, backend = sys.argv[1:]
fixtures = Path(fixtures)
trace = []
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args): pass
    def handle(self):
        try: super().handle()
        except (BrokenPipeError, ConnectionResetError): pass
    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        trace.append(path)
        if path == '/redirect.ttf':
            self.send_response(302); self.send_header('Location', '/good.ttf'); self.send_header('Content-Length', '0'); self.end_headers(); return
        status = 200; kind = 'font/ttf'
        if path in ('/good.ttf', '/good.otf', '/slow.ttf', '/demand-first.ttf', '/demand-fallback.ttf', '/never-needed.ttf', '/never-hidden.ttf'):
            if path == '/slow.ttf': time.sleep(.08)
            data = (fixtures / ('AsterIcons.otf' if path.endswith('.otf') else 'AsterIcons.ttf')).read_bytes()
        elif path == '/corrupt.ttf': data = b'not a font'
        elif path == '/truncated.ttf': data = (fixtures / 'AsterIcons.ttf').read_bytes()[:80]
        elif path == '/oversize.ttf': data = b'x' * 8192
        elif path == '/transport-limit.ttf': data = b'x' * (300 * 1024)
        elif path == '/policy.css':
            data = b'@font-face{font-family:Remote;src:url(file:///AsterIcons.ttf)}'; kind = 'text/css'
        else: data = b'missing'; status = 404
        self.send_response(status); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(data))); self.end_headers(); self.wfile.write(data)
server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler); server.daemon_threads = True
thread = threading.Thread(target=server.serve_forever, daemon=True); thread.start()
try:
    base = 'http://127.0.0.1:' + str(server.server_port) + '/'
    run = subprocess.run([binary, str(fixtures), base, backend], text=True, capture_output=True, timeout=120)
    print(run.stdout, end=''); print(run.stderr, file=sys.stderr, end='')
    counts = {path: trace.count(path) for path in sorted(set(trace))}; print(json.dumps(dict(requests=counts)), flush=True)
    assert run.returncode == 0, run.returncode
    assert counts.get('/oversize.ttf') == 2, counts
    assert counts.get('/policy.css') == 2, counts
    assert counts.get('/transport-limit.ttf') == 1, counts
    assert counts.get('/demand-first.ttf') == 1 and counts.get('/demand-fallback.ttf') == 1, counts
    assert '/never-needed.ttf' not in counts and '/never-hidden.ttf' not in counts, counts
finally:
    server.shutdown(); server.server_close(); thread.join(timeout=2)
