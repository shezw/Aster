# Aster | Synchronous computed style and rendered geometry | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from math import isqrt
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


WIDTH, HEIGHT = 240, 164
FONTS = ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf')


def green_rows(pixels, scale, x):
    green = bytes.fromhex('4f701fff')
    stride = WIDTH * scale * 4
    offsets = (y * scale * stride + x * scale * 4 for y in range(HEIGHT))
    return sum(pixels[offset:offset + 4] == green for offset in offsets)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend', choices=('roman','cairo','thorvg'))
    parser.add_argument('--window', action='store_true')
    parser.add_argument('--capture', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        app = Path(directory)
        shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
        for name in FONTS:
            shutil.copyfile(args.fonts / name, app / name)
        frame = app / 'end.argb'
        cmd = [args.binary, '--app', app, '--backend', args.backend, '--viewport', f'{WIDTH}x{HEIGHT}',
               '--run-ms', '500', '--trace-navigation', '--dump', frame]
        if not args.window:
            cmd.append('--headless')
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=20)
        log = result.stdout + result.stderr
        match = re.search(r'^ATTRIBUTE_RESULT (\[.*\])$', log, re.M)
        checks = json.loads(match[1]) if match else []
        raw = frame.read_bytes() if frame.exists() else b''
        scale = isqrt(len(raw) // (WIDTH * HEIGHT * 4))
        whole_frame = scale > 0 and len(raw) == WIDTH * HEIGHT * 4 * scale**2
        # Font metrics can move the cards vertically. Measure their filled rows.
        inside = green_rows(raw, scale, 60)
        outside = green_rows(raw, scale, 90)
        def pixel(x, y):
            offset = 4 * (y * WIDTH * scale + x) * scale
            return raw[offset:offset + 4]

        passed = (whole_frame and result.returncode == 0 and 'title=Stock ready' in log
                  and len(checks) == 23 and all(check['passed'] for check in checks)
                  and inside == 64 and outside == 0
                  and all(pixel(x, y) == bytes.fromhex(color)
                          for x, y, color in ((6, 142, '1c5ab9ff'), (16, 148, 'd3620eff'))))
        if args.capture and whole_frame:
            from PIL import Image
            Image.frombytes('RGBA', (WIDTH * scale, HEIGHT * scale), raw, 'raw', 'BGRA').convert('RGB').save(args.capture)
        print(json.dumps(dict(checks=checks, scale=scale, green_rows=inside, outside_rows=outside, passed=passed)))
        if not passed:
            print(log)
        return int(not passed)


if __name__ == '__main__':
    raise SystemExit(main())
