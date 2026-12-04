# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay positioning actions through both backends and directory/package mounts."""
import json
from pathlib import Path
import struct
import subprocess
import sys
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True)
events=[]
for x in (70,200,310,70,200):
    for kind,buttons in ((0,1),(2,0)):
        event=bytearray(156);event[:4]=b'AIN1'
        struct.pack_into('<IIIQQIIi',event,4,156,kind,0,0,91,0,buttons,0)
        struct.pack_into('<fffff',event,44,x,130,0,0,.5 if buttons else 0)
        events.append(event)
record=out/'actions.ainp';record.write_bytes(b''.join(events));runs={};images={}
expected=[(False,False),(True,False),(True,True),(False,False),(True,False),(True,True)]
for backend in ('cairo','thorvg'):
    for source in ('app','app.astp'):
        name=backend+'-'+source;target=out/(name+'.argb')
        run=subprocess.run([str(binary.resolve()),'--app',str(fixtures/source),'--backend',backend,'--headless','--frames','1','--replay',str(record),'--dump',str(target)],capture_output=True,text=True,timeout=40)
        runs[name]=dict(returncode=run.returncode,stdout=run.stdout,stderr=run.stderr)
        (out/(name+'.log')).write_text(run.stdout+run.stderr)
        assert run.returncode==0,runs[name]
        states=[json.loads(s.split('=',1)[1]) for s in run.stderr.splitlines() if s.startswith('ASTER_POSITION_STATE=')]
        assert [(s['moved'],s['scrolled']) for s in states]==expected,states
        assert all(s['badge']==states[0]['badge'] for s in states),states
        assert states[-1]['card']==[126,211,288,168] and states[-1]['scroll']==[100,50],states[-1]
        runs[name]['states']=states;images[name]=target.read_bytes()
        assert struct.unpack_from('<I',images[name],(370*800+140)*4)[0]==0xfff9e9c8
    assert images[backend+'-app']==images[backend+'-app.astp']
a,b=images['cairo-app'],images['thorvg-app'];assert len(a)==len(b)==800*480*4
maximum=max(abs(x-y) for x,y in zip(a,b));mean=sum(abs(x-y) for x,y in zip(a,b))/len(a)
report=dict(runs=runs,events=len(events),directory_package_identical=True,max_channel_error=maximum,mean_channel_error=mean,tolerance=dict(max_channel_error=80,mean_channel_error=.2))
(out/'results.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(dict(events=len(events),runs=len(runs),max_channel_error=maximum,mean_channel_error=mean)))
assert maximum<=80 and mean<=.2,report
