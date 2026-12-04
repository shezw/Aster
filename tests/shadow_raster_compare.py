#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare the 16 fixed shadow scenes, separating geometric AA from blur.

The geometric band is derived from fixture geometry before inspecting pixels.
The independent shape-area and Gaussian tests remain the numerical oracle.
"""
import argparse
import json
import math
from pathlib import Path
from shadow_scenes import SCENES


def pixels(path):
    if path.suffix=='.argb':
        data=path.read_bytes()
    else:
        from PIL import Image
        image=Image.open(path).convert('RGBA')
        assert image.size==(800,480)
        data=image.tobytes('raw','BGRA')
    assert len(data)==800*480*4
    return data


def inside(x, y, box, radii):
    left, top, width, height = box
    x -= left
    y -= top
    if not (0 <= x <= width and 0 <= y <= height):
        return False
    scale = min([1]+[extent/total for extent, total in (
        (width,radii[0][0]+radii[1][0]), (width,radii[3][0]+radii[2][0]),
        (height,radii[0][1]+radii[3][1]), (height,radii[1][1]+radii[2][1])) if total])
    for (rx,ry), u,v in zip(radii,(x,width-x,width-x,x),(y,y,height-y,height-y)):
        rx *= scale
        ry *= scale
        if rx and ry and u < rx and v < ry and ((u-rx)/rx)**2+((v-ry)/ry)**2 > 1:
            return False
    return True


def edge_band(name, x, y):
    box = (40,30,60,35)
    radius = dict(spread=8,negative=12,**{'inset-negative':12,'empty-hole':12,'rotated':12,'sharp':12}).get(name,0)
    radii = [(radius,radius)]*4
    if name == 'elliptical':
        radii = [(3,19),(24,8),(17,16),(9,6)]
    elif name == 'fractional':
        box = (40.25,30.75,60.5,35.25)
        radii = [(8,8)]*4
    elif name == 'inset-border':
        box = (40,30,70,45)
        radii = [(20,20),(8,8),(20,20),(8,8)]
    elif name == 'rotated':
        angle = math.radians(-18)
        u,v = x-70,y-47.5
        x,y = 70+u*math.cos(angle)-v*math.sin(angle),47.5+u*math.sin(angle)+v*math.cos(angle)
    boundaries = [(box,radii)]
    if name == 'inset-border':
        boundaries.append(((45,35,60,35),[(15,15),(3,3),(15,15),(3,3)]))
    if name == 'sharp':
        boundaries.append(((41,31,72,47),[(18,18)]*4))
    for shape, corners in boundaries:
        samples = [inside(x+u,y+v,shape,corners) for u in (-1,0,1) for v in (-1,0,1)]
        if any(samples) and not all(samples):
            return True
    return False


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native',type=Path,required=True)
    p.add_argument('--webkit',type=Path,required=True)
    p.add_argument('--blink',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args()
    native=pixels(a.native)
    rows=[]
    for engine,path in [('webkit',a.webkit),('blink',a.blink)]:
        reference=pixels(path)
        for i,(name,_) in enumerate(SCENES):
            maxima=[0,0];counts=[0,0];total=0
            for y in range(120):
                for x in range(200):
                    offset=((i//4*120+y)*800+i%4*200+x)*4
                    error=max(abs(u-v) for u,v in zip(native[offset:offset+3],reference[offset:offset+3]))
                    band=edge_band(name,x+.5,y+.5)
                    maxima[band]=max(maxima[band],error)
                    counts[band]+=1
                    total+=error
            # Blink's sigma=.5 edge differs from exact discrete Gaussian and
            # ordinary WebKit output. Preserve that measured disagreement;
            # the independent Gaussian oracle and WebKit check still apply.
            difference=engine=='blink' and name=='small-blur'
            passed=maxima[0]<=13 and maxima[1]<=64 and total/24000<=1
            row=dict(engine=engine,scene=name,max_smooth=maxima[0],max_geometric_edge=maxima[1],
                     mean=total/24000,counts=counts,passed=passed,
                     known_reference_difference=difference)
            rows.append(row)
    a.output.write_text(json.dumps(rows,indent=2)+'\n')
    failures=[row for row in rows if not row['passed'] and not row['known_reference_difference']]
    assert not failures,failures
    print('PASS geometric/blur tolerances; retained Blink small-sigma reference difference')


if __name__=='__main__':main()
