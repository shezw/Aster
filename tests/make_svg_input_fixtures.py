#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Prepare the interactive SVG app, package and portable native input replay."""
from pathlib import Path
import shutil
import struct
import subprocess
import sys

output, fonts = map(Path, sys.argv[1:])
root = Path(__file__).resolve().parents[1]
app = output/'app'
shutil.copytree(root/'examples/svg-input', app, dirs_exist_ok=True)
for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
    shutil.copyfile(fonts/name, app/name)
subprocess.run([sys.executable, str(root/'tools/pack.py'), str(app), str(output/'app.astp')], check=True)

records = []
def event(kind, x=0, y=0, key='', device=0, pointer=91):
    data = bytearray(156)
    data[:4] = b'AIN1'
    pressed = kind in (0, 1)
    struct.pack_into('<IIIQQIIi', data, 4, 156, kind, 0, 0, pointer, device, int(pressed), -1 if kind == 1 else 0)
    struct.pack_into('<fffff', data, 44, x, y, 0, 0, .5 if pressed else 0)
    data[92:92+len(key)] = key.encode()
    data[124:124+len(key)] = key.encode()
    records.append(data)

event(0, 124, 200); event(1, 184, 200); event(2, 184, 200)
event(5, key='ArrowRight'); event(6, key='ArrowRight')
event(0, 324, 200); event(1, 364, 200); event(2, 364, 200)
event(0, 194, 200, device=1, pointer=1001)
event(0, 364, 200, device=1, pointer=1002)
event(1, 204, 200, device=1, pointer=1001)
event(1, 374, 200, device=1, pointer=1002)
event(3, 204, 200, device=1, pointer=1001)
event(2, 374, 200, device=1, pointer=1002)
(output/'actions.ainp').write_bytes(b''.join(records))
(output/'ready').write_text('SVG input application, fonts, package and AIN1 replay\n')
