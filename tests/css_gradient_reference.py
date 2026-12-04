#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare the private gradient value sampler with browser document images.
This is a module witness, not evidence that Aster renders CSS backgrounds yet.
No operating-system screen capture is used.
"""
import argparse
import base64
import html
import json
import math
from pathlib import Path
import subprocess
from shadow_raster_compare import pixels
from gradient_color_oracle import CASES as COMPONENT_CASES, white_rgb as component_rgb

SCENES = [
    ('linear', 'linear-gradient(to right, red, blue)'),
    ('corner', 'linear-gradient(to bottom right, red, blue)'),
    ('angle', 'linear-gradient(37deg, red, lime, blue)'),
    ('alpha', 'linear-gradient(to right, red, rgba(0,0,255,0))'),
    ('hint', 'linear-gradient(to right, red, 25%, blue)'),
    ('fixup', 'linear-gradient(to right, red 80%, lime 20%, blue)'),
    ('multiposition', 'linear-gradient(to right, red 10% 30%, blue 60%, white)'),
    ('repeating', 'repeating-linear-gradient(to right, red 10px, blue 30px)'),
    ('zero-period', 'repeating-linear-gradient(to right, red 0, white 0, blue 0)'),
    ('ellipse', 'radial-gradient(red, blue)'),
    ('circle', 'radial-gradient(circle 40px at 20px 30px, red, blue)'),
    ('closest-corner', 'radial-gradient(ellipse closest-corner at 20% 70%, red, blue)'),
    ('outside-center', 'radial-gradient(ellipse farthest-side at -20% 120%, red, blue)'),
    ('radial-repeat', 'repeating-radial-gradient(circle at 50% 50%, red 10px, blue 30px)'),
    ('radial-negative', 'radial-gradient(circle, red -10px, blue 50px)'),
    ('zero-width', 'radial-gradient(0px 20px, red 0px, blue 20px)'),
    ('zero-height', 'radial-gradient(20px 0px, red, blue)'),
    ('hint-before-auto', 'linear-gradient(to right, red, 20%, blue, lime 90%)'),
    ('hint-after-auto', 'linear-gradient(to right, red, blue, 70%, lime)'),
    ('endpoints', 'linear-gradient(to right, red -40%, blue 140%)'),
]

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('sampler', type=Path)
p.add_argument('output', type=Path)
p.add_argument('--webkit-export', type=Path)
p.add_argument('--webkit', type=Path)
p.add_argument('--chromium', type=Path)
p.add_argument('--references', type=Path)
p.add_argument('--missing', action='store_true', help='Exercise missing-component interpolation independently of the ordinary suite')
p.add_argument('--cases', type=Path, help='Explicit named gradient cases; maximum20 in the fixed reference viewport')
a = p.parse_args()
if a.missing:
    SCENES = [
        ('missing-red', 'linear-gradient(to right,rgb(none 0 0),red)'),
        ('both-missing-red', 'linear-gradient(to right,rgb(none 0 0),rgb(none 0 255))'),
        ('pair-local', 'linear-gradient(to right,red,rgb(none 255 none),blue)'),
        ('missing-alpha', 'linear-gradient(to right,rgb(255 0 0 / none),rgb(0 0 255 / .5))'),
        ('both-missing-alpha', 'linear-gradient(to right,rgb(255 0 0 / none),rgb(0 0 255 / none))'),
        ('hsl-hue', 'linear-gradient(to right,hsl(none 100% 50%),blue)'),
        ('hsl-set', 'linear-gradient(to right,hsl(none none none),blue)'),
        ('hwb-set-alpha', 'linear-gradient(to right,hwb(none none none / none),rgb(0 0 255 / .5))'),
        ('missing-hint', 'linear-gradient(to right,rgb(none none none),25%,red)'),
        ('missing-single', 'linear-gradient(rgb(none none none / none))'),
        ('missing-current', 'linear-gradient(to right,currentcolor,rgb(none none none / none),blue)'),
        ('missing-repeat', 'repeating-linear-gradient(to right,red 0px,rgb(none 255 none) 10px,blue 20px)'),
        ('missing-extent', 'linear-gradient(to right,rgb(none 0 0) 25%,red 75%)'),
        ('missing-dual-position', 'linear-gradient(to right,red,rgb(none 255 none) 30% 70%,blue)'),
        ('hwb-partial', 'linear-gradient(to right,hwb(120 none 20% / none),rgb(0 0 255 / .5))'),
        ('missing-radial', 'radial-gradient(circle 40px,red,rgb(none 255 none),blue)'),
        ('missing-radial-repeat', 'repeating-radial-gradient(circle,red 0px,rgb(none 255 none) 10px,blue 20px)'),
        ('missing-hard-stop', 'linear-gradient(to right,red 40%,rgb(none 255 none) 40%,blue)'),
        ('missing-zero-period', 'repeating-linear-gradient(to right,rgb(none 0 0) 0,red 0)'),
    ]
if a.cases:
    SCENES = json.loads(a.cases.read_text())
    assert 0 < len(SCENES) <= 20
root = Path(__file__).resolve().parents[1]
a.output = a.output.resolve()
a.output.mkdir(parents=True, exist_ok=True)

def run(tag, command):
    r = subprocess.run([str(x) for x in command], capture_output=True, text=True, timeout=90)
    (a.output / (tag + '.log')).write_text(r.stdout + r.stderr)
    assert r.returncode == 0, r.stdout + r.stderr
    return r

body = '<div style="position:relative;width:800px;height:480px;background:white;color:lime">'
for i, (_, value) in enumerate(SCENES):
    body += f'<div style="position:absolute;left:{i%5*160}px;top:{i//5*120}px;width:160px;height:100px;background-image:{html.escape(value, quote=True)}"></div>'
body += '</div>'
page = a.output / 'reference.html'
page.write_text('<!doctype html><style>html,body{margin:0;background:white}</style>' + body)
if a.webkit_export:
    run('webkit-export', [a.webkit_export.resolve(), page, a.output / 'webkit-pdf'])
if a.chromium or a.webkit:
    svg = '<svg xmlns="http://www.w3.org/2000/svg" width="800" height="480"><foreignObject width="800" height="480"><div xmlns="http://www.w3.org/1999/xhtml">' + body + '</div></foreignObject></svg>'
    url = 'data:image/svg+xml;base64,' + base64.b64encode(svg.encode()).decode()
    blink = a.output / 'blink.html'
    blink.write_text('<!doctype html><script>const i=new Image;i.onload=()=>{const c=document.createElement("canvas");c.width=800;c.height=480;c.getContext("2d").drawImage(i,0,0);globalThis.__wptResults={png:c.toDataURL("image/png")};globalThis.__wptFinished=true};i.src=' + json.dumps(url) + ';</script>')
    for engine, command in [('blink', ['node', root / 'tools/chromium_reference.mjs', a.chromium.resolve(), blink.as_uri()] if a.chromium else None),
                            ('webkit', [a.webkit.resolve(), blink.as_uri()] if a.webkit else None)]:
        if command:
            r = run(engine + '-image-export', command)
            (a.output / (engine + '.png')).write_bytes(base64.b64decode(json.loads(r.stdout)['results']['png'].split(',')[1]))
for engine in ('webkit', 'blink'):
    path = a.output / (engine + '.png')
    if path.exists():
        (a.output / (engine + '.argb')).write_bytes(pixels(path))
refs = a.references.resolve() if a.references else a.output
rows = []
# Blink ReplaceColorHintsWithColorStops uses nine linear approximation points.
# Independently construct that comparison curve and also check Aster against
# CSS Images 3's analytic power curve, rather than widening its pixel tolerance.
# https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/css/css_gradient_value.cc
HINTS = {'hint': (0, 40, 160), 'hint-before-auto': (0, 32, 88), 'hint-after-auto': (56, 112, 160)}
def hint_color(name, x, approximate):
    left, hint, right = HINTS[name]
    first, last = ((0, 0, 255), (0, 255, 0)) if name == 'hint-after-auto' else ((255, 0, 0), (0, 0, 255))
    if x < left:
        return (255*(1-x/left), 0, 255*x/left)
    if x > right:
        t = min(1, (x-right)/(144-right))
        return (0, 255*t, 255*(1-t))
    exponent = math.log(.5)/math.log((hint-left)/(right-left))
    weight = ((x-left)/(right-left))**exponent
    if approximate:
        l, r = hint-left, right-hint
        internal = ([left+l*(7+j)/13 for j in range(7)] + [hint+r/3, hint+r*2/3]) if l>r else ([left+l/3, left+l*2/3] + [hint+r*j/13 for j in range(7)])
        stops = [(q, ((q-left)/(right-left))**exponent) for q in [left, *internal, right]]
        for (p, a0), (q, b0) in zip(stops, stops[1:]):
            if p <= x <= q:
                weight = a0 + (b0-a0)*(x-p)/(q-p)
                break
    return tuple(a0+(b0-a0)*weight for a0,b0 in zip(first,last))

def rgb(data, pos):
    return tuple(data[pos+k]+255-data[pos+3] for k in (2,1,0))

for i, (name, value) in enumerate(SCENES):
    target = a.output / (name + '.argb')
    run(name, [a.sampler.resolve(), '--image', value, 160, 100, target])
    actual = target.read_bytes()
    assert len(actual) == 160 * 100 * 4
    for engine in ('webkit', 'blink'):
        reference = refs / (engine + '.argb')
        if not reference.exists():
            continue
        expected = reference.read_bytes()
        assert len(expected) == 800 * 480 * 4
        errors = []
        native_model_errors = []
        browser_model_errors = []
        outside_ring_errors = []
        ring_envelope_errors = []
        for y in range(100):
            for x in range(160):
                pos = (y * 160 + x) * 4
                ref = ((i // 5 * 120 + y) * 800 + i % 5 * 160 + x) * 4
                # Browser document has a white backdrop. Sampler is premultiplied.
                alpha = actual[pos + 3]
                errors.append(max(abs(actual[pos + k] + 255 - alpha - expected[ref + k]) for k in range(3)))
                if name in COMPONENT_CASES:
                    native_model_errors.append(max(abs(v-c) for v,c in zip(rgb(actual,pos),component_rgb(name,(x+.5)/160))))
                    browser_model_errors.append(max(abs(v-c) for v,c in zip(rgb(expected,ref),component_rgb(name,(x+.5)/160,engine=='webkit'))))
                elif name in HINTS:
                    native_model_errors.append(max(abs(v-round(c)) for v,c in zip(rgb(actual,pos),hint_color(name,x+.5,False))))
                    browser_model_errors.append(max(abs(v-round(c)) for v,c in zip(rgb(expected,ref),hint_color(name,x+.5,True))))
                elif name in ('zero-period', 'zero-width'):
                    # CSS Images 3 sections 3.2.3 and 3.3 explicitly define
                    # mirrored zero-width length stops and zero-period mean.
                    t = min(1,abs(x+.5-80)/20)
                    wanted = (191,128,191) if name=='zero-period' else (round(255*(1-t)),0,round(255*t))
                    native_model_errors.append(max(abs(v-c) for v,c in zip(rgb(actual,pos),wanted)))
                    browser_model_errors.append(max(abs(v-c) for v,c in zip(rgb(expected,ref),(0,0,255))))
                elif name=='radial-repeat' and engine=='webkit':
                    phase=(math.hypot(x+.5-80,y+.5-50)-10)%20
                    if min(phase,20-phase)>.75:
                        outside_ring_errors.append(errors[-1])
                    else:
                        neighbors=[(ny*160+nx)*4 for ny in range(max(0,y-1),min(100,y+2)) for nx in range(max(0,x-1),min(160,x+2))]
                        residual=0
                        for k in range(3):
                            lo=min(actual[n+k] for n in neighbors);hi=max(actual[n+k] for n in neighbors)
                            residual=max(residual,lo-expected[ref+k],expected[ref+k]-hi)
                        ring_envelope_errors.append(residual)
        row=dict(scene=name,reference=engine,max_error=max(errors),mean_error=sum(errors)/len(errors),mode='pixel-match',passed=max(errors)<=3)
        if native_model_errors:
            row.update(mode='documented-browser-difference',native_formula_error=max(native_model_errors),browser_model_error=max(browser_model_errors),
                       passed=max(native_model_errors)<=1 and max(browser_model_errors)<=3)
            if name in COMPONENT_CASES:
                row['mode']='component-oracle' if max(errors)<=3 else 'documented-analogous-set-difference'
        if outside_ring_errors:
            row.update(mode='point-sample-versus-edge-coverage',outside_ring_error=max(outside_ring_errors),ring_envelope_error=max(ring_envelope_errors),
                       passed=max(outside_ring_errors)<=3 and max(ring_envelope_errors)<=3)
        rows.append(row)
(a.output / 'comparison.json').write_text(json.dumps(rows, indent=2) + '\n')
print(json.dumps(rows, indent=2))
assert len(rows) == len(SCENES)*2, 'Both browser references are required'
assert all(r['passed'] for r in rows), 'See per-scene pixel errors'
