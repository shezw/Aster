#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Scene oracle independent of rasterizer and integer compositing kernel."""
import json,math,sys
from pathlib import Path
from canvas_composite_kernel import composite
ops=['source-over','source-in','source-out','source-atop','destination-over','destination-in','destination-out','destination-atop','lighter','copy','xor','multiply','screen']
def rgba(r,g,b,a):return [r/255*a,g/255*a,b/255*a,a]
def premul(p):return [c/255*p[3]/255 for c in p[:3]]+[p[3]/255]
def expected(name,x,y):
    if name.startswith(('alpha ','opaque ')):
        prefix,mode=name.split();opaque=prefix=='opaque';d=rgba(210,80,30,.6) if x<6 and y<6 else [0,0,0,0]
        if opaque:d[3]=1
        s=rgba(40,150,220,.35) if x>=2 and y>=2 else [0,0,0,0]
        return composite(s,d,ops.index(mode),opaque=opaque),2
    if name.startswith('clip '):
        _,mode,fractional=name.split();a=1.5 if fractional=='true' else 1;b=a+5
        cover=max(0,min(x+1,b)-max(x,a))*max(0,min(y+1,b)-max(y,a))
        return composite(rgba(0,0,255,.5) if x>=3 else [0]*4,rgba(255,0,0,1),ops.index(mode),cover),2
    if name.startswith(('complex clip ','mask ')):
        shape=name.split()[-1];n=64
        def inside(px,py):
            if shape=='circle':return (px-4)**2+(py-4)**2<=9
            return px>=1 and py>=1 and px+py<=8 and (shape!='nested' or (2<=px<=6 and 2<=py<=6))
        cover=sum(inside(x+(i+.5)/n,y+(j+.5)/n) for i in range(n) for j in range(n))/(n*n)
        # 3 px circles exercise the renderer's established curve flattening.
        # Allow coverage error only at the analytical curved boundary; the
        # compositing equation is separately checked against the mask control.
        tolerance=16 if shape=='circle' and 0<cover<1 else 3
        return ([cover]*4 if name.startswith('mask ') else composite(rgba(0,0,255,.5) if x>=3 else [0]*4,rgba(255,0,0,1),ops.index('copy'),cover)),tolerance
    return None
if __name__=='__main__':
    actual_dir,reference_dir,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True)
    oracles=[];comparisons=[]
    for backend in ('roman','cairo','thorvg'):
        data=json.loads((actual_dir/f'canvas-composite-{backend}.json').read_text());assert not data['errors'],data['errors']
        assert len(data['cases'])==52;assert data['observations']==[{'name':'optional overlay','actual':'multiply'}]
        by_name={c['name']:c for c in data['cases']}
        for case in data['cases']:
            pixels=case['pixels'];errors=[];tolerance=0;ratios=[]
            for y in range(8):
                for x in range(8):
                    reference=expected(case['name'],x,y)
                    if reference is None:continue
                    want,tolerance=reference;value=premul(pixels[(y*8+x)*4:(y*8+x+1)*4])
                    errors.extend(abs(a-b)*255 for a,b in zip(value,want))
                    ratios.append(max(abs(a-b)*255 for a,b in zip(value,want))/tolerance)
            if errors:
                error=max(errors);assert max(ratios)<=1,(backend,case['name'],error,max(ratios))
                oracles.append(dict(backend=backend,scene=case['name'],max_premultiplied_error=error,max_tolerance_fraction=max(ratios)))
            if case['name'].startswith('complex clip '):
                mask=by_name['mask '+case['name'].split()[-1]]['pixels'];maximum=0
                for k in range(0,len(pixels),4):
                    want=composite(rgba(0,0,255,128/255) if k//4%8>=3 else [0]*4,rgba(255,0,0,1),9,mask[k+3]/255)
                    error=max(abs(a-b)*255 for a,b in zip(premul(pixels[k:k+4]),want));maximum=max(maximum,error)
                assert maximum<=2,(backend,case['name'],'mask equation',maximum)
                oracles.append(dict(backend=backend,scene=case['name']+' mask equation',max_premultiplied_error=maximum,tolerance=2))
        for engine in ('webkit','blink'):
            ref=json.loads((reference_dir/f'{engine}.json').read_text())['results'];assert not ref['errors']
            assert len(ref['cases'])==len(data['cases'])
            for a,b in zip(data['cases'],ref['cases']):
                assert a['name']==b['name'];name=a['name'];errors=[]
                for k in range(0,len(a['pixels']),4):errors.extend(abs(x-y)*255 for x,y in zip(premul(a['pixels'][k:k+4]),premul(b['pixels'][k:k+4])))
                error=max(errors);reason=''
                if engine=='webkit' and name.startswith('opaque '):reason='WKWebView ignores alpha:false; independent opaque oracle is authoritative'
                elif engine=='webkit' and name.startswith('clip ') and name.endswith('true'):reason='WebKit fractional Canvas clip differs; independently integrated rectangle coverage'
                elif (engine=='blink' and name=='clip copy true') or name.startswith('complex clip '):reason='Browser copy clip coverage differs from one application of the drawing-model clip; independent geometric and mask-control oracles'
                elif name=='mask circle':
                    reason='Browser and native curve coverage differ on the 3 px circle boundary; independent area oracle limits native error'
                    for k in range(0,len(a['pixels']),4):
                        want,_=expected(name,k//4%8,k//4//8)
                        if want[3] in (0,1):assert max(abs(x-y)*255 for x,y in zip(premul(a['pixels'][k:k+4]),premul(b['pixels'][k:k+4])))<=3
                elif engine=='webkit' and name=='singular pattern then normal':reason='WebKit singular pattern does not clear copy destination'
                tolerance=16 if name in ('complex clip circle','mask circle') else 3
                assert error<=tolerance or reason,(backend,engine,name,error)
                comparisons.append(dict(backend=backend,engine=engine,scene=name,max_premultiplied_error=error,tolerance=tolerance,classified_difference=reason))
    (out/'oracles.json').write_text(json.dumps(oracles,indent=2)+'\n')
    (out/'comparison.json').write_text(json.dumps(comparisons,indent=2)+'\n')
    print(f'PASS {len(oracles)} independent scene oracles; {len(comparisons)} browser comparisons with explicit differences')
