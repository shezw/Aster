# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Native CSS timing model versus real Web Animations clocks, not Aster WAAPI."""
import argparse
import itertools
import json
import math
from pathlib import Path
import random
import subprocess
import tempfile
p = argparse.ArgumentParser()
p.add_argument('binary', type=Path)
p.add_argument('output', type=Path)
p.add_argument('--webkit', type=Path)
p.add_argument('--chromium', type=Path)
a = p.parse_args()
root = Path(__file__).resolve().parent.parent
cases = []
for direction, fill in itertools.product(range(4), range(4)):
    for duration, delay, count in [(1,.25,2),(1,-.5,2.5),(0,.25,2.5),(0,.25,'infinity'),(1,-.5,0),(.1,0,3)]:
        end = delay + duration*(float(count) if count!='infinity' else 0)
        for time in sorted(set([-.25,0,delay,max(0,end),max(0,end)+.1])):
            cases.append(dict(duration=duration,delay=delay,iterations=count,direction=direction,fill=fill,time=time,easing='linear'))
for direction, fill in itertools.product(range(4), range(4)):
    for time in [-.25,0,.25,.5,1.25,2.25,2.5]:
        cases.append(dict(duration=1,delay=.25,iterations=2,direction=direction,fill=fill,time=time,easing='steps(4,start)'))
rng = random.Random(3001)
for _ in range(100):
    cases.append(dict(duration=rng.choice([.1,.5,1,2]),delay=rng.choice([-.5,0,.25]),iterations=rng.choice([.5,2,2.5,'infinity']),
                      direction=rng.randrange(4),fill=rng.randrange(4),time=rng.randrange(-10,50)/10,easing=rng.choice(['ease','steps(4,jump-none)','steps(4,jump-both)'])))
report = dict(scope='internal timing API; CSS animation integration pending', cases=cases, aster=[])
for c in cases:
    command = [str(a.binary.resolve())]+[str(c[k]) for k in ('duration','delay','iterations','direction','fill','time','easing')]
    run = subprocess.run(command,capture_output=True,text=True,check=True,timeout=20)
    report['aster'].append(json.loads(run.stdout))
script = 'const cases='+json.dumps(cases)+';\n'+r'''
const directions=['normal','reverse','alternate','alternate-reverse'],fills=['none','forwards','backwards','both'];
globalThis.__wptResults=cases.map((c,i)=>{
    const el=document.createElement('div');document.body.appendChild(el);let anim;
    try{
        anim=el.animate({opacity:[0,1]},{duration:c.duration*1000,delay:c.delay*1000,iterations:c.iterations==='infinity'?Infinity:c.iterations,
            direction:directions[c.direction],fill:fills[c.fill],easing:c.easing});
        anim.pause();anim.currentTime=c.time*1000;
        const t=anim.effect.getComputedTiming();
        return {name:String(i),passed:true,value:[t.progress,t.currentIteration===Infinity?'infinity':t.currentIteration]};
    }catch(error){return {name:String(i),passed:false,error:String(error)};}
    finally{anim?.cancel();el.remove();}
});globalThis.__wptFinished=true;
'''
with tempfile.TemporaryDirectory(prefix='aster-timing-') as temporary:
    page=Path(temporary)/'index.html';page.write_text('<!doctype html><body><script>'+script+'</script>')
    if a.webkit:
        run=subprocess.run([str(a.webkit),page.as_uri()],capture_output=True,text=True,check=True,timeout=40)
        report['webkit']=json.loads(run.stdout)
    if a.chromium:
        run=subprocess.run(['node',str(root/'tools/chromium_reference.mjs'),str(a.chromium),page.as_uri()],capture_output=True,text=True,check=True,timeout=40)
        report['blink']=json.loads(run.stdout)
reviewed=json.loads((root/'tests/timing-browser-differences.json').read_text())['reviewed']
failures=[]
def close(x,y):
    if x is None or y is None or isinstance(x,str) or isinstance(y,str):return x==y
    if isinstance(x,list):return isinstance(y,list) and len(x)==len(y) and all(close(u,v) for u,v in zip(x,y))
    return math.isfinite(x) and math.isfinite(y) and abs(x-y)<2e-6
for browser in ('webkit','blink'):
    if browser not in report:continue
    records=report[browser]['results'];assert len(records)==len(cases)
    for i,r in enumerate(records):
        if not r['passed'] or not close(report['aster'][i],r.get('value')):
            failures.append(dict(browser=browser,index=i,case=cases[i],actual=report['aster'][i],reference=r))
for f in failures:
    match=next((r for r in reviewed if r['browser']==f['browser'] and r['case']==f['case']),None)
    f['reviewed_reason']=match['reason'] if match and close(f['actual'],match['actual']) and close(f['reference'].get('value'),match['reference']) else None
unreviewed=[f for f in failures if not f['reviewed_reason']]
report['failures']=failures
a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(dict(samples=len(cases),browsers=[b for b in ('webkit','blink') if b in report],raw_differences=len(failures),unreviewed=len(unreviewed))))
for f in unreviewed[:12]:print(json.dumps(f))
raise SystemExit(bool(unreviewed))
