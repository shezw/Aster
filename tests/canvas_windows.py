#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Actual-window Canvas demo: buttons, range, package, 8 MiB, both backends.
Framebuffer dumps are runtime output, not operating-system screenshots.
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
import tempfile
from host_memory import closed_memory_matches

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('host', type=Path)
p.add_argument('app', type=Path)
p.add_argument('output', type=Path)
a = p.parse_args()
a.host, a.app, a.output = (x.resolve() for x in (a.host, a.app, a.output))
a.output.mkdir(parents=True, exist_ok=True)
root = Path(__file__).resolve().parents[1]
events = []
def event(kind, x=0, y=0, buttons=0, key='', code=''):
    data = bytearray(156)
    data[:4] = b'AIN1'
    struct.pack_into('<III', data, 4, 156, kind, 0)
    struct.pack_into('<Q', data, 24, 1)
    struct.pack_into('<IIi', data, 32, 0, buttons, 0)
    struct.pack_into('<ff', data, 44, x, y)
    data[92:92+len(key)] = key.encode()
    data[124:124+len(code)] = code.encode()
    events.append(data)
def click(x, y):
    event(0, x, y, 1)
    event(2, x, y)
def key(name, code):
    event(5, key=name, code=code)
    event(6, key=name, code=code)
event(11)
event(1)
key('F12', 'F12')
click(145, 444)  # Clear: assertions below also prove the actual hit target.
key('F12', 'F12')
click(62, 444)   # Draw.
key('F12', 'F12')
click(280, 444)
key('End', 'End')
key('F12', 'F12')
(a.output/'input.ainp').write_bytes(b''.join(events))
observer = """
;document.addEventListener('keydown',e=>{if(e.key==='F12'){
 const c=document.getElementById('plot'),g=c.getContext('2d');
 const text=g.getImageData(118,88,60,16).data;
 const textInk=text.reduce((count,v,i)=>count+(i%4===0&&v<60&&text[i+1]<120&&text[i+2]<120&&text[i+3]>200),0);
 const rect=id=>{const r=document.getElementById(id).getBoundingClientRect();return [r.x,r.y,r.width,r.height]};
 console.log('CANVAS_WINDOW='+JSON.stringify({revision,level:level.value,status:status.textContent,
 pixel:Array.from(g.getImageData(1,1,1,1).data),checker:Array.from(g.getImageData(274,16,1,1).data),
 pathPixel:Array.from(g.getImageData(240,32,1,1).data),
 clipPixel:Array.from(g.getImageData(80,100,1,1).data),clipOutside:Array.from(g.getImageData(64,100,1,1).data),
 objectPixel:Array.from(g.getImageData(116,96,1,1).data),objectGap:Array.from(g.getImageData(190,96,1,1).data),textInk,
 imagePixel:Array.from(g.getImageData(278,56,1,1).data),imageOther:Array.from(g.getImageData(300,56,1,1).data),
 gradientPixel:Array.from(g.getImageData(158,64,1,1).data),
 patternPixel:Array.from(g.getImageData(114,74,1,1).data),patternOther:Array.from(g.getImageData(118,74,1,1).data),
 opaquePixel:Array.from(g.getImageData(226,74,1,1).data),opaqueGray:Array.from(g.getImageData(254,74,1,1).data),
 dashPixel:Array.from(g.getImageData(106,8,1,1).data),dashGap:Array.from(g.getImageData(114,8,1,1).data),
 compositePixel:Array.from(g.getImageData(132,22,1,1).data),
 rects:['plot','draw','clear','level'].map(rect)}));
}});
"""
env = {**os.environ, 'ASAN_OPTIONS':'symbolize=0', 'UBSAN_OPTIONS':'halt_on_error=1:print_stacktrace=0'}
if sys.platform.startswith('linux'):
    env['SDL_FRAMEBUFFER_ACCELERATION'] = '0'
