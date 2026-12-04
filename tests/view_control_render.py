# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Native text editing replay on both raster backends and both resource mounts."""
import json,struct,subprocess,sys
from pathlib import Path
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True);records=[]
def event(kind,x=0,y=0,buttons=0,key='',text='',modifiers=0):
    data=text.encode();p=bytearray(156+len(data));p[:4]=b'AIN1';struct.pack_into('<IIIQQIIi',p,4,len(p),kind,modifiers,0,91,0,buttons,0)
    struct.pack_into('<fffff',p,44,x,y,0,0,.5 if buttons else 0);struct.pack_into('<I',p,88,len(data));p[92:92+len(key)]=key.encode();p[156:]=data;records.append(p)
event(0,80,150,1);event(2,80,150);event(5,key='End');event(7,text=' local');event(5,key='Tab');event(5,key='End',modifiers=2);event(5,key='Enter');event(7,text='Saved locally.');event(5,key='Backspace')
record=out/'edit.ainp';record.write_bytes(b''.join(records));images={};runs={}
for backend in ('cairo','thorvg'):
    for source in ('app','app.astp'):
        name=backend+'-'+source;target=out/(name+'.argb')
        r=subprocess.run([str(binary.resolve()),'--app',str(fixtures/source),'--backend',backend,'--headless','--frames','1','--replay',str(record),'--dump',str(target)],text=True,capture_output=True,timeout=40)
        runs[name]=dict(returncode=r.returncode,stdout=r.stdout,stderr=r.stderr)
        assert r.returncode==0,r.stdout+r.stderr
        states=[json.loads(line.split('=',1)[1]) for line in r.stderr.splitlines() if line.startswith('ASTER_CONTROL_STATE=')]
        assert len(states)==5,states
        assert states[-1]==dict(name='Aster local',notes='Local first.\n你好 · مرحبا · á\nSaved locally'),states
        images[name]=target.read_bytes()
    assert images[backend+'-app']==images[backend+'-app.astp']
a,b=images['cairo-app'],images['thorvg-app'];assert len(a)==len(b)==800*480*4
maximum=max(abs(x-y) for x,y in zip(a,b));mean=sum(abs(x-y) for x,y in zip(a,b))/len(a)
report=dict(runs=runs,directory_package_identical=True,max_channel_error=maximum,mean_channel_error=mean,tolerance=dict(max_channel_error=80,mean_channel_error=.2))
(out/'results.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2));assert maximum<=80 and mean<=.2,report
