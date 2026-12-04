# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Directory/package range app parity with mouse, keyboard and two touches."""
import json,struct,subprocess,sys
from pathlib import Path
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True)
def run(backend,source,extra=()):
    r=subprocess.run([str(binary.resolve()),'--app',str(fixtures/source),'--backend',backend,'--headless','--frames','1',*map(str,extra)],text=True,capture_output=True,timeout=40)
    assert not r.returncode,r.stdout+r.stderr
    return r
def messages(r,prefix):return [json.loads(s[len(prefix):]) for s in r.stderr.splitlines() if s.startswith(prefix)]
g=messages(run('cairo','app'),'ASTER_RANGE_GEOMETRY=')[0];records=[]
def event(kind,id,fraction=.5,key='',touch=0,pointer=1):
    x,y,w,h=g[id];x+=8+(w-16)*fraction;y+=h/2
    p=bytearray(156);p[:4]=b'AIN1';struct.pack_into('<IIIQQIIi',p,4,len(p),kind,0,0,pointer,touch,1 if kind in (0,1) else 0,0)
    struct.pack_into('<fffff',p,44,x,y,0,0,.5 if kind in (0,1) else 0);p[92:92+len(key)]=key.encode();records.append(p)
event(0,'brightness',.5);event(1,'brightness',1);event(2,'brightness',1)
event(5,'brightness',key='ArrowLeft');event(6,'brightness',key='ArrowLeft')
event(0,'gain',0,touch=1,pointer=11);event(0,'level',0,touch=1,pointer=12)
event(1,'gain',.75,touch=1,pointer=11);event(1,'level',1,touch=1,pointer=12)
event(2,'gain',.75,touch=1,pointer=11);event(2,'level',1,touch=1,pointer=12)
record=out/'range.ainp';record.write_bytes(b''.join(records));images={};runs={}
for backend in ('cairo','thorvg'):
    for source in ('app','app.astp'):
        name=backend+'-'+source;target=out/(name+'.argb');r=run(backend,source,('--replay',record,'--dump',target))
        assert messages(r,'ASTER_RANGE_GEOMETRY=')[0]==g
        states=messages(r,'ASTER_RANGE_STATE=');assert states[0]==dict(brightness=50,temperature=25,gain=.5,level=3),states
        assert states[-1]==dict(brightness=99,temperature=25,gain=.75,level=0),states
        commits=[s for s in r.stderr.splitlines() if s.startswith('ASTER_RANGE_COMMIT=')];assert len(commits)==4,commits
        images[name]=target.read_bytes();runs[name]=dict(stdout=r.stdout,states=states,commits=commits)
    assert images[backend+'-app']==images[backend+'-app.astp']
a,b=images['cairo-app'],images['thorvg-app'];assert len(a)==len(b)==800*480*4
maximum=max(abs(x-y) for x,y in zip(a,b));mean=sum(abs(x-y) for x,y in zip(a,b))/len(a)
# Text at fractional positions passes through each backend's bitmap sampler;
# compare the range vector regions separately from that existing text variation.
controls={}
for id in ('brightness','temperature','gain','level'):
    x,y,w,h=map(int,g[id]);delta=[abs(a[(j*800+i)*4+k]-b[(j*800+i)*4+k]) for j in range(y,y+h) for i in range(x,x+w) for k in range(4)]
    controls[id]=dict(max_channel_error=max(delta),mean_channel_error=sum(delta)/len(delta))
report=dict(runs=runs,directory_package_identical=True,geometry_identical=True,controls=controls,max_channel_error=maximum,mean_channel_error=mean,tolerance=dict(page_max=128,page_mean=.3,control_max=64,control_mean=.3))
(out/'results.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2));assert maximum<=128 and mean<=.3,report
assert all(v['max_channel_error']<=64 and v['mean_channel_error']<=.3 for v in controls.values()),controls
