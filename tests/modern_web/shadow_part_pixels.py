# Aster | Render both sides of the upstream CSS shadow parts reftests | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare every pinned WPT part reference pair and verify its painted content."""
import argparse
from collections import Counter
from functools import partial
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import subprocess
import tempfile
import threading

from govuk_task import packet


MANIFEST = Path(__file__).resolve().parents[1] / 'shadow-parts-corpus.json'
WIDTH, HEIGHT = 480, 200


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def serve_tree(manifest, cache, root):
    for item in manifest['files'] + manifest['resources']:
        data = (cache / Path(item['path']).name).read_bytes()
        digest = hashlib.sha1(b'blob ' + str(len(data)).encode() + b'\0' + data).hexdigest()
        if digest != item['git_blob_sha']:
            raise ValueError('WPT resource mismatch: ' + item['path'])
        target = root / item['path']
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    for row in manifest['reftests']:
        if row.get('click'):
            # Record WPT's own readiness flag after dispatching a real host click.
            with (root / row['path']).open('ab') as page:
                page.write(b"<script>setTimeout(()=>console.log('PART_READY=' + "
                           b"!document.documentElement.classList.contains('reftest-wait')),1100)</script>")


def render(args, url, dest, click):
    cmd = [args.binary.resolve(), '--meditation', '--app', args.app.resolve(), '--entry', url,
           '--backend', args.backend, '--cache-dir', dest.parent/'cache',
           '--budget-mib', 'unlimited', '--viewport', f'{WIDTH}x{HEIGHT}',
           '--run-ms', '1450' if click else '350', '--dump', dest]
    if click:
        stream = dest.with_suffix('.ainp')
        stream.write_bytes(packet(1, 0, 0, 0) + packet(0, 0, 0, 400) + packet(2, 0, 0, 460))
        cmd.extend(['--timed-replay', stream, '--replay-click-targets', click])
    run = subprocess.run(cmd, capture_output=True, text=True, timeout=25)
    log = run.stdout + run.stderr
    dest.with_suffix('.log').write_text(log)
    data = dest.read_bytes() if dest.is_file() else b''
    errors = re.findall(r'^JS: (.*)$', log, re.M)
    ok = (run.returncode == 0 and not errors and len(data) == WIDTH*HEIGHT*4
          and (not click or 'PART_READY=true' in log))
    return data, {'ok': bool(ok), 'exit': run.returncode, 'errors': errors,
                  'ready': 'PART_READY=true' in log if click else None}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary', 'app', 'cache', 'output'):
        parser.add_argument(arg, type=Path)
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    manifest = json.loads(MANIFEST.read_text())
    rows = []
    with tempfile.TemporaryDirectory() as root:
        serve_tree(manifest, args.cache, Path(root))
        with ThreadingHTTPServer(('127.0.0.1', 0), partial(Handler, directory=root)) as server:
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                for spec in manifest['reftests']:
                    screens, states = [], []
                    for key in ('path', 'reference'):
                        name = spec[key]
                        pixels, status = render(args, f'http://127.0.0.1:{server.server_port}/{name}',
                                                args.output/(Path(name).stem+'.argb'),
                                                spec.get('click') if key == 'path' else None)
                        screens.append(memoryview(pixels).cast('I'))
                        states.append(status)
                    actual, reference = screens
                    colors = Counter(reference)
                    ink = len(reference) - max(colors.values(), default=0)
                    diff = sum(x != y for x,y in zip(actual, reference)) if len(actual)==len(reference) else None
                    rows.append({**spec, 'runs': states, 'different_pixels': diff, 'reference_ink': ink,
                                 'pass': all(s['ok'] for s in states) and ink > 0 and diff == 0})
            finally:
                server.shutdown()
                thread.join()
    (args.output/'results.json').write_text(json.dumps(rows, indent=2)+'\n')
    print(f'{sum(r["pass"] for r in rows)} / {len(rows)} match painted references')
    return int(any(not r['pass'] for r in rows))


if __name__ == '__main__':
    raise SystemExit(main())
