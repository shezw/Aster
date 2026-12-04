# Aster | Verify line-edge layout, hit testing and final pixels | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import re
import shutil
import subprocess
import tempfile
from math import isqrt
from pathlib import Path


def main():
    p = argparse.ArgumentParser()
    p.add_argument('binary', type=Path)
    p.add_argument('fonts', type=Path)
    p.add_argument('backend')
    p.add_argument('--window', action='store_true')
    args = p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        app = Path(tmp)
        shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
        for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
            shutil.copyfile(args.fonts / name, app / name)
        dump = app / 'frame.argb'
        cmd = [args.binary, '--app', app, '--viewport', '320x360', '--backend', args.backend,
               '--run-ms', '500', '--trace-navigation', '--dump', dump]
        if not args.window:
            cmd.append('--headless')
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=25)
        log = proc.stdout + proc.stderr
        match = re.search(r'^LINE_ALIGNMENT (\[.*\])$', log, re.M)
        checks = json.loads(match[1]) if match else []
        pixels = dump.read_bytes() if dump.exists() else b''
        scale = isqrt(len(pixels) // (320 * 360 * 4))
        samples = []
        for x, y in ((120, 8), (130, 80), (225, 40), (225, 60)):
            offset = 4 * (y * scale * 320 * scale + x * scale)
            samples.append(pixels[offset:offset + 4].hex())
        passed = (proc.returncode == 0 and len(checks) == 27 and all(c['passed'] for c in checks)
                  and 'title=Aligned' in log and scale and len(pixels) == 320 * 360 * 4 * scale**2
                  and samples == ['476817ff', '476817ff', '00ccffff', 'ffffffff'])
        print(json.dumps(dict(checks=checks, samples=samples, scale=scale, passed=bool(passed))))
        if not passed:
            print(log)
        return int(not passed)


if __name__ == '__main__':
    raise SystemExit(main())
