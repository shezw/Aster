# Aster | Meditation verification of custom-drawn checkbox and radio appearance | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from number_edit import Inputs, fixture

W, H = 300, 200


def rgb(frame, x, y):
    i = (y * W + x) * 4
    return (frame[i + 2], frame[i + 1], frame[i])


def deviating(frame, x0, y0, w, h, expected):
    return sum(rgb(frame, x, y) != expected for y in range(y0, y0 + h) for x in range(x0, x0 + w))


def near_count(frame, x0, y0, w, h, expected, tol=24):
    er, eg, eb = expected
    return sum(
        abs(r - er) <= tol and abs(g - eg) <= tol and abs(b - eb) <= tol
        for y in range(y0, y0 + h)
        for x in range(x0, x0 + w)
        for r, g, b in (rgb(frame, x, y),)
    )


def outline_ring_count(frame, bx, by, bw, bh, bg=(255, 255, 255)):
    hits = 0
    for y in range(by - 2, by + bh + 2):
        for x in range(bx - 2, bx + bw + 2):
            if bx <= x < bx + bw and by <= y < by + bh:
                continue
            if rgb(frame, x, y) != bg:
                hits += 1
    return hits


def check(binary, fonts, backend, work):
    app = work / 'app'
    fixture(app, fonts)
    shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
    frames = work / 'frames'
    frames.mkdir(exist_ok=True)

    inp = Inputs()
    marks = {}

    def mark(name, fn_num):
        inp.key(f'F{fn_num}', 111 + fn_num)
        inp.time += 40
        marks[name] = inp.count
        inp.key('Shift', 16)

    # Initial frame & click -> uncheck -> recheck on custom checkbox & radio switch.
    mark('initial', 1)
    inp.click(26, 26)
    mark('checked-once', 2)
    inp.click(26, 26)
    mark('unchecked', 3)
    inp.click(26, 26)
    inp.click(106, 26)
    mark('rechecked', 4)

    # Dynamic appearance transitions & restoration on #dyn.
    mark('dyn-none', 5)
    mark('dyn-restored', 6)
    mark('dyn-webkit-class', 7)
    mark('dyn-class-auto', 8)

    # Indeterminate on appearance:none checkbox.
    mark('cb-indeterminate', 9)

    # Keyboard Tab + focus-visible + Space + ArrowLeft.
    mark('before-tab', 10)
    inp.key('Tab', 9)
    inp.key(' ', 32)
    inp.key('Tab', 9)
    inp.key('ArrowLeft', 37)
    mark('after-keys', 11)

    replay = work / 'input.ainp'
    replay.write_bytes(inp.stream)
    cmd = [
        str(binary), '--meditation', '--budget-mib', '8',
        '--app', str(app), '--backend', backend,
        '--viewport', f'{W}x{H}',
        '--run-ms', str(inp.time + 350),
        '--timed-replay', str(replay),
        '--replay-checkpoints', str(frames),
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    log = proc.stdout + proc.stderr
    assert proc.returncode == 0 and 'exceptions=0' in log and 'video=meditation ' in log, log

    stages = json.loads(next(line[10:] for line in log.splitlines() if line.startswith('CHOICEAPP ')))
    by_stage = {s['stage']: s for s in stages}
    assert by_stage['initial']['cb'] == [False, False, 'none', 'none'], by_stage['initial']
    assert by_stage['initial']['rad'] == [True, False, 'none'], by_stage['initial']
    assert by_stage['initial']['dyn'] == [True, 'auto', 'auto'], by_stage['initial']
    assert by_stage['initial']['ncb'] == [False, 'auto'], by_stage['initial']
    assert by_stage['initial']['num'] == 'auto', by_stage['initial']
    assert by_stage['checked-once']['cb'][0] is True
    assert by_stage['unchecked']['cb'][0] is False
    assert by_stage['rechecked']['cb'][0] is True and by_stage['rechecked']['rad'][:2] == [False, True]
    assert by_stage['dyn-none']['dyn'] == [True, 'none', 'none']
    assert by_stage['dyn-restored']['dyn'] == [True, 'auto', 'auto']
    assert by_stage['dyn-webkit-class']['dyn'] == [True, 'none', 'none']
    assert by_stage['dyn-class-auto']['dyn'] == [True, 'auto', 'auto']
    assert by_stage['cb-indeterminate']['cb'][:2] == [True, True]
    assert by_stage['after-keys']['cb'][0] is False
    assert by_stage['after-keys']['rad'][:2] == [True, False]
    assert by_stage['after-keys']['active'] == 'r1' and by_stage['after-keys']['focusVisible'] is True
    assert by_stage['after-keys']['submitted'] == 1

    UNCHECKED = (0x27, 0x63, 0x50)
    CHECKED = (0x96, 0x42, 0x62)
    INDET = (0x4b, 0x5d, 0x8c)
    WHITE = (255, 255, 255)
    CELADON = (0x2f, 0x69, 0x73)
    PORCELAIN = (0xfd, 0xfd, 0xfc)
    JADE = (0x6e, 0xb0, 0xbc)
    TENMOKU = (0x14, 0x17, 0x16)

    def frame(name):
        raw = (frames / f'{marks[name]}.argb').read_bytes()
        assert len(raw) == W * H * 4
        return raw

    f0 = frame('initial')
    assert deviating(f0, 16, 16, 20, 20, UNCHECKED) == 0, backend
    assert deviating(f0, 56, 16, 20, 20, CHECKED) == 0, backend
    assert deviating(f0, 96, 16, 20, 20, UNCHECKED) == 0, backend
    # Minimal appearance:none checked checkbox stays pure page white (zero native teal/checkmark leak).
    assert deviating(f0, 136, 16, 20, 20, WHITE) == 0, backend
    # #dyn starts native (auto).
    assert near_count(f0, 174, 14, 24, 24, CELADON, 18) > 200, backend
    assert near_count(f0, 174, 14, 24, 24, PORCELAIN, 32) > 20, backend
    # Light & Dark native controls + accent-color + disabled + dark appearance:none.
    assert rgb(f0, 20, 72) == PORCELAIN
    assert rgb(f0, 50, 72) == PORCELAIN and rgb(f0, 42, 64) == WHITE
    assert near_count(f0, 74, 66, 12, 12, (0xc6, 0x3d, 0x30), 18) > 40
    dis_px = rgb(f0, 105, 67)
    assert dis_px != WHITE and dis_px != CELADON and dis_px[0] > CELADON[0] + 40
    assert rgb(f0, 20, 124) == (0x1d, 0x22, 0x20)
    assert near_count(f0, 44, 118, 12, 12, JADE, 18) > 40
    assert near_count(f0, 44, 118, 12, 12, TENMOKU, 36) > 8
    assert rgb(f0, 80, 124) == TENMOKU
    assert deviating(f0, 116, 116, 20, 20, CHECKED) == 0

    f_once = frame('checked-once')
    assert deviating(f_once, 16, 16, 20, 20, CHECKED) == 0, backend

    f_un = frame('unchecked')
    assert deviating(f_un, 16, 16, 20, 20, UNCHECKED) == 0, backend

    f_re = frame('rechecked')
    assert deviating(f_re, 16, 16, 20, 20, CHECKED) == 0, backend
    assert deviating(f_re, 56, 16, 20, 20, UNCHECKED) == 0, backend
    assert deviating(f_re, 96, 16, 20, 20, CHECKED) == 0, backend

    f_dn = frame('dyn-none')
    assert deviating(f_dn, 176, 16, 20, 20, CHECKED) == 0, backend

    f_dr = frame('dyn-restored')
    assert near_count(f_dr, 174, 14, 24, 24, CELADON, 18) > 200, backend
    assert near_count(f_dr, 174, 14, 24, 24, PORCELAIN, 32) > 20, backend

    f_dw = frame('dyn-webkit-class')
    assert deviating(f_dw, 176, 16, 20, 20, CHECKED) == 0, backend

    f_da = frame('dyn-class-auto')
    assert near_count(f_da, 174, 14, 24, 24, CELADON, 18) > 200, backend

    f_ind = frame('cb-indeterminate')
    assert deviating(f_ind, 16, 16, 20, 20, INDET) == 0, backend

    f_keys = frame('after-keys')
    assert deviating(f_keys, 16, 16, 20, 20, UNCHECKED) == 0, backend
    assert deviating(f_keys, 56, 16, 20, 20, CHECKED) == 0, backend
    assert deviating(f_keys, 96, 16, 20, 20, UNCHECKED) == 0, backend
    assert outline_ring_count(f_keys, 52, 12, 28, 28, WHITE) > 80, backend

    print(f'{backend}: 11 meditation checkpoints, 8 MiB budget, 400/400 pure center pixels and dynamic restoration passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend', choices=['roman','cairo','thorvg'])
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        check(args.binary.resolve(), args.fonts.resolve(), args.backend, args.output or Path(tmp))
