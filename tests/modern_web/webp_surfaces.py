# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise compressed WebP through three consumers and compare their rendered pixels."""
import base64
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

WIDTH, HEIGHT = 48, 16


def png(rgba):
    def chunk(kind, data):
        return struct.pack('>I', len(data))+kind+data+struct.pack('>I', zlib.crc32(kind+data))
    rows = b''.join(b'\0'+rgba[y*36:(y+1)*36] for y in range(5))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR', struct.pack('>2I5B',9,5,8,6,0,0,0))+
            chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b''))


def run(binary, root, backend, data, mime):
    (root/'asset.jpg').write_bytes(data)
    source = 'data:'+mime+';base64,'+base64.b64encode(data).decode()
    (root/'index.html').write_text(f"""<!doctype html><style>
body{{margin:0;background:white}} img,div,canvas{{position:absolute;top:3px;width:9px;height:5px}}
img{{left:2px}}div{{left:18px;background-image:url('{source}')}}canvas{{left:34px}}
</style><img id="source"><div></div><canvas id="c" width="9" height="5"></canvas><script>
const im=document.getElementById('source'),ctx=document.getElementById('c').getContext('2d');
im.onload=()=>{{ctx.drawImage(im,0,0);document.title='ready '+im.naturalWidth+'x'+im.naturalHeight;}};
im.src='asset.jpg';</script>""")
    frame = root/'frame.argb'
    proc = subprocess.run([binary,'--app',root,'--backend',backend,'--headless','--budget-mib','16',
                           '--viewport',f'{WIDTH}x{HEIGHT}','--trace-navigation','--frames','6','--dump',frame],
                          capture_output=True,text=True,timeout=30,check=True)
    if 'title=ready 9x5' not in proc.stderr or 'exceptions=0' not in proc.stdout:
        raise RuntimeError(proc.stdout+proc.stderr)
    pixels=frame.read_bytes()
    if len(pixels)!=4*WIDTH*HEIGHT:
        raise ValueError('Unexpected drawable')
    return pixels


def main():
    binary,fonts,backend=sys.argv[1:]
    assets=Path(__file__).resolve().parents[1]/'assets/webp'
    rgba=(assets/'alpha-lossless.rgba').read_bytes()
    with tempfile.TemporaryDirectory() as work:
        root=Path(work)
        for file in Path(fonts).iterdir():
            if file.suffix in ('.ttf','.otf'):
                shutil.copyfile(file,root/file.name)
        actual=run(binary,root,backend,(assets/'alpha-lossless.webp').read_bytes(),'image/webp')
        control=run(binary,root,backend,png(rgba),'image/png')
        if actual!=control:
            raise AssertionError('WebP and PNG frames differ')
        for name,left in [('img',2),('background',18),('canvas',34)]:
            colors={actual[i:i+4] for y in range(3,8) for x in range(left,left+9)
                    for i in [(y*WIDTH+x)*4]}
            if len(colors)<15:
                raise AssertionError(f'{name} only drew {len(colors)} colors')
        print(f'{backend}: img, CSS data URL and drawImage match PNG over {WIDTH*HEIGHT} pixels')


if __name__=='__main__':
    main()
