#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Windowed SVG image demo, both backends and directory/package at 8 MiB.
The dumped application framebuffer is not an operating-system screenshot.
"""
from array import array
import json
from host_memory import closed_memory_matches
import os
from pathlib import Path
import shutil
import subprocess
import sys

binary, fonts, output = (Path(s).resolve() for s in sys.argv[1:])
root = Path(__file__).resolve().parents[1]
app = output / 'app'
shutil.copytree(root / 'examples/svg-images', app, dirs_exist_ok=True)
for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
    shutil.copyfile(fonts / name, app / name)
with (app / 'index.html').open('a') as f:
    f.write('''<script>addEventListener('load',()=>{
if(imageEvents.length!==5||imageEvents.some(e=>e[0]!=='load'))throw Error('SVG image load');
for(const id of ['large','small']){let i=document.getElementById(id);if(i.naturalWidth!==40||i.naturalHeight!==20)throw Error('SVG size')}
console.log('SVG_IMAGES_PASS')});</script>''')
subprocess.run([sys.executable, str(root / 'tools/pack.py'), str(app), str(output / 'app.astp')], check=True)
if sys.platform.startswith('linux'):
    os.environ.setdefault('SDL_FRAMEBUFFER_ACCELERATION', '0')
expected = array('I', [0xffffffff]) * (800*480)
for x, y, w, h, color in [(10,10,40,40,0xff000000),(50,10,40,40,0xff0000ff),
                          (110,10,20,20,0xff000000),(130,10,20,20,0xff0000ff),
                          (10,60,80,20,0xffff0000),(110,60,40,20,0xff008000),(20,100,30,40,0xffff7f7f)]:
    for line in range(y, y+h):
        expected[line*800+x:line*800+x+w] = array('I', [color])*w
summary = []
for backend in ('roman','cairo','thorvg'):
    for source in ('app', 'app.astp'):
        framebuffer = output / f'{backend}-{source}.argb'
        command = [str(binary), '--app', str(output/source), '--backend', backend, '--frames', '6',
                   '--budget-mib', '8', '--deny-network', '--dump', str(framebuffer)]
        run = subprocess.run(command, text=True, capture_output=True, timeout=45)
        row = dict(backend=backend, source=source, command=command, returncode=run.returncode, stdout=run.stdout, stderr=run.stderr)
        (output / f'{backend}-{source}.json').write_text(json.dumps(row, indent=2))
        assert run.returncode == 0 and 'SVG_IMAGES_PASS' in run.stderr, row
        assert 'exceptions=0' in run.stdout and closed_memory_matches(run.stdout), row
        assert 'video=' in run.stdout and all('video='+v not in run.stdout for v in ('headless','dummy','unavailable')), row
        pixels = array('I'); pixels.frombytes(framebuffer.read_bytes())
        assert len(pixels) == len(expected)
        over = 0
        for actual, want in zip(pixels, expected):
            if actual != want and any(abs(((actual>>s)&255)-((want>>s)&255))>2 for s in (0,8,16,24)):
                over += 1
        row['pixels_over_tolerance'] = over
        assert over == 0, row
        summary.append(row)
        print(json.dumps(row), flush=True)
(output / 'summary.json').write_text(json.dumps(summary, indent=2))
print('PASS SVG image window demo: both backends, directory/package, load events, full framebuffer and cleanup')
