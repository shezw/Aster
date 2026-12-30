#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay independent browser SVG value-object observations against both backends."""
import argparse
import json
import math
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--native', type=Path, required=True)
p.add_argument('--assets', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--references', type=Path)
p.add_argument('--backend', choices=['roman','cairo','thorvg'], action='append')
args = p.parse_args()
root = Path(__file__).resolve().parents[1]
args.output.mkdir(parents=True, exist_ok=True)
witnesses = {'blink': json.loads((root/'tests/svg_values_expected.json').read_text())['results']}
if args.references:
    for name in ('blink', 'webkit'):
        witnesses[name] = json.loads((args.references/(name+'.json')).read_text())['results']

def near(a, b):
    if isinstance(a, (int, float)) and isinstance(b, (int, float)):
        return math.isclose(a, b, rel_tol=1e-12, abs_tol=1e-6)
    if isinstance(a, list) and isinstance(b, list):
        return len(a) == len(b) and all(near(x, y) for x, y in zip(a, b))
    return a == b

comparisons = []
for backend in args.backend or ('cairo', 'thorvg'):
    run = subprocess.run([str(args.native.resolve()), str(args.assets.resolve()), backend,
                          str(root/'tests/svg_values.js')], text=True, capture_output=True, timeout=60)
    (args.output/(backend+'.log')).write_text(run.stdout+run.stderr)
    assert run.returncode == 0, run.stdout+run.stderr
    native = json.loads(next(x.split('=', 1)[1] for x in run.stdout.splitlines() if x.startswith('ASTER_SVG_VALUES=')))
    for engine, expected in witnesses.items():
        assert len(native) == len(expected)
        for a, b in zip(native, expected):
            assert a['name'] == b['name']
            value = b['value']
            known = None
            if engine == 'webkit' and b['name'] in ('zero x vector', 'zero y vector'):
                assert value == {'error': 'TypeError'}
                value = {'error': 'InvalidAccessError'}
                known = 'SVG 1.1 SVGMatrix.rotateFromVector zero component: InvalidAccessError; Blink agrees'
            comparisons.append(dict(backend=backend, engine=engine, case=a['name'], actual=a['value'],
                                    expected=value, original_browser_value=b['value'],
                                    reviewed_difference=known, passed=near(a['value'], value)))
(args.output/'comparison.json').write_text(json.dumps(comparisons, indent=2))
failures = [row for row in comparisons if not row['passed']]
print(json.dumps(dict(comparisons=len(comparisons), failures=failures)))
assert not failures, 'SVG value-object behavior mismatch'
