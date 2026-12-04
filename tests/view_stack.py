# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Stacking interior pixels and native hits against actual browser hit witnesses."""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
p=argparse.ArgumentParser()
p.add_argument('binary',type=Path)
p.add_argument('fonts',type=Path)
p.add_argument('output',type=Path)
p.add_argument('--corpus',type=Path,default=Path(__file__).with_name('view-stack-corpus.json'))
p.add_argument('--backend',default='cairo')
p.add_argument('--webkit',type=Path)
p.add_argument('--chromium',type=Path)
p.add_argument('--write-witnesses',action='store_true')
a=p.parse_args()
corpus=a.corpus
cases=json.loads(corpus.read_text())
report=[]
with tempfile.TemporaryDirectory(prefix='aster-stack-') as tmp:
    tmp=Path(tmp)
    for file in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):shutil.copyfile(a.fonts/file,tmp/file)
    for case in cases:
        samples=case['samples'];page=tmp/'index.html';points=tmp/'points';pixels=tmp/'pixels'
        points.write_text(''.join(f"{s['x']} {s['y']}\n" for s in samples))
        script='''<script>document.fonts.ready.then(()=>{const hits={};for(const [x,y] of POINTS)hits[x+','+y]=document.elementFromPoint(x,y)?.id||'';window.__wptResults=[{hits}];window.__wptFinished=true;});</script>'''.replace('POINTS',json.dumps([[s['x'],s['y']] for s in samples]))
        page.write_text('<!doctype html><meta charset=utf-8><style>@font-face{font-family:Test;src:url(NotoSans-Regular.ttf)}html,body{margin:0;padding:0}body{font-family:Test;font-size:20px;line-height:30px}'+case['css']+'</style><body>'+case['html']+script)
        run=subprocess.run([str(a.binary.resolve()),str(a.fonts.resolve()),str(page),a.backend,str(pixels),str(points)],capture_output=True,text=True,timeout=30)
        row={'name':case['name'],'failures':[]}
        if run.returncode:row['failures'].append(run.stderr)
        else:
            native=json.loads(run.stdout);row['aster']=native;data=pixels.read_bytes();row['pixels']={}
            for s in samples:
                key=f"{s['x']},{s['y']}";value=struct.unpack_from('=I',data,(s['y']*800+s['x'])*4)[0];rgb=[(value>>shift)&255 for shift in (16,8,0)];row['pixels'][key]=rgb
                if max(abs(x-y) for x,y in zip(rgb,s['rgb']))>2:row['failures'].append({'point':key,'rgb':rgb,'expected':s['rgb']})
                if native['hits'].get(key)!=s['hit']:row['failures'].append({'point':key,'hit':native['hits'].get(key),'expected':s['hit']})
        for engine,program in [('webkit',a.webkit),('blink',a.chromium)]:
            if not program:continue
            cmd=[str(program),page.as_uri()] if engine=='webkit' else ['node',str(Path(__file__).resolve().parent.parent/'tools/chromium_reference.mjs'),str(program),page.as_uri()]
            run=subprocess.run(cmd,env={**os.environ,'ASTER_REFERENCE_VIEWPORT':'800x480'},capture_output=True,text=True,check=True,timeout=40)
            witness=json.loads(run.stdout)['results'][0]['hits'];row[engine]=witness
            if a.write_witnesses:case[engine+'_hits']=witness
            expected={f"{s['x']},{s['y']}":s['hit'] for s in samples}
            if witness!=expected:
                known=case.get('browser_differences',{}).get(engine)
                difference={engine:witness,'expected':expected}
                if known and known['hits']==witness:
                    row.setdefault('browser_differences',[]).append({**difference,'note':known['note']})
                else:row['failures'].append(difference)
            elif engine in case.get('browser_differences',{}):row['failures'].append({'stale_browser_difference':engine})
        report.append(row);print(json.dumps({'name':row['name'],'failures':row['failures']}),flush=True)
if a.write_witnesses:corpus.write_text(json.dumps(cases,indent=2)+'\n')
a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+'\n')
raise SystemExit(any(row['failures'] for row in report))
