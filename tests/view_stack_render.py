# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Layer lab replay: paint order, group opacity, local package and hit routing."""
import json
from pathlib import Path
import struct
import subprocess
import sys
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True)
events=[]
for x,y in [(330,270),(70,130),(330,270),(200,130),(350,130),(330,270)]:
    for kind,buttons in ((0,1),(2,0)):
        event=bytearray(156);event[:4]=b'AIN1';struct.pack_into('<IIIQQIIi',event,4,156,kind,0,0,91,0,buttons,0)
        struct.pack_into('<fffff',event,44,x,y,0,0,.5 if buttons else 0);events.append(event)
record=out/'actions.ainp';record.write_bytes(b''.join(events));runs={};images={}
for backend in ('cairo','thorvg'):
    for source in ('app','app.astp'):
        name=backend+'-'+source;target=out/(name+'.argb')
        run=subprocess.run([str(binary.resolve()),'--app',str(fixtures/source),'--backend',backend,'--headless','--frames','1','--replay',str(record),'--dump',str(target)],capture_output=True,text=True,timeout=40)
        runs[name]=dict(returncode=run.returncode,stdout=run.stdout,stderr=run.stderr);(out/(name+'.log')).write_text(run.stdout+run.stderr)
        assert run.returncode==0,runs[name]
        states=[json.loads(s.split('=',1)[1]) for s in run.stderr.splitlines() if s.startswith('ASTER_STACK_STATE=')]
        assert len(states)==7,states
        assert states[1]['last']=='b' and states[1]['hit']=='b',states
        assert states[3]['last']=='a' and states[3]['hit']=='a',states
        assert states[-1]==dict(swapped=True,dimmed=True,scrolled=True,last='a',scroll=[40,20],hit='a'),states
        runs[name]['states']=states;images[name]=target.read_bytes()
        for x,y in [(100,330),(300,330)]:
            value=struct.unpack_from('=I',images[name],(y*800+x)*4)[0];rgb=[(value>>shift)&255 for shift in (16,8,0)]
            assert max(abs(a-b) for a,b in zip(rgb,[227,205,160]))<=2,(name,rgb)
    assert images[backend+'-app']==images[backend+'-app.astp']
a,b=images['cairo-app'],images['thorvg-app'];assert len(a)==len(b)==800*480*4
maximum=max(abs(x-y) for x,y in zip(a,b));mean=sum(abs(x-y) for x,y in zip(a,b))/len(a)
report=dict(runs=runs,events=len(events),directory_package_identical=True,max_channel_error=maximum,mean_channel_error=mean,tolerance=dict(max_channel_error=80,mean_channel_error=.2))
(out/'results.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(dict(events=len(events),runs=len(runs),max_channel_error=maximum,mean_channel_error=mean)))
assert maximum<=80 and mean<=.2,report
