# Aster | JS updates, submitted control values and painted glyphs | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from number_edit import Inputs, fixture

WIDTH, HEIGHT = 530, 290
EXPECTED = ['2028-03-01', '1969-12', '2021-W01', '00:00:00.125', '1970-01-01T00:00']


def field_pixels(frame, x, y):
    return b''.join(frame[(row * WIDTH + x) * 4:(row * WIDTH + x + 234) * 4]
                    for row in range(y, y + 28))


def verify(binary, fonts, backend, work, export):
    app = work / 'app'
    fixture(app, fonts)
    shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
    input_events = Inputs()
    input_events.time = 250
    input_events.click(70, 260)
    replay = work / 'input.ainp'
    replay.write_bytes(input_events.stream)
    frames = work / 'frames'
    frames.mkdir()
    proc = subprocess.run([binary, '--meditation', '--app', app, '--backend', backend,
                           '--viewport', f'{WIDTH}x{HEIGHT}', '--budget-mib', 'unlimited',
                           '--run-ms', '750', '--timed-replay', replay, '--replay-checkpoints', frames],
                          capture_output=True, text=True, timeout=30)
    log = proc.stdout + '\n' + proc.stderr
    assert proc.returncode == 0 and 'video=meditation ' in log and 'exceptions=0 ' in log, log
    result, = [json.loads(line[10:]) for line in log.splitlines() if line.startswith('DEPARTURE ')]
    assert result == dict(values=EXPECTED, edits=0, valid=True, trusted=True,
                          epoch='2028-03-01T00:00:00.000Z'), result
    before, after = [(frames / f'{index}.argb').read_bytes() for index in (0, input_events.count)]
    for i in range(len(EXPECTED)):
        y = 72 + 34 * i
        expected = field_pixels(after, 272, y)
        assert len(set(expected)) > 4 and expected == field_pixels(before, 272, y)
        assert field_pixels(before, 12, y) != expected, (i, 'control already matches before applying')
        assert field_pixels(after, 12, y) == expected, (i, 'wrong rendered value')
    if export:
        from PIL import Image
        export.mkdir(parents=True, exist_ok=True)
        for label, raw in [('before', before), ('after', after)]:
            Image.frombytes('RGB', (WIDTH, HEIGHT), raw, 'raw', 'BGRX').save(export / f'{label}.png')
        (export / 'result.json').write_text(json.dumps(result, indent=2)+'\n')
    print(backend, '5 script updates and static pixel references, 1 native submit, 0 edit events')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend', choices=['roman','cairo','thorvg'])
    parser.add_argument('--export', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as work:
        verify(args.binary.resolve(), args.fonts.resolve(), args.backend, Path(work), args.export)
