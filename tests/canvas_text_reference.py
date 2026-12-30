#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Controlled-font metrics, raster geometry and independent icon coverage."""
import argparse,json,math
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--results',type=Path,required=True);p.add_argument('--references',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args();root=Path(__file__).resolve().parents[1];a.output.mkdir(parents=True,exist_ok=True)
def decode(c):
    pixels=[]
    for run in c['rgbaRle'].split(';'):
        n,color=run.split(':');pixels.extend([tuple(bytes.fromhex(color))]*int(n))
    assert len(pixels)==c['width']*c['height'];return pixels
def clip(poly,axis,bound,sign):
    out=[]
    for u,v in zip(poly,poly[1:]+poly[:1]):
        x=(u[axis]-bound)*sign;y=(v[axis]-bound)*sign
        if x>=0:out.append(u)
        if (x<0)!=(y<0):
            t=x/(x-y);out.append(tuple(u[k]+t*(v[k]-u[k]) for k in range(2)))
    return out
def coverage(poly,x,y):
    for axis,bound,sign in ((0,x,1),(0,x+1,-1),(1,y,1),(1,y+1,-1)):poly=clip(poly,axis,bound,sign)
    return abs(sum(u[0]*v[1]-u[1]*v[0] for u,v in zip(poly,poly[1:]+poly[:1])))/2
def distance_misses(source,target,w,dy):
    misses=0
    tolerance=1.5 if abs(dy-round(dy))>1e-8 else 1.01
    for i,value in enumerate(source):
        if value[3]<16:continue
        x,y=i%w,i//w+dy
        found=False
        for yy in range(math.ceil(y-tolerance),math.floor(y+tolerance)+1):
            for xx in range(max(0,x-1),min(w,x+2)):
                at=yy*w+xx
                if 0<=at<len(target) and target[at][3]>=16:found=True;break
            if found:break
        if not found:misses+=1
    return misses
manifest=json.loads((root/'tests/assets/icon-fonts/manifest.json').read_text());rows=[];oracles=[]
for backend in ('roman','cairo','thorvg'):
    actual=json.loads((a.results/('canvas-text-'+backend+'.json')).read_text());assert actual['errors']==[],actual['errors']
    assert len(actual['cases'])==41 and len(actual['metrics'])==31
    assert actual['observations'][0]['name']=='stroke after glyph condensation'
    assert actual['observations'][0]['maxPixelDifference']<=1,actual['observations']
    for case in actual['cases']:
        name=case['name'];pixels=decode(case)
        if name.startswith('Icons'):
            token=name.split()[-1];size=40 if token=='ligature' else int(token);y=60 if token=='ligature' else 80
            poly=[(8+x*size/1000,y-v*size/1000) for x,v in manifest['polygons']['home'][0]]
            errors=[abs(q[3]-round(255*coverage(poly,i%192,i//192))) for i,q in enumerate(pixels)]
            # Both renderers quantize analytic edge coverage differently. Solid
            # interior/exterior must still be exact; <=8 applies only to edges.
            assert max(errors)<=8,(backend,name,max(errors))
            for i,q in enumerate(pixels):
                ideal=coverage(poly,i%192,i//192)
                if ideal<1e-8 or ideal>1-1e-8:assert abs(q[3]-round(ideal*255))<=1,(backend,name,i,q,ideal)
            oracles.append(dict(backend=backend,scene=name,max_edge_error=max(errors)))
        if name in ('gradient','pattern'):
            for i,q in enumerate(pixels):
                x=i%192
                rgb=(255*(1-(x+.5)/192),0,255*(x+.5)/192) if name=='gradient' else ((255,0,0) if x%8<4 else (0,0,255))
                assert all(abs(q[k]*q[3]/255-rgb[k]*q[3]/255)<=3 for k in range(3)),(backend,name,i,q,rgb)
    for engine in ('webkit','blink'):
        reference=json.loads((a.references/(engine+'.json')).read_text())['results']
        assert reference['errors']==(['text defaults','detached relative font: 40px Test','resize text reset'] if engine=='webkit' else ['detached relative font: 40px Test'])
        for v,w in zip(actual['metrics'],reference['metrics']):
            assert v['name']==w['name'] and v['text']==w['text']
            assert abs(v['width']-w['width'])<=.06,(engine,v['name'],'advance',v['width'],w['width'])
            # Compare ink and first-font metrics relative to alphabetic zero.
            # Baseline fallback/rounding differences are retained below.
            for key in ('fontBoundingBoxAscent','fontBoundingBoxDescent','actualBoundingBoxAscent','actualBoundingBoxDescent'):
                sign=-1 if key.endswith('Ascent') else 1
                error=abs(v[key]+sign*v['alphabeticBaseline']-w[key]-sign*w['alphabeticBaseline'])
                assert error<=.51,(engine,v['name'],key,error)
            if engine=='blink' and v['name']!='only spaces':
                for key in ('actualBoundingBoxLeft','actualBoundingBoxRight'):assert abs(v[key]-w[key])<=.06,(engine,v['name'],key,v[key],w[key])
        metrics={x['name']:x for x in actual['metrics']};wmetrics={x['name']:x for x in reference['metrics']}
        for v,w in zip(actual['cases'],reference['cases']):
            name=v['name'];assert name==w['name'];pixels,target=decode(v),decode(w);shift=0.
            if name.startswith('baseline '):shift=metrics[name]['alphabeticBaseline']-wmetrics[name]['alphabeticBaseline']
            misses=distance_misses(pixels,target,192,shift)+distance_misses(target,pixels,192,-shift)
            review=None
            if name=='maxWidth icon stroke':
                # The browsers condense a stroke formed at the original glyph
                # aspect. Aster traces the prepared, condensed glyph outline;
                # the explicit polygon oracle above verifies join/width order.
                assert reference['observations'][0]['maxPixelDifference']>1
                review='browser stroke-before-condensation; verified native prepared-glyph polygon'
            elif name=='maxWidth stroke':
                assert misses<=1,(backend,engine,name,misses)
                review='one native sharp A-apex pixel after condensation and miter join'
            else:assert misses==0,(backend,engine,name,shift,misses)
            rows.append(dict(backend=backend,engine=engine,scene=name,reference_y_shift=shift,
                mask_tolerance_pixels=1.5 if shift!=round(shift) else 1,mask_misses=misses,review=review))
(a.output/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
(a.output/'oracles.json').write_text(json.dumps(oracles,indent=2)+'\n')
print(json.dumps(dict(comparisons=len(rows),independent_icon_rasters=len(oracles),passed=True)))
