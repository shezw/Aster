# Aster | CSS line-edge Web Platform Tests | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the pinned testharness page and its two sibling reftests against Aster."""
import argparse
import functools
import json
import re
import subprocess
import tempfile
import threading
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


BASE = 'css/CSS2/linebox/vertical-align-'
PAGES = ('top-bottom-001', 'nested-top-001', 'top-bottom-padding')


class WptHandler(SimpleHTTPRequestHandler):
    report_setup = b''

    def do_GET(self):
        if self.path != '/resources/testharnessreport.js':
            return super().do_GET()
        reporter = (Path(self.directory) / self.path[1:]).read_bytes()
        reporter += self.report_setup + b"""
add_completion_callback((tests, status) => console.log('ALIGN_WPT ' +
    JSON.stringify({status: status.status, tests: tests.map(t => [t.name, t.status, t.message])})));
"""
        self.send_response(200)
        self.send_header('Content-Type', 'application/javascript')
        self.send_header('Content-Length', str(len(reporter)))
        self.end_headers()
        self.wfile.write(reporter)

    def log_message(self, *_):
        pass


def run(args, origin, tmp, name):
    frame = tmp / (name + '.argb')
    cmd = [args.binary, '--app', args.fonts, '--entry', origin + BASE + name + '.html',
           '--viewport', '320x520', '--headless', '--backend', args.backend, '--budget-mib',
           'unlimited', '--trace-navigation', '--run-ms', '1200', '--dump', frame]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=25, check=True)
    pixels = frame.read_bytes()
    if len(pixels) != 320 * 520 * 4:
        raise ValueError('Incomplete frame: ' + name)
    return pixels, proc.stdout + proc.stderr


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary', type=Path)
    p.add_argument('fonts', type=Path)
    p.add_argument('wpt_root', type=Path)
    p.add_argument('backend', choices=('roman','cairo','thorvg'))
    args = p.parse_args()
    result = {}
    handler = functools.partial(WptHandler, directory=str(args.wpt_root))
    with ThreadingHTTPServer(('127.0.0.1', 0), handler) as http, tempfile.TemporaryDirectory() as tmp:
        thread = threading.Thread(target=http.serve_forever, daemon=True)
        thread.start()
        try:
            origin = f'http://127.0.0.1:{http.server_port}/'
            for name in PAGES:
                pixels, log = run(args, origin, Path(tmp), name)
                if name == 'top-bottom-001':
                    match = re.search(r'^ALIGN_WPT (.+)$', log, re.M)
                    if not match:
                        raise ValueError('WPT did not complete: ' + log[-1000:])
                    result[name] = json.loads(match[1])
                    continue
                reference, _ = run(args, origin, Path(tmp), name + '-ref')
                result[name] = {
                    'differentPixels': sum(pixels[i:i+4] != reference[i:i+4] for i in range(0, len(pixels), 4)),
                    'inkPixels': sum(pixels[i:i+3] != b'\xff\xff\xff' for i in range(0, len(pixels), 4)),
                }
        finally:
            http.shutdown()
            thread.join()
    print(json.dumps(result, ensure_ascii=False, indent=2))
    suite = result[PAGES[0]]
    return int(suite['status'] != 0 or len(suite['tests']) != 20 or any(t[1] for t in suite['tests'])
               or any(result[n]['differentPixels'] or not result[n]['inkPixels'] for n in PAGES[1:]))


if __name__ == '__main__':
    raise SystemExit(main())
