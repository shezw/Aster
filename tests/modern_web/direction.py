# Aster | Verify live directionality in the framebuffer | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from pathlib import Path
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet


def verify(frame, rtl):
    pixels = list(struct.iter_unpack('<I', frame))
    assert len(pixels) == 240 * 104
    ink = [i % 240 for i, (pixel,) in enumerate(pixels) if i // 240 >= 64 and (pixel & 0xffffff) < 0x444444]
    assert ink and (min(ink) > 120 if rtl else max(ink) < 120), (rtl, min(ink, default=None), max(ink, default=None))
    badge_color = 0x127737 if rtl else 0xb53912
    badge = [x for x in range(240) if pixels[48 * 240 + x][0] & 0xffffff == badge_color]
    assert badge == list(range(228, 240) if rtl else range(12)), (rtl, badge)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('hebrew_font', type=Path)
    parser.add_argument('backend', choices=['roman','cairo','thorvg'])
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        app = Path(tmp)
        shutil.copyfile(Path(__file__).with_suffix('.html'), app/'index.html')
        for font in args.fonts.glob('Noto*'):
            if font.is_file():
                (app/font.name).symlink_to(font.resolve())
        (app/'hebrew.ttf').symlink_to(args.hebrew_font.resolve(strict=True))
        original = None
        for clicks in range(3):
            command = [args.binary, '--app', app, '--meditation', '--backend', args.backend,
                       '--viewport', '240x104', '--budget-mib', '8', '--dump', app/'frame',
                       '--run-ms', str(300 + 200 * clicks)]
            if clicks:
                path = app/'input'
                path.write_bytes(b''.join(packet(kind, 68, 15, 130 + 200*i + delay)
                                          for i in range(clicks) for kind, delay in [(0, 0), (2, 30)]))
                command.extend(['--timed-replay', path])
            run = subprocess.run(command, capture_output=True, timeout=15)
            assert run.returncode == 0, run.stderr.decode()
            assert b'DIRECTION_CASES_PASSED' in run.stderr + run.stdout, run.stderr.decode()
            frame = (app/'frame').read_bytes()
            verify(frame, clicks != 1)
            if clicks == 0:
                original = frame
            elif clicks == 2:
                assert original == frame
            if args.output:
                args.output.mkdir(parents=True, exist_ok=True)
                (args.output/f'{args.backend}-{clicks}.argb').write_bytes(frame)


if __name__ == '__main__':
    main()
