#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Text-shadow demo: real SDL window, range/keyboard/button, directory/package.
Only the runtime framebuffer is dumped; no operating-system screenshot.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from host_memory import closed_memory_matches

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('host',type=Path);p.add_argument('app',type=Path);p.add_argument('output',type=Path)
a=p.parse_args();a.host,a.app,a.output=(v.resolve() for v in (a.host,a.app,a.output))
a.output.mkdir(parents=True,exist_ok=True)
app=a.output/'app';shutil.copytree(a.app,app,dirs_exist_ok=True)
with (app/'app.js').open('a') as f:
    f.write("""
document.addEventListener('keydown',e=>{if(e.key==='F12'){
 const r=document.getElementById('target').getBoundingClientRect();
 console.log('SHADOW_WINDOW='+JSON.stringify({state:textShadowState,rect:[r.x,r.y,r.width,r.height],
 value:getComputedStyle(document.getElementById('target')).textShadow,status:document.getElementById('status').textContent}));
}});
""")
root=Path(__file__).resolve().parents[1];package=a.output/'app.astp'
subprocess.run([sys.executable,str(root/'tools/pack.py'),str(app),str(package)],check=True)
events=[]
def event(kind,x=0,y=0,buttons=0,key='',code=''):
    data=bytearray(156);data[:4]=b'AIN1';struct.pack_into('<III',data,4,156,kind,0)
    struct.pack_into('<Q',data,24,1);struct.pack_into('<IIi',data,32,0,buttons,0)
    struct.pack_into('<ff',data,44,x,y);data[92:92+len(key)]=key.encode();data[124:124+len(code)]=code.encode();events.append(data)
def key(name):event(5,key=name,code=name);event(6,key=name,code=name)
def click(x,y):event(0,x,y,1);event(2,x,y)
event(11);event(1);key('F12');click(120,452);key('End');key('F12');click(360,450);key('F12')
record=a.output/'input.ainp';record.write_bytes(b''.join(events))
env={**os.environ,'ASAN_OPTIONS':'symbolize=0','UBSAN_OPTIONS':'halt_on_error=1:print_stacktrace=0'}
if sys.platform.startswith('linux'):env['SDL_FRAMEBUFFER_ACCELERATION']='0'
rows=[]
for backend in ('roman','cairo','thorvg'):
    for source in (app,package):
        tag=backend+'-'+source.name;dump=a.output/(tag+'.argb')
        command=[str(a.host),'--app',str(source),'--backend',backend,'--budget-mib','8','--frames','24','--replay',str(record),'--dump',str(dump)]
        run=subprocess.run(command,capture_output=True,text=True,timeout=90,env=env)
        log=run.stdout+run.stderr;(a.output/(tag+'.log')).write_text(log)
        assert run.returncode==0 and 'status=ok exceptions=0' in log,log
        assert closed_memory_matches(run.stdout),log
        assert 'video=' in log and not any('video='+v in log for v in ('headless','dummy','unavailable')),log
        observed=[json.loads(line.split('=',1)[1]) for line in log.splitlines() if line.startswith('SHADOW_WINDOW=')]
        assert len(observed)==3,observed
        assert [v['state']['blur'] for v in observed]==[3,12,12],observed
        assert [v['state']['transparent'] for v in observed]==[False,False,True],observed
        assert all(v['rect']==[32,78,700,44] for v in observed),observed
        assert '12px' in observed[-1]['value'],observed
        assert observed[-1]['status']=='Shadow only / 12px',observed
        pixels=dump.read_bytes();assert len(pixels)==800*480*4
        # The exact glyph/shadow pixels are checked in the native rendering test.
        def pixel(x,y):return struct.unpack_from('<I',pixels,(y*800+x)*4)[0]
        assert pixel(790,410)==0xfff1f4f8
        assert any(pixel(x,y)!=0xfff1f4f8 for y in range(80,140) for x in range(30,450)), 'shadow is missing'
        rows.append(dict(backend=backend,source=source.name,command=command,observations=observed,pixel_sha256=hashlib.sha256(pixels).hexdigest(),passed=True))
        (a.output/'results.json').write_text(json.dumps(rows,indent=2)+'\n')
        print(tag,'PASS',flush=True)
    assert rows[-1]['pixel_sha256']==rows[-2]['pixel_sha256'],'directory/package pixels differ'
print('PASS text shadow demo windows, input, directory/package, 8 MiB, both backends')
