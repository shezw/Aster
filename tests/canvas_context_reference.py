#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Opaque pixel oracle; browser observations are separate from conformance."""
import json
from pathlib import Path
import sys
results,references,output=map(Path,sys.argv[1:]);output.mkdir(parents=True,exist_ok=True)
black=[0,0,0,255]*16;transparent=[0]*64;red=[255,0,0,255]*16
outside=[0]*144
for y in range(1,5):
    for x in range(1,5):outside[(y*6+x)*4+3]=255
put=[251,30,91,255,41,209,88,255,7,57,191,255,31,61,91,255]
partial=put+[128,128,128,255]*12
for y in range(4):
    for x in (1,2):partial[(y*4+x)*4:(y*4+x+1)*4]=[0,0,0,255]
fractional=partial.copy()
for y in range(4):
    for x in range(4):
        amount=max(0,min(x+1,2.5)-max(x,.5))*max(0,min(y+1,2.5)-max(y,.5))
        for k in range(3):fractional[(y*4+x)*4+k]=round(partial[(y*4+x)*4+k]*(1-amount))
expected=[('opaque initial',black,0),('outside opaque',outside,0),('alpha source-over',[128,128,128,255]*16,1),
    ('opaque put alpha ignored',put,0),('partial clear',partial,1),('fractional clipped clear',fractional,2),
    ('opaque reset',black,0),('opaque resize',black,0),('opaque blank image source',black,0),
    ('opaque pattern snapshot',black,0),('transparent initial',transparent,0),('transparent onto opaque',red,0),('opaque self copy',red,0)]
rows=[];oracles=[]
for backend in ('roman','cairo','thorvg'):
    actual=json.loads((results/f'canvas-context-{backend}.json').read_text());assert actual['errors']==[],actual['errors']
    assert len(actual['cases'])==len(expected)
    for case,(name,pixels,tolerance) in zip(actual['cases'],expected):
        assert case['name']==name and len(case['pixels'])==len(pixels)
        error=max(abs(x-y) for x,y in zip(case['pixels'],pixels));assert error<=tolerance,(backend,name,error)
        oracles.append(dict(backend=backend,scene=name,max_error=error,tolerance=tolerance))
    assert actual['observations'][0]['order']==['alpha','colorSpace','colorType','desynchronized','toneMapping','tone.mode','willReadFrequently']
    assert actual['observations'][-1]==dict(name='reentrant',same=True,current=True,alpha=False)
    for row in actual['observations'][1:-1]:
        settings=row['actual'];assert settings['colorSpace']=='srgb' and settings['colorType']=='unorm8'
        assert settings['toneMapping']=={'mode':'standard'} and settings['desynchronized'] is False
    for engine in ('webkit','blink'):
        reference=json.loads((references/f'{engine}.json').read_text())['results']
        assert len(reference['cases'])==len(expected)
        for native,browser in zip(actual['cases'],reference['cases']):
            assert native['name']==browser['name'];error=max(abs(x-y) for x,y in zip(native['pixels'],browser['pixels']))
            if error>2:
                allowed=('opaque initial','outside opaque','alpha source-over','opaque put alpha ignored','partial clear','fractional clipped clear',
                         'opaque reset','opaque resize','opaque blank image source','opaque pattern snapshot') if engine=='webkit' else (
                         'opaque initial','outside opaque','opaque put alpha ignored','partial clear','fractional clipped clear')
                assert native['name'] in allowed,(backend,engine,native['name'],error)
            rows.append(dict(backend=backend,engine=engine,scene=native['name'],max_error=error,
                             matches_within_2=error<=2,note=None if error<=2 else 'explicit browser opacity difference; native independently checked'))
(output/'oracles.json').write_text(json.dumps(oracles,indent=2)+'\n')
(output/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
print(json.dumps(dict(independent_oracles=len(oracles),browser_observations=len(rows),within_2=sum(r['matches_within_2'] for r in rows))))
