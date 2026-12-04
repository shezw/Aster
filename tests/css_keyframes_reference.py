# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Resolved @keyframes against paused real CSS animations; runtime gate stays off."""
import argparse,json,math,re,subprocess,tempfile,os
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('binary',type=Path);p.add_argument('output',type=Path)
p.add_argument('--webkit',type=Path);p.add_argument('--chromium',type=Path);a=p.parse_args();root=Path(__file__).resolve().parent.parent
base='font-size:20px;opacity:.2;color:red;transform:none;--amount:.6;'
definitions=[
 ('duplicates','from,25%,50%{opacity:.8}50%{opacity:.6!important}50%{opacity:.4}to{opacity:1}', 'opacity'),
 ('missing','50%{opacity:1}', 'opacity'),
 ('start-only','from{opacity:1}', 'opacity'),
 ('end-only','to{opacity:1}', 'opacity'),
 ('sparse','from{opacity:0;transform:translateX(0)}25%{color:blue}50%{opacity:1}to{opacity:0;transform:translateX(100%)}', 'transform'),
 ('units','from{transform:translateX(calc(50% + 1em))}to{transform:translateX(100%)}','transform'),
 ('turns','from{transform:rotate(0deg)}50%{transform:rotate(720deg)}to{transform:rotate(360deg)}','transform'),
 ('segments','from{transform:translateX(0)}50%{transform:translateX(100%)}to{transform:rotate(180deg)}','transform'),
 ('easing','from{opacity:0;animation-timing-function:steps(2,end)}50%{opacity:1}to{opacity:0;animation-timing-function:steps(1,start)}','opacity'),
 ('easing-duplicates','from{opacity:0;animation-timing-function:step-end}from{animation-timing-function:linear}to{opacity:1}','opacity'),
 ('group-order','0%{opacity:.1;animation-timing-function:step-end}0%{opacity:.3}0%{opacity:.6;animation-timing-function:step-end}to{opacity:1}','opacity'),
 ('invalid-selectors','0%,oops{opacity:1}100%,{opacity:1}-1%{opacity:1}101%{opacity:1}50%{opacity:.6}','opacity'),
 ('variables','from{opacity:var(--amount)}50%{opacity:var(--missing)}to{opacity:1}','opacity'),
 ('keyframe-variables','from{--local:.4;opacity:var(--local)}to{opacity:var(--amount)}','opacity'),
 ('keyframe-alias','from{--a:.3;--b:var(--a);opacity:var(--b)}to{--a:.8;--b:var(--a);opacity:var(--b)}','opacity'),
 ('keyframe-cycle','from{--a:var(--b);--b:var(--a);opacity:var(--a,.7)}to{--a:.4;opacity:var(--a)}','opacity'),
 ('keyframe-variable-easing','from{--a:.3;opacity:var(--a);animation-timing-function:step-end}to{--a:.8;opacity:var(--a)}','opacity'),
 ('keyframe-variable-transform','from{--a:.4;transform:translateX(calc(var(--a,1)*100px))}to{transform:translateX(200px)}','transform'),
 ('inherit','from{opacity:inherit}to{opacity:initial}','opacity'),
 ('current-color','from{background-color:currentColor}to{background-color:blue}','background-color'),
 ('animated-current-color','from{color:red;background-color:currentColor}to{color:blue;background-color:currentColor}','background-color'),
 ('color-inherit','from{color:currentColor}to{color:blue}','color'),
 ('premultiplication','from{color:rgba(255,0,0,.5)}to{color:blue}','color'),
]
cases=[]
for label,body,prop in definitions:
 for progress in [0,.125,.25,.5,.75,.999,1]:
  cases.append(dict(label=label,source='@keyframes sample{'+body+'}',name='sample',base=base,property=prop,progress=progress,easing='linear'))
for label,source,name in [
 ('last-definition','@keyframes sample{from{opacity:1}}@keyframes "sample"{from{opacity:0}to{opacity:0}}','sample'),
 ('case-sensitive','@keyframes sample{from{opacity:0}to{opacity:0}}@keyframes SAMPLE{from{opacity:1}to{opacity:1}}','sample'),
 ('quoted-none','@keyframes none{from{opacity:0}}@keyframes "none"{from{opacity:.6}to{opacity:.6}}','none'),
 ('conditional','@keyframes sample{from{opacity:.3}to{opacity:.3}}@media(min-width:900px){@keyframes sample{from{opacity:1}}}@supports(aster-invalid:yes){@keyframes sample{from{opacity:1}}}','sample')]:
 cases.append(dict(label=label,source=source,name=name,base=base,property='opacity',progress=.5,easing='linear'))
