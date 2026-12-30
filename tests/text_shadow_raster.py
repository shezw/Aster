#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Fixed rectangular icon glyphs expose text-shadow and font coverage differences.
References use document export and an in-memory HTML image, not display capture.
"""
import argparse
import base64
import json
from pathlib import Path
import shutil
import subprocess
from host_memory import closed_memory_matches
from shadow_raster_compare import pixels

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('host',type=Path);p.add_argument('fonts',type=Path);p.add_argument('output',type=Path)
p.add_argument('--webkit-export',type=Path);p.add_argument('--chromium',type=Path);p.add_argument('--references',type=Path)
a=p.parse_args();root=Path(__file__).resolve().parents[1];a.output=a.output.resolve();a.output.mkdir(parents=True,exist_ok=True)
app=a.output/'app';app.mkdir(exist_ok=True)
for name in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
    shutil.copy2(a.fonts/name,app/name)
font=root/'tests/assets/icon-fonts/AsterIcons.ttf';shutil.copy2(font,app/font.name)
scenes=[
 ('offset','12px 7px red',''),('gaussian','12px 7px 4px red',''),
 ('large-blur','12px 7px 12px red',''),('fractional','12.5px 7.25px 4px red',''),
 ('layers','12px 7px red,20px 10px 4px blue',''),('alpha','12px 7px 4px rgba(255,0,0,.5)',''),
 ('clip','12px 7px 6px red','overflow:hidden;width:50px'),('offscreen-source','120px 7px 4px red','left:-100px'),
]
def body(url):
    out='<style>@font-face{font-family:ShadowIcon;src:url('+url+')}html,body{margin:0;background:white}.t{position:absolute;left:30px;top:10px;font-family:ShadowIcon;font-size:100px;line-height:100px;color:transparent;font-weight:400}</style>'
    for i,(name,shadow,extra) in enumerate(scenes):
        x,y=(i%4)*200,(i//4)*200
        out+=f'<div style="position:absolute;left:{x}px;top:{y}px;width:200px;height:180px;overflow:hidden"><div class="t" style="text-shadow:{shadow};{extra}">h</div></div>'
    return out
html='<!doctype html>'+body(font.name);(app/'index.html').write_text(html)
def run(tag,args):
    r=subprocess.run([str(x) for x in args],capture_output=True,text=True,timeout=90)
    (a.output/(tag+'.log')).write_text(r.stdout+r.stderr);assert r.returncode==0,r.stdout+r.stderr;return r
if a.webkit_export:run('webkit-export',[a.webkit_export.resolve(),app/'index.html',a.output/'webkit'])
if a.chromium:
    data='data:font/ttf;base64,'+base64.b64encode(font.read_bytes()).decode()
    svg='<svg xmlns="http://www.w3.org/2000/svg" width="800" height="480"><foreignObject width="800" height="480"><div xmlns="http://www.w3.org/1999/xhtml" style="position:relative;width:800px;height:480px;background:white">'+body(data)+'</div></foreignObject></svg>'
    url='data:image/svg+xml;base64,'+base64.b64encode(svg.encode()).decode();page=a.output/'blink.html'
    page.write_text('<!doctype html><script>const i=new Image;i.onload=()=>{const c=document.createElement("canvas");c.width=800;c.height=480;c.getContext("2d").drawImage(i,0,0);globalThis.__wptResults={png:c.toDataURL("image/png")};globalThis.__wptFinished=true};i.src='+json.dumps(url)+';</script>')
    r=run('blink-export',['node',root/'tools/chromium_reference.mjs',a.chromium.resolve(),page.as_uri()]);data=json.loads(r.stdout)
    (a.output/'blink.png').write_bytes(base64.b64decode(data['results']['png'].split(',')[1]))
for engine in ('webkit','blink'):
    png=a.output/(engine+'.png')
    if png.exists():(a.output/(engine+'.argb')).write_bytes(pixels(png))
refs=a.references.resolve() if a.references else a.output;rows=[]
for backend in ('roman','cairo','thorvg'):
    dump=a.output/(backend+'.argb');r=run(backend,[a.host.resolve(),'--headless','--frames','2','--budget-mib','8','--app',app,'--backend',backend,'--dump',dump])
    assert 'status=ok exceptions=0' in r.stdout and closed_memory_matches(r.stdout),r.stdout
    actual=dump.read_bytes();assert len(actual)==800*480*4
    for engine in ('webkit','blink'):
        reference=refs/(engine+'.argb')
        if not reference.exists():continue
        expected=reference.read_bytes();assert len(expected)==len(actual)
        for i,(name,_,_) in enumerate(scenes):
            errors=[];residuals=[];x,y=(i%4)*200,(i//4)*200
            for py in range(y,y+180):
                for px in range(x,x+200):
                    pos=(py*800+px)*4;errors.append(max(abs(actual[pos+k]-expected[pos+k]) for k in range(4)))
                    # Bidirectional one-pixel envelope, not arbitrary alignment.
                    # Font rasterizers distribute edge coverage differently;
                    # exact native translation tests remain a separate gate.
                    residual=0
                    neighbors=[(ny*800+nx)*4 for ny in range(max(y,py-1),min(y+180,py+2)) for nx in range(max(x,px-1),min(x+200,px+2))]
                    for src,dst in ((actual,expected),(expected,actual)):
                        for k in range(4):
                            lo=min(dst[n+k] for n in neighbors);hi=max(dst[n+k] for n in neighbors)
                            residual=max(residual,lo-src[pos+k],src[pos+k]-hi)
                    residuals.append(residual)
            rows.append(dict(backend=backend,reference=engine,scene=name,max_error=max(errors),mean_error=sum(errors)/len(errors),
                             one_pixel_envelope_max=max(residuals),passed=max(residuals)<=13 and sum(errors)/len(errors)<=1))
(a.output/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
print(json.dumps(rows,indent=2))
if a.references or (a.webkit_export and a.chromium):assert len(rows)==32, 'Both reference images are required'
assert all(r['passed'] for r in rows), 'See raw errors and font-envelope residuals in comparison.json'
