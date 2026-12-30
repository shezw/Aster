# Aster | Verify submitted form events and native or authored feedback | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from govuk_task import packet

EXPECTED = dict(pattern=True, regexp=True, interfaces=True, newlines="a\nb\nc\0d\ud800", brand=3, disabled=True,
                reset=True, adopt=True, flags=True, decimal=True, clock=True, email=True,
                form="false|outside:false:true,inside:false:true,outside:false:true,inside:false:true|1")


def rgb(frame, x, y):
    start = (y * 300 + x) * 4
    return frame[start:start + 3][::-1].hex()


def run(binary, fonts, backend, work):
    app = work / 'app'
    app.mkdir(parents=True, exist_ok=True)
    for font in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
        path = app / font
        if not path.exists():
            path.symlink_to((fonts / font).resolve())
    taps = work / 'taps'
    events = [(1, 1, 1, 0), (0, 48, 126, 120), (2, 48, 126, 160), (0, 143, 126, 290),
              (2, 143, 126, 330), (0, 48, 126, 500), (2, 48, 126, 550)]
    taps.write_bytes(b''.join(packet(*e) for e in events))
    for mode in ('index', 'native', 'check', 'report', 'pattern'):
        entry = mode + '.html'
        shutil.copyfile(Path(__file__).with_suffix('.html'), app / entry)
        captures = work / mode
        captures.mkdir(exist_ok=True)
        cmd = [binary, '--app', app, '--entry', entry, '--meditation', '--backend', backend,
               '--viewport', '300x290', '--run-ms', '700', '--timed-replay', taps,
               '--replay-checkpoints', captures]
        proc = subprocess.run(cmd, text=True, capture_output=True, timeout=20)
        log = proc.stdout + proc.stderr
        (captures / 'result.log').write_text(log)
        assert proc.returncode == 0 and 'exceptions=0' in log and 'video=meditation' in log, log
        checks = json.loads(next(line[11:] for line in log.splitlines() if line.startswith('CONSTRAINT ')))
        assert checks == EXPECTED, checks
        events_seen = [line for line in log.splitlines() if line.startswith(('invalid ', 'reserved '))]
        message = 'Choose H and one digit.' if mode == 'pattern' else 'Seat G7 is taken'
        assert events_seen == ['invalid '+message, 'reserved H3'], (mode, events_seen)
        for index in (1, 3, 5, 7):
            frame = (captures / f'{index}.argb').read_bytes()
            assert len(frame) == 300 * 290 * 4
            author_feedback = mode == 'index' and index in (3, 5)
            state = '206746' if index == 7 else '962f41' if author_feedback else 'dce4e9'
            assert rgb(frame, 225, 178) == state, (backend, mode, index, state)
            notice = mode in ('native', 'report', 'pattern') and index == 3
            assert rgb(frame, 120, 230) == ('fdfdfc' if notice else 'ffffff'), (backend, mode, index, rgb(frame, 120, 230))
            if notice:
                # Validation notice avoids covering #seat at the top and uses Porcelain warning styling.
                assert rgb(frame, 150, 220) == 'd98a2b', (backend, mode, rgb(frame, 150, 220))
                assert rgb(frame, 100, 76) == 'fdfdfc', (backend, mode, 'invalid input occluded')
                # Check actual ink in the message, excluding its frame, badge and Close button.
                ink = sum(max(frame[(y*300+x)*4:(y*300+x)*4+3]) < 155
                          for y in range(230, 266) for x in range(56, 235))
                assert ink > 120, (backend, mode, ink)
            if index == 3 and mode in ('index', 'native', 'pattern'):
                # Failed submission marks #seat :user-invalid with Porcelain vermilion border.
                assert rgb(frame, 100, 62) == 'c63d30', (backend, mode, rgb(frame, 100, 62))
    print(f'{backend}: 5 validation routes, 20 presented frames, custom state and event checks passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend', choices=['roman','cairo','thorvg'])
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        run(args.binary.resolve(), args.fonts, args.backend, args.output or Path(tmp))
