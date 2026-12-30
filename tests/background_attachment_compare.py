#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Classify all background page comparisons, including browser divergences.
Straight interiors require channel error <=2. Only the four known PDF border
corners allow 3. Curved edges allow a one-pixel geometric band, independently
constructed from the CSS boxes/radii; geometry outside that band is strict.
Two WebKit divergences stay explicit and are checked against an independent
native geometry/color model and Blink, not counted as matching WebKit.
"""
import argparse,json,math
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--references',type=Path);a=p.parse_args()
root=a.output;refs=a.references or root
def rounded(x,y,bx,by,w,h,rx,ry):
    if not (bx<=x<bx+w and by<=y<by+h):return False
    if not rx or not ry:return True
    cx=max(bx+rx,min(bx+w-rx,x));cy=max(by+ry,min(by+h-ry,y))
    return ((x-cx)/rx)**2+((y-cy)/ry)**2<=1
def capsule(x,y):
    for top,offset in ((24,0),(54,80)):
        if 20<=x<100 and top<=y<top+22 and rounded(x+offset,y,20,top,160,22,80,10):return True
    return False
def edge(function,x,y):
    states=[function(x+dx,y+dy) for dx in (-1,0,1) for dy in (-1,0,1)]
    return any(states) and not all(states)
def curved_band(scene,x,y):
    if scene=='inline-radius':return edge(capsule,x,y)
    if scene.startswith('local-rounded'):
        radius=10 if scene=='local-rounded-small' else 35
        for bx,by,w,h,r in ((20,20,100,100,radius),(21,21,98,98,radius-1),(41,41,58,58,max(0,radius-21))):
            if edge(lambda x,y:rounded(x,y,bx,by,w,h,r,r),x,y):return True
    return False
def rgb(path):return list(Image.open(path).convert('RGB').crop((0,0,240,180)).getdata())
rows=[];errors=[];models=[]
scenes=sorted(p.name for p in root.iterdir() if p.is_dir() and (p/'cairo.png').exists())
assert len(scenes)==20,scenes
for scene in scenes:
    native={backend:rgb(root/scene/(backend+'.png')) for backend in ('roman','cairo','thorvg')}
    for backend,pixels in native.items():
        # Independent shape/stop models justify the selected behavior when
        # the browsers disagree, rather than treating that difference as AA.
        checked=bad=0
        if scene in ('inline-radius','local-rtl'):
            for i,color in enumerate(pixels):
                x,y=i%240,i//240
                if scene=='inline-radius':
                    if edge(capsule,x+.5,y+.5):continue
                    expected=(255,0,0) if capsule(x+.5,y+.5) else (255,255,255)
                else:
                    if not (22<=x<119 and 22<=y<119):continue
                    r=(x+.5+281)/440*255;expected=(round(r),0,round(255-r))
                checked+=1;bad+=max(abs(c-e) for c,e in zip(color,expected))>2
            models.append(dict(scene=scene,backend=backend,checked=checked,bad=bad))
            if bad:errors.append(f'{scene}/{backend}: independent model {bad} bad pixels')
        for engine in ('webkit','blink'):
            reference=rgb(refs/scene/(engine+'.png'));bad=0;edge_pixels=0;maximum=0;interior_max=0;different=0
            divergence=engine=='webkit' and scene in ('local-rtl','inline-radius')
            for i,(left,right) in enumerate(zip(pixels,reference)):
                x,y=i%240,i//240;delta=max(abs(c-d) for c,d in zip(left,right));maximum=max(maximum,delta);different+=delta>2
                if divergence:continue
                if curved_band(scene,x+.5,y+.5):edge_pixels+=delta>2;continue
                interior_max=max(interior_max,delta)
                corner=scene.startswith('local-') and x in (20,119) and y in (20,119)
                if delta>(3 if corner else 2):bad+=1
            classification='webkit_divergence' if divergence else 'curved_edge_band' if edge_pixels else 'pdf_border_corner' if different else 'pixel_match'
            rows.append(dict(scene=scene,backend=backend,reference=engine,classification=classification,
                max_delta=maximum,pixels_over_2=different,edge_band_pixels_over_2=edge_pixels,interior_max_delta=interior_max,unexpected_pixels=bad))
            if bad:errors.append(f'{scene}/{backend}/{engine}: {bad} unexpected pixels')
result=dict(passed=not errors,comparison_count=len(rows),rows=rows,independent_models=models,errors=errors)
# Keep known reference differences separate from the passing geometry checks.
result['webkit_pixel_parity']=False
(root/'validated-comparison.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps({'passed':not errors,'comparisons':len(rows),'classes':{k:sum(x['classification']==k for x in rows) for k in sorted({x['classification'] for x in rows})},'errors':errors},indent=2))
assert not errors,errors