report=dict(scope='keyframe resolution and sampling; document animation integration still gated',cases=cases,aster=[])
for c in cases:
 r=subprocess.run([str(a.binary.resolve()),'sample',c['source'],c['name'],c['base'],c['property'],str(c['progress']),c['easing']],capture_output=True,text=True,check=True,timeout=15)
 report['aster'].append(json.loads(r.stdout))
script='const cases='+json.dumps(cases)+''';
globalThis.__wptResults=cases.map((c,i)=>{
 const style=document.createElement('style');style.textContent=c.source;document.head.append(style);
 const element=document.createElement('div');element.style.cssText='width:200px;height:80px;'+c.base;document.body.append(element);
 try{
  element.getBoundingClientRect();
  element.style.animationName=JSON.stringify(c.name);element.style.animationDuration='1s';element.style.animationTimingFunction=c.easing;
  element.style.animationFillMode='both';element.style.animationPlayState='paused';getComputedStyle(element).opacity;
  const animation=element.getAnimations()[0];if(animation)animation.currentTime=c.progress*1000;
  let value=getComputedStyle(element).getPropertyValue(c.property);
  if(c.property==='opacity')value=Number(value);
  if(c.property==='transform'){const m=new DOMMatrix(value);value=[m.a,m.b,m.c,m.d,m.e,m.f];}
  return {name:String(i),passed:true,value};
 }catch(error){return {name:String(i),passed:false,error:String(error)};}
 finally{element.remove();style.remove();}
});globalThis.__wptFinished=true;'''
with tempfile.TemporaryDirectory(prefix='aster-keyframes-') as temp:
 page=Path(temp)/'index.html';page.write_text('<!doctype html><meta charset=utf-8><style>body{color:rgb(0,128,0);opacity:.4;font-size:16px}</style><body><script>'+script+'</script>')
 if a.webkit:report['webkit']=json.loads(subprocess.run([str(a.webkit),page.as_uri()],capture_output=True,text=True,check=True,timeout=45).stdout)
 if a.chromium:report['blink']=json.loads(subprocess.run(['node',str(root/'tools/chromium_reference.mjs'),str(a.chromium),page.as_uri()],capture_output=True,text=True,check=True,timeout=45,env={**os.environ,'ASTER_REFERENCE_VIEWPORT':'800x480'}).stdout)
known=json.loads((root/'tests/keyframes-browser-differences.json').read_text())
failures=[]
for browser in ('webkit','blink'):
 if browser not in report:continue
 assert len(report[browser]['results'])==len(cases)
 for i,r in enumerate(report[browser]['results']):
  native=report['aster'][i];value=r.get('value');color=isinstance(value,str) and value.startswith(('rgb(', 'rgba('))
  if color:
   numbers=[float(v) for v in re.findall(r'[-+]?(?:\d+(?:\.\d*)?|\.\d+)',value)];value=[v/255 for v in numbers[:3]]+[numbers[3] if len(numbers)==4 else 1]
  if not isinstance(native,list):native=[native]
  if not isinstance(value,list):value=[value]
  same=r['passed'] and len(native)==len(value) and all(isinstance(y,(int,float)) and math.isclose(x,y,rel_tol=1e-5,abs_tol=.002 if color else 2e-5) for x,y in zip(native,value))
  if not same:
   reason=next((k['reason'] for k in known if k['browser']==browser and k['case']==cases[i] and k['native']==native and k['reference']==r.get('value')),None)
   failures.append(dict(browser=browser,index=i,case=cases[i],native=native,reference=r,reviewed_reason=reason))
report['failures']=failures;a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+'\n')
unreviewed=[f for f in failures if not f['reviewed_reason']]
print(json.dumps(dict(cases=len(cases),differences=len(failures),unreviewed=len(unreviewed))))
for f in failures:print(json.dumps(f,ensure_ascii=False))
raise SystemExit(bool(unreviewed))
