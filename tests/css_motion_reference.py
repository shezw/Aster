# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Computed animation longhands in the native compiler and actual browsers."""
import argparse,json,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('binary',type=Path);p.add_argument('output',type=Path)
p.add_argument('--webkit',type=Path);p.add_argument('--chromium',type=Path);a=p.parse_args()
root=Path(__file__).resolve().parent.parent
values={
 'transition-property':['all','none','OPACITY, UnknownProp, --Custom','none, opacity','transform, color'],
 'transition-duration':['100ms, 2s','calc(-1s), 3s','-1s','0','calc(1em / 1px * 1s)'],
 'transition-delay':['-100ms, 1s','calc(1s - 250ms)','1s,'],
 'transition-timing-function':['ease','steps(4,start), ease-in-out','cubic-bezier(.2,calc(1em / 1px),.8,1)'],
 'animation-name':['Spin, "none", NONE','"Hello world", Fade','default','initial','Foo, fOo'],
 'animation-duration':['100ms, 2s','calc(-1s), 3s','-1s'],
 'animation-delay':['-1s, 100ms','calc(1s - 250ms)'],
 'animation-timing-function':['step-start, steps(3,jump-both)','cubic-bezier(.2,-1,.8,2)'],
 'animation-iteration-count':['2.5, infinite','calc(-1), calc(1.5)','-1'],
 'animation-direction':['alternate-reverse, normal','reversed'],
 'animation-fill-mode':['both, backwards','none, all'],
 'animation-play-state':['paused, running','stop']}
cases=[dict(property=prop,css='font-size:20px;'+prop+':'+value) for prop,items in values.items() for value in items]
# Validate every projected component, not merely acceptance of the shorthand.
transition=['opacity 1s','1s ease','none','opacity 100ms -50ms ease-in, transform 2s','ease ease 1s',
 'linear 1s ease','OPACITY 2s, UnknownProp 300ms','-1s opacity','none 1s, opacity 2s','opacity 1s 2s 3s',
 'opacity 1s,','opacity 1s,,transform 2s','calc(-1s) transform','initial','all 0s ease 0s']
animation=['1s Spin','ease ease 1s','3s none backwards','normal 1s normal','none none 1s','1s "none"',
 '1s "Hello world"','1s "inherit"','1s "ease"','1s ""','1s paused both alternate 2 Fade -1s',
 'Fade 1s, Spin 2s ease-in 100ms 2 reverse both paused','calc(-1s) Fade','-1s Fade',
 '1s -2 Fade','Fade 1s,','none','initial']
for shorthand,items in [('transition',transition),('animation',animation)]:
 for value in items:
  for prop in values:
   if prop.startswith(shorthand+'-'):cases.append(dict(property=prop,css='font-size:20px;'+shorthand+':'+value))
for shorthand,items in [('transition',['OPACITY 100ms ease-in -50ms, UnknownProp 2s','linear ease 1s','none 2s','opacity 1s 2s 3s']),
                        ('animation',['100ms Fade, Spin 2s ease-in 100ms 2 reverse both paused','1s "NoNe"','1s "Hello world"','3s none backwards','1s -2 Fade'])]:
 for value in items:
  for prop in values:
   if prop.startswith(shorthand+'-'):cases.append(dict(property=prop,css=shorthand+':'+value,specified=True,source=shorthand,value=value))
report=dict(scope='native provisional computed values, not public CSS support',cases=cases,aster=[])
for c in cases:
 args=['--specified',c['source'],c['value'],c['property']] if c.get('specified') else [c['css'],c['property']]
 r=subprocess.run([str(a.binary.resolve()),*args],capture_output=True,text=True,check=True,timeout=20)
 report['aster'].append(r.stdout.rstrip('\n'))
script='const cases='+json.dumps(cases)+';'+'''
globalThis.__wptResults=cases.map((c,i)=>{const el=document.createElement('div');el.style.cssText=c.css;document.body.appendChild(el);
try{return {name:String(i),passed:true,value:(c.specified?el.style:getComputedStyle(el)).getPropertyValue(c.property)};}finally{el.remove();}});globalThis.__wptFinished=true;
'''
with tempfile.TemporaryDirectory(prefix='aster-motion-') as temp:
 page=Path(temp)/'index.html';page.write_text('<!doctype html><body><script>'+script+'</script>')
 if a.webkit:
  r=subprocess.run([str(a.webkit),page.as_uri()],capture_output=True,text=True,check=True,timeout=40);report['webkit']=json.loads(r.stdout)
 if a.chromium:
  r=subprocess.run(['node',str(root/'tools/chromium_reference.mjs'),str(a.chromium),page.as_uri()],capture_output=True,text=True,check=True,timeout=40);report['blink']=json.loads(r.stdout)
failures=[]
for browser in ('webkit','blink'):
 if browser not in report:continue
 records=report[browser]['results'];assert len(records)==len(cases)
 for i,r in enumerate(records):
  if not r['passed'] or report['aster'][i]!=r.get('value'):failures.append(dict(browser=browser,index=i,case=cases[i],actual=report['aster'][i],reference=r))
for f in failures:
 c=f['case'];peer=report.get('webkit',{}).get('results',[])
 f['reviewed_reason']=('Blink rejects font-relative typed arithmetic in cubic-bezier; native compiler and WebKit resolve the20px font context.'
    if f['browser']=='blink' and c['css']=='font-size:20px;transition-timing-function:cubic-bezier(.2,calc(1em / 1px),.8,1)'
    and f['actual']=='cubic-bezier(0.2, 20, 0.8, 1)' and f['reference'].get('value')=='ease'
    and len(peer)==len(cases) and peer[f['index']].get('value')==f['actual'] else None)
 # CSS <string> permits an empty name; retain its quotes so serialization
 # doesn't erase a list item or turn a name into the none keyword.
 if (c==dict(property='animation-name',css='font-size:20px;animation:1s ""')
     and f['actual']=='""' and f['reference'].get('value')==({'webkit':'','blink':'none'}.get(f['browser']))):
  f['reviewed_reason']='Empty keyframes string is preserved as a quoted name; WebKit emits an empty value, Blink substitutes none. Native roundtrip asserts this remains a one-item named list.'
unreviewed=[f for f in failures if not f['reviewed_reason']]
report['failures']=failures;a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(dict(cases=len(cases),raw_differences=len(failures),unreviewed=len(unreviewed))))
for f in unreviewed:print(json.dumps(f))
raise SystemExit(bool(unreviewed))
