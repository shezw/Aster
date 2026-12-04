# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay choice, label, text and reset behavior in directory/package apps."""
import json, struct, subprocess, sys
from pathlib import Path
binary,fixtures,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True)
def run(backend,source,extra=()):
    r=subprocess.run([str(binary.resolve()),'--app',str(fixtures/source),'--backend',backend,'--headless','--frames','1',*map(str,extra)],text=True,capture_output=True,timeout=40)
    assert r.returncode==0,r.stdout+r.stderr
    return r
def messages(r,prefix):return [json.loads(line[len(prefix):]) for line in r.stderr.splitlines() if line.startswith(prefix)]
initial=run('cairo','app');geometry=messages(initial,'ASTER_FORM_GEOMETRY=')[0];records=[]
def event(kind,x=0,y=0,buttons=0,key='',text=''):
    data=text.encode();p=bytearray(156+len(data));p[:4]=b'AIN1';struct.pack_into('<IIIQQIIi',p,4,len(p),kind,0,0,91,0,buttons,0)
    struct.pack_into('<fffff',p,44,x,y,0,0,.5 if buttons else 0);struct.pack_into('<I',p,88,len(data));p[92:92+len(key)]=key.encode();p[156:]=data;records.append(p)
def click(id):
    x,y,w,h=geometry[id];event(0,x+w/2,y+h/2,1);event(2,x+w/2,y+h/2)
click('alerts-label');click('offline-label');click('full-label');click('name');event(5,key='End');event(7,text=' edited');click('reset');click('alerts-label');click('low-label');event(5,key='ArrowRight')
record=out/'forms.ainp';record.write_bytes(b''.join(records));images={};runs={}
default=dict(alerts=False,offline=True,power='low',name='Station 01')
for backend in ('cairo','thorvg'):
    for source in ('app','app.astp'):
        name=backend+'-'+source;target=out/(name+'.argb');r=run(backend,source,('--replay',record,'--dump',target))
        states=messages(r,'ASTER_FORM_STATE=');assert states[0]==default,states
        assert dict(alerts=True,offline=False,power='full',name='Station 01 edited') in states,states
        assert default in states[1:],states
        assert states[-1]==dict(alerts=True,offline=True,power='full',name='Station 01'),states
        images[name]=target.read_bytes();runs[name]=dict(stdout=r.stdout,states=states)
    assert images[backend+'-app']==images[backend+'-app.astp']
a,b=images['cairo-app'],images['thorvg-app'];assert len(a)==len(b)==800*480*4
maximum=max(abs(x-y) for x,y in zip(a,b));mean=sum(abs(x-y) for x,y in zip(a,b))/len(a)
report=dict(runs=runs,directory_package_identical=True,max_channel_error=maximum,mean_channel_error=mean,tolerance=dict(max_channel_error=80,mean_channel_error=.2))
(out/'results.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2));assert maximum<=80 and mean<=.2,report
