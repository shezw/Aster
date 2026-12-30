#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare SVG descendants and stacking hit lists with both real browser engines."""
import argparse
import json
from pathlib import Path
import subprocess
from svg_hit_oracle import authored, review

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--chrome')
p.add_argument('--webkit', type=Path)
p.add_argument('--native', type=Path, required=True)
p.add_argument('--assets', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--references', type=Path)
p.add_argument('--oracle-only', action='store_true', help='Check only the independently authored geometry subset; no browser invocation')
p.add_argument('--allow-known-incomplete', action='store_true', help='Allow documented Alpha gaps in this incremental run, retaining failed comparison rows')
p.add_argument('--backend', choices=['roman','cairo','thorvg'], action='append')
args = p.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
cases = json.loads((root/'tests/svg_interaction_cases.json').read_text())
points = [[40, 40], [40, 20], [40, 17], [21, 21], [10, 10], [80, 60]]
def add(name, content, sample=points, attributes='', wrapper=None, setup=None):
    html = f'<svg id="svg" width="120" height="100" {attributes}>{content}</svg>'
    if wrapper:
        html = wrapper.format(html)
    row = dict(name=name, html=html, points=sample)
    if setup:
        row['setup'] = setup
    cases.append(row)

for policy in ('auto', 'none', 'all', 'visible', 'painted', 'visiblePainted', 'fill',
               'visibleFill', 'stroke', 'visibleStroke', 'bounding-box'):
    for visibility in ('visible', 'hidden'):
        for paint in ('fill="none" stroke="none"', 'fill="red" stroke="none"',
                      'fill="none" stroke="blue"', 'fill="transparent" stroke="transparent"'):
            add(f'policy/{policy}/{visibility}/{paint}',
                f'<circle id="shape" cx="40" cy="40" r="20" stroke-width="8" visibility="{visibility}" pointer-events="{policy}" {paint}/>')
for name, content, attributes in [
    ('overlap', '<rect id="back" width="80" height="80"/><rect id="front" x="20" y="20" width="40" height="40"/>', ''),
    ('hidden override', '<g visibility="hidden"><rect id="shape" width="80" height="80" visibility="visible"/></g>', ''),
    ('root none override', '<rect id="shape" width="80" height="80" pointer-events="all"/>', 'pointer-events="none"'),
    ('transparent group', '<g opacity="0"><rect id="shape" width="80" height="80"/></g>', ''),
    ('group bounding gap', '<g id="group" pointer-events="bounding-box"><rect id="one" width="10" height="10"/><rect id="two" x="60" y="60" width="10" height="10"/></g>', ''),
    ('group inert', '<g inert><rect id="shape" width="80" height="80" pointer-events="all"/></g>', ''),
    ('use overlap dedup', '<defs><g id="source"><rect width="80" height="80"/><rect x="10" y="10" width="60" height="60"/></g></defs><use id="instance" href="#source"/>', ''),
    ('use inherits stroke', '<defs><circle id="source" cx="40" cy="40" r="20"/></defs><use id="instance" href="#source" fill="none" stroke="red" stroke-width="8"/>', ''),
    ('use none child override', '<defs><g id="source"><circle cx="40" cy="40" r="20" pointer-events="all"/></g></defs><use id="instance" href="#source" pointer-events="none"/>', ''),
    ('nested use host', '<defs><g id="source"><rect width="80" height="80"/></g><use id="middle" href="#source"/></defs><use id="instance" href="#middle"/>', ''),
    ('use hidden all', '<defs><rect id="source" width="80" height="80"/></defs><use id="instance" href="#source" visibility="hidden" pointer-events="all"/>', ''),
    ('invalid paint reference', '<circle id="shape" cx="40" cy="40" r="20" fill="url(#missing)"/>', ''),
    ('invalid paint fallback none', '<circle id="shape" cx="40" cy="40" r="20" fill="url(#missing) none"/>', ''),
    ('valid gradient transparent', '<defs><linearGradient id="paint"><stop stop-opacity="0"/><stop offset="1" stop-opacity="0"/></linearGradient></defs><circle id="shape" cx="40" cy="40" r="20" fill="url(#paint)"/>', ''),
    ('clip root', '<defs><clipPath id="clip"><circle cx="40" cy="40" r="20"/></clipPath></defs><rect id="shape" width="80" height="80"/>', 'clip-path="url(#clip)"'),
    ('clip union', '<defs><clipPath id="clip"><circle cx="20" cy="20" r="10"/><rect x="50" y="50" width="20" height="20"/></clipPath></defs><rect id="shape" width="80" height="80" clip-path="url(#clip)"/>', ''),
    ('clip intersection', '<defs><clipPath id="a"><rect x="10" y="10" width="70" height="70"/></clipPath><clipPath id="b" clip-path="url(#a)"><circle cx="40" cy="40" r="20"/></clipPath></defs><g transform="translate(5 5)" clip-path="url(#b)"><rect id="shape" width="80" height="80"/></g>', ''),
    ('clip object box', '<defs><clipPath id="clip" clipPathUnits="objectBoundingBox"><circle cx=".5" cy=".5" r=".25"/></clipPath></defs><rect id="shape" x="10" y="10" width="80" height="60" clip-path="url(#clip)"/>', ''),
    ('clip use transform', '<defs><circle id="circle" cx="20" cy="20" r="15"/><clipPath id="clip"><use href="#circle" x="10" y="10"/></clipPath></defs><g transform="translate(5 5)" clip-path="url(#clip)"><rect id="shape" width="80" height="80"/></g>', ''),
    ('clip evenodd', '<defs><clipPath id="clip"><path clip-rule="evenodd" d="M0 0H80V80H0Z M10 10H70V70H10Z"/></clipPath></defs><rect id="shape" width="80" height="80" clip-path="url(#clip)"/>', ''),
    ('zero nested no hit', '<svg width="0" height="60"><rect id="shape" width="80" height="80" pointer-events="all"/></svg>', ''),
    ('nested viewport clip', '<svg x="20" y="20" width="40" height="40"><rect id="shape" x="-20" y="-20" width="100" height="100"/></svg>', ''),
    ('nested overflow visible', '<svg x="20" y="20" width="40" height="40" overflow="visible"><rect id="shape" x="-20" y="-20" width="100" height="100"/></svg>', ''),
]:
    add(name, content, attributes=attributes)
add('outer overflow visible', '<rect id="shape" x="-20" y="-20" width="160" height="140"/>',
    [[5,5],[25,25],[135,115],[175,145]], attributes='overflow="visible" style="margin:20px"')
add('HTML scrolling clip', '<rect id="shape" width="120" height="100"/>', [[10,10],[25,25],[45,45],[80,80]],
    wrapper='<div id="scroller" style="margin:20px;width:40px;height:40px;overflow:auto">{}</div>',
    setup='document.getElementById("scroller").scrollTop=25')
add('HTML rounded clip', '<rect id="shape" width="120" height="100"/>', [[21,21],[25,40],[40,40],[60,60]],
    wrapper='<div id="wrapper" style="margin:20px;width:60px;height:60px;border-radius:20px;overflow:hidden">{}</div>')
add('HTML inert ancestor', '<rect id="shape" width="80" height="80" pointer-events="all"/>', [[40,40]],
    wrapper='<div inert>{}</div>')

script = '''const cases=CASES,results=[];
for(const c of cases){document.body.innerHTML=c.html;if(c.setup)Function(c.setup)();
 results.push({name:c.name,hits:c.points.map(([x,y])=>({x,y,first:document.elementFromPoint(x,y)?.id||null,
 all:document.elementsFromPoint(x,y).map(n=>n.id||n.tagName)}))});}
globalThis.__wptResults=results;globalThis.__wptFinished=true;console.log('ASTER_SVG_HITS='+JSON.stringify(results));
'''.replace('CASES', json.dumps(cases))
html = '<!doctype html><style>html,body{margin:0}svg{display:block}</style><body><script>'+script+'</script>'
(args.output/'index.html').write_text(html)
source = args.output/'native.js'
source.write_text(script)
witnesses = {}
for engine in (() if args.oracle_only else ('blink', 'webkit')):
    if args.references:
        assert (args.references/'index.html').read_text() == html, 'stale browser fixture'
        data = json.loads((args.references/(engine+'.json')).read_text())
    else:
        assert args.chrome and args.webkit
        command = (['node', str(root/'tools/chromium_reference.mjs'), args.chrome] if engine == 'blink'
                   else [str(args.webkit.resolve())])+[(args.output/'index.html').resolve().as_uri()]
        run = subprocess.run(command, capture_output=True, text=True, timeout=60)
        assert run.returncode == 0, run.stderr
        data = json.loads(run.stdout)
    (args.output/(engine+'.json')).write_text(json.dumps(data, indent=2))
    witnesses[engine] = data['results']

comparisons = []
oracle_checks = []
for backend in args.backend or ('cairo', 'thorvg'):
    run = subprocess.run([str(args.native.resolve()), str(args.assets.resolve()), backend, str(source.resolve())],
                         capture_output=True, text=True, timeout=60)
    (args.output/(backend+'.log')).write_text(run.stdout+run.stderr)
    assert run.returncode == 0, run.stdout+run.stderr
    native = json.loads(next(s.split('=',1)[1] for s in run.stdout.splitlines() if s.startswith('ASTER_SVG_HITS=')))
    (args.output/(backend+'.json')).write_text(json.dumps(native, indent=2))
    for case in native:
        for row in case['hits']:
            oracle = authored(case['name'], row['x'], row['y'])
            if oracle is not None:
                oracle_checks.append(dict(backend=backend, case=case['name'], actual=row,
                                          expected=oracle, passed=row == oracle))
    for engine, witness in witnesses.items():
        assert len(native) == len(witness) == len(cases)
        for a, b in zip(native, witness):
            assert a['name'] == b['name']
            assert len(a['hits']) == len(b['hits'])
            reviews = []
            for actual, expected in zip(a['hits'], b['hits']):
                if actual != expected:
                    classification, reason = review(engine, a['name'], actual, expected)
                    reviews.append(dict(x=actual['x'], y=actual['y'], classification=classification, reason=reason))
            comparisons.append(dict(backend=backend, engine=engine, case=a['name'], actual=a['hits'],
                                    expected=b['hits'], passed=a['hits'] == b['hits'], reviews=reviews))
(args.output/'comparison.json').write_text(json.dumps(comparisons, indent=2))
failures = [row for row in comparisons if not row['passed']]
(args.output/'differences.json').write_text(json.dumps(failures, indent=2))
(args.output/'oracle.json').write_text(json.dumps(oracle_checks, indent=2))
incomplete = [row for row in failures if any(r['classification'] == 'known-incomplete' for r in row['reviews'])]
summary = dict(cases=len(cases), comparisons=len(comparisons), differences=len(failures),
               oracle_checks=len(oracle_checks), oracle_failures=sum(not r['passed'] for r in oracle_checks),
               known_incomplete=len(incomplete), complete_interoperability=bool(comparisons) and not failures)
(args.output/'summary.json').write_text(json.dumps(summary, indent=2))
print(json.dumps(summary))
assert oracle_checks and all(row['passed'] for row in oracle_checks), 'Independent SVG hit geometry mismatch'
assert not incomplete or args.allow_known_incomplete, 'Known Alpha gaps remain; see differences.json (not an interoperability pass)'
