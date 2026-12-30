# Aster | Visible navigation state after a real cross-origin link click | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
from pathlib import Path
import subprocess
import threading

from PIL import Image
from govuk_task import packet


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        a, b = self.server.origins
        if self.path == '/guide':
            markup = f'<a href="{b}/story">Open reading view</a>'
        elif self.path == '/story':
            wire = json.dumps(self.headers.get('Referer', ''))
            markup = f"""<h1>Checking source</h1><script>
const ok=document.referrer==={json.dumps(a + '/')} && document.referrer==={wire};
document.body.className=ok?'verified':'error';
document.querySelector('h1').textContent=ok?'Source verified':'Source mismatch';
console.log('REFERENCE '+JSON.stringify([document.referrer,{wire}]));
</script>"""
        else:
            self.send_error(404)
            return
        body = ("""<!doctype html><style>
body{margin:0;background:#28456e;color:white;font:16px sans-serif}
a,h1{display:block;padding:18px;color:white;font:20px sans-serif;margin:0}
.verified{background:#197447}.error{background:#a71d31}
</style><body>""" + markup).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('app', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--backend', required=True, choices=['roman','cairo','thorvg'])
    args = parser.parse_args()
    out = args.output
    out.mkdir(exist_ok=True, parents=True)
    events = out/'input.ainp'
    events.write_bytes(packet(1, 2, 2, 0) + packet(0, 44, 26, 450) +
                       packet(2, 44, 26, 500) + packet(1, 11, 10, 900))
    with ExitStack() as stack:
        servers = [stack.enter_context(ThreadingHTTPServer(('127.0.0.1', 0), Handler)) for _ in range(2)]
        origins = [f'http://127.0.0.1:{s.server_port}' for s in servers]
        for server in servers:
            server.origins = origins
            threading.Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        run = subprocess.run([str(args.binary.resolve()), '--app', str(args.app), '--entry', origins[0]+'/guide#here',
                              '--backend', args.backend, '--viewport', '240x96', '--budget-mib', 'unlimited',
                              '--run-ms', '1200', '--trace-navigation', '--timed-replay', str(events),
                              '--replay-checkpoints', str(out), '--dump', str(out/'final.argb')],
                             capture_output=True, text=True, timeout=25)
        (out/'window.log').write_text(run.stdout + run.stderr)
        observed = [line[10:] for line in run.stderr.splitlines() if line.startswith('REFERENCE ')]
        assert run.returncode == 0 and len(observed) == 1 and json.loads(observed[0]) == [origins[0]+'/']*2, run
    samples = []
    for name, color in [('1', (40, 69, 110)), ('final', (25, 116, 71))]:
        data = (out/(name+'.argb')).read_bytes()
        scale = math.isqrt(len(data)//(240*96*4))
        im = Image.frombytes('RGBA', (240*scale, 96*scale), data, 'raw', 'BGRA').convert('RGB')
        area = im.crop((8*scale, 64*scale, 100*scale, 78*scale))
        matches = sum(count for count, c in area.getcolors(area.width*area.height) if c == color)
        samples.append({'frame': name, 'scale': scale, 'pixels': area.width*area.height, 'match': matches})
        im.save(out/(name+'.png'))
    (out/'samples.json').write_text(json.dumps(samples, indent=2) + '\n')
    assert all(s['pixels'] == s['match'] for s in samples), samples


if __name__ == '__main__':
    main()
