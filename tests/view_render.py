# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Render the same HTML/CSS/JS directory and package through both backends."""
from pathlib import Path
import json
import subprocess
import sys
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True)
images={};runs={}
for backend in ('cairo','thorvg'):
    for source in ('app','app.astp'):
        target=out/('view-'+backend+('-package' if source.endswith('.astp') else '')+'.argb')
        run=subprocess.run([str(binary.resolve()),'--app',str(fixtures/source),'--backend',backend,'--headless','--frames','1','--dump',str(target)],capture_output=True,text=True,check=True,timeout=30)
        runs[backend+'/'+source]=run.stdout.strip();images[backend,source]=target.read_bytes()
    assert images[backend,'app']==images[backend,'app.astp'],backend+' directory/package mismatch'
a,b=images['cairo','app'],images['thorvg','app'];assert len(a)==len(b)==800*480*4
maximum=0;total=0;outliers=[];interior=[]
for pixel in range(800*480):
    at=pixel*4;error=max(abs(a[at+c]-b[at+c]) for c in range(4));maximum=max(maximum,error)
    total+=sum(abs(a[at+c]-b[at+c]) for c in range(4))
    if error<=16:continue
    outliers.append(pixel);x=pixel%800;y=pixel//800
    neighbors=[(yy*800+xx)*4 for yy in range(max(0,y-1),min(480,y+2)) for xx in range(max(0,x-1),min(800,x+2))]
    edge=any(max(image[n+c] for n in neighbors)-min(image[n+c] for n in neighbors)>16 for image in (a,b) for c in range(3))
    if not edge:interior.append(pixel)
report=dict(runs=runs,max_channel_error=maximum,mean_channel_error=total/len(a),pixels_over_16=len(outliers),interior_outliers=interior,
            tolerance=dict(max_channel_error=80,mean_channel_error=.2,edge_pixels_over_16=1800,interior_outliers=0))
(out/'view-render-results.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
assert maximum<=80 and total/len(a)<=.2 and len(outliers)<=1800 and not interior,report
