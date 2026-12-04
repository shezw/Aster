# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Legacy color motion witness, retaining every mismatching browser result."""
import argparse,json,re,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('binary',type=Path);p.add_argument('output',type=Path)
p.add_argument('--webkit',type=Path);p.add_argument('--chromium',type=Path);a=p.parse_args();root=Path(__file__).resolve().parent.parent
cases=[['red','blue'],['red','rgb(0 0 255 / .5)'],['rgb(none 0 0)','rgb(200 100 0)'],
 ['rgb(255 0 0 / none)','rgb(0 0 255 / .5)'],['rgb(255 0 0 / none)','rgb(0 0 255 / none)'],
 ['rgb(none 0 none)','rgb(none 100 none)'],['hsl(none none none / none)','blue'],
 ['hwb(0 0% 0% / none)','rgb(0 0 255 / .5)'],['rgba(255,0,0,0)','rgba(0,0,255,0)']]
report=dict(cases=cases,aster=[])
for start,end in cases:
 r=subprocess.run([str(a.binary.resolve()),'color',start,end,'1','0','linear','.5',end,'1','0','linear','0'],capture_output=True,text=True,check=True,timeout=10)
 report['aster'].append(json.loads(r.stdout))
script='const cases='+json.dumps(cases)+''';globalThis.__wptResults=cases.map(([start,end],i)=>{
 const e=document.createElement('div');e.style.cssText='color:'+start+';transition:color 1s linear';document.body.append(e);
 try{getComputedStyle(e).color;e.style.color=end;getComputedStyle(e).color;const a=e.getAnimations()[0];if(a){a.pause();a.currentTime=500;}
 return {name:String(i),passed:true,value:getComputedStyle(e).color};}catch(error){return {name:String(i),passed:false,error:String(error)};}finally{e.remove();}
});globalThis.__wptFinished=true;'''
with tempfile.TemporaryDirectory(prefix='aster-color-motion-') as temp:
 page=Path(temp)/'index.html';page.write_text('<!doctype html><body><script>'+script+'</script>')
 if a.webkit:report['webkit']=json.loads(subprocess.run([str(a.webkit),page.as_uri()],capture_output=True,text=True,check=True,timeout=45).stdout)
 if a.chromium:report['blink']=json.loads(subprocess.run(['node',str(root/'tools/chromium_reference.mjs'),str(a.chromium),page.as_uri()],capture_output=True,text=True,check=True,timeout=45).stdout)
known_path=root/'tests/transition-color-browser-differences.json';known=json.loads(known_path.read_text()) if known_path.exists() else []
failures=[]
for browser in ('webkit','blink'):
 if browser not in report:continue
 assert len(report[browser]['results'])==len(cases)
 for i,r in enumerate(report[browser]['results']):
  value=r.get('value','');numeric=None
  if value.startswith(('rgb(', 'rgba(')):
   parts=[float(v) for v in re.findall(r'[-+]?(?:\d+(?:\.\d*)?|\.\d+)',value)];numeric=[v/255 for v in parts[:3]]+[parts[3] if len(parts)==4 else 1]
  actual=report['aster'][i]['value'];same=r['passed'] and numeric and all(abs(x-y)<(.501/255 if n<3 else 1e-5) for n,(x,y) in enumerate(zip(actual,numeric)))
  if not same:
   reviewed=next((k['reason'] for k in known if k['browser']==browser and k['case']==cases[i] and k['reference']==value and all(abs(x-y)<1e-6 for x,y in zip(k['aster'],actual))),None)
   failures.append(dict(browser=browser,index=i,case=cases[i],actual=actual,reference=r,reviewed_reason=reviewed))
report['failures']=failures;a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+'\n')
unreviewed=[f for f in failures if not f['reviewed_reason']];print(json.dumps(dict(cases=len(cases),differences=len(failures),unreviewed=len(unreviewed))))
for f in unreviewed:print(json.dumps(f))
raise SystemExit(bool(unreviewed))
