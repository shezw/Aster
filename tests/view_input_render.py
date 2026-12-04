# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay identical native inputs against both backends and both local mounts."""
import json,struct,subprocess,sys
from pathlib import Path
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True);records=[]
def event(kind,x=0,y=0,buttons=0,button=0,key='',code='',delta=0):
    p=bytearray(156);p[:4]=b'AIN1';struct.pack_into('<IIIQQIIi',p,4,156,kind,0,0,91,0,buttons,button)
    struct.pack_into('<fffff',p,44,x,y,0,delta,.5 if buttons else 0);p[92:92+len(key)]=key.encode();p[124:124+len(code)]=code.encode();records.append(p)
for _ in range(2):event(0,60,112,1);event(2,60,112)
event(5,key='Enter',code='Enter');event(6,key='Enter',code='Enter');event(5,key='Tab',code='Tab');event(6,key='Tab',code='Tab')
event(5,key=' ',code='Space');event(6,key=' ',code='Space');event(4,500,300,delta=60)
record=out/'actions.ainp';record.write_bytes(b''.join(records));runs={};images={}
for backend in ('cairo','thorvg'):
    for source in ('app','app.astp'):
        name=backend+'-'+source;target=out/(name+'.argb')
        run=subprocess.run([str(binary.resolve()),'--app',str(fixtures/source),'--backend',backend,'--headless','--frames','1','--replay',str(record),'--dump',str(target)],text=True,capture_output=True,timeout=40)
        runs[name]=dict(returncode=run.returncode,stdout=run.stdout,stderr=run.stderr)
        if run.returncode:raise RuntimeError(run.stdout+run.stderr)
        states=[json.loads(line.split('=',1)[1]) for line in run.stderr.splitlines() if line.startswith('ASTER_INPUT_STATE=')]
        assert states==[dict(actions=0,dark=False),dict(actions=1,dark=False),dict(actions=2,dark=False),dict(actions=3,dark=False),dict(actions=3,dark=True)],states
        images[name]=target.read_bytes()
    assert images[backend+'-app']==images[backend+'-app.astp']
a,b=images['cairo-app'],images['thorvg-app'];assert len(a)==len(b)==800*480*4
maximum=max(abs(x-y) for x,y in zip(a,b));mean=sum(abs(x-y) for x,y in zip(a,b))/len(a)
report=dict(runs=runs,max_channel_error=maximum,mean_channel_error=mean,directory_package_identical=True,tolerance=dict(max_channel_error=80,mean_channel_error=.2))
(out/'results.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
assert maximum<=80 and mean<=.2,report
