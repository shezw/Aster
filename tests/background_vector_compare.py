#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Keep PDF reference discrepancies explicit; independently check native
fractional coverage and alpha blending instead of widening color tolerances.
This verifies the no-repeat increment, not complete SVG backgrounds.
"""
import argparse,json
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--references',type=Path);a=p.parse_args()
root=a.output;refs=a.references or root
def rgb(path):return list(Image.open(path).convert('RGB').crop((0,0,240,180)).getdata())
def coverage(x,y):
    return max(0,min(x+1,63.75)-max(x,30.25))*max(0,min(y+1,50.75)-max(y,31.5))
def edge(x,y):
    return ((abs(x+.5-30.25)<=1 or abs(x+.5-63.75)<=1) and 30.5<=y+.5<=51.75) or \
           ((abs(y+.5-31.5)<=1 or abs(y+.5-50.75)<=1) and 29.25<=x+.5<=64.75)
rows=[];errors=[];models=[]
scenes=sorted(p.name for p in root.iterdir() if p.is_dir() and (p/'cairo.png').exists())
assert len(scenes)==16,scenes
for scene in scenes:
    for backend in ('roman','cairo','thorvg'):
        native=rgb(root/scene/(backend+'.png'))
        if scene in ('svg-fractional','svg-alpha'):
            bad=0
            for i,color in enumerate(native):
                x,y=i%240,i//240
                if scene=='svg-fractional':
                    green=round(255*(1-coverage(x,y)));expected=(255,green,green)
                elif 30<=x<110 and 40<=y<80:expected=(128,0,127)
                elif 20<=x<120 and 20<=y<100:expected=(0,0,255)
                else:expected=(255,255,255)
                bad+=max(abs(c-e) for c,e in zip(color,expected))>2
            models.append(dict(scene=scene,backend=backend,pixels=len(native),bad=bad))
            if bad:errors.append(f'{scene}/{backend}: native model differs at {bad} pixels')
        for engine in ('webkit','blink'):
            reference=rgb(refs/scene/(engine+'.png'));different=maximum=bad=0
            category='pixel_match'
            if scene=='svg-fractional':category='pdf_fractional_edge'
            if scene=='svg-alpha' and engine=='webkit':category='webkit_pdf_color_divergence'
            if scene=='svg-local' and engine=='blink':category='pdf_border_corner'
            for i,(actual,expected) in enumerate(zip(native,reference)):
                x,y=i%240,i//240;delta=max(abs(c-d) for c,d in zip(actual,expected));maximum=max(maximum,delta);different+=delta>2
                if category=='webkit_pdf_color_divergence' and 30<=x<110 and 40<=y<80:
                    # The retained PDF witness differs in green inside this
                    # translucent rectangle. Red/blue and the rest of the
                    # image still receive the ordinary strict comparison.
                    bad+=max(abs(actual[k]-expected[k]) for k in (0,2))>2
                    continue
                if category=='pdf_fractional_edge' and edge(x,y):continue
                allowed=3 if category=='pdf_border_corner' and x in (20,119) and y in (20,119) else 2
                bad+=delta>allowed
            if bad:errors.append(f'{scene}/{backend}/{engine}: {bad} unexplained pixels')
            rows.append(dict(scene=scene,backend=backend,reference=engine,category=category,max_delta=maximum,pixels_over_2=different,unexplained=bad))
counts={category:sum(r['category']==category for r in rows) for category in sorted({r['category'] for r in rows})}
result=dict(passed=not errors,comparisons=len(rows),counts=counts,complete_pixel_parity=False,
            models=models,rows=rows,errors=errors,scope='private SVG no-repeat; PDF export references, not window acceptance')
(root/'validated-comparison.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps({k:v for k,v in result.items() if k not in ('models','rows')},indent=2))
raise SystemExit(bool(errors))
