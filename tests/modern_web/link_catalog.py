# Aster | Exercise catalog Fetch admission, cancellation and rendered selection | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from math import isqrt
from pathlib import Path
import re
import subprocess
import tempfile
import threading
import time

from govuk_task import packet


class Catalog(BaseHTTPRequestHandler):
    def reply(self, body, kind):
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == '/':
            self.reply(Path(__file__).with_suffix('.html').read_bytes(), 'text/html')
            return
        if self.path == '/favicon.ico':
            self.send_error(404)
            return
        with self.server.lock:
            self.server.hits[self.path] += 1
            self.server.active += 1
            self.server.peak = max(self.server.peak, self.server.active)
        try:
            if self.path.startswith('/hold/'):
                time.sleep(8 if self.server.slow_admission else .18)
                self.reply(b'ready', 'text/plain')
            elif self.path.startswith('/catalog/item/'):
                if self.server.slow_admission and self.path=='/catalog/item/11':
                    time.sleep(8.5)
                name = 'Item ' + self.path.rsplit('/', 1)[1]
                self.reply(json.dumps(dict(name=name)).encode(), 'application/json')
            else:
                self.send_error(404)
        finally:
            with self.server.lock:
                self.server.active -= 1

    def do_POST(self):
        if self.path != '/echo':
            self.send_error(404)
            return
        with self.server.lock:
            self.server.hits[self.path] += 1
        body = self.rfile.read(int(self.headers['Content-Length']))
        self.reply((self.headers['X-Catalog'] + ':' + body.hex()).encode(), 'text/plain')

    def log_message(self, *_):
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary')
    parser.add_argument('fonts')
    parser.add_argument('output', type=Path)
    parser.add_argument('--backend', default='cairo')
    parser.add_argument('--window', action='store_true')
    parser.add_argument('--slow-admission', action='store_true', help='Hold four slots for 8 s, then delay the selected item for 8.5 s')
    parser.add_argument('--reference', choices=['blink', 'webkit'])
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with ThreadingHTTPServer(('127.0.0.1', 0), Catalog) as server, tempfile.TemporaryDirectory() as tmp:
        server.slow_admission=args.slow_admission
        server.lock, server.hits = threading.Lock(), Counter()
        server.active = server.peak = 0
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        url = f'http://127.0.0.1:{server.server_port}/'
        try:
            if args.reference:
                options = (['node', str(Path(__file__).resolve().parents[2] / 'tools/chromium_reference.mjs'), args.binary, url]
                           if args.reference == 'blink' else [args.binary, url, '--window'])
                proc = subprocess.run(options, check=True, capture_output=True, text=True, timeout=35)
                print(proc.stdout)
                (args.output/'reference.json').write_text(proc.stdout)
                report = json.loads(proc.stdout)
                checks = report if isinstance(report,list) else report['results']
                return int(not checks or not all(c['passed'] for c in checks))
            frame = Path(tmp) / 'frame.argb'
            actions = Path(tmp) / 'select.ainp'
            click_ms=20000 if args.slow_admission else 1000
            actions.write_bytes(packet(1, 24, 20, 0) + packet(0, 24, 20, click_ms) + packet(2, 24, 20, click_ms+70))
            proc = subprocess.run([args.binary, '--entry', url, '--app', args.fonts, '--backend', args.backend,
                '--viewport', '240x80', '--run-ms', str(click_ms+600), '--timed-replay', actions, '--dump', frame,
                '--trace-navigation', *([] if args.window else ['--headless'])],
                capture_output=True, text=True, timeout=click_ms/1000+24)
            log = proc.stderr + proc.stdout
            (args.output/'host.log').write_text(log)
            checks = re.search(r'^CATALOG (\[.*\])$', log, re.M)
            checks = json.loads(checks[1]) if checks else []
            raw = frame.read_bytes() if frame.exists() else b''
        finally:
            server.shutdown()
            worker.join()
        expected = ['/echo', *[f'/hold/{i}' for i in range(4)], *[f'/catalog/item/{i}' for i in range(12)]]
        scale = isqrt(len(raw) // (240*80*4))
        offset = (64*scale*240*scale + 120*scale)*4
        pixel = raw[offset:offset+4].hex()
        good = (proc.returncode == 0 and checks and all(c['passed'] for c in checks)
                and server.hits == Counter(expected) and 1 < server.peak <= 4 and 'title=Item 11\n' in log
                and 'exceptions=0' in log and pixel == '596e27ff')
        result = dict(passed=bool(good), checks=checks, hits=server.hits, peak_get=server.peak,
                      pixel_bgra=pixel, scale=scale, backend=args.backend)
        if args.window and scale:
            from PIL import Image
            Image.frombytes('RGBA', (240*scale,80*scale), raw, 'raw','BGRA').convert('RGB').save(args.output/'selection.png')
        (args.output/'results.json').write_text(json.dumps(result, indent=2)+'\n')
        print(json.dumps(result))
        if not good:
            print(log)
        return int(not good)


if __name__ == '__main__':
    raise SystemExit(main())
