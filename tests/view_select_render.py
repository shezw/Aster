# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Select app, directory/package parity and shared rendering comparison."""
import json,struct,subprocess,sys
from pathlib import Path
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True)
def run(backend,source,extra=()):
 r=subprocess.run([str(binary.resolve()),'--app',str(fixtures/source),'--backend',backend,'--headless','--frames','1',*map(str,extra)],text=True,capture_output=True,timeout=40)
 assert not r.returncode,r.stdout+r.stderr
 return r
def messages(r,prefix):return [json.loads(s[len(prefix):]) for s in r.stderr.splitlines() if s.startswith(prefix)]
g=messages(run('cairo','app'),'ASTER_SELECT_GEOMETRY=')[0];records=[]
def event(kind,x=0,y=0,key='',modifiers=0):
 p=bytearray(156);p[:4]=b'AIN1';struct.pack_into('<IIIQQIIi',p,4,len(p),kind,modifiers,0,1,0,1 if kind==0 else 0,0);struct.pack_into('<fffff',p,44,x,y,0,0,0);p[92:92+len(key)]=key.encode();records.append(p)
def click(id,row=None,modifiers=0):
 x,y,w,h=g[id];x+=30;y+=h/2 if row is None else 4+24*row+12
 event(0,x,y,modifiers=modifiers);event(2,x,y,modifiers=modifiers)
def key(value,modifiers=0):event(5,key=value,modifiers=modifiers);event(6,key=value,modifiers=modifiers)
click('language');popup=out/'popup.ainp';popup.write_bytes(b''.join(records));key('Escape');click('language');key('End');key('Enter')
click('profile');key('End');key('Enter');click('sensors',0);click('sensors',2,2);key('End',2);key(' ',2);click('port',1);key('ArrowDown')
record=out/'select.ainp';record.write_bytes(b''.join(records));images={};runs={}
for backend in ('cairo','thorvg'):
 for source in ('app','app.astp'):
  name=backend+'-'+source;target=out/(name+'.argb');r=run(backend,source,('--replay',record,'--dump',target));assert 'frames=1 ' in r.stdout;assert messages(r,'ASTER_SELECT_GEOMETRY=')[0]==g
  states=messages(r,'ASTER_SELECT_STATE=');assert states[0]==dict(language='en',profile='balanced',sensors=['temp','humidity'],port='UART 1'),states
  assert states[-1]==dict(language='ja',profile='boost',sensors=['temp','pressure','sound'],port='BLE'),states
  commits=[s for s in r.stderr.splitlines() if s.startswith('ASTER_SELECT_COMMIT=')];assert len(commits)==7,commits
  images[name]=target.read_bytes();runs[name]=dict(stdout=r.stdout,states=states,commits=commits)
 assert images[backend+'-app']==images[backend+'-app.astp']
 run(backend,'app',('--replay',popup,'--dump',out/(backend+'-popup.argb')))
a,b=images['cairo-app'],images['thorvg-app'];assert len(a)==len(b)==800*480*4
maximum=max(abs(x-y) for x,y in zip(a,b));mean=sum(abs(x-y) for x,y in zip(a,b))/len(a)
controls={}
for id,(x,y,w,h) in g.items():
 x,y,w,h=map(int,(x,y,w,h));delta=[abs(a[(j*800+i)*4+k]-b[(j*800+i)*4+k]) for j in range(y,y+h) for i in range(x,x+w) for k in range(4)]
 controls[id]=dict(max_channel_error=max(delta),mean_channel_error=sum(delta)/len(delta))
report=dict(runs=runs,directory_package_identical=True,geometry_identical=True,controls=controls,max_channel_error=maximum,mean_channel_error=mean,tolerance=dict(page_max=128,page_mean=.4,control_max=64,control_mean=.3))
(out/'results.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2));assert maximum<=128 and mean<=.4,report
assert all(v['max_channel_error']<=64 and v['mean_channel_error']<=.3 for v in controls.values()),controls
