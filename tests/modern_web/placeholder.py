# Aster | Placeholder selector, glyphs and floating label on the presented surface
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet, text_packet


def check(binary, fonts, backend, work):
    app = work / 'app'
    frames = work / 'frames'
    app.mkdir(parents=True, exist_ok=True)
    frames.mkdir(exist_ok=True)
    for font in fonts.glob('Noto*'):
        target = app / font.name
        if not target.exists():
            target.symlink_to(font.resolve())
    shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
    events = work / 'input'
    events.write_bytes(packet(1, 1, 1, 0) + packet(0, 48, 23, 100) + packet(2, 48, 23, 145)
                       + packet(0, 48, 23, 182) + packet(2, 48, 23, 206)
                       + text_packet('MMMM', 240) + packet(0, 251, 75, 360) + packet(2, 251, 75, 405))
    proc = subprocess.run([binary, '--meditation', '--backend', backend, '--viewport', '320x120',
                           '--app', app, '--run-ms', '580', '--timed-replay', events,
                           '--replay-checkpoints', frames], text=True, capture_output=True, timeout=20)
    log = proc.stdout + proc.stderr
    assert proc.returncode == 0 and 'exceptions=0' in log and 'video=meditation ' in log, log

    def observation(prefix):
        return json.loads(next(line[len(prefix):] for line in log.splitlines() if line.startswith(prefix)))

    observed = observation('PLACEHOLDER ')
    green = 'rgb(19, 115, 65)'
    supported = {'text', 'search', 'url', 'tel', 'email', 'password', 'number'}
    types = {name: name in supported for name in supported | {'date', 'hidden', 'checkbox', 'range', 'button'}}
    assert observed == dict(rows=[[True, 30, green], [False, 8, green], [True, 30, green]],
                            types=types, area=[True, False, True], missing=False,
                            changed=[False, True, False, True, True, True], size='24px'), observed
    native = observation('NATIVE ')
    assert native == [['', True, True, 8], ['MMMM', False, True, 8], ['', True, False, 30]], native
    for index, state in [(1, 'idle'), (3, 'focused'), (6, 'typed'), (8, 'idle')]:
        frame = (frames / f'{index}.argb').read_bytes()
        assert len(frame) == 320 * 120 * 4

        def rgb(x, y):
            start = 4 * (320 * y + x)
            return tuple(frame[start:start + 3][::-1])

        label = (19, 93, 119)
        assert (rgb(230, 32) == label) == (state == 'idle'), (backend, state, 'label')
        assert (rgb(230, 10) == label) == (state != 'idle'), (backend, state, 'raised label')
        pixels = [rgb(x, y) for y in range(5, 45) for x in range(10, 212)]
        ink, background, value = (19, 115, 65), (225, 246, 210), (145, 52, 50)
        if state == 'idle':
            assert pixels.count(ink) > 60 and pixels.count(background) > 1200
            assert all(rgb(x, y) != ink for y in range(5, 45) for x in range(12, 80))
            assert value not in pixels
        else:
            assert ink not in pixels and background not in pixels
            # A focused empty editor still paints its narrow caret.
            value_width = len({x for x in range(10, 212) if any(rgb(x, y) == value for y in range(5, 45))})
            assert (1 <= value_width <= 2 if state == 'focused' else value_width > 4), (state, value_width)
        # The second field stays unfocused. Its translucent blue glyphs blend into white.
        assert sum(125 <= r < 175 and b-r > 50 and r < g < b for r,g,b in
                   (rgb(x,y) for y in range(58,100) for x in range(10,145))) > 20
    print(f'{backend}: live placeholder selectors, input, reset, caret and four painted states passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend', choices=('roman','cairo','thorvg'))
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        check(args.binary.resolve(), args.fonts, args.backend, args.output or Path(tmp))
