#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Attribute the six large differences in the captured Color4 witness.

This preserves the original raw failures. It separately verifies the native
rules and explicit observed reference curves, not a larger pixel tolerance.
The nine-stop hint witness matches the captured WebKit pixels too; that does
not identify a particular internal WebKit call path.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
from gradient_color_oracle import to_lab, to_rgb, BLUE, RED, BORROW_LIGHTNESS, BLACK

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('native', type=Path)
parser.add_argument('references', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
environment = json.loads((args.references/'environment.json').read_text())
assert environment['browser'] == '141.0.7390.37', 'This profile is for the captured Chromium141 reference'
original = json.loads((args.native/'comparison.json').read_text())
names = list(dict.fromkeys(row['scene'] for row in original))
green = to_lab([0, 1, 0])
positions = [0, 40/3, 80/3, *[40+120*j/13 for j in range(7)], 160]
hints = [(x, math.sqrt(x/160)) for x in positions]

def blend(start, end, fraction, alpha=1):
    return [255*(v*alpha+1-alpha) for v in to_rgb([a+(b-a)*fraction for a,b in zip(start, end)])]

def hint(x):
    for (a, aa), (b, bb) in zip(hints, hints[1:]):
        if a <= x <= b:
            return aa+(bb-aa)*(x-a)/(b-a)
    raise AssertionError(x)

def expected(name, engine, x):
    t = (x+.5)/160
    native = engine == 'aster'
    if name == 'hsl-set':
        return [0, 0, 255] if native else blend(BORROW_LIGHTNESS, BLUE, t)
    if name == 'hwb-set-alpha':
        return [127.5, 127.5, 255] if native else blend(RED, BLUE, t, .5)
    if name == 'missing-single':
        return [0, 0, 0] if engine == 'blink' else [255]*3
    if name == 'missing-zero-period':
        return [127.5 if native else 255, 0, 0]
    if name == 'missing-current':
        if native:
            return [0, 255, 0] if t < .5 else [0, 0, 255]
        return blend(green, BLACK, t*2) if t < .5 else blend(BLACK, BLUE, (t-.5)*2)
    if name == 'missing-hint':
        # The first Chromium141 hint segment retains its literal black stop;
        # following synthesized stops carry red. WebKit retains a full ramp.
        return [255, 0, 0] if native else blend(BLACK, RED, hint(x+.5) if engine == 'webkit' else min(1, (x+.5)/(40/3)))
    raise AssertionError(name)

rows = []
for name in ['hsl-set', 'hwb-set-alpha', 'missing-hint', 'missing-single', 'missing-current', 'missing-zero-period']:
    index = names.index(name)
    for engine in ['aster', 'webkit', 'blink']:
        native = engine == 'aster'
        path = args.native/(name+'.argb') if native else args.references/(engine+'.argb')
        data = path.read_bytes()
        assert len(data) == (160*100 if native else 800*480)*4
        errors = []
        for x in range(160):
            model = expected(name, engine, x)
            for y in range(100):
                offset = (y*160+x)*4 if native else ((index//5*120+y)*800+index%5*160+x)*4
                b, g, r, alpha = data[offset:offset+4]
                errors.append(max(abs(v+255-alpha-w) for v,w in zip([r, g, b], model)))
        rows.append(dict(scene=name, reference=engine, maximum_model_error=max(errors),
                         mean_model_error=sum(errors)/len(errors), passed=max(errors)<=(1 if native else 3),
                         source_sha256=hashlib.sha256(data).hexdigest()))
explained = {(r['scene'], r['reference']) for r in rows if r['reference']!='aster' and r['passed']}
failures = [r for r in original if not r['passed']]
remaining = [r for r in failures if (r['scene'], r['reference']) not in explained]
report = dict(original_failed_comparisons=len(failures), explained_by_separate_models=len(failures)-len(remaining),
              unexplained=remaining, models=rows, complete_pixel_parity=False, reference_environment=environment)
args.output.write_text(json.dumps(report, indent=2)+'\n')
print(json.dumps({k:v for k,v in report.items() if k not in ['models', 'reference_environment']}, indent=2))
assert all(r['passed'] for r in rows), 'A native or reference model is contradicted by the pixels'
