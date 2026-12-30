#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare the exact Canvas corpus against real WebKit/Blink witnesses."""
import argparse
import json
import math
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--native', type=Path, required=True)
p.add_argument('--assets', type=Path, required=True)
p.add_argument('--references', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--backend', choices=['roman','cairo','thorvg'], action='append')
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
source = root / 'tests/canvas_web.js'
assert (a.references/'reference.html').read_text() == '<!doctype html><body><script>'+source.read_text()+'</script>'
witnesses = {engine: json.loads((a.references/(engine+'-final.json')).read_text()) for engine in ('webkit', 'blink')}
for engine, value in witnesses.items():
    assert not value['results']['errors'], (engine, value)
a.output.mkdir(parents=True, exist_ok=True)
results = []
for backend in a.backend or ('cairo', 'thorvg'):
    path = a.output/(backend+'.json')
    command = [str(a.native.resolve()), str(a.assets.resolve()), backend, str(source), str(path.resolve())]
    run = subprocess.run(command, capture_output=True, text=True, timeout=60)
    (a.output/(backend+'.log')).write_text(run.stdout+run.stderr)
    assert run.returncode == 0, run.stdout+run.stderr
    actual = json.loads(path.read_text())
    assert not actual['errors'], actual
    for engine, value in witnesses.items():
        expected = value['results']
        assert actual['dimensions'] == expected['dimensions'], (backend, engine, 'dimensions')
        assert len(actual['matrix']) == len(expected['matrix']) == 6
        assert all(math.isclose(x, y, rel_tol=1e-12, abs_tol=1e-12) for x, y in zip(actual['matrix'], expected['matrix'])), (backend, engine, 'matrix')
        assert len(actual['pixels']) == len(expected['pixels']) == 12
        error = max(abs(x-y) for row, want in zip(actual['pixels'], expected['pixels']) for x, y in zip(row, want))
        assert error <= 1, (backend, engine, 'pixels', error)
        results.append(dict(backend=backend, engine=engine, userAgent=value['userAgent'], pixel_channel_error=error, passed=True))
(a.output/'comparison.json').write_text(json.dumps(results, indent=2)+'\n')
print(json.dumps(dict(passed=True, comparisons=results)))
