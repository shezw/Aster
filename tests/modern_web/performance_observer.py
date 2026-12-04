# Aster | Native PerformanceObserver, callback ordering and presented state | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import re
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import threading

SOURCE = Path(__file__).resolve().parent
CHECKS = 19


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        document = self.path.split('?', 1)[0] == '/performance_observer.html'
        data = (SOURCE/'performance_observer.html').read_bytes() if document else b'sample'
        if self.path.startswith('/kind/'):
            document = True
            data = b"""<!doctype html><script>
                addEventListener('load', () => {
                    const kind=performance.getEntriesByType('navigation')[0].type;
                    console.log('NAVIGATION_KIND '+location.pathname+' '+kind);
                    setTimeout(() => {
                        if(location.pathname==='/kind/second')history.back();
                        else if(kind==='reload')location.assign('/kind/second');
                        else if(kind==='navigate')location.reload();
                    }, 20);
                });</script>"""
        if self.path.startswith('/mediawiki/'):
            document = True
            data = ('<!doctype html><script>'+self.server.site_function+
                    "const p=getRawHeader();p.then(value=>console.log('SITE_RESULT '+JSON.stringify([p===getRawHeader(),value])));"
                    '</script>').encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8' if document else 'text/plain')
        self.send_header('Server-Timing', 'cache;desc="hit, edge";dur=3.5;dur=9')
        if self.path != '/mediawiki/absent':
            self.send_header('Server-Timing', 'WMF-Uniq;desc="trial-A", cache;dur=2')
        self.send_header('Access-Control-Allow-Origin', '*')
        if self.path == '/timing-allowed':
            self.send_header('Timing-Allow-Origin', '*')
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *_):
        pass


def verify(rows):
    assert len(rows) == CHECKS and all(r['passed'] for r in rows), rows


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary')
    parser.add_argument('app')
    parser.add_argument('backend')
    parser.add_argument('--webkit')
    parser.add_argument('--blink')
    parser.add_argument('--results', type=Path)
    parser.add_argument('--mediawiki-module', type=Path)
    args = parser.parse_args()
    records = {}
    with ExitStack() as stack, TemporaryDirectory() as tmp:
        servers = [stack.enter_context(ThreadingHTTPServer(('127.0.0.1', 0), Handler)) for _ in range(2)]
        for server in servers:
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            stack.callback(thread.join)
            stack.callback(server.shutdown)
        url = f'http://127.0.0.1:{servers[0].server_port}/performance_observer.html?peer={servers[1].server_port}'
        frame = Path(tmp)/'view.argb'
        run = subprocess.run([args.binary, '--meditation', '--app', args.app, '--backend', args.backend,
                              '--entry', url, '--cache-dir', '', '--viewport', '300x150', '--run-ms',
                              '1400', '--dump', frame], capture_output=True, text=True, timeout=20)
        log = run.stdout+run.stderr
        print(log)
        rows = json.loads(next(s.removeprefix('OBSERVER_RESULT ') for s in log.splitlines()
                               if s.startswith('OBSERVER_RESULT ')))
        assert run.returncode == 0 and 'exceptions=0' in log
        verify(rows['checks'])
        assert frame.read_bytes()[-4:-1] == bytes.fromhex('476919')
        records['aster'] = rows
        base = f'http://127.0.0.1:{servers[0].server_port}'
        def run_entry(path):
            task = subprocess.run([args.binary, '--meditation', '--app', args.app, '--backend', args.backend,
                                   '--entry', base+path, '--cache-dir', '', '--viewport', '300x150',
                                   '--run-ms', '1200'], capture_output=True, text=True, timeout=15)
            log = task.stdout+task.stderr
            assert task.returncode == 0 and 'exceptions=0' in log, log
            return log
        kinds = re.findall(r'^NAVIGATION_KIND (.+)$', run_entry('/kind/first'), re.M)
        records['navigationKinds'] = kinds
        assert kinds == ['/kind/first navigate','/kind/first reload','/kind/second navigate',
                         '/kind/first back_forward'], kinds
        if args.mediawiki_module:
            script = args.mediawiki_module.read_text()
            start = script.index('function getRawHeader()')
            end = script.index('function getHeaderEnrollments()', start)
            header = re.search(r"const HEADER_NAME='[^']+';", script)[0]
            servers[0].site_function = 'let rawHeaderPromise;'+header+script[start:end]
            readings = {}
            for case, expected in [('present','trial-A'),('absent','')]:
                output = run_entry('/mediawiki/'+case)
                value = json.loads(re.search(r'^SITE_RESULT (.+)$',output,re.M)[1])
                assert value == [True,expected], value
                readings[case] = value
            records['mediawiki'] = readings
        references = {}
        if args.webkit:
            references['webkit'] = [args.webkit]
        if args.blink:
            references['blink'] = ['node', str(SOURCE.parents[1]/'tools/chromium_reference.mjs'), args.blink]
        for engine, driver in references.items():
            data = json.loads(subprocess.check_output([*driver,url], text=True, timeout=30))
            records[engine] = data
        if args.results:
            args.results.write_text(json.dumps(records, ensure_ascii=False, indent=2)+'\n')
        for engine in references:
            data = records[engine]
            rows = data['results']
            differences = {r['name'] for r in rows if not r['passed']}
            known = {'drop options','main HTTP response measured','timing-allow-origin exposes metrics'}
            assert len(rows) == CHECKS and differences <= (known if engine == 'webkit' else set()), rows


if __name__ == '__main__':
    main()
