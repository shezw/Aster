# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise contention using actual deferred scripts, PNGs, load events and pixels."""
import argparse
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import threading
import time

import zlib

SIZE = (240, 64)


def png(width, height, rgb):
    def chunk(name, data):
        return struct.pack('>I', len(data)) + name + data + struct.pack('>I', zlib.crc32(name + data))
    stride = width * 3
    rows = b''.join(b'\0' + rgb[i:i+stride] for i in range(0, len(rgb), stride))
    header = struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0)
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')


def color(index):
    return (20 + index * 9, 190 - index * 5, 40 + index * 6)


def page(count):
    scripts = ''.join(f'<script defer src="/s{i}.js"></script>' for i in range(count))
    images = ''.join(f'<img src="/i{i}.png" width="8" height="8" '
                     f'style="position:absolute;top:4px;left:{i * 9}px">' for i in range(count))
    return (f'<!doctype html><title>Resource queue</title><style>body{{margin:0}}</style>'
            f'<script>var order=[]; window.addEventListener("load",function(){{'
            f'console.log("ORDER="+order.join(","));'
            f'if(order.length==={count})document.getElementById("flag").style.backgroundColor="#307050";'
            f'}});</script>{scripts}<body>{images}<div id="flag" style="position:absolute;'
            'left:0;top:32px;width:24px;height:8px;background-color:#c01010"></div>').encode()


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        path = self.path[1:]
        with self.server.lock:
            self.server.hits[path] += 1
        if path == 'index.html':
            kind, body = 'text/html', page(self.server.count)
        elif path.startswith('s') and path.endswith('.js'):
            index = int(path[1:-3])
            kind, body = 'application/javascript', f'order.push({index});'.encode()
            time.sleep(.030 if index % 4 == 0 else .006)
        elif path.startswith('i') and path.endswith('.png'):
            index = int(path[1:-4])
            kind, body = 'image/png', png(8, 8, bytes(color(index)) * 64)
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self, *args):
        pass


def run(args, count):
    with tempfile.TemporaryDirectory() as temp, ThreadingHTTPServer(('127.0.0.1', 0), Site) as server:
        server.count, server.hits, server.lock = count, Counter(), threading.Lock()
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        raw = Path(temp) / 'frame.argb'
        url = f'http://127.0.0.1:{server.server_port}/index.html'
        try:
            proc = subprocess.run([args.binary, '--app', args.app, '--entry', url,
                                   '--budget-mib', args.budget, '--backend', args.backend,
                                   '--viewport', '240x64', '--run-ms', '1400', '--dump', str(raw),
                                   *([] if args.window else ['--headless'])],
                                  capture_output=True, text=True, timeout=25)
        finally:
            server.shutdown()
            worker.join()
        images, flag = [], False
        if raw.exists():
            pixels = raw.read_bytes()
            def sample(x, y):
                at = (y * SIZE[0] + x) * 4
                return tuple(reversed(pixels[at:at+3]))
            images = [i for i in range(count) if sample(i * 9 + 4, 8) == color(i)]
            flag = sample(10, 36) == (48, 112, 80)
            if args.output:
                rgb = bytearray(SIZE[0] * SIZE[1] * 3)
                rgb[0::3], rgb[1::3], rgb[2::3] = pixels[2::4], pixels[1::4], pixels[0::4]
                (args.output / f'{count}.png').write_bytes(png(*SIZE, rgb))
        order = 'ORDER=' + ','.join(map(str, range(count)))
        ordered = any(line.endswith(order) for line in proc.stderr.splitlines())
        expected = ['index.html'] + [f's{i}.js' for i in range(count)] + [f'i{i}.png' for i in range(count)]
        exact = server.hits == Counter(expected)
        return dict(each=count, correct_images=len(images), marker=flag, ordered=ordered,
                    distinct_requests=len(server.hits), once_each=exact, host=proc.stdout.strip(),
                    passed=proc.returncode == 0 and ordered and flag and exact and len(images) == count)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary')
    p.add_argument('app')
    p.add_argument('--backend', default='cairo')
    p.add_argument('--budget', default='8')
    p.add_argument('--window', action='store_true')
    p.add_argument('--output', type=Path)
    args = p.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    rows = [run(args, count) for count in (8, 24)]
    result = json.dumps(rows, indent=2) + '\n'
    if args.output:
        (args.output / 'runs.json').write_text(result)
    print(result)
    return int(not all(r['passed'] for r in rows))


if __name__ == '__main__':
    raise SystemExit(main())
