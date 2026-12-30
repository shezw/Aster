#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Path2D/roundRect: exact semantic exceptions and bounded AA comparisons."""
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
source=Path(__file__).resolve().parent/'canvas_objects.js'
assert (a.references/'reference.html').read_text()=='<!doctype html><body><script>'+source.read_text()+'</script>'
refs={engine:json.loads((a.references/(engine+'.json')).read_text()) for engine in ('webkit','blink')}
fresh=['addPath starts fresh continuation','string starts fresh continuation']
for engine,value in refs.items():
    errors=[name+' pixel 6,14: 255,0,0,255' for name in fresh]
    if engine=='blink':errors+=['nonfinite coordinates before empty radii: RangeError']
    errors+=['empty source before matrix validation: TypeError']
    if engine=='webkit':errors+=['interface arity: 0,1,5,2']
    assert value['results']['errors']==errors,(engine,value['results']['errors'])
a.output.mkdir(parents=True,exist_ok=True)
rows=[];semantics=[]
def pixels(case):
    raw=bytes.fromhex(case['rgba']);assert len(raw)==64*48*4
    return [tuple((raw[i+j]*raw[i+3]+127)//255 for j in range(3))+(raw[i+3],) for i in range(0,len(raw),4)]
def fresh_oracle(actual,witness):
    area=0
    for i,(v,w) in enumerate(zip(actual,witness)):
        x,y=i%64,i//64;box=4<=x<16 and 4<=y<16
        assert w==((255,0,0,255) if box else (0,0,0,0)),('reviewed browser square changed',i,w)
        assert v[0]==v[3] and v[1]==v[2]==0
        if not box or x<y:assert v[3]==0,(i,v)
        elif x>y:assert v[3]==255,(i,v)
        else:assert 112<=v[3]<=144,(i,v)
        area+=v[3]/255
    assert 71<=area<=73,area
for backend in ('roman','cairo','thorvg'):
    path=a.output/(backend+'.json')
    run=subprocess.run([str(a.native.resolve()),str(a.assets.resolve()),backend,str(source),str(path.resolve())],capture_output=True,text=True,timeout=60)
    (a.output/(backend+'.log')).write_text(run.stdout+run.stderr)
    assert run.returncode==0,run.stderr[-3000:]
    actual=json.loads(path.read_text());assert not actual['errors'],actual['errors']
    for engine,ref in refs.items():
        expected=ref['results'];assert len(actual['cases'])==len(expected['cases'])==26
        for item,witness in zip(actual['cases'],expected['cases']):
            assert item['name']==witness['name'];name=item['name'];v,w=pixels(item),pixels(witness)
            reviewed=None
            if name in fresh:
                fresh_oracle(v,w)
                reviewed='HTML creates a final fresh subpath; native triangle and browser square independently checked.'
            maximum=interior=edge=0
            for i,(x,y) in enumerate(zip(v,w)):
                delta=max(abs(c-d) for c,d in zip(x,y));maximum=max(maximum,delta)
                if delta<=3:continue
                px,py=i%64,i//64
                adjacent=[w[r*64+c] for r in range(max(0,py-1),min(48,py+2)) for c in range(max(0,px-1),min(64,px+2))]
                if all(q==y for q in adjacent):interior+=1
                else:edge+=1
            row=dict(backend=backend,engine=engine,name=name,max_premultiplied_error=maximum,boundary_pixels_over_3=edge,
                     interior_pixels_over_3=interior,reviewed_difference=reviewed)
            rows.append(row);assert not interior or reviewed,row
        assert len(actual['queries'])==len(expected['queries'])==20
        for v,w in zip(actual['queries'],expected['queries']):
            assert v['name']==w['name']
            difference=engine=='blink' and v['name']=='degenerate fill boundary'
            if difference:assert v['value'] is True and w['value'] is False
            else:assert v==w,(engine,v,w)
            semantics.append(dict(backend=backend,engine=engine,kind='query',native=v,witness=w,reviewed_difference=difference))
        for kind in ('conversions','observations'):
            assert len(actual[kind])==len(expected[kind])
            for v,w in zip(actual[kind],expected[kind]):
                assert v['name']==w['name'];difference=False
                if v['name']=='empty source before matrix validation':
                    assert v['value']=='none' and w['value']=='TypeError';difference=True
                elif v['name']=='nonfinite coordinates before empty radii' and engine=='blink':
                    assert v['value']=='none' and w['value']=='RangeError';difference=True
                elif v['name']=='interface arity' and engine=='webkit':
                    assert v['value']==[0,1,4,2] and w['value']==[0,1,5,2];difference=True
                else:assert v==w,(engine,v,w)
                semantics.append(dict(backend=backend,engine=engine,kind=kind,native=v,witness=w,reviewed_difference=difference))
(a.output/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
(a.output/'semantics.json').write_text(json.dumps(semantics,indent=2)+'\n')
print(json.dumps(dict(cases=26,raster_comparisons=len(rows),reviewed_raster_differences=sum(bool(x['reviewed_difference']) for x in rows),
    semantic_comparisons=len(semantics),reviewed_semantic_differences=sum(x['reviewed_difference'] for x in semantics),unreviewed_differences=0)))
