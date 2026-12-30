# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Complete document-flow geometry compared with frozen/actual browser witnesses."""
import argparse
import os
import html
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
p=argparse.ArgumentParser()
p.add_argument('binary',type=Path)
p.add_argument('fonts',type=Path)
p.add_argument('output',type=Path)
p.add_argument('--webkit',type=Path)
p.add_argument('--chromium',type=Path)
p.add_argument('--write-witnesses',action='store_true')
p.add_argument('--fragments',action='store_true')
p.add_argument('--corpus',type=Path,default=Path(__file__).with_name('view-flow-corpus.json'))
p.add_argument('--backend',default='roman',choices=('roman','cairo','thorvg'))
p.add_argument('--case',help='Only cases with this substring (diagnostic browser runs).')
a=p.parse_args()
corpus=a.corpus
cases=json.loads(corpus.read_text())
font_css=''.join('@font-face{font-family:'+family+';src:url('+file+')} ' for family,file in [
    ('Test','NotoSans-Regular.ttf'),('Arabic','NotoNaskhArabic-Regular.ttf'),('CJK','NotoSansCJKsc-Regular.otf')])
script='''<script>
document.fonts.ready.then(()=>{
 const rectangles={},fragments={};for(const e of document.querySelectorAll('[id]')){const r=e.getBoundingClientRect();rectangles[e.id]=[r.x,r.y,r.width,r.height];fragments[e.id]=Array.from(e.getClientRects(),r=>[r.x,r.y,r.width,r.height]);}
 window.__wptResults=[{rectangles,fragments}];window.__wptFinished=true;
 const out=document.createElement('pre');out.id='__aster_wpt_output';out.textContent=JSON.stringify(__wptResults);document.body.appendChild(out);
});</script>'''
report=[]
field='fragments' if a.fragments else 'rectangles'
with tempfile.TemporaryDirectory(prefix='aster-flow-') as tmp:
    tmp=Path(tmp)
    for file in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'): shutil.copyfile(a.fonts/file,tmp/file)
    for index,case in enumerate(cases):
        if a.case and a.case not in case['name']:continue
        page=tmp/'index.html'
        page.write_text('<!doctype html><meta charset=utf-8><style>'+font_css+'*{scrollbar-width:none}html,body{margin:0;padding:0}body{width:800px;font-family:Test,Arabic,CJK;font-size:20px;line-height:30px}'+case.get('css','')+'</style><body>'+case['html']+script)
        run=subprocess.run([str(a.binary.resolve()),str(a.fonts.resolve()),str(page),a.backend],text=True,capture_output=True,timeout=30)
        row=dict(name=case['name'])
        if run.returncode: row['error']=run.stderr
        else:
            native=json.loads(run.stdout);row['aster']=native[field]
            if a.fragments:row['aster_bounds']={k:v if v is not None else [0,0,0,0] for k,v in native['rectangles'].items()}
        if a.webkit:
            run=subprocess.run([str(a.webkit.resolve()),page.as_uri()],text=True,capture_output=True,check=True,timeout=40)
            witness=json.loads(run.stdout)['results'][0];row['webkit']=witness[field]
            if a.fragments:row['webkit_bounds']=witness['rectangles']
        if a.chromium:
            run=subprocess.run(['node',str(Path(__file__).resolve().parent.parent/'tools/chromium_reference.mjs'),str(a.chromium),page.as_uri()],
                env={**os.environ,'ASTER_REFERENCE_VIEWPORT':'800x480'},text=True,capture_output=True,check=True,timeout=40)
            witness=json.loads(run.stdout)['results'][0];row['blink']=witness[field]
            if a.fragments:row['blink_bounds']=witness['rectangles']
        def equal(x,y):
            if isinstance(y,list):return isinstance(x,list) and len(x)==len(y) and all(equal(q,r) for q,r in zip(x,y))
            return isinstance(x,(int,float)) and abs(x-y)<=.08
        def differences(x,y):
            return {k:dict(actual=x.get(k),expected=v) for k,v in y.items() if not equal(x.get(k),v)}
        if a.write_witnesses:
            assert a.webkit and a.chromium
            diff=differences(row['webkit'],row['blink'])
            if a.fragments:diff.update({'bounds:'+k:v for k,v in differences(row['webkit_bounds'],row['blink_bounds']).items()})
            if diff:
                row['browser_differences']=diff
                if case.get('reference_engine') in ('webkit','blink') and case.get('reference_note'):
                    case['expected']=row[case['reference_engine']]
                    for engine in ('webkit','blink'):case[engine+'_expected']=row[engine]
                    row['reference_note']=case['reference_note']
                    row['unreviewed_browser_difference']=False
                else:
                    row['unreviewed_browser_difference']=not case.get('expected') or any(
                        differences(row[engine],case.get(engine+'_expected',case['expected'])) for engine in ('webkit','blink'))
            else: case['expected']=row['blink']
            if a.fragments and not row.get('unreviewed_browser_difference'):
                case['expected_bounds']=row[case.get('reference_engine','blink')+'_bounds']
                if case.get('bounds_rule')=='cssom':
                    def cssom_bounds(rects):
                        if not rects:return [0,0,0,0]
                        if not any(r[2] and r[3] for r in rects):return rects[0]
                        boxes=[r for r in rects if r[2] or r[3]]
                        x=min(r[0] for r in boxes);y=min(r[1] for r in boxes)
                        return [x,y,max(r[0]+r[2] for r in boxes)-x,max(r[1]+r[3] for r in boxes)-y]
                    case['expected_bounds']={k:cssom_bounds(v) for k,v in case['expected'].items()}
        if not a.write_witnesses: assert case.get('expected'),case['name']
        row['differences']=differences(row.get('aster',{}),case.get('expected',{}))
        if a.fragments:
            assert a.write_witnesses or 'expected_bounds' in case,case['name']
            row['differences'].update({'bounds:'+k:v for k,v in differences(row.get('aster_bounds',{}),case.get('expected_bounds',{})).items()})
        report.append(row)
        print(json.dumps(row,ensure_ascii=False),flush=True)
if a.write_witnesses: corpus.write_text(json.dumps(cases,ensure_ascii=False,indent=2)+'\n')
a.output.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n')
raise SystemExit(any('error' in row or row['differences'] or row.get('unreviewed_browser_difference') for row in report))
