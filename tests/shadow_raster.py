#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Reproducible native shadow scenes and optional real-browser references."""
import argparse
import base64
import json
from pathlib import Path
import shutil
import subprocess
import sys
from host_memory import closed_memory_matches
from shadow_scenes import body,native
from shadow_raster_compare import pixels

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('host',type=Path);p.add_argument('fonts',type=Path);p.add_argument('output',type=Path)
p.add_argument('--webkit-export',type=Path);p.add_argument('--chromium',type=Path)
p.add_argument('--references',type=Path)
p.add_argument('--backend',action='append',choices=['roman','cairo','thorvg'])
a=p.parse_args();root=Path(__file__).resolve().parents[1]
a.output=a.output.resolve();a.output.mkdir(parents=True,exist_ok=True);app=a.output/'app';app.mkdir(exist_ok=True)
(app/'index.html').write_text(native())
for name in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
    shutil.copy2(a.fonts/name,app/name)
def run(tag,args):
    result=subprocess.run([str(s) for s in args],capture_output=True,text=True,timeout=90)
    (a.output/(tag+'.log')).write_text(result.stdout+result.stderr)
    assert result.returncode==0,result.stdout+result.stderr
    return result
if a.webkit_export:
    run('webkit-export',[a.webkit_export.resolve(),app/'index.html',a.output/'webkit'])
if a.chromium:
    svg='<svg xmlns="http://www.w3.org/2000/svg" width="800" height="480"><foreignObject width="800" height="480"><div xmlns="http://www.w3.org/1999/xhtml" style="position:relative;width:800px;height:480px;background-color:white">'+body()+'</div></foreignObject></svg>'
    url='data:image/svg+xml;base64,'+base64.b64encode(svg.encode()).decode()
    page=a.output/'blink.html'
    page.write_text('<!doctype html><script>const i=new Image;i.onload=()=>{const c=document.createElement("canvas");c.width=800;c.height=480;c.getContext("2d").drawImage(i,0,0);globalThis.__wptResults={png:c.toDataURL("image/png")};globalThis.__wptFinished=true};i.onerror=()=>{globalThis.__wptResults={error:"load"};globalThis.__wptFinished=true};i.src='+json.dumps(url)+';</script>')
    result=run('blink-export',['node',root/'tools/chromium_reference.mjs',a.chromium.resolve(),page.as_uri()])
    data=json.loads(result.stdout);assert 'png' in data['results'],data
    (a.output/'blink.json').write_text(result.stdout)
    (a.output/'blink.png').write_bytes(base64.b64decode(data['results']['png'].split(',')[1]))
for engine in ('webkit','blink'):
    png=a.output/(engine+'.png')
    if png.exists():
        # Raw references let minimal Linux hosts compare without Pillow.
        (a.output/(engine+'.argb')).write_bytes(pixels(png))
references=a.references.resolve() if a.references else a.output
rows=[]
for backend in a.backend or ('cairo','thorvg'):
    dump=a.output/(backend+'.argb')
    command=[a.host.resolve(),'--headless','--frames','2','--budget-mib','8','--app',app,'--backend',backend,'--dump',dump]
    result=run(backend,command)
    assert 'status=ok exceptions=0' in result.stdout and closed_memory_matches(result.stdout),result.stdout
    assert dump.stat().st_size==800*480*4
    compared=False
    if a.references or (a.webkit_export and a.chromium):
        def reference(engine):
            raw=references/(engine+'.argb')
            return raw if raw.exists() else references/(engine+'.png')
        run('compare-'+backend,[sys.executable,root/'tests/shadow_raster_compare.py','--native',dump,
            '--webkit',reference('webkit'),'--blink',reference('blink'),'--output',a.output/('compare-'+backend+'.json')])
        compared=True
    rows.append(dict(backend=backend,command=[str(s) for s in command],browser_comparison=compared,passed=True))
    (a.output/'results.json').write_text(json.dumps(rows,indent=2)+'\n')
    print(backend,'PASS',flush=True)
