# Aster | Live document collections and image button replay | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import math
from pathlib import Path
import shutil
import subprocess
import tempfile

from govuk_task import packet


def sample(work, frame, points, output):
    raw = (work / (frame + '.argb')).read_bytes()
    scale = math.isqrt(len(raw) // (320 * 134 * 4))
    width, height = 320 * scale, 134 * scale
    assert scale and len(raw) == width * height * 4
    colors = []
    for x, y in points:
        offset = 4 * (y * scale * width + x * scale)
        colors.append(raw[offset:offset + 3][::-1].hex())
    if output:
        from PIL import Image
        Image.frombytes('RGBA', (width, height), raw, 'raw', 'BGRA').convert('RGB').save(output / (frame + '.png'))
    return colors


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), required=True)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--window', action='store_true')
    args = parser.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        app = work / 'app'
        app.mkdir()
        shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
        for font in args.fonts.glob('Noto*'):
            if font.is_file():
                (app / font.name).symlink_to(font.resolve())
        events = [(1, 2, 2, 0), (0, 44, 24, 300), (2, 44, 24, 360), (1, 3, 3, 630),
                  (0, 44, 94, 790), (2, 44, 94, 850), (1, 3, 3, 1030),
                  (0, 302, 15, 1120), (2, 302, 15, 1180)]
        (work / 'input').write_bytes(b''.join(packet(*e) for e in events))
        cmd = [str(args.binary.resolve()), '--app', str(app), '--backend', args.backend,
               '--viewport', '320x134', '--budget-mib', '8', '--timed-replay', str(work / 'input'),
               '--replay-checkpoints', str(work), '--run-ms', '1500', '--dump', str(work / 'final.argb')]
        if not args.window:
            cmd.append('--headless')
        run = subprocess.run(cmd, capture_output=True, text=True, timeout=25)
        log = run.stdout + run.stderr
        if args.output:
            (args.output / 'window.log').write_text(log)
        assert run.returncode == 0 and 'status=ok exceptions=0' in log, log
        checks = [json.loads(s.removeprefix('LINKCHECK ')) for s in log.splitlines() if s.startswith('LINKCHECK ')]
        pixels = {frame: sample(work, frame, [(246, 57), (246, 94), (304, 16)], args.output)
                  for frame in ('1', '4', 'final')}
        result = dict(checks=checks, pixels=pixels, actions=[s for s in log.splitlines()
                      if s.startswith(('ISSUEINDEX ', 'ISSUEREAD ', 'IMAGECLICK ', 'IMAGELOAD ', 'IMAGESTATE '))])
        if args.output:
            (args.output / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
        assert len(checks) == 1 and len(checks[0]) == 25 and all(v is True for v in checks[0].values()), checks
        assert 'ISSUEINDEX ["Parser order","Selection after navigation"]' in result['actions'], result
        assert 'ISSUEREAD Selection after navigation' in result['actions'], result
        assert result['actions'].count('IMAGESTATE [["load"],0,0]') == 1, result
        assert 'IMAGELOAD 18' in result['actions'] and 'IMAGECLICK ["imageSubmit","6","7"]' in result['actions'], result
        assert pixels == {'1': ['273c55', '273c55', '18aab5'], '4': ['286449', '674086', '18aab5'],
                          'final': ['99531e', '99531e', '18aab5']}, pixels
        print('25 interface checks, three submitted frames, image submit at (6, 7)')


if __name__ == '__main__':
    main()
