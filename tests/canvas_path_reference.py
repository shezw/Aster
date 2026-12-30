#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Canvas path corpus: authored geometry and separately reported UA differences."""
import argparse
import json
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--native', type=Path, required=True)
p.add_argument('--assets', type=Path, required=True)
p.add_argument('--references', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
source = root/'tests/canvas_path.js'
assert (a.references/'reference.html').read_text() == '<!doctype html><body><script>'+source.read_text()+'</script>'
notes = {
    'singular fill CTM': 'HTML intended current path already contains construction transforms; solid color remains defined with a singular paint CTM. Both browser witnesses suppress this fill.',
    'resize after singular CTM': 'HTML width assignment resets the drawing state and current path. WebKit witness retains a noninvertible-state effect until resetTransform; fresh-context cases isolate this difference.',
    'arcTo negative radius ensures initial point': 'HTML arcTo ensures a subpath before throwing IndexSizeError for negative radius. Both browser witnesses throw without creating that point.',
}
refs = {engine:json.loads((a.references/(engine+'.json')).read_text()) for engine in ('webkit','blink')}
for engine, value in refs.items():
    accepted = ['singular fill CTM pixel ', 'arcTo negative radius ensures initial point pixel ']
    if engine == 'webkit': accepted.append('resize after singular CTM pixel ')
    assert all(any(message.startswith(prefix) for prefix in accepted) for message in value['results']['errors']), (engine,value['results']['errors'])
a.output.mkdir(parents=True, exist_ok=True)
rows = []
def pixels(case):
    raw = bytes.fromhex(case['rgba'])
    assert len(raw) == 64*48*4
    # Compare visual premultiplied values, avoiding meaningless RGB differences
    # between transparent and barely covered edge pixels.
    return [tuple((raw[i+j]*raw[i+3]+127)//255 for j in range(3))+(raw[i+3],) for i in range(0,len(raw),4)]
for backend in ('roman','cairo','thorvg'):
    path = a.output/(backend+'.json')
    run = subprocess.run([str(a.native.resolve()),str(a.assets.resolve()),backend,str(source),str(path.resolve())],capture_output=True,text=True,timeout=60)
    (a.output/(backend+'.log')).write_text(run.stdout+run.stderr)
    assert run.returncode == 0, run.stderr[-3000:]
    actual = json.loads(path.read_text())
    assert not actual['errors'], actual['errors']
    for engine, ref in refs.items():
        expected = ref['results']
        assert len(actual['cases']) == len(expected['cases']) == 28
        for item, witness in zip(actual['cases'],expected['cases']):
            assert item['name'] == witness['name']
            name = item['name'];v,w = pixels(item),pixels(witness)
            maximum=interior=edge=0
            for i,(x,y) in enumerate(zip(v,w)):
                delta=max(abs(c-d) for c,d in zip(x,y));maximum=max(maximum,delta)
                if delta<=3:continue
                px,py=i%64,i//64
                adjacent=[w[r*64+c] for r in range(max(0,py-1),min(48,py+2)) for c in range(max(0,px-1),min(64,px+2))]
                if all(q==y for q in adjacent):interior+=1
                else:edge+=1
            reviewed = notes.get(name) if name!='resize after singular CTM' or engine=='webkit' else None
            if reviewed:
                if name in ('singular fill CTM','resize after singular CTM'):
                    assert all(q==(0,0,0,0) for q in w), (engine,name,'witness no longer matches reviewed empty result')
                    peer='construction transform and fill CTM' if name=='singular fill CTM' else 'mixed construction matrices'
                    assert item['rgba']==next(q['rgba'] for q in actual['cases'] if q['name']==peer), (backend,name,'native shape changed')
                else:
                    assert v==[(255,0,0,255) if 4<=i%64<20 and 4<=i//64<20 else (0,0,0,0) for i in range(64*48)], (backend,name,'native initial point missing')
                    assert all(q[0]==q[3] and q[1]==q[2]==0 and (q[3]==0 or 4<=i%64<20 and 4<=i//64<20) for i,q in enumerate(w))
                    assert 127*255<=sum(q[3] for q in w)<=129*255, (engine,name,'reviewed triangle changed')
            # Defined AA tolerance: differences >3 must be within one pixel of
            # the witness contour. Report all such pixels instead of calling
            # differing images identical. Semantic differences get no AA waiver.
            assert not interior or reviewed, (backend,engine,name,interior)
            rows.append(dict(backend=backend,engine=engine,name=name,max_premultiplied_error=maximum,
                             boundary_pixels_over_3=edge,interior_pixels_over_3=interior,reviewed_difference=reviewed,
                             matches_with_edge_tolerance=interior==0))
(a.output/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
differences=[r for r in rows if r['reviewed_difference']]
(a.output/'browser-differences.json').write_text(json.dumps(differences,indent=2)+'\n')
print(json.dumps(dict(authored_cases_per_backend=28,comparisons=len(rows),reviewed_browser_differences=len(differences),unreviewed_interior_differences=0)))
