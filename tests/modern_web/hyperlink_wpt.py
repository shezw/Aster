# Aster | Upstream HTML hyperlink parsing, origin and setter tests | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the unchanged WPT test bodies and all declared variants on a local origin."""
import argparse
import functools
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import subprocess
import threading

VARIANTS = ('?include=file', '?include=javascript', '?include=mailto', '?exclude=(file|javascript|mailto)')
CASES = {
    'a-element': (138, 14, 15, 748),
    'a-element-origin': (423,),
    'url-setters-a-area.window': (47, 13, 13, 499)
}
REPORTER = b"""
setup({output:false});
add_completion_callback((tests,s)=>console.log('HYPERLINK_WPT '+JSON.stringify({
    harness:s.status,message:s.message,total:tests.length,
    failures:tests.filter(t=>t.status).map(t=>[t.name,t.status,t.message])})));
"""


class Handler(SimpleHTTPRequestHandler):
    def do_GET(self):
        route = self.path.partition('?')[0]
        if route == '/url/url-setters-a-area.window.html':
            # Standard .window.js wrapper, including its declared META dependency.
            files = ['/resources/testharness.js', '/resources/testharnessreport.js',
                     '/common/subset-tests-by-key.js', '/url/url-setters-a-area.window.js']
            body = ('<!doctype html><meta charset=utf-8>' +
                    ''.join(f'<script src="{f}"></script>' for f in files)).encode()
            mime = 'text/html'
        elif route == '/resources/testharnessreport.js':
            body = (Path(self.directory)/route[1:]).read_bytes() + REPORTER
            mime = 'application/javascript'
        else:
            return super().do_GET()
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'app', 'corpus'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), default='cairo')
    args = parser.parse_args()
    handler = functools.partial(Handler, directory=str(args.corpus))
    results = {}
    passed = True
    with ThreadingHTTPServer(('127.0.0.1', 0), handler) as server:
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            for page, counts in CASES.items():
                variants = VARIANTS if len(counts)>1 else ('',)
                assert len(variants) == len(counts)
                for suffix, count in zip(variants, counts):
                    path = '/url/'+page+'.html'+suffix
                    proc = subprocess.run([args.binary,'--app',args.app,'--entry',
                        f'http://127.0.0.1:{server.server_port}'+path,'--budget-mib','unlimited',
                        '--headless','--viewport','320x240','--backend',args.backend,'--run-ms','1600'],
                        capture_output=True, text=True, errors='replace', timeout=45)
                    log = proc.stdout + proc.stderr
                    match = re.search(r'^HYPERLINK_WPT (.+)$', log, re.M)
                    row = json.loads(match[1]) if match else {'incomplete':log[-1600:]}
                    results[path] = row
                    passed &= (proc.returncode == 0 and row.get('total') == count and
                               row.get('harness') == 0 and not row.get('failures') and
                               'status=ok exceptions=0' in log)
        finally:
            server.shutdown()
            worker.join()
    print(json.dumps(results, ensure_ascii=True, indent=2))
    return int(not passed)


if __name__ == '__main__':
    raise SystemExit(main())
