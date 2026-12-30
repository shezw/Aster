# Aster | Relational selectors invalidate painted subjects | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check DOM observations and the complete final software display."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from attribute_cascade import FONTS

EXPECTED = {
    'before': [52, 'rgb(160, 38, 48)', 20], 'after': [52, 'rgb(32, 108, 56)', 32],
    'without': 12,
    'selectors': [True, True, False, True, True, False, True, False, *(['SyntaxError'] * 6), True],
    'scoped': 1, 'detached': 'rgb(160, 38, 48)', 'checked': [20, 28], 'shadow': [False, True, 30, 10]
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend', choices=('roman','cairo','thorvg'))
    args = parser.parse_args()
    with TemporaryDirectory() as directory:
        app = Path(directory)
        shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
        for name in FONTS:
            shutil.copyfile(args.fonts / name, app / name)
        frame = app / 'frame.argb'
        cmd = [args.binary, '--meditation', '--app', app, '--viewport', '320x112',
               '--backend', args.backend, '--frames', '1', '--dump', frame]
        run = subprocess.run(cmd, capture_output=True, text=True, timeout=20)
        log = run.stdout + run.stderr
        result = next((json.loads(line[9:]) for line in log.splitlines() if line.startswith('RELATIVE ')), None)
        pixels = frame.read_bytes() if frame.exists() else b''
        white = bytes.fromhex('ffffffff')
        blue = bytes.fromhex('a07020ff')
        green = bytes.fromhex('386c20ff')
        row = blue * 80 + white * 16 + green * 32 + white * 192
        expected = row * 20 + (blue * 80 + white * 240) * 32 + white * (320 * 60)
        if run.returncode or result != EXPECTED or pixels != expected:
            print(log, 'frame_matches=', pixels == expected)
            return 1
        print('Relational matching, live mutations, shadow boundaries and 35,840 pixels passed.')
        return 0


if __name__ == '__main__':
    raise SystemExit(main())
