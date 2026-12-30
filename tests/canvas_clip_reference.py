#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare identical clipping scenes with real WebKit/Blink pixel witnesses."""
import argparse
import json
from pathlib import Path
import subprocess

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--native',type=Path,required=True)
p.add_argument('--assets',type=Path,required=True)
p.add_argument('--references',type=Path,required=True)
p.add_argument('--output',type=Path,required=True)
a=p.parse_args()
source=Path(__file__).resolve().parent/'canvas_clip.js'
assert (a.references/'reference.html').read_text()=='<!doctype html><body><script>'+source.read_text()+'</script>'
refs={engine:json.loads((a.references/(engine+'.json')).read_text()) for engine in ('webkit','blink')}
for engine,value in refs.items():
    assert not value['results']['errors'],(engine,value['results']['errors'])
a.output.mkdir(parents=True,exist_ok=True)
rows=[]
def pixels(case):
    raw=bytes.fromhex(case['rgba']);assert len(raw)==64*48*4
    return [tuple((raw[i+j]*raw[i+3]+127)//255 for j in range(3))+(raw[i+3],) for i in range(0,len(raw),4)]
for backend in ('roman','cairo','thorvg'):
    path=a.output/(backend+'.json')
    run=subprocess.run([str(a.native.resolve()),str(a.assets.resolve()),backend,str(source),str(path.resolve())],capture_output=True,text=True,timeout=60)
    (a.output/(backend+'.log')).write_text(run.stdout+run.stderr)
    assert run.returncode==0,run.stderr[-3000:]
    actual=json.loads(path.read_text());assert not actual['errors'],actual['errors']
    by_name={x['name']:x['rgba'] for x in actual['cases']}
    for single,repeated in [('single fractional rectangle','repeated fractional rectangle idempotent'),('single curve','repeated curve idempotent')]:
        assert by_name[single]==by_name[repeated],(backend,'duplicate clipping erodes coverage',single)
    for engine,ref in refs.items():
        expected=ref['results'];assert len(actual['cases'])==len(expected['cases'])==26
        for item,witness in zip(actual['cases'],expected['cases']):
            assert item['name']==witness['name'];v,w=pixels(item),pixels(witness)
            maximum=interior=edge=0
            for i,(x,y) in enumerate(zip(v,w)):
                delta=max(abs(c-d) for c,d in zip(x,y));maximum=max(maximum,delta)
                if delta<=3:continue
                px,py=i%64,i//64
                adjacent=[w[r*64+c] for r in range(max(0,py-1),min(48,py+2)) for c in range(max(0,px-1),min(64,px+2))]
                if all(q==y for q in adjacent):interior+=1
                else:edge+=1
            row=dict(backend=backend,engine=engine,name=item['name'],max_premultiplied_error=maximum,boundary_pixels_over_3=edge,interior_pixels_over_3=interior)
            rows.append(row)
            # Known edge tolerance only; no per-scene semantic exceptions.
            assert not interior,row
(a.output/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
print(json.dumps(dict(authored_cases_per_backend=26,comparisons=len(rows),interior_differences_over_3=0,boundary_pixels_over_3=sum(r['boundary_pixels_over_3'] for r in rows))))