summary = []
with tempfile.TemporaryDirectory(prefix='canvas-demo-', dir=a.output) as temporary:
    app = Path(temporary)/'app'
    shutil.copytree(a.app, app)
    with (app/'app.js').open('a') as f:
        f.write(observer)
    package = Path(temporary)/'app.astp'
    subprocess.run([sys.executable, str(root/'tools/pack.py'), str(app), str(package)], check=True)
    for backend in ('roman','cairo','thorvg'):
        for source in (app, package):
            name = backend+'-'+source.name
            command = [str(a.host), '--app', str(source), '--backend', backend, '--budget-mib', '8',
                       '--frames', '44', '--replay', str(a.output/'input.ainp'), '--dump', str(a.output/(name+'.argb'))]
            run = subprocess.run(command, capture_output=True, text=True, timeout=90, env=env)
            log = run.stdout+run.stderr
            (a.output/(name+'.log')).write_text(log)
            rows = [json.loads(line.split('=', 1)[1]) for line in log.splitlines() if line.startswith('CANVAS_WINDOW=')]
            assert run.returncode == 0 and 'status=ok exceptions=0' in log, log
            assert closed_memory_matches(run.stdout),log
            assert 'video=' in log and all('video='+v not in log for v in ('headless', 'dummy', 'unavailable')), log
            assert len(rows) == 4, rows
            assert rows[0]['revision'] == 1 and rows[0]['pixel'] == [32,50,70,255], rows
            assert rows[1]['status'] == 'Cleared' and rows[1]['pixel'] == rows[1]['checker'] == [0,0,0,0], rows
            assert rows[1]['pathPixel'] == [0,0,0,0], rows
            assert rows[1]['compositePixel'] == [0,0,0,0], rows
            for row in (rows[0],rows[2],rows[3]):
                assert all(abs(v-w)<=1 for v,w in zip(row['compositePixel'],[121,123,119,255])), row
            assert rows[1]['clipPixel'] == rows[1]['clipOutside'] == [0,0,0,0], rows
            assert rows[1]['objectPixel'] == rows[1]['objectGap'] == [0,0,0,0], rows
            assert rows[1]['textInk'] == 0,rows
            assert rows[1]['imagePixel'] == rows[1]['imageOther'] == [0,0,0,0], rows
            assert rows[1]['gradientPixel'] == [0,0,0,0], rows
            assert rows[1]['patternPixel'] == rows[1]['patternOther'] == [0,0,0,0], rows
            assert rows[1]['opaquePixel'] == rows[1]['opaqueGray'] == [0,0,0,0], rows
            assert rows[1]['dashPixel'] == rows[1]['dashGap'] == [0,0,0,0], rows
            for row in (rows[0],rows[2],rows[3]):
                assert all(abs(x-y)<=1 for x,y in zip(row['pathPixel'],[243,188,119,255])), row
                assert row['clipPixel'] == [243,188,119,255] and row['clipOutside'] == [32,50,70,255], row
                assert row['objectPixel'] == [77,197,177,255] and row['objectGap'] == [32,50,70,255], row
                assert row['textInk'] > 20,row
                assert row['imagePixel'] == [243,188,119,255] and row['imageOther'] == [77,197,177,255], row
                assert all(abs(x-y)<=3 for x,y in zip(row['gradientPixel'],[128,167,254,255])), row
                assert row['patternPixel'] == [243,188,119,255] and row['patternOther'] == [77,197,177,255], row
                assert row['opaquePixel'] == [0,0,0,255] and all(abs(x-y)<=1 for x,y in zip(row['opaqueGray'],[128,128,128,255])),row
                assert row['dashPixel'] == [243,188,119,255] and row['dashGap'] == [32,50,70,255],row
            assert rows[2]['revision'] == 2 and rows[2]['pixel'] == [32,50,70,255], rows
            assert rows[3]['level'] == '100' and rows[3]['revision'] > rows[2]['revision'], rows
            pixels = (a.output/(name+'.argb')).read_bytes()
            assert len(pixels) == 800*480*4
            # CSS page background; catches unreadable demo styling independently
            # of the Canvas pixels that the JS observer reads.
            assert struct.unpack_from('<I', pixels, (470*800+790)*4)[0] == 0xff15202d
            row = dict(backend=backend, source=source.name, passed=True, command=command, observations=rows,
                       pixel_sha256=hashlib.sha256(pixels).hexdigest())
            summary.append(row)
            (a.output/'results.json').write_text(json.dumps(summary, indent=2)+'\n')
            print(json.dumps(dict(backend=backend, source=source.name, passed=True)), flush=True)
        assert summary[-1]['pixel_sha256'] == summary[-2]['pixel_sha256'], 'directory/package differ'
print('PASS Canvas window input and display: both backends, directory/package, 8 MiB')
