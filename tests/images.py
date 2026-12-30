# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run identical local-image behavior witnesses in Aster, WebKit and Blink."""
import argparse,json,shutil,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('binary',type=Path);p.add_argument('fixtures',type=Path);p.add_argument('output',type=Path)
p.add_argument('--backend',choices=['roman','cairo','thorvg']);p.add_argument('--layout',action='store_true');p.add_argument('--fonts',type=Path);p.add_argument('--stack-limit',default='1048576');p.add_argument('--webkit',type=Path);p.add_argument('--chromium',type=Path);a=p.parse_args();tests=Path(__file__).resolve().parent
report={}
with tempfile.TemporaryDirectory(prefix='aster-images-') as tmp:
    root=Path(tmp);shutil.copytree(a.fixtures,root,dirs_exist_ok=True)
    if a.fonts:shutil.copyfile(a.fonts/'NotoSans-Regular.ttf',root/'NotoSans-Regular.ttf')
    source='\n'.join((tests/name).read_text() for name in ['wpt_sync_harness.js','wpt_promise_harness.js','image_layout.js' if a.layout else 'images.js'])
    source+='\n__wptPromiseTail.then(()=>{globalThis.__wptFinished=true;console.log("ASTER_IMAGE_RESULTS="+JSON.stringify(__wptResults));});'
    (root/'test.js').write_text(source);(root/'index.html').write_text('<!doctype html><meta charset=utf-8><body><img id=initial><script src="test.js"></script>')
    run=subprocess.run([str(a.binary.resolve()),'--app',str(root),'--run-ms','6000','--stack-limit',a.stack_limit]+(['--backend',a.backend] if a.backend else []),capture_output=True,text=True,timeout=40)
    records=[json.loads(line) for line in run.stdout.splitlines() if line.startswith('{')]
    results=[json.loads(r['message'].split('=',1)[1]) for r in records if r.get('kind')=='console' and r['message'].startswith('ASTER_IMAGE_RESULTS=')]
    report['aster']={'results':results[0] if results else [],'returncode':run.returncode,'memory':records[-1] if records else None,'stderr':run.stderr}
    if not results:report['aster']['output']=run.stdout
    for key,cmd in [('webkit',[str(a.webkit.resolve()),(root/'index.html').as_uri()] if a.webkit else None),('blink',['node',str(tests.parent/'tools/chromium_reference.mjs'),str(a.chromium),(root/'index.html').as_uri()] if a.chromium else None)]:
        if cmd:
            run=subprocess.run(cmd,text=True,capture_output=True,timeout=40);report[key]=json.loads(run.stdout) if run.returncode==0 else {'results':[],'error':run.stderr,'returncode':run.returncode}
reviewed=json.loads((tests/'images-browser-differences.json').read_text())
for key,result in report.items():
    result['failures']=[r for r in result['results'] if not r['passed']]
    result['unreviewed']=[r for r in result['failures'] if reviewed.get(key,{}).get(r['name'])!=r['error']]
a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n')
print(json.dumps({key:{'cases':len(r['results']),'failures':r['failures'],'returncode':r.get('returncode',0)} for key,r in report.items()},ensure_ascii=False))
raise SystemExit(any(len(r['results'])!=(22 if a.layout else 12) or r['unreviewed'] or r.get('returncode',0) for r in report.values()))
