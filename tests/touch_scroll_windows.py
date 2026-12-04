# Aster | A S T E R | 2026-11-20
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay two contacts and a native scrollbar drag in the desktop scroll-view."""
import argparse
import itertools
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile


def contact(kind, pointer, x, y, touch=True):
    record = bytearray(156)
    record[:4] = b'AIN1'
    struct.pack_into('<II', record, 4, len(record), kind)
    struct.pack_into('<QIIiff', record, 24, pointer, int(touch), int(kind < 2),
                     -1 if kind == 1 else 0, x, y)
    if kind < 2:
        struct.pack_into('<f', record, 60, .5)
    return record


def run(host, fonts, output):
    tests = Path(__file__).resolve().parent
    rows = []
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        source = root / 'source'
        shutil.copytree(tests.parent / 'examples' / 'scroll-view', source)
        with (source / 'app.js').open('a') as script:
            script.write("""
let cancellations=0, clicks=0;
document.addEventListener('pointercancel', e => { if(e.isTrusted) cancellations++; });
document.addEventListener('click', () => clicks++);
for (const panel of [left,right]) panel.addEventListener('scrollend', () =>
    console.log('PAN='+JSON.stringify([panel.id,left.scrollTop,right.scrollTop,cancellations,clicks])));
const frame=left.getBoundingClientRect();
console.log('BOX='+JSON.stringify([frame.x+left.clientLeft,frame.y+left.clientTop,
    left.clientWidth,left.clientHeight,left.scrollHeight]));
""")
        subprocess.run([sys.executable, str(tests / 'make_view_fixtures.py'),
                        str(root), str(source), str(fonts)], check=True)
        events = [(0, 1, 165, 250), (0, 2, 500, 250),
                  (1, 1, 165, 220), (1, 2, 500, 205),
                  (2, 1, 165, 216), (2, 2, 500, 200)]
        # Read actual layout once so the sample can change title, padding or fonts.
        probe = subprocess.run([str(host.resolve()), '--app', str(root/'app'), '--backend', 'cairo',
                                '--headless', '--frames', '1'], text=True, capture_output=True, check=True)
        box, = [json.loads(line[4:]) for line in probe.stderr.splitlines() if line.startswith('BOX=')]
        x,y,width,height,extent = box
        maximum = extent-height
        along = y + 2 + (height-4)*(166+height*.5)/extent
        events += [(0, 3, x+width-5, along, False), (1, 3, x+width+40, y+height+30, False),
                   (2, 3, x+width+40, y+height+30, False)]
        replay = root / 'gestures.ainp'
        replay.write_bytes(b''.join(contact(*event) for event in events))
        for backend, app in itertools.product(('cairo', 'thorvg'), ('app', 'app.astp')):
            trial = subprocess.run([str(host.resolve()), '--app', str(root / app),
                                    '--backend', backend, '--frames', '4', '--replay', str(replay)],
                                   capture_output=True, text=True, timeout=45)
            seen = [json.loads(line[4:]) for line in trial.stderr.splitlines() if line.startswith('PAN=')]
            # Initialization itself scrolls both lists. The two end events
            # after pointer cancellation must each describe the right owner.
            completed = [row for row in seen if row[3]]
            expected = [['left', 166, 265, 2, 0], ['right', 166, 270, 2, 0], ['left', maximum, 270, 2, 0]]
            if (trial.returncode or 'status=ok exceptions=0' not in trial.stdout or
                    'video=headless' in trial.stdout or completed != expected):
                raise RuntimeError(f'{backend} {app}: {trial.stdout} {trial.stderr}')
            rows.append(dict(backend=backend, app=app, events=completed, host=trial.stdout.strip()))
    output.write_text(json.dumps(rows, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('host', 'fonts', 'output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    run(args.host, args.fonts, args.output)
