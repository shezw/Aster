#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare the same gradient corpus, retaining the observed WebKit mutation gap."""
import argparse,json
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--results',type=Path,required=True);p.add_argument('--references',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args();rows=[]
assert (a.references/'reference.html').read_text()=='<!doctype html><body><script>'+(Path(__file__).parent/'canvas_gradients.js').read_text()+'</script>'
def pixels(case):
    data=bytes.fromhex(case['rgba']);assert len(data)==64*48*4
    return [tuple((data[i+j]*data[i+3]+127)//255 for j in range(3))+(data[i+3],) for i in range(0,len(data),4)]
for backend in ('roman','cairo','thorvg'):
    actual=json.loads((a.results/('canvas-gradients-'+backend+'.json')).read_text());assert not actual['errors'] and len(actual['cases'])==27
    for engine in ('webkit','blink'):
        reference=json.loads((a.references/(engine+'.json')).read_text())['results'];assert len(reference['cases'])==27
        assert actual['conversions']==reference['conversions']
        assert reference['errors']==(['stop snapshot at submission pixel 31,32: 129,0,125,255'] if engine=='webkit' else [])
        for sample,witness in zip(actual['cases'],reference['cases']):
            name=sample['name'];assert name==witness['name'];v,w=pixels(sample),pixels(witness);reviewed=None
            limit=4 if name=='unpremultiplied color interpolation' else 3
            deltas=[max(abs(c-d) for c,d in zip(x,y)) for x,y in zip(v,w)]
            if engine=='webkit' and name=='stop snapshot at submission':
                # Explicit two-region oracle: upper half is the old two-stop
                # gradient, lower half adds green. WebKit retains the old ramp.
                for y in range(48):
                    for x in range(64):
                        t=(x+.5)/64;r=round(255*(1-t));b=round(255*t);old=(r,0,b,255)
                        newer=(round(255*(1-2*t)),round(255*2*t),0,255) if t<.5 else (0,round(255*(2-2*t)),round(255*(2*t-1)),255)
                        want=old if y<24 else newer;i=y*64+x
                        assert max(abs(c-d) for c,d in zip(v[i],want))<=3
                        assert max(abs(c-d) for c,d in zip(w[i],old))<=3
                reviewed='Observed WebKit retains the old stops for subsequent drawing; Aster and Blink use current stops and preserve already-submitted pixels.'
            else:assert max(deltas)<=limit,(backend,engine,name,max(deltas),limit)
            rows.append(dict(backend=backend,engine=engine,name=name,max_premultiplied_error=max(deltas),tolerance=limit,reviewed_difference=reviewed))
a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(rows,indent=2)+'\n')
print('PASS',len(rows),'comparisons;',sum(bool(x['reviewed_difference']) for x in rows),'explicit WebKit mutation differences')
