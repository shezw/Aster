# Aster | Pixel checks for CSS2 middle alignment in the pinned WPT checkout
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread

from PIL import Image, ImageChops


class Handler(SimpleHTTPRequestHandler):
    extensions_map = {**SimpleHTTPRequestHandler.extensions_map, '.xht': 'application/xhtml+xml'}

    def log_message(self, *args):
        pass


def render(args, origin, output, case):
    dump = output / (case + '.argb')
    proc = subprocess.run([args.binary, '--app', args.app, '--entry',
                           f'{origin}/css/CSS2/linebox/vertical-align-{case}.xht',
                           '--viewport', '800x600', '--backend', args.backend,
                           '--budget-mib', 'unlimited', '--run-ms', '650', '--headless', '--dump', dump],
                          capture_output=True, text=True, timeout=30, check=True)
    if 'status=ok exceptions=0' not in proc.stdout + proc.stderr:
        raise RuntimeError(proc.stdout + proc.stderr)
    return Image.frombytes('RGBA', (800, 600), dump.read_bytes(), 'raw', 'BGRA').convert('RGB')


def ahem_boxes(im):
    # The 144px Ahem X sits beside a 48px X that should be fully covered.
    # Count contiguous black runs after the explanatory paragraph. Permit one
    # pixel of font rounding at the horizontal and vertical glyph edges.
    red = sum(count for count,(r,g,b) in im.getcolors(im.width*im.height) if r>100 and g<r/2 and b<r/2)
    runs = {144:0, 192:0}
    black = im.convert('L').point(lambda v: 255 if v == 0 else 0)
    for y in range(40, im.height):
        row = black.crop((0, y, im.width, y+1))
        box = row.getbbox()
        if box:
            width = box[2] - box[0]
            if row.histogram()[255] == width:
                for length in runs:
                    if abs(width-length)<=1:
                        runs[length]+=1
    return dict(red_pixels=red, small_rows=runs[192], tall_rows=sum(runs.values()),
                passed=red==0 and abs(runs[192]-48)<=1 and abs(sum(runs.values())-144)<=1)


def main():
    parser = argparse.ArgumentParser()
    for key in ('binary', 'app', 'wpt'):
        parser.add_argument(key, type=Path)
    parser.add_argument('backend', choices=('roman','cairo','thorvg'))
    args=parser.parse_args()
    with ThreadingHTTPServer(('127.0.0.1',0), partial(Handler,directory=str(args.wpt))) as server, TemporaryDirectory() as tmp:
        Thread(target=server.serve_forever,daemon=True).start()
        try:
            origin=f'http://127.0.0.1:{server.server_port}'
            results={name:ahem_boxes(render(args,origin,Path(tmp),name)) for name in ('114','120')}
            actual=render(args,origin,Path(tmp),'122')
            ref=render(args,origin,Path(tmp),'122-ref')
            diff=ImageChops.difference(actual,ref)
            pixels=sum(diff.convert('L').histogram()[1:])
            painted=ref.width*ref.height-ref.convert('L').histogram()[255]
            results['122']=dict(different_pixels=pixels,reference_nonwhite=painted,
                                passed=painted>1000 and diff.getbbox() is None)
        finally:
            server.shutdown()
    print(json.dumps(results))
    return int(not all(case['passed'] for case in results.values()))


if __name__=='__main__':
    raise SystemExit(main())
