# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare native running transitions with actual paused CSS transitions."""
import argparse,json,math,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('binary',type=Path);p.add_argument('output',type=Path)
p.add_argument('--webkit',type=Path);p.add_argument('--chromium',type=Path);a=p.parse_args()
root=Path(__file__).resolve().parent.parent
triples=[('opacity','0','1','0'),('opacity','0','1','.4'),('opacity','.2','.8','.8'),
 ('transform','rotate(0deg)','rotate(720deg)','rotate(0deg)'),
 ('transform','rotate(0deg)','rotate(720deg)','rotate(1080deg)'),
 ('transform','translateX(0%)','translateX(100%)','translateX(25%)'),
 ('transform','rotate(0deg)','translateX(100%)','translateX(25%)'),
 ('transform','translateX(0px)','translateX(calc(100% + 20px))','translateX(calc(25% + 5px))'),
 ('transform','translateX(calc(20% + 4px))','translateX(calc(100% + 20px))','translateX(calc(40% + 8px))'),
 ('transform','none','translateX(100px)','none'),
 ('transform','matrix(0,0,0,1,0,0)','translateX(100px)','translateX(25px)')]
timings=[(1,0,'linear',.25,1,0,'linear'),(1,.2,'linear',.1,1,0,'linear'),
 (1,-.2,'linear',.3,1,-.2,'linear'),(1,0,'ease',.5,2,0,'ease-in'),
 (1,0,'steps(4,start)',.5,1,.2,'linear'),(1,0,'linear',1.1,1,0,'linear'),
 (0,.3,'linear',.1,0,.2,'linear'),(1,-1,'linear',.1,1,0,'linear')]
cases=[dict(property=p,start=x,middle=y,target=z,duration=d,delay=l,easing=e,interrupt=i,
            next_duration=nd,next_delay=nl,next_easing=ne,later=t)
       for p,x,y,z in triples for d,l,e,i,nd,nl,ne in timings for t in (0,.125,.6,2.1)]
report=dict(scope='native transition lifecycle and live computed values; public DOM/CSS motion remains gated',cases=cases,aster=[])
for c in cases:
 args=[c['property'],c['start'],c['middle'],str(c['duration']),str(c['delay']),c['easing'],str(c['interrupt']),
       c['target'],str(c['next_duration']),str(c['next_delay']),c['next_easing'],str(c['later'])]
 r=subprocess.run([str(a.binary.resolve()),*args],text=True,capture_output=True,check=True,timeout=20)
 report['aster'].append(json.loads(r.stdout))
script='const cases='+json.dumps(cases)+''';
globalThis.__wptResults=cases.map((c,i)=>{
 const e=document.createElement('div');e.style.cssText='width:100px;height:50px;transform-origin:0 0';
 e.style.transition=c.property+' '+c.duration+'s '+c.delay+'s '+c.easing;
 e.style[c.property]=c.start;document.body.append(e);
 try{
  getComputedStyle(e)[c.property];e.style[c.property]=c.middle;getComputedStyle(e)[c.property];
  const old=e.getAnimations()[0];if(old){old.pause();old.currentTime=c.interrupt*1000;}
  const before=getComputedStyle(e)[c.property];
  e.style.transition=c.property+' '+c.next_duration+'s '+c.next_delay+'s '+c.next_easing;
  e.style[c.property]=c.target;getComputedStyle(e)[c.property];
  const effect=e.getAnimations()[0];
  if(effect){effect.pause();effect.currentTime=(effect===old?c.interrupt+c.later:c.later)*1000;}
  let value=getComputedStyle(e)[c.property];
  if(c.property==='opacity')value=Number(value);
  else{const m=new DOMMatrix(value);value=[m.a,m.b,m.c,m.d,m.e,m.f];}
  const timing=effect?.effect.getComputedTiming();
  return {name:String(i),passed:true,value,before,active:!!effect && effect.currentTime<timing.endTime};
 }catch(error){return {name:String(i),passed:false,error:String(error)};}finally{e.remove();}
});globalThis.__wptFinished=true;
'''
with tempfile.TemporaryDirectory(prefix='aster-transition-') as temp:
 page=Path(temp)/'index.html';page.write_text('<!doctype html><body><script>'+script+'</script>')
 if a.webkit:
  r=subprocess.run([str(a.webkit),page.as_uri()],capture_output=True,text=True,check=True,timeout=60);report['webkit']=json.loads(r.stdout)
 if a.chromium:
  r=subprocess.run(['node',str(root/'tools/chromium_reference.mjs'),str(a.chromium),page.as_uri()],capture_output=True,text=True,check=True,timeout=60);report['blink']=json.loads(r.stdout)
def same(x,y):
 if isinstance(x,list):return isinstance(y,list) and len(x)==len(y) and all(same(v,w) for v,w in zip(x,y))
 return isinstance(y,(int,float)) and math.isfinite(x) and math.isfinite(y) and math.isclose(x,y,rel_tol=2e-5,abs_tol=2e-5)
failures=[]
for browser in ('webkit','blink'):
 if browser not in report:continue
 records=report[browser]['results'];assert len(records)==len(cases)
 for i,r in enumerate(records):
  if not r['passed'] or not same(report['aster'][i]['value'],r.get('value')) or report['aster'][i]['active']!=r.get('active'):
   c=cases[i];reason=None;peer=report.get('blink',{}).get('results',[])
   affine=(c['start'],c['middle'],c['target']) in {
    ('translateX(0px)','translateX(calc(100% + 20px))','translateX(calc(25% + 5px))'),
    ('translateX(calc(20% + 4px))','translateX(calc(100% + 20px))','translateX(calc(40% + 8px))')}
   if (browser=='webkit' and affine and c['interrupt']==.25 and c['easing']=='linear' and c['delay']==0
       and c['duration']==1 and c['next_duration']==1 and c['next_delay']==0 and c['next_easing']=='linear'
       and r['passed'] and same(report['aster'][i]['value'],r.get('value'))
       and report['aster'][i]['active'] is False and r.get('active') is True
       and len(peer)==len(cases) and peer[i]['passed'] and peer[i].get('active') is False
       and same(report['aster'][i]['value'],peer[i].get('value'))):
    reason='Canonical affine current value equals the new endpoint: Aster cancels as Blink does. WebKit retains a visually constant transition for these calc values.'
   failures.append(dict(browser=browser,index=i,case=c,actual=report['aster'][i],reference=r,reviewed_reason=reason))
report['failures']=failures;a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+'\n')
unreviewed=[f for f in failures if not f['reviewed_reason']]
print(json.dumps(dict(cases=len(cases),differences=len(failures),unreviewed=len(unreviewed))))
for f in unreviewed[:12]:print(json.dumps(f))
raise SystemExit(bool(unreviewed))
