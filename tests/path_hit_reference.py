#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare path-local fill/stroke predicates to real WebKit and Blink Canvas."""
import argparse
import json
from pathlib import Path
import random
import subprocess
import time
from bezier_distance import cubic_distance, validate

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--chrome', required=True)
p.add_argument('--webkit', type=Path, required=True)
p.add_argument('--native', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--reuse-browser', type=Path)
args = p.parse_args()
validate()
args.output.mkdir(parents=True, exist_ok=True)
M, L, C, Z = 0, 1, 2, 3
rect = [[M, 10, 10], [L, 70, 10], [L, 70, 60], [L, 10, 60], [Z]]
paths = {
    'rectangle': rect,
    'open-triangle': [[M, 10, 10], [L, 70, 10], [L, 50, 60]],
    'hole': rect+[[M, 20, 20], [L, 60, 20], [L, 60, 50], [L, 20, 50], [Z]],
    'opposite-hole': rect+[[M, 20, 20], [L, 20, 50], [L, 60, 50], [L, 60, 20], [Z]],
    'crossing': [[M, 10, 10], [L, 70, 60], [L, 70, 10], [L, 10, 60], [Z]],
    'line': [[M, 20, 30], [L, 60, 30]],
    'zero-line': [[M, 20, 30], [L, 20, 30]],
    'move-only': [[M, 20, 30]],
    'zero-closed': [[M, 20, 30], [L, 20, 30], [Z]],
    'move-closed': [[M, 20, 30], [Z]],
    'backtracking': [[M, 20, 30], [L, 60, 30], [L, 20, 30]],
    'cubic-backtracking': [[M, 20, 30], [C, 90, 30, -20, 30, 50, 30]],
    'cubic-loop': [[M, 40, 40], [C, 100, -30, -20, -30, 40, 40]],
    'cubic-closed': [[M, 10, 60], [C, 10, -20, 80, -20, 80, 60], [Z]],
    'cubic-inflection': [[M, 10, 50], [C, 20, -60, 70, 120, 80, 10]],
    'cubic-cusp': [[M, 20, 50], [C, 60, -10, 60, -10, 20, 50]],
    'curve-join': [[M, 10, 60], [C, 10, 10, 30, 10, 40, 40], [L, 75, 10]],
    'tight-miter': [[M, 10, 60], [L, 40, 0], [L, 45, 60]],
    'after-close': rect+[[L, 90, 90]],
    'multiple-moves': [[M, 5, 5], [M, 10, 10], [L, 20, 20], [M, 50, 50], [L, 80, 50]],
}
rng = random.Random(7218)
# Exact boundary/degenerate samples alongside reproducible off-grid coverage.
points = [[x, y] for x in range(0, 101, 2) for y in range(-10, 101, 2)]
points += [[rng.uniform(-10, 110), rng.uniform(-20, 110)] for _ in range(3000)]
cases = []
for name, commands in paths.items():
    for cap, join in [(0, 0), (1, 1), (2, 2)]:
        cases.append(dict(name=f'{name}-{cap}-{join}', commands=commands, cap=cap, join=join,
                          rule=0, width=10, miter=4))
cases += [dict(name='hole-evenodd', commands=paths['hole'], cap=0, join=0, rule=1, width=10, miter=4),
          dict(name='limited-miter', commands=paths['tight-miter'], cap=0, join=0, rule=0, width=10, miter=1)]
script = '''
const ctx=document.createElement('canvas').getContext('2d');
const ns='http://www.w3.org/2000/svg',svg=document.createElementNS(ns,'svg');
document.body.append(svg);
globalThis.__wptResults=cases.map(c=>{
 const path=new Path2D();for(const [op,...v] of c.commands){
  if(op===0)path.moveTo(...v);else if(op===1)path.lineTo(...v);
  else if(op===2)path.bezierCurveTo(...v);else path.closePath();
 }
 ctx.lineWidth=c.width;ctx.miterLimit=c.miter;
 ctx.lineCap=['butt','round','square'][c.cap];ctx.lineJoin=['miter','round','bevel'][c.join];
 const shape=document.createElementNS(ns,'path');
 shape.setAttribute('d',c.commands.map(([op,...v])=>['M','L','C','Z'][op]+v.join(' ')).join(' '));
 shape.style.cssText=`fill:red;stroke:blue;stroke-width:${c.width};stroke-miterlimit:${c.miter};stroke-linecap:${ctx.lineCap};stroke-linejoin:${ctx.lineJoin};fill-rule:${c.rule?'evenodd':'nonzero'}`;
 svg.append(shape);
 const result={fill:points.map(([x,y])=>ctx.isPointInPath(path,x,y,c.rule?'evenodd':'nonzero')?'1':'0').join(''),
         stroke:points.map(([x,y])=>ctx.isPointInStroke(path,x,y)?'1':'0').join(''),
         svgFill:points.map(([x,y])=>shape.isPointInFill(new DOMPoint(x,y))?'1':'0').join(''),
         svgStroke:points.map(([x,y])=>shape.isPointInStroke(new DOMPoint(x,y))?'1':'0').join('')};
 shape.remove();return result;
});globalThis.__wptFinished=true;
'''
html = args.output/'reference.html'
html.write_text('<!doctype html><body><script>const cases='+json.dumps(cases)+';const points='+json.dumps(points)+';'+script+'</script>')
(args.output/'cases.json').write_text(json.dumps(dict(cases=cases, points=points)))
captured = {}
for engine, command in {
    'blink': ['node', str(root/'tools/chromium_reference.mjs'), args.chrome, html.resolve().as_uri()],
    'webkit': [str(args.webkit.resolve()), html.resolve().as_uri()],
}.items():
    if args.reuse_browser:
        assert json.loads((args.reuse_browser/'cases.json').read_text()) == dict(cases=cases, points=points)
        data = json.loads((args.reuse_browser/(engine+'.json')).read_text())
        assert all('svgFill' in row and 'svgStroke' in row for row in data['results'])
        (args.output/(engine+'.json')).write_text(json.dumps(data))
        captured[engine] = data['results']
        continue
    run = subprocess.run(command, capture_output=True, text=True, timeout=60)
    (args.output/(engine+'-stderr.log')).write_text(run.stderr)
    assert run.returncode == 0, run.stderr
    data = json.loads(run.stdout)
    assert len(data['results']) == len(cases), data
    (args.output/(engine+'.json')).write_text(json.dumps(data))
    captured[engine] = data['results']
lines = [str(len(cases))]
for case in cases:
    lines.append(f"{len(case['commands'])} {len(points)} {case['cap']} {case['join']} {case['rule']} {case['width']} {case['miter']} .00001")
    for command in case['commands']:
        lines.append(' '.join(map(str, command+[0]*(7-len(command)))))
    lines.extend(f'{x:.17g} {y:.17g}' for x, y in points)
protocol = '\n'.join(lines)+'\n'
(args.output/'native-input.txt').write_text(protocol)
started = time.monotonic()
run = subprocess.run([str(args.native.resolve()), '--oracle'], input=protocol, capture_output=True, text=True, timeout=180)
elapsed = time.monotonic()-started
(args.output/'native-stderr.log').write_text(run.stderr)
assert run.returncode == 0, run.stderr
native = json.loads(run.stdout)
(args.output/'native.json').write_text(json.dumps(native))
failures, disagreements, certificates = [], [], []
for index, case in enumerate(cases):
    for field in ('fill', 'stroke', 'svgFill', 'svgStroke'):
        n, b, w = native[index][field.lower().removeprefix('svg')], captured['blink'][index][field], captured['webkit'][index][field]
        assert len(n) == len(b) == len(w) == len(points)
        for i, (nv, bv, wv) in enumerate(zip(n, b, w)):
            row = dict(case=case['name'], field=field, point=points[i], native=nv, blink=bv, webkit=wv)
            if bv != wv:
                disagreements.append(row)
            elif nv != bv:
                commands = case['commands']
                certificate = None
                # The runtime predicate follows SVG zero-length closed stroke
                # semantics. Canvas witnesses are retained, never relabelled.
                if field == 'stroke' and nv == '1' and bv == '0' and commands[-1] == [Z]:
                    start = commands[0][1:]
                    zero = all(command == [Z] or command[1:] == start for command in commands)
                    if zero and case['cap'] in (1, 2):
                        assert captured['blink'][index]['svgStroke'][i] == captured['webkit'][index]['svgStroke'][i] == nv
                        certificate = dict(reason='SVG closed zero-length cap; both SVG APIs agree; Canvas differs',
                            source='https://www.w3.org/TR/SVG2/painting.html#StrokeShape')
                if len(commands) >= 2 and commands[0][0] == M and commands[1][0] == C:
                    v = commands[1][1:]
                    curve = [commands[0][1:], v[:2], v[2:4], v[4:6]]
                    (distance, t), stationary = cubic_distance(curve, points[i])
                    if nv == '1' and field.lower().endswith('fill') and distance < 1e-8:
                        certificate = dict(reason='point on cubic; SVG and Canvas include path boundary',
                            distance=distance, t=t, stationary=stationary,
                            source='https://www.w3.org/TR/SVG2/types.html#InterfaceSVGGeometryElement')
                    elif nv == '1' and field.lower().endswith('stroke') and 1e-6 < t < 1-1e-6 and distance < case['width']/2-1e-4:
                        certificate = dict(reason='interior stationary point within stroke radius; independent polynomial distance',
                            distance=distance, t=t, radius=case['width']/2, stationary=stationary,
                            source='https://www.w3.org/TR/SVG2/painting.html#StrokeShape')
                if certificate:
                    certificates.append(dict(**row, certificate=certificate))
                else:
                    failures.append(row)
(args.output/'browser-differences.json').write_text(json.dumps(disagreements, indent=2))
(args.output/'failures.json').write_text(json.dumps(failures, indent=2))
(args.output/'analytic-deviations.json').write_text(json.dumps(certificates, indent=2))
summary = dict(cases=len(cases), points_per_case=len(points), queries=len(cases)*len(points)*2,
               browser_comparisons=len(cases)*len(points)*4, browser_disagreements=len(disagreements),
               independently_explained_deviations=len(certificates), native_failures=len(failures), native_seconds=elapsed)
(args.output/'summary.json').write_text(json.dumps(summary, indent=2))
print(json.dumps(summary))
assert not failures, f'{len(failures)} shared-browser mismatches; see failures.json'
