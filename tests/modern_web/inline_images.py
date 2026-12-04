# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify data images and failure isolation at CSS, DOM, native pixel and I/O boundaries."""
import argparse
import base64
from collections import Counter
import functools
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import random
import shutil
import subprocess
import tempfile
import threading
from urllib.parse import quote, quote_from_bytes
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

from resource_pressure import png

SIZE = (240, 64)


def fixture(app, fonts, svg):
    for file in Path(fonts).iterdir():
        if file.suffix in ('.ttf', '.otf'):
            shutil.copyfile(file, app / file.name)
    rng = random.Random(42)
    rgb = bytearray(rng.randrange(256) for _ in range(48 * 40 * 3))
    for y in range(14, 21):
        start = (y * 48 + 12) * 3
        rgb[start:start+21] = bytes((33, 144, 196)) * 7
    encoded = png(48, 40, rgb)
    b64 = base64.b64encode(encoded).decode().replace('+', '%2B').rstrip('=')
    assert len(b64) > 4096
    data = 'DaTa:image/png; BASE64,' + b64[:100] + '%0A' + b64[100:] + '#icon'
    raw = 'data:image/png,' + quote_from_bytes(encoded, safe='')
    vector = quote('<svg xmlns="http://www.w3.org/2000/svg" width="48" height="40">'
                   '<rect width="48" height="40" fill="#408020"/></svg>', safe='')
    style = ('.box{position:absolute;top:0;width:48px;height:40px;margin:0;}'
             f'#bg{{left:0;background-image:url("{data}")}}'
             '#bad{left:180px;background-color:#d0a040;background-image:url("data:image/png;base64,A===")}')
    style += '#longpath{top:44px;height:12px;left:180px;background-color:#503090;background-image:url("/' + 'x'*4200 + '")}'
    if svg:
        style += f'#vec{{left:122px;background-image:url("data:image/svg+xml,{vector}")}}'
    (app / 'style.css').write_text(style)
    (app / 'index.html').write_text(f'''<!doctype html><link rel="stylesheet" href="style.css">
<body style="margin:0"><div id="bg" class="box"></div>
<img class="box" style="left:60px" id="bitmap" src="{raw}">
<div class="box" id="longpath"></div><div class="box" id="vec"></div><div class="box" id="bad"></div><img id="badimg" style="display:none">
<script>
var failures=0, broken=document.getElementById("badimg");
broken.addEventListener("error",function(){{failures++;console.log("INLINE_ERROR_EVENT");}});
broken.src="data:image/png;base64,"+"A".repeat(349528);
window.addEventListener("load",function(){{
  var image=document.getElementById("bitmap");
  var css=getComputedStyle(document.getElementById("bg")).backgroundImage;
  var observed=[image.naturalWidth,image.naturalHeight,failures,css.includes("data:image/png;")];
  console.log("INLINE_RESULT="+observed.join(","));
  window.__wptResults=observed;window.__wptFinished=true;
}});
</script>''')
    return rgb


class Server(SimpleHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path] += 1
        super().do_GET()

    def log_message(self, *args):
        pass


def run(args, app, mode, package, expected_rgb):
    remote = mode == 'http'
    raw = app / 'frame.argb'
    raw.unlink(missing_ok=True)
    command = [args.binary, '--app', package if mode == 'astp' else app, '--budget-mib', '16', '--backend', args.backend,
               '--viewport', '240x64', '--run-ms', '750', '--deny-remote-local', '--dump', raw]
    if not args.window:
        command.append('--headless')
    hits = None
    if remote:
        with ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Server, directory=str(app))) as server:
            server.hits = Counter()
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                proc = subprocess.run(command + ['--entry', f'http://127.0.0.1:{server.server_port}/index.html'],
                                      capture_output=True, text=True, timeout=20)
            finally:
                server.shutdown()
                thread.join()
            hits = dict(server.hits)
    else:
        proc = subprocess.run(command, capture_output=True, text=True, timeout=20)
    colors = {}
    mismatches = {}
    if raw.is_file():
        pixels = raw.read_bytes()
        for label, x in [('background', 15), ('img', 75), ('invalid-fallback', 195), ('svg', 137)]:
            offset = (17 * SIZE[0] + x) * 4
            colors[label] = list(reversed(pixels[offset:offset+3]))
        for label, left in [('background', 0), ('img', 60)]:
            different = 0
            for y in range(40):
                for x in range(48):
                    at = (y * SIZE[0] + left + x) * 4
                    source = (y * 48 + x) * 3
                    if pixels[at:at+3][::-1] != expected_rgb[source:source+3]:
                        different += 1
            mismatches[label] = different
        at = (50 * SIZE[0] + 195) * 4
        colors['long-url-fallback'] = list(reversed(pixels[at:at+3]))
        if args.output:
            image = bytearray(SIZE[0] * SIZE[1] * 3)
            image[0::3], image[1::3], image[2::3] = pixels[2::4], pixels[1::4], pixels[0::4]
            (args.output / (mode+'.png')).write_bytes(png(*SIZE, image))
    logs = [line for line in proc.stderr.splitlines() if 'INLINE_' in line or line.startswith('JS:')]
    ok = (proc.returncode == 0 and 'INLINE_RESULT=48,40,1,true' in logs and logs.count('INLINE_ERROR_EVENT') == 1
          and mismatches == {'background': 0, 'img': 0}
          and colors.get('background') == colors.get('img') == [33, 144, 196]
          and colors.get('invalid-fallback') == [208, 160, 64] and colors.get('long-url-fallback') == [80, 48, 144]
          and (not args.svg or colors.get('svg') == [64, 128, 32])
          and (not remote or hits == {'/index.html': 1, '/style.css': 1}))
    return dict(mode=mode, logs=logs, colors=colors, bitmap_pixel_mismatches=mismatches, network_requests=hits, host=proc.stdout.strip(), passed=ok)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary')
    p.add_argument('fonts')
    p.add_argument('--backend', default='cairo')
    p.add_argument('--svg', action='store_true')
    p.add_argument('--window', action='store_true')
    p.add_argument('--local-only', action='store_true')
    p.add_argument('--output', type=Path)
    args = p.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        app = Path(directory) / 'app'
        app.mkdir()
        expected_rgb = fixture(app, args.fonts, args.svg)
        package = Path(directory) / 'images.astp'
        with ZipFile(package, 'w') as archive:
            for path in app.iterdir():
                method = ZIP_STORED if path.suffix in ('.ttf', '.otf') else ZIP_DEFLATED
                archive.write(path, path.name, method)
        modes = ['directory', 'astp']
        if not args.local_only:
            modes.append('http')
        rows = [run(args, app, mode, package, expected_rgb) for mode in modes]
    result = json.dumps(rows, indent=2) + '\n'
    if args.output:
        (args.output / 'runs.json').write_text(result)
    print(result)
    return int(not all(row['passed'] for row in rows))


if __name__ == '__main__':
    raise SystemExit(main())
