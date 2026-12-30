#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare Canvas image rasters with explicit sampling/standard differences."""
import argparse
import json
from pathlib import Path

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--results',type=Path,required=True)
p.add_argument('--references',type=Path,required=True)
p.add_argument('--output',type=Path,required=True)
a=p.parse_args();rows=[];semantics=[]
def pixels(case):
    b=bytes.fromhex(case['rgba']);assert len(b)==64*48*4
    return [tuple((b[i+j]*b[i+3]+127)//255 for j in range(3))+(b[i+3],) for i in range(0,len(b),4)]
def rectangles(w,h,split):
    return [(255,0,0,255) if x<split and y<h else (0,0,255,255) if x<w and y<h else (0,0,0,0) for y in range(48) for x in range(64)]
for corpus,source,prefix,count in [('canvas','canvas_draw_image.js','canvas-draw-image',26),('loaded','canvas_loaded_images.js','canvas-loaded-images',15)]:
    folder=a.references/corpus
    assert (folder/'reference.html').read_text()=='<!doctype html><body><script>'+(Path(__file__).parent/source).read_text()+'</script>'
    for backend in ('roman','cairo','thorvg'):
        suffix='-app' if corpus=='loaded' else ''
        actual=json.loads((a.results/(prefix+'-'+backend+suffix+'.json')).read_text())
        assert not actual['errors'] and len(actual['cases'])==count
        if corpus=='loaded':
            assert actual==json.loads((a.results/(prefix+'-'+backend+'-app.astp.json')).read_text()),'directory/package differ'
        for engine in ('webkit','blink'):
            witness=json.loads((folder/(engine+'.json')).read_text())['results']
            if corpus=='canvas':
                expected_errors=['nonfinite zero Canvas: InvalidStateError']
                assert actual['conversions']==witness['conversions']
            else:
                expected_errors=(['nonfinite broken.png: InvalidStateError','nonfinite missing.png: InvalidStateError'] if engine=='webkit' else [])
                expected_errors+=['old image while replacement pending pixel 5,5: 0,0,0,0']
                expected_errors+=(['SVG default object size is Canvas pixel 8,8: 0,0,0,0','SVG default object size is Canvas pixel 50,8: 0,0,0,0'] if engine=='webkit' else ['SVG default object size is Canvas pixel 8,40: 255,0,0,255'])
                assert actual['observations']==[{'name':'SVG natural dimensions','value':[8,4,300,150,5,3]}]
                assert witness['observations']==[{'name':'SVG natural dimensions','value':[8,4,8,4,5,3] if engine=='webkit' else [8,4,300,150,6,4]}]
            assert witness['errors']==expected_errors,(corpus,engine,witness['errors'])
            semantics.append(dict(corpus=corpus,backend=backend,engine=engine,reviewed_browser_errors=expected_errors))
            assert len(witness['cases'])==count
            for item,reference in zip(actual['cases'],witness['cases']):
                name=item['name'];assert name==reference['name'];v,w=pixels(item),pixels(reference)
                reviewed=None
                if name=='old image while replacement pending':
                    colors=[(255,0,0,255),(0,255,0,255),(0,0,255,255),(255,255,0,255)]
                    assert v==[colors[((y-4)//4)*2+(x-4)//4] if 4<=x<12 and 4<=y<12 else (0,0,0,0) for y in range(48) for x in range(64)]
                    assert w==[(0,0,0,0)]*(64*48)
                    reviewed='Aster retains the completed current image until replacement finishes; browser Canvas skips the pending source.'
                elif name=='SVG default object size is Canvas':
                    assert v==rectangles(64,32,32)
                    assert w==rectangles(8,4,4) if engine=='webkit' else w==rectangles(64,48,32)
                    reviewed='HTML default object size plus SVG intrinsic ratio yields 64x32; observed browsers use 8x4 / 64x48.'
                maximum=interior=edge=0
                for i,(x,y) in enumerate(zip(v,w)):
                    delta=max(abs(c-d) for c,d in zip(x,y));maximum=max(maximum,delta)
                    if delta<=3:continue
                    px,py=i%64,i//64
                    uniform=all(w[r*64+c]==y for r in range(max(0,py-1),min(48,py+2)) for c in range(max(0,px-1),min(64,px+2)))
                    if uniform:interior+=1
                    else:edge+=1
                row=dict(corpus=corpus,backend=backend,engine=engine,name=name,max_premultiplied_error=maximum,interior_over_3=interior,boundary_over_3=edge,reviewed_difference=reviewed)
                assert not interior or reviewed,row
                limits={'rotation and clip':(80,128),'fractional source crop':(200,120),'bilinear crop uses adjacent original pixels':(24,400),'downsample':(128,9),'sampling captured per call':(16,128),'SVG fractional intrinsic size':(144,24)}
                if maximum>3 and not reviewed:
                    assert name in limits,row
                    maximum_limit,count_limit=limits[name];assert maximum<=maximum_limit and edge<=count_limit,row
                rows.append(row)
a.output.mkdir(parents=True,exist_ok=True)
(a.output/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
(a.output/'semantics.json').write_text(json.dumps(semantics,indent=2)+'\n')
print(json.dumps(dict(raster_comparisons=len(rows),reviewed_raster_differences=sum(bool(r['reviewed_difference']) for r in rows),semantic_groups=len(semantics),unreviewed_differences=0)))
