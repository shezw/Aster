#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""SVG local point predicates: authored geometric/IDL expectations and UA witnesses."""
import argparse
import json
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
comparisons = []
witnesses = {}
def reviewed(engine, row):
    name, actual, expected = row['name'], row['value'], row['expected']
    if actual == expected:
        return None
    if name == 'visual independence display' and actual == [False, False]:
        return 'SVG2 4.4.3 geometric queries can resolve connected non-rendered shapes; Blink source explicitly leaves display:none support TODO'
    if name.endswith(('detached boundary', 'getter adoption')) and actual is False:
        return 'Aster resolves detached geometry through the shared style/path query; the origin is on this rectangle boundary. Current browsers skip detached/viewless local geometry'
    zero_rect = {'zero rect', 'zero rect stroke inside', 'zero rect height', 'zero rect height inside',
                 'zero rect rounded', 'zero rect CSS', 'zero rect hidden', 'zero rect both round', 'zero rect both square'}
    base = name.removesuffix(' painted')
    if base in zero_rect and actual == [False, False] and expected == [False, True]:
        if engine == 'webkit' or base in ('zero rect hidden', 'zero rect both round', 'zero rect both square'):
            return 'SVG2 rect equivalent path remains queryable when rendering is disabled; midpoint distances and paired zero-length path/cap witnesses distinguish geometric stroke from render eligibility'
    if name in ('zero stroke width', 'zero stroke width painted') and actual == [True, True]:
        return 'SVG2 13.5.7 starts with an empty stroke shape and only adds geometry when stroke-width > 0'
    if name in ('move only', 'move only painted') and engine == 'webkit' and actual == [True, False]:
        return 'Move-only path has no drawn segment or enclosed area; Blink and shared path oracle agree with false'
    no_paint = {'visual independence no paint', 'circle cardinal', 'circle outer', 'ellipse',
                'line interior stroke', 'line round beyond', 'line square corner', 'zero line round',
                'polygon closed stroke', 'curve stroke', 'zero closed path', 'percent stroke',
                'zero rect round equivalent path', 'zero rect square equivalent path'}
    if engine == 'webkit' and name in no_paint and actual == [expected[0], False]:
        return 'SVG2 point-in-stroke is independent of stroke paint; paired explicit-stroke cases also captured'
    raise AssertionError(f'Unreviewed {engine} difference: {row}')

if args.references:
    # Never apply stale browser outputs to a different script.
    assert (args.references/'index.html').read_text() == '<!doctype html><body><script>'+(root/'tests/svg_points.js').read_text()+'</script>'
    for engine in ('blink', 'webkit'):
        witnesses[engine] = json.loads((args.references/(engine+'.json')).read_text())['results']

for backend in args.backend or ('cairo', 'thorvg'):
    run = subprocess.run([str(args.native.resolve()), str(args.assets.resolve()), backend,
                          str(root/'tests/svg_points.js')], capture_output=True, text=True, timeout=60)
    (args.output/(backend+'.log')).write_text(run.stdout+run.stderr)
    assert run.returncode == 0, run.stdout+run.stderr
    native = json.loads(next(x.split('=', 1)[1] for x in run.stdout.splitlines() if x.startswith('ASTER_SVG_POINTS=')))
    (args.output/(backend+'.json')).write_text(json.dumps(native, indent=2))
    for row in native:
        comparisons.append(dict(backend=backend, oracle='authored geometry / Web IDL', **row,
                                passed=row['expected'] == row['value']))
    for engine, witness in witnesses.items():
        assert len(native) == len(witness)
        for a, b in zip(native, witness):
            assert a['name'] == b['name'] and a['expected'] == b['expected']
            # Keep each browser discrepancy; the authored expectation is not
            # replaced with whichever browser happens to agree with native.
            comparisons.append(dict(backend=backend, oracle=engine, name=a['name'],
                                    value=a['value'], expected=b['value'],
                                    reviewed_difference=reviewed(engine, b),
                                    passed=a['value'] == b['value']))
(args.output/'comparison.json').write_text(json.dumps(comparisons, indent=2))
failures = [r for r in comparisons if r['oracle'] == 'authored geometry / Web IDL' and not r['passed']]
browser_differences = [r for r in comparisons if r['oracle'] != 'authored geometry / Web IDL' and not r['passed']]
(args.output/'browser-differences.json').write_text(json.dumps(browser_differences, indent=2))
print(json.dumps(dict(comparisons=len(comparisons), failures=failures, browser_differences=len(browser_differences))))
assert not failures, 'SVG point geometry or binding mismatch'
