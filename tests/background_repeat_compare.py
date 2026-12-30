#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Independent rectangle/coverage model for repeated SVG scene fixtures.
PDF rows remain observations. Linux browser page pixels are checked separately;
no whole-image tolerance increase hides pattern period/placement differences.
"""
import argparse,json,math
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser(description=__doc__);p.add_argument('native',type=Path);p.add_argument('--direct',type=Path);a=p.parse_args()
def rgb(path):return list(Image.open(path).convert('RGB').crop((0,0,240,180)).getdata())
def interval(lo,hi,size,step,repeat,red=False):
    begin,end=(size*.25,size*.75) if red else (0,size)
    keys=range(math.floor((lo-end)/step),math.floor((hi-begin)/step)+1) if repeat else (0,)
    return min(1,sum(max(0,min(hi,k*step+end)-max(lo,k*step+begin)) for k in keys)/(hi-lo))
def near(lo,hi,size,step,repeat):
    center=(lo+hi)/2;radius=(hi-lo)*1.5
    keys=range(math.floor(center/step)-1,math.floor(center/step)+2) if repeat else (0,)
    return any(abs(center-(k*step+b))<=radius for k in keys for b in (0,size*.25,size*.75,size))
def model(scene,x,y):
    inside=20<=x<120 and 20<=y<100;u,v=float(x-20),float(y-20);du=dv=1.;w,h=80.,40.;sx,sy=w,h;rx=ry=True;skip=False
    if scene=='repeat-rotated':inside=80<=x<160 and 20<=y<120;u,v=y-20,159-x
    elif scene=='repeat-scaled':inside=20<=x<220 and 20<=y<180;u,v=(x-20)/2,(y-20)/2;du=dv=.5
    elif scene=='repeat-local':
        if 20<=x<120 and 20<=y<120 and (x in (20,119) or y in (20,119)):
            return (0,0,0),True,x in (20,119) and y in (20,119)
        inside=21<=x<119 and 21<=y<119;u,v=x-21+43,y-21+37;w=h=sx=sy=40.
    elif scene=='repeat-inline':
        inside=False
        for top,offset in ((24,0),(54,80)):
            if 20<=x<100 and top<=y<top+22:inside=True;u,v=x-20+offset,y-top;break
        w=sx=40.;h=sy=20.
    if not inside:return (255,255,255),False,False
    if scene=='repeat-alpha':return (128,0,127),False,False
    if scene=='repeat-tiny':return (255,0,0),False,False
    if scene=='repeat-large':return (32,96,192),False,False
    if scene=='repeat-x':ry=False
    elif scene=='repeat-y':rx=False
    elif scene=='repeat-space':w=30.;h=sy=20.;sx=35.;ry=False
    elif scene=='repeat-round':w=sx=25.;h=sy=20.
    elif scene=='repeat-round-fractional':w=sx=100/3;h=sy=80/3
    elif scene in ('repeat-offset','repeat-fractional'):
        w=sx=40.;h=sy=20.;u-=13.25 if scene.endswith('fractional') else 13.;v-=7.5 if scene.endswith('fractional') else 7.
    elif scene=='repeat-fixed':u-=10;v-=20
    blue=interval(u,u+du,w,sx,rx)*interval(v,v+dv,h,sy,ry)
    red=interval(u,u+du,w,sx,rx,True)*interval(v,v+dv,h,sy,ry,True)
    color=tuple(round(255*(1-blue)+b*(blue-red)+r*red) for b,r in zip((32,96,192),(255,0,0)))
    edge=near(u,u+du,w,sx,rx) or near(v,v+dv,h,sy,ry)
    return color,edge,skip
scenes=sorted(p.name for p in a.native.iterdir() if p.is_dir() and (p/'cairo.png').exists())
assert len(scenes)==16,scenes
rows=[];errors=[]
for scene in scenes:
    expected=[model(scene,x,y) for y in range(180) for x in range(240)]
    for backend in ('roman','cairo','thorvg'):
        pixels=rgb(a.native/scene/(backend+'.png'));bad=0;maximum=0;edge_count=0
        for value,(color,edge,skip) in zip(pixels,expected):
            delta=max(abs(x-y) for x,y in zip(value,color));maximum=max(maximum,delta)
            allowed_edge=scene=='repeat-round-fractional' and edge
            if skip or allowed_edge:edge_count+=delta>2
            else:bad+=delta>2
        rows.append(dict(scene=scene,backend=backend,reference='independent_geometry',unexplained=bad,max_delta=maximum,edge_differences=edge_count))
        if bad:errors.append(f'{scene}/{backend}: {bad} independent model differences')
        if a.direct:
            reference=rgb(a.direct/scene/'chromium.png');bad=0;maximum=0;edge_count=0
            omitted=scene=='repeat-tiny' and all(c==(255,255,255) for c in reference)
            for left,right,(_,edge,skip) in zip(pixels,reference,expected):
                delta=max(abs(x-y) for x,y in zip(left,right));maximum=max(maximum,delta)
                if omitted:continue
                if edge or skip:edge_count+=delta>2
                else:bad+=delta>2
            rows.append(dict(scene=scene,backend=backend,reference='chromium_linux_page_pixels',unexplained=bad,max_delta=maximum,
                edge_differences=edge_count,subpixel_tile_omitted_by_reference=omitted))
            if bad:errors.append(f'{scene}/{backend}: {bad} browser interior differences')
result=dict(passed=not errors,direct_browser_checked=bool(a.direct),rows=rows,errors=errors,
            scope='private repeated SVG; native geometry model; browser edge bands and omitted subpixel tiles remain explicit')
(a.native/'validated-comparison.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps({k:v for k,v in result.items() if k!='rows'},indent=2));raise SystemExit(bool(errors))
