#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run identical SVG mouse/key/multitouch replay in local and packaged apps."""
import argparse
import json
from host_memory import closed_memory_matches
import struct
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--binary', type=Path, required=True)
p.add_argument('--fixtures', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--window', action='store_true')
args = p.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
expected = [dict(left=left, right=right, revision=i, source=source) for i, (left, right, source) in enumerate(
    [(50, 150, 'ready'), (80, 150, 'mouse'), (85, 150, 'keyboard'), (85, 170, 'mouse'), (90, 170, 'touch'), (90, 175, 'touch')])]
reports = []
for backend in ('roman','cairo','thorvg'):
    images = []
    for source in ('app', 'app.astp'):
        name = backend+'-'+source
        target = args.output/(name+'.argb')
        command = [str(args.binary.resolve()), '--app', str((args.fixtures/source).resolve()), '--backend', backend,
                   '--budget-mib', '8', '--deny-network', '--frames', '3' if args.window else '1',
                   '--replay', str((args.fixtures/'actions.ainp').resolve()), '--dump', str(target.resolve())]
        if not args.window:
            command.append('--headless')
        run = subprocess.run(command, capture_output=True, text=True, timeout=60)
        states = [json.loads(line.split('=', 1)[1]) for line in run.stderr.splitlines() if line.startswith('SVG_INPUT_STATE=')]
        row = dict(backend=backend, source=source, command=command, returncode=run.returncode,
                   stdout=run.stdout, stderr=run.stderr, states=states)
        (args.output/(name+'.json')).write_text(json.dumps(row, indent=2))
        assert run.returncode == 0 and states == expected, row
        assert 'exceptions=0' in run.stdout and closed_memory_matches(run.stdout), row
        if args.window:
            assert 'video=' in run.stdout and 'video=headless' not in run.stdout and 'video=dummy' not in run.stdout, row
        images.append(target.read_bytes())
        assert len(images[-1]) == 800*480*4
        # State changes alone do not prove that the interactive graphics are
        # visible. Samples are well inside solid fills, away from AA edges.
        samples = {label:struct.unpack_from('<I', images[-1], 4*(y*800+x))[0] for label, x, y in
                   [('left', 204, 200), ('right', 374, 200), ('track', 100, 200), ('panel', 30, 120), ('page', 5, 5)]}
        assert samples['left'] in (0xff37b7bd, 0xffe99b42), samples
        assert samples['right'] in (0xff37b7bd, 0xffe99b42), samples
        assert samples['track'] == 0xffccd6e0 and samples['panel'] == 0xffffffff and samples['page'] == 0xfff3f5f9, samples
        row['pixel_samples'] = {key:hex(value) for key, value in samples.items()}
        reports.append(row)
    assert images[0] == images[1], 'directory and package rendering diverged'
(args.output/'results.json').write_text(json.dumps(reports, indent=2))
print(json.dumps(dict(passed=True, runs=len(reports), window=args.window,
                     replay='mouse drag, key movement, simultaneous independent touch drag and cancellation',
                     directory_package_pixels_equal=True)))
