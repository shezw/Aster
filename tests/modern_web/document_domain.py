# Aster | Effective domain, redirects and the upstream XHR document test | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import functools
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

from line_alignment_wpt import WptHandler


class DomainHandler(WptHandler):
    report_setup = b"setup({output:false});"

    def do_GET(self):
        if self.path == '/redirect':
            self.send_response(302)
            self.send_header('Location', f'http://127.0.0.1:{self.server.server_port}/fixture')
            self.end_headers()
        elif self.path == '/fixture':
            page = Path(__file__).with_suffix('.html').read_bytes()
            self.send_response(200)
            self.send_header('Content-Type', 'text/html; charset=utf-8')
            self.send_header('Content-Length', str(len(page)))
            self.end_headers()
            self.wfile.write(page)
        else:
            super().do_GET()


def expected(host):
    checks = {'active': host}
    for name in ['constructed', 'html', 'xml', 'parsed', 'clone', 'detachedClone', 'template', 'templateFactory']:
        checks[name] = '' if name in ('template', 'templateFactory') else host
        checks[name + ' detached assignment'] = 'SecurityError'
    return {**checks, 'detached URL': 'about:blank', 'cross-site base': host,
            'after changing fragment': host, 'agent cluster': True,
            'accessors': ['function', 'function', True, True], 'brand': 'TypeError',
            'assign own hostname': host or 'SecurityError', 'unrelated domain': 'SecurityError',
            'invalid domain': 'SecurityError', 'after invalid write': host}


def run(binary, app, url, prefix):
    cmd = [binary, '--app', app, '--run-ms', '1200']
    if url:
        cmd += ['--entry', url]
    log = subprocess.run(cmd, capture_output=True, text=True, timeout=20, check=True)
    records = [json.loads(line) for line in log.stdout.splitlines()]
    end = records[-1]
    assert end['status'] == 'ok' and not end['exceptions'] and end['closed_live'] < 1024, end
    payload = next(r['message'][len(prefix):] for r in records if r.get('message', '').startswith(prefix))
    return json.loads(payload)


def main():
    binary, corpus, output = map(Path, sys.argv[1:])
    manifest = json.loads((Path(__file__).resolve().parents[1] / 'document-domain-corpus.json').read_text())
    with tempfile.TemporaryDirectory() as app, ThreadingHTTPServer(
            ('127.0.0.1', 0), functools.partial(DomainHandler, directory=str(corpus))) as server:
        (Path(app) / 'index.html').write_bytes(Path(__file__).with_suffix('.html').read_bytes())
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        result = {}
        try:
            for label, url, host in [('local', None, ''),
                                     ('redirect', f'http://localhost:{server.server_port}/redirect', '127.0.0.1')]:
                result[label] = dict(run(binary, app, url, 'DOMAIN '))
                assert result[label] == expected(host), result[label]
            path = manifest['files'][0]['path']
            result['wpt'] = run(binary, app, f'http://127.0.0.1:{server.server_port}/{path}', 'ALIGN_WPT ')
            tests = result['wpt']['tests']
            assert result['wpt']['status'] == 0 and len(tests) == 4 and all(t[1] == 0 for t in tests), tests
        finally:
            server.shutdown()
            thread.join()
            output.write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    main()
