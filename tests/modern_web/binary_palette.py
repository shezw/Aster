# Aster | Verify Base64-decoded Canvas output in the host framebuffer | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from math import isqrt
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def run():
    parser = argparse.ArgumentParser()
    for name in ('binary', 'fonts', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--backend', required=True, choices=('roman','cairo','thorvg'))
    parser.add_argument('--window', action='store_true')
    args = parser.parse_args()
    args.output.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory() as tmp:
        app = Path(tmp)
        shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
        for name in ('NotoSans-Regular.ttf', 'NotoSansCJKsc-Regular.otf', 'NotoNaskhArabic-Regular.ttf'):
            shutil.copyfile(args.fonts / name, app / name)
        frame = app / 'palette.argb'
        cmd = [args.binary, '--app', app, '--backend', args.backend, '--viewport', '208x80',
               '--run-ms', '200', '--trace-navigation', '--dump', frame]
        if not args.window:
            cmd.append('--headless')
        proc = subprocess.run(cmd, check=True, capture_output=True, text=True, timeout=20)
        log = proc.stdout + proc.stderr
        (args.output / 'host.log').write_text(log)
        raw = frame.read_bytes()
    scale = isqrt(len(raw) // (208 * 80 * 4))
    assert scale > 0 and len(raw) == 208 * 80 * 4 * scale ** 2
    hits = []
    # Leave one CSS pixel on each side for the sampling kernel under Retina.
    for i, rgb in enumerate(((0,255,128), (208,32,0), (16,96,255))):
        pixel = bytes((*reversed(rgb), 255))
        start = (9 + 64*i) * scale
        hits.append(sum(raw[(y*208*scale+x)*4:(y*208*scale+x+1)*4] == pixel
                        for y in range(9*scale,71*scale) for x in range(start,start+62*scale)))
    expected = (62*scale)**2
    video = re.search(r' video=(\S+)', log)[1]
    ok = ('title=Palette ready\n' in log and 'exceptions=0' in log and
          hits == [expected]*3 and (not args.window or video != 'headless'))
    result = dict(scale=scale, backend=args.backend, video=video, pixels=hits, expected_per_color=expected, passed=ok)
    (args.output / 'results.json').write_text(json.dumps(result, indent=2)+'\n')
    if args.window:
        from PIL import Image
        Image.frombytes('RGBA', (208*scale, 80*scale), raw, 'raw', 'BGRA').convert('RGB').save(args.output / 'palette.png')
    print(json.dumps(result))
    if not ok:
        raise RuntimeError(log)


if __name__ == '__main__':
    run()
