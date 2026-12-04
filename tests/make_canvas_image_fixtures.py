# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Deterministic image resources for Canvas, in a directory and .astp."""
from pathlib import Path
import shutil
import struct
import sys
import zlib
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from pack import pack

def png(path,w,h,pixels):
    def chunk(kind,data):
        return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    rows=b''.join(b'\0'+pixels[y*w*4:(y+1)*w*4] for y in range(h))
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b''))

out,fonts=map(Path,sys.argv[1:]);app=out/'app';app.mkdir(parents=True,exist_ok=True)
colors=[bytes([255,0,0,255]),bytes([0,255,0,255]),bytes([0,0,255,255]),bytes([255,255,0,255])]
png(app/'quadrants.png',8,8,b''.join(colors[(y//4)*2+x//4] for y in range(8) for x in range(8)))
png(app/'blue.png',8,8,colors[2]*64)
for name in ['baseline.jpg','progressive.jpg']:
    shutil.copyfile(ROOT/'tests/assets/jpeg'/name,app/name)
png(app/'jpeg-oracle.png',32,24,(ROOT/'tests/assets/jpeg/baseline.rgba').read_bytes())
shape='<rect width="4" height="4" fill="red"/><rect x="4" width="4" height="4" fill="blue"/>'
for name,attrs in [('fixed','width="8" height="4"'),('ratio',''),('fractional','width="5.5" height="3.5"')]:
    (app/(name+'.svg')).write_text('<svg xmlns="http://www.w3.org/2000/svg" '+attrs+' viewBox="0 0 8 4" preserveAspectRatio="none">'+shape+'</svg>')
(app/'broken.png').write_bytes(b'not an image')
(app/'index.html').write_text('<!doctype html><title>Canvas image fixtures</title>')
shutil.copyfile(fonts/'NotoSans-Regular.ttf',app/'NotoSans-Regular.ttf')
pack(app,out/'app.astp')
