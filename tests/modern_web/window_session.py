# Aster | Inspect a live public task through its Linux test window | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run under a private Xvfb display. Read one JSON action per line from stdin."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time

from PIL import ImageGrab


VIEWPORT = (1366, 768)


def find_window(process):
    deadline = time.monotonic() + 45
    while process.poll() is None and time.monotonic() < deadline:
        found = subprocess.run(
            ['xdotool', 'search', '--onlyvisible', '--pid', str(process.pid)],
            text=True, capture_output=True,
        )
        if found.returncode == 0 and found.stdout.strip():
            return found.stdout.splitlines()[0]
        time.sleep(.1)
    raise RuntimeError('Aster did not present a window. See host.log.')


def xdo(*parts):
    return subprocess.check_output(['xdotool', *map(str, parts)], text=True).strip()


def apply_action(action, window, output):
    op, *values = action
    if op in ('click', 'wheel'):
        x, y = values[:2]
        if not (0 <= x < VIEWPORT[0] and 0 <= y < VIEWPORT[1]):
            raise ValueError('Coordinates outside test window')
        xdo('mousemove', '--window', window, x, y)
        if op == 'click':
            xdo('click', 1)
        else:
            ticks = int(values[2])
            if ticks:
                xdo('click', '--repeat', abs(ticks), '--delay', 75, 5 if ticks > 0 else 4)
    elif op == 'key':
        xdo('key', '--clearmodifiers', values[0])
    elif op == 'frame':
        name = values[0]
        if not name.replace('-', '').isalnum():
            raise ValueError('Invalid frame name')
        geometry = dict(row.split('=', 1) for row in xdo('getwindowgeometry', '--shell', window).splitlines())
        x, y, width, height = (int(geometry[k]) for k in ('X', 'Y', 'WIDTH', 'HEIGHT'))
        if (width, height) != VIEWPORT:
            raise RuntimeError('Unexpected window dimensions')
        image = ImageGrab.grab((x, y, x+width, y+height), xdisplay=os.environ['DISPLAY'])
        image.save(output / (name + '.png'))
    else:
        raise ValueError('Unknown window action: ' + op)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('binary', 'app', 'ca', 'output'):
        parser.add_argument(key, type=Path)
    parser.add_argument('url')
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), default='cairo')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, SDL_VIDEODRIVER='x11', SDL_FRAMEBUFFER_ACCELERATION='0')
    cmd = [
        args.binary, '--app', args.app, '--entry', args.url, '--ca', args.ca,
        '--backend', args.backend, '--viewport', '1366x768', '--budget-mib', 'unlimited',
        '--deny-remote-local', '--trace-navigation', '--record', args.output / 'input.ainp', '--escape-quit',
    ]
    with (args.output / 'host.log').open('w') as log, (args.output / 'actions.jsonl').open('w') as journal:
        with subprocess.Popen(cmd, env=env, stdout=log, stderr=log) as proc:
            try:
                start = time.monotonic()
                window = find_window(proc)
                xdo('windowfocus', '--sync', window)
                print('ready', flush=True)
                for line in sys.stdin:
                    action = json.loads(line)
                    if proc.poll() is not None:
                        raise RuntimeError('Aster exited during input. See host.log.')
                    if action == ['end']:
                        break
                    apply_action(action, window, args.output)
                    journal.write(json.dumps({'ms': round((time.monotonic()-start)*1000), 'action': action}) + '\n')
                    journal.flush()
                    print('ok', action, flush=True)
                xdo('key', 'Escape')
                result = proc.wait(timeout=10)
                print('host exit', result, 'see host.log for page exceptions and cleanup counters', flush=True)
                return result
            finally:
                if proc.poll() is None:
                    proc.terminate()


if __name__ == '__main__':
    raise SystemExit(main())
