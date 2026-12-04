# Aster | IndexedDB Window WPT runner | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Execute pinned upstream pages in the document host or a windowless reference."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import partial
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread

ROOT = Path(__file__).resolve().parents[2]
REPORTER = """setup({output:false});
const cases = [];
add_result_callback(t => {
    const result = [t.name, t.status, t.message];
    cases.push(result);
    console.log('IDBCASE '+JSON.stringify(result));
});
add_completion_callback((tests, s) => {
    const end = [s.status, tests.length];
    console.log('IDBEND '+JSON.stringify(end));
    globalThis.__wptResults = {cases, end};
    globalThis.__wptFinished = true;
});"""


class QuietOrigin(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def install(app, corpus, manifest):
    for item in manifest['files'] + manifest['resources']:
        path = Path(item['path'])
        data = (corpus / path).read_bytes()
        header = b'blob ' + str(len(data)).encode() + b'\0'
        if hashlib.sha1(header + data).hexdigest() != item['git_blob_sha']:
            raise ValueError('WPT source mismatch: ' + str(path))
        dest = app / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    (app / 'index.html').write_text('<!doctype html>')
    (app / 'report.js').write_text(REPORTER)
    for item in manifest['files']:
        path = app / item['path']
        dependencies = re.findall(r'^// META: script=(\S+)', path.read_text(), re.M)
        scripts = ['/resources/testharness.js', '/report.js', *dependencies, path.name]
        page = '<!doctype html><title>IndexedDB</title>' + ''.join(f'<script src="{s}"></script>' for s in scripts)
        path.with_suffix('.js.html').write_text(page)


def run_reference(binary, engine, app, entry):
    # The catalog tests enumerate and delete all databases in their origin.
    # Give concurrent pages separate origins, as each Aster test gets its own profile.
    handler = partial(QuietOrigin, directory=str(app))
    with ThreadingHTTPServer(('127.0.0.1', 0), handler) as server:
        worker = Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            url = f'http://127.0.0.1:{server.server_port}/{entry}'
            cmd = ([binary, url, '--background'] if engine == 'webkit' else
                   ['node', ROOT / 'tools/chromium_reference.mjs', binary, url])
            proc = subprocess.run(cmd, capture_output=True, text=True, timeout=40)
        finally:
            server.shutdown()
            worker.join()
    if proc.returncode or (engine == 'webkit' and 'presentation=background visible=0' not in proc.stderr):
        return [], None, [proc.stderr[-1500:]], proc.returncode
    result = json.loads(proc.stdout)['results']
    return result['cases'], result['end'], [], proc.returncode


def run_aster(binary, app, entry):
    proc = subprocess.run([binary, '--app', app, '--entry', entry, '--run-ms', '11500',
                           '--memory-limit', '64M', '--stack-limit', '2097152', '--execution-limit-ms', '10000'],
                          capture_output=True, text=True, timeout=35)
    cases, errors, end = [], [], None
    for line in proc.stdout.splitlines():
        row = json.loads(line)
        message = row.get('message', '')
        if message.startswith('IDBCASE '):
            cases.append(json.loads(message[8:]))
        elif message.startswith('IDBEND '):
            end = json.loads(message[7:])
        elif row.get('kind') in ('exception', 'error'):
            errors.append(message)
    if proc.returncode and proc.stderr:
        errors.append(proc.stderr[-1500:])
    return cases, end, errors, proc.returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'corpus', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--manifest',type=Path,default=ROOT/'tests/indexed-db-corpus.json')
    parser.add_argument('--engine', choices=['aster', 'webkit', 'chromium'], default='aster')
    args = parser.parse_args()
    manifest = json.loads(args.manifest.read_text())
    binary = args.binary.resolve()
    with TemporaryDirectory() as tmp:
        app = Path(tmp)
        install(app, args.corpus, manifest)

        def run(item):
            path = item['path']
            entry = path + '.html'
            try:
                if args.engine == 'aster':
                    cases, end, errors, code = run_aster(binary, app, entry)
                else:
                    cases, end, errors, code = run_reference(binary, args.engine, app, entry)
            except (subprocess.TimeoutExpired, ValueError, KeyError) as exc:
                cases, end, errors, code = [], None, [str(exc)], None
            passed = bool(code == 0 and not errors and cases and end == [0, len(cases)]
                          and all(case[1] == 0 for case in cases))
            return path, dict(cases=cases, end=end, exit=code, errors=errors, passed=passed)

        # The WebKit witness opens the same platform-managed WebKit data store in
        # each process. Origins are isolated, but its storage process is shared.
        workers = 1 if args.engine == 'webkit' else 4
        with ThreadPoolExecutor(max_workers=workers) as pool:
            results = dict(pool.map(run, manifest['files']))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(results, indent=2) + '\n')
    for name, row in results.items():
        print(name, sum(case[1] == 0 for case in row['cases']), len(row['cases']), row['end'], row['passed'])
    return int(any(not row['passed'] for row in results.values()))


if __name__ == '__main__':
    raise SystemExit(main())
