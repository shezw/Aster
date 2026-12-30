# Aster | Manual slot distribution across input, layout and paint | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet

SIZE = (200, 104)
# Each click either changes the component state or hits the newly first button.
CLICKS = [(40, 16), (40, 48), (40, 16), (40, 16)]
COLORS = [(0x185a91, 0xa94d19, 0x555555), (0xa94d19, 0x185a91, 0x555555),
          (0xa94d19, 0x185a91, 0x269340), (0xdbe1cd, 0xdbe1cd, 0x269340),
          (0x185a91, 0xa94d19, 0x269340)]


def verify(raw, step):
    assert len(raw) == SIZE[0] * SIZE[1] * 4
    samples = []
    for y in (48, 80, 100):
        start = (y * SIZE[0] + 10) * 4
        samples.append(int.from_bytes(raw[start:start + 3], 'little'))
    assert tuple(samples) == COLORS[step], (step, samples)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend', choices=('roman','cairo','thorvg'))
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        app = Path(tmp)
        shutil.copyfile(Path(__file__).with_name('manual_slot.html'), app/'index.html')
        for font in args.fonts.glob('Noto*'):
            if font.is_file():
                (app/font.name).symlink_to(font.resolve())
        for step in range(len(COLORS)):
            command = [args.binary, '--app', app, '--meditation', '--backend', args.backend,
                       '--budget-mib', '8', '--viewport', '200x104', '--dump', app/'frame',
                       '--run-ms', str(300 + step*180)]
            if step:
                (app/'touch').write_bytes(b''.join(packet(kind, x, y, 120 + 180*i + delay)
                    for i, (x, y) in enumerate(CLICKS[:step]) for kind, delay in [(0, 0), (2, 30)]))
                command.extend(['--timed-replay', app/'touch'])
            result = subprocess.run(command, capture_output=True, timeout=12)
            log = (result.stdout + result.stderr).decode()
            assert result.returncode == 0 and 'exceptions=0' in log, log
            assert 'SLOT_JOBS_PASSED' in log, log
            assert log.count('SLOT_HIT evening') == int(step >= 2), log
            frame = (app/'frame').read_bytes()
            verify(frame, step)
            if args.output:
                args.output.mkdir(parents=True, exist_ok=True)
                (args.output/f'{args.backend}-{step}.argb').write_bytes(frame)


if __name__ == '__main__':
    main()
