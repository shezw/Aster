# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Retarget real CSS transitions, pause, resize, and compare captured values."""
import argparse,json,math,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('binary',type=Path);p.add_argument('output',type=Path)
p.add_argument('--webkit',type=Path);p.add_argument('--chromium',type=Path);a=p.parse_args()
root=Path(__file__).resolve().parent.parent
triples=[
 ('rotate(0deg)','rotate(720deg)','rotate(1080deg)',False),
 ('translateX(0%)','translateX(100%)','translateX(25%)',False),
 ('translateX(0px)','translateX(min(100%,80px))','translateX(10%)',False),
 ('translate(10px,20%)','translate(80%,30px)','translateY(-50%)',False),
 ('rotate(0deg)','translateX(100%)','translateX(25%)',True),
 ('rotate(0deg) scale(1)','rotate(720deg) translateX(100%)','rotate(1080deg) translateX(25%)',True),
 ('scaleX(2)','scaleY(4)','scale(6,8)',False),
 ('translateX(20px)','translateX(80px) rotate(720deg)','translateX(50px) rotate(1080deg)',False),
 ('skewX(0deg)','skewX(60deg)','skewX(80deg)',False),
 ('matrix(1,0,0,1,0,0)','matrix(0,1,-1,0,20,30)','matrix(-1,0,0,-1,50,60)',False),
 ('translate(20%,30px) rotate(30deg)','translate(80%,90px) rotate(750deg)','translate(40%,15px) rotate(1000deg)',False),
 ('translateX(min(50%,30px))','translateX(max(25%,80px))','translateX(10px)',False)]
cases=[dict(start=x,middle=y,target=z,frozen_tail=frozen,interrupt=t,progress=q,width=w,height=h)
       for x,y,z,frozen in triples for t in (.25,.5,.75) for q in (0,.25,.75) for w,h in ((50,25),(100,50),(200,80))]
report=dict(scope='native snapshots compared with actual CSS transition interruption, not Aster public animations',cases=cases,aster=[])
for c in cases:
 args=['capture',c['start'],c['middle'],str(c['interrupt']),c['target'],str(c['progress']),'100','50',str(c['width']),str(c['height'])]
 r=subprocess.run([str(a.binary.resolve()),*args],text=True,capture_output=True,check=True,timeout=20)
 report['aster'].append(json.loads(r.stdout))
script='const cases='+json.dumps(cases)+''';
globalThis.__wptResults=cases.map((c,i)=>{
 const e=document.createElement('div');e.style.cssText='width:100px;height:50px;transform-origin:0 0;transition:transform 1s linear';
 e.style.transform=c.start;document.body.append(e);
 try{
  getComputedStyle(e).transform;e.style.transform=c.middle;getComputedStyle(e).transform;
  const old=e.getAnimations()[0];if(!old)throw Error('first transition missing');old.pause();old.currentTime=c.interrupt*1000;
  const before=getComputedStyle(e).transform;e.style.transform=c.target;getComputedStyle(e).transform;
  const effect=e.getAnimations()[0];if(effect){effect.pause();effect.currentTime=0;}
  getComputedStyle(e).transform;e.style.width=c.width+'px';e.style.height=c.height+'px';
  // Resize must reach layout before sampling the new time. Some engines
  // compute an animation's matrix during style, before updating that box.
  e.getBoundingClientRect();getComputedStyle(e).transform;
  if(effect)effect.currentTime=effect.effect.getTiming().duration*c.progress;
  const matrix=new DOMMatrix(getComputedStyle(e).transform);
  return {name:String(i),passed:true,value:[matrix.a,matrix.b,matrix.c,matrix.d,matrix.e,matrix.f],before};
 }catch(error){return {name:String(i),passed:false,error:String(error)};}finally{e.remove();}
});globalThis.__wptFinished=true;
'''
with tempfile.TemporaryDirectory(prefix='aster-transform-capture-') as temp:
 page=Path(temp)/'index.html';page.write_text('<!doctype html><body><script>'+script+'</script>')
 if a.webkit:
  r=subprocess.run([str(a.webkit),page.as_uri()],capture_output=True,text=True,check=True,timeout=60);report['webkit']=json.loads(r.stdout)
 if a.chromium:
  r=subprocess.run(['node',str(root/'tools/chromium_reference.mjs'),str(a.chromium),page.as_uri()],capture_output=True,text=True,check=True,timeout=60);report['blink']=json.loads(r.stdout)
def same(x,y):
 return isinstance(y,list) and len(x)==len(y) and all(math.isfinite(v) and math.isclose(v,w,rel_tol=2e-5,abs_tol=2e-5) for v,w in zip(x,y))
failures=[]
for browser in ('webkit','blink'):
 if browser not in report:continue
 records=report[browser]['results'];assert len(records)==len(cases)
 for i,r in enumerate(records):
  if not r['passed'] or not same(report['aster'][i],r.get('value')):
   reason=None;peer=report.get('webkit',{}).get('results',[])
   if (browser=='blink' and cases[i]['frozen_tail'] and cases[i]['width']!=100 and r['passed']
       and len(peer)==len(cases) and peer[i]['passed'] and same(report['aster'][i],peer[i].get('value'))):
    reason='Unmatched tail captured as a used matrix, matching actual WebKit; Blink retains a size-dependent interpolation. Matching prefixes still keep turns and percentages.'
   failures.append(dict(browser=browser,index=i,case=cases[i],actual=report['aster'][i],reference=r,reviewed_reason=reason))
report['failures']=failures;unreviewed=[f for f in failures if not f['reviewed_reason']]
a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(dict(cases=len(cases),raw_differences=len(failures),unreviewed=len(unreviewed))))
for f in unreviewed[:12]:print(json.dumps(f))
raise SystemExit(bool(unreviewed))
