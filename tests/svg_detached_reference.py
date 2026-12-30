#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Local SVG queries: authored geometry, both backends, unmodified UA witnesses."""
import argparse
import json
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--native', type=Path, required=True)
p.add_argument('--assets', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--references', type=Path, required=True)
args = p.parse_args()
root = Path(__file__).resolve().parents[1]
source = root/'tests/svg_detached.js'
assert (args.references/'index.html').read_text() == '<!doctype html><body><script>'+source.read_text()+'</script>'
args.output.mkdir(parents=True, exist_ok=True)
references = {engine: json.loads((args.references/(engine+'.json')).read_text())['results'] for engine in ('blink', 'webkit')}
bounds = {'detached attributes', 'owner document rules', 'detached inline winner',
          'detached inheritance viewport', 'detached group local bounds', 'detached root transformed bounds',
          'detached inherited mutation', 'removed same geometry', 'detached use document reference',
          'detached symbol document reference', 'detached reference mutation', 'viewless document bounds',
          'adoption new style scope', 'fragment geometry'}
points = {'detached fill inside', 'detached stroke inside', 'viewless document fill', 'point getter adoption uses new document'}
identity = [1, 0, 0, 1, 0, 0]
def reason(row):
    name, value, expected = row['name'], row['value'], row['expected']
    if value == expected:
        return None
    if name in bounds and value == [0, 0, 0, 0]:
        return 'SVG2 8.10 retains non-rendered/detached object bounds; authored dimensions, inheritance and affine arithmetic define the expected result'
    if name in points and value is False:
        return 'SVG2 local predicate can resolve this detached geometry; browser skips detached/viewless shapes'
    if name == 'detached client boxes' and value == [0, identity, identity]:
        return 'SVG2 matrix algorithms return null for nodes outside the document; no client box is created'
    if name == 'viewless document matrix' and value == identity:
        return 'No associated view establishes an embedding coordinate system; Aster returns null'
    if name == 'detached snapshot' and value == [0, 0]:
        return 'Both queries resolve detached rect attributes; returned boxes remain independent snapshots'
    raise AssertionError(('unreviewed browser difference', row))

rows = []
for backend in ('roman','cairo','thorvg'):
    run = subprocess.run([str(args.native.resolve()), str(args.assets.resolve()), backend, str(source)],
                         capture_output=True, text=True, timeout=60)
    (args.output/(backend+'.log')).write_text(run.stdout+run.stderr)
    assert run.returncode == 0, run.stdout+run.stderr
    actual = json.loads(next(line.split('=', 1)[1] for line in run.stdout.splitlines() if line.startswith('ASTER_SVG_DETACHED=')))
    (args.output/(backend+'.json')).write_text(json.dumps(actual, indent=2))
    for row in actual:
        rows.append(dict(backend=backend, oracle='authored geometry', **row, passed=row['value'] == row['expected']))
    for engine, reference in references.items():
        assert len(reference) == len(actual)
        for a, b in zip(actual, reference):
            assert a['name'] == b['name'] and a['expected'] == b['expected']
            rows.append(dict(backend=backend, oracle=engine, name=a['name'], value=a['value'],
                             expected=b['value'], reviewed_difference=reason(b), passed=a['value'] == b['value']))
(args.output/'comparison.json').write_text(json.dumps(rows, indent=2))
failures = [r for r in rows if r['oracle'] == 'authored geometry' and not r['passed']]
differences = [r for r in rows if r['oracle'] != 'authored geometry' and not r['passed']]
(args.output/'browser-differences.json').write_text(json.dumps(differences, indent=2))
print(json.dumps(dict(cases=len(actual), comparisons=len(rows), failures=failures, browser_differences=len(differences))))
assert not failures
