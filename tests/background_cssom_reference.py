#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare the background compiler, public DOM bindings and pinned browser results."""
import argparse,hashlib,json,subprocess
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('binary',type=Path);p.add_argument('output',type=Path)
p.add_argument('--webkit',type=Path);p.add_argument('--chromium',type=Path);p.add_argument('--reference',type=Path)
p.add_argument('--check',action='store_true',help='Fail on any difference not explicitly reviewed in the pinned fixture')
p.add_argument('--runtime',type=Path,help='Exercise the same declarations via the public JS API in a local app')
p.add_argument('--cases',type=Path);p.add_argument('--differences',type=Path)
a=p.parse_args();root=Path(__file__).resolve().parents[1];out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
case_path=a.cases or root/'tests/background-cssom-cases.json';cases=json.loads(case_path.read_text())
properties=['background-image','background-position','background-size','background-repeat','background-attachment','background-origin','background-clip','background-color','background']
script='const cases='+json.dumps(cases)+';const properties='+json.dumps(properties)+''';
globalThis.__wptResults=cases.map(c=>{
 const e=document.createElement('div');e.style.cssText=c.css;document.body.appendChild(e);
 const specified={},computed={},roundtrip={},roundtripComputed={},style=getComputedStyle(e);
 for(const p of properties){specified[p]=e.style.getPropertyValue(p);computed[p]=style.getPropertyValue(p);}
 const back=document.createElement('div');back.style.cssText='font-size:'+style.fontSize+';color:'+style.color;
 back.style.background=specified.background;document.body.appendChild(back);const backStyle=getComputedStyle(back);
 for(const p of properties){roundtrip[p]=back.style.getPropertyValue(p);roundtripComputed[p]=backStyle.getPropertyValue(p);}
 e.remove();back.remove();return {id:c.id,passed:true,specified,computed,roundtrip,roundtripComputed};
});globalThis.__wptFinished=true;'''
page=out/'index.html';page.write_text('''<!doctype html><meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; base-uri https://aster.invalid"><base href="https://aster.invalid/css/base.css"><body><script>'''+script+'</script>')
report={'cases':cases,'aster':[],'browsers':{},'differences':[]}
for c in cases:
 run=subprocess.run([str(a.binary.resolve()),c['css']],capture_output=True,text=True,check=True,timeout=20)
 report['aster'].append({'id':c['id'],**json.loads(run.stdout)})
if a.runtime:
 application = out / 'application'
 entry = application / 'css' / 'index.html'
 entry.parent.mkdir(parents=True, exist_ok=True)
 (application / 'index.html').write_text('<!doctype html>')
 entry.write_text('<!doctype html><body><script>' + script +
                  '\nfor (const row of __wptResults) console.log(JSON.stringify(row));</script>')
 run = subprocess.run([str(a.runtime.resolve()), '--app', str(application), '--entry', 'css/index.html',
                       '--stack-limit', '1048576', '--run-ms', '0'], capture_output=True, text=True, timeout=40, check=True)
 records = [json.loads(line) for line in run.stdout.splitlines()]
 rows = [json.loads(r['message']) for r in records if r['kind'] == 'console']
 assert [r['id'] for r in rows] == [c['id'] for c in cases], records
 report['public_runtime'] = rows
 public_differences = []
 for native, public in zip(report['aster'], rows):
  for phase in ['specified', 'computed']:
   for prop in properties:
    # The public app is mounted at file:///css/index.html. The compiler
    # fixture uses https://aster.invalid/css/base.css in the same directory.
    wanted = native[phase][prop].replace('url("https://aster.invalid/', 'url("file:///') if phase == 'computed' else native[phase][prop]
    if public[phase][prop] != wanted:
     public_differences.append(dict(id=native['id'], phase=phase, property=prop, expected=wanted, actual=public[phase][prop]))
 report['public_differences'] = public_differences
if a.reference:
 saved=json.loads(a.reference.read_text())
 if 'case_sha256' in saved:assert saved['case_sha256']==hashlib.sha256(case_path.read_bytes()).hexdigest()
 report['browsers']=saved['browsers']
for name,cmd in [('webkit',[str(a.webkit.resolve()),page.as_uri()] if a.webkit else None),
                 ('blink',['node',str(root/'tools/chromium_reference.mjs'),str(a.chromium.resolve()),page.as_uri()] if a.chromium else None)]:
 if cmd:
  run=subprocess.run(cmd,capture_output=True,text=True,timeout=45);(out/(name+'.log')).write_text(run.stdout+run.stderr)
  if run.returncode:raise RuntimeError(name+': '+run.stderr)
  report['browsers'][name]=json.loads(run.stdout)
for browser,reference in report['browsers'].items():
 assert [r['id'] for r in reference['results']]==[c['id'] for c in cases]
 for native,ref in zip(report['aster'],reference['results']):
  for phase in ['specified','computed']:
   for prop in properties:
    if native[phase][prop]!=ref[phase][prop]:report['differences'].append({'browser':browser,'id':native['id'],'phase':phase,'property':prop,'aster':native[phase][prop],'reference':ref[phase][prop]})
if a.check:
 known=json.loads((a.differences or root/'tests/background-cssom-differences.json').read_text());unreviewed=[];used=set()
 for d in report['differences']:
  match=next((i for i,k in enumerate(known) if all(k[key]==value for key,value in d.items())),None)
  if match is None:unreviewed.append(d)
  else:used.add(match);d['reviewed_reason']=known[match]['reason']
 report['unreviewed']=unreviewed;report['stale_reviewed_differences']=[k for i,k in enumerate(known) if k['browser'] in report['browsers'] and i not in used]
 report['passed']=bool(report['browsers']) and not unreviewed and not report['stale_reviewed_differences'] and not report.get('public_differences')
 report['complete_cssom_parity']=not report['differences']
(out/'comparison.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps({'cases':len(cases),'browsers':list(report['browsers']),'differences':len(report['differences']),'passed':report.get('passed')}))
if a.check and not report['passed']:raise SystemExit(1)
