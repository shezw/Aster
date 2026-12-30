#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""SVG img geometry and explicit raster witnesses, not general HTML paint.

Keep original browser output. Also decode at each concrete viewport: Canvas
may rasterize SVG using its intrinsic viewport. The root-transform case has
an independent equivalent child-group witness. Known engine differences are
checked against explicit expected pixels, never hidden by a larger tolerance.
"""
import argparse
import base64
import json
from pathlib import Path
import subprocess
from PIL import Image, ImageDraw

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
for name in ('chrome', 'webkit', 'native', 'output'):
    p.add_argument('--' + name, type=Path, required=True)
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
app = root / 'examples/svg-images'
sources = {s.name: s.read_text() for s in app.glob('*.svg')}
page = (app / 'index.html').read_text()
for name, source in sources.items():
    url = 'data:image/svg+xml;base64,' + base64.b64encode(source.encode()).decode()
    page = page.replace('src="' + name + '"', 'data-source="' + name + '" src="' + url + '"')
page += '<script>const svgSources=' + json.dumps(sources) + ';</script>'
page += '''<script>
addEventListener('load',async()=>{try{
 const images=Array.from(document.images),samples=[];
 const decode=s=>new Promise((resolve,reject)=>{let i=new Image();i.onload=()=>resolve(i);i.onerror=reject;
   i.src='data:image/svg+xml;base64,'+btoa(unescape(encodeURIComponent(s)))});
 function paint(i,w,h){let c=document.createElement('canvas');c.width=w;c.height=h;let g=c.getContext('2d');
   g.fillStyle='white';g.fillRect(0,0,w,h);g.drawImage(i,0,0,w,h);return c.toDataURL('image/png')}
 for(const i of images){if(!i.complete||!i.naturalWidth)throw Error('image failed '+i.id);
  const b=i.getBoundingClientRect(),w=b.width,h=b.height;
  const xml=new DOMParser().parseFromString(svgSources[i.dataset.source],'image/svg+xml'),r=xml.documentElement;
  r.setAttribute('width',w);r.setAttribute('height',h);
  const concrete=await decode(new XMLSerializer().serializeToString(xml));
  // This fixture has no root viewBox: a child group is an equivalent witness.
  if(i.id==='effects'){
    let g=xml.createElementNS('http://www.w3.org/2000/svg','g');
    for(const key of ['transform','opacity']){g.setAttribute(key,r.getAttribute(key));r.removeAttribute(key)}
    while(r.firstChild)g.appendChild(r.firstChild);r.appendChild(g);
  }
  const oracle=await decode(new XMLSerializer().serializeToString(xml));
  samples.push({id:i.id,natural:[i.naturalWidth,i.naturalHeight],box:[b.x,b.y,w,h],
    original:paint(i,w,h),concrete:paint(concrete,w,h),oracle:paint(oracle,w,h)});
 }
 globalThis.__wptResults={samples};globalThis.__wptFinished=true;
}catch(e){globalThis.__wptResults={error:String(e)};globalThis.__wptFinished=true}});
</script>'''
html = a.output / 'reference.html'
html.write_text(page)
cases = {
    'large': ([40, 20], [10, 10, 80, 40]),
    'small': ([40, 20], [110, 10, 40, 20]),
    'wide': ([60, 20], [10, 60, 80, 20]),
    'narrow': ([60, 20], [110, 60, 40, 20]),
    'effects': ([80, 40], [10, 100, 80, 40]),
}
def expected(name, engine=None, mode=None):
    _, (_, _, w, h) = cases[name]
    image = Image.new('RGBA', (w, h), 'white')
    draw = ImageDraw.Draw(image)
    if name in ('large', 'small'):
        draw.rectangle((0, 0, w//2-1, h-1), fill='black')
        draw.rectangle((w//2, 0, w-1, h-1), fill='blue')
    elif name in ('wide', 'narrow'):
        color = 'red' if name == 'wide' else 'green'
        if name == 'wide' and engine == 'blink' and mode == 'original':
            color = 'green'  # Captured drawImage intrinsic-viewport behavior.
        draw.rectangle((0, 0, w-1, h-1), fill=color)
    else:
        x = 0 if engine == 'webkit' and mode != 'oracle' else 10
        draw.rectangle((x, 0, x+29, h-1), fill=(255, 127, 127, 255))
    return image

def difference(left, right):
    assert left.size == right.size
    errors = [max(abs(x-y) for x, y in zip(p, q)) for p, q in zip(left.getdata(), right.getdata())]
    return dict(maximum_channel_error=max(errors), pixels_over_tolerance=sum(x > 2 for x in errors))

report = {'scope': __doc__, 'tolerance': 2, 'browser': [], 'native': []}
browser = {}
for engine, command in {
    'blink': ['node', str(root / 'tools/chromium_reference.mjs'), str(a.chrome), html.resolve().as_uri()],
    'webkit': [str(a.webkit.resolve()), html.resolve().as_uri()],
}.items():
    run = subprocess.run(command, capture_output=True, text=True, timeout=45)
    (a.output / (engine + '-stderr.log')).write_text(run.stderr)
    assert run.returncode == 0, run.stderr
    data = json.loads(run.stdout)
    (a.output / (engine + '.json')).write_text(json.dumps(data, indent=2))
    assert 'error' not in data['results'], data
    assert len(data['results']['samples']) == len(cases)
    browser[engine] = {}
    for sample in data['results']['samples']:
        name = sample['id']
        natural, box = cases[name]
        # Captured WebKit reports the concrete viewport for these CSS-sized
        # SVG images; Blink keeps the source's intrinsic dimensions.
        assert sample['natural'] == (box[2:] if engine == 'webkit' else natural), sample
        assert sample['box'] == box, sample
        for mode in ('original', 'concrete', 'oracle'):
            path = a.output / f'{engine}-{name}-{mode}.png'
            path.write_bytes(base64.b64decode(sample[mode].split(',', 1)[1]))
            image = Image.open(path).convert('RGBA')
            report['browser'].append(dict(engine=engine, case=name, mode=mode,
                expected_behavior=difference(image, expected(name, engine, mode)),
                native_semantics=difference(image, expected(name))))
            if mode == 'oracle':
                browser[engine][name] = image

full = Image.new('RGBA', (240, 160), 'white')
for name, (_, (x, y, w, h)) in cases.items():
    full.paste(expected(name), (x, y))
full.save(a.output / 'independent-expected.png')
for backend in ('roman','cairo','thorvg'):
    for source in ('app', 'store.astp', 'deflate.astp'):
        raw = (a.native / f'svg-image-{backend}-{source}.argb').read_bytes()
        actual = Image.frombytes('RGBA', (240, 160), raw, 'raw', 'BGRA')
        if source == 'app':
            actual.save(a.output / (backend + '.png'))
        row = dict(backend=backend, source=source, independent=difference(actual, full), browser=[])
        for engine, references in browser.items():
            for name, image in references.items():
                _, (x, y, w, h) = cases[name]
                row['browser'].append(dict(engine=engine, case=name,
                    **difference(actual.crop((x, y, x+w, y+h)), image)))
        report['native'].append(row)
report['passed'] = all(r['expected_behavior']['pixels_over_tolerance'] == 0 for r in report['browser']) and all(
    r['independent']['pixels_over_tolerance'] == 0 and all(b['pixels_over_tolerance'] == 0 for b in r['browser'])
    for r in report['native'])
(a.output / 'comparison.json').write_text(json.dumps(report, indent=2))
print(json.dumps({'passed': report['passed'], 'browser_witnesses': len(report['browser']),
                  'native_frames': len(report['native']), 'scope': report['scope']}))
assert report['passed'], 'Inspect original/concrete/oracle outputs; engine differences are not silently excluded'
