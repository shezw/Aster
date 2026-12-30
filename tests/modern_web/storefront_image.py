# Aster | Independent decoding of an observed storefront response | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare an unchanged captured response and a PNG control decoded from those bytes."""
import argparse
import hashlib
import json
from math import isqrt
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from PIL import Image, ImageChops

HTML = """<!doctype html><meta charset=utf-8><style>body{margin:0;background:#eee}
img{display:block;width:400px;height:167px}</style><img id=hero><script>
const hero=document.getElementById('hero');for(const type of ['load','error'])
hero.addEventListener(type,()=>document.title=type+' '+hero.naturalWidth+'x'+hero.naturalHeight);
hero.src='item.bin';</script>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','fonts','response','output'):
        parser.add_argument(arg, type=Path)
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), required=True)
    parser.add_argument('--window', action='store_true', help='exercise the SDL window host')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    data = args.response.read_bytes()
    with Image.open(args.response) as im:
        result = dict(format=im.format, pixels=list(im.size), response_bytes=len(data),
                      sha256=hashlib.sha256(data).hexdigest(), backend=args.backend)
        reference = im.convert('RGB')
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        for f in args.fonts.iterdir():
            if f.suffix in ('.otf','.ttf'):
                shutil.copy(f,root)
        (root/'index.html').write_text(HTML)
        for case in ('response','png'):
            if case=='response':
                (root/'item.bin').write_bytes(data)
            else:
                reference.save(root/'item.bin',format='PNG')
            raw=root/'frame.argb'
            p=subprocess.run([args.binary, '--app', root, '--backend', args.backend, *([] if args.window else ['--headless']),
                    '--budget-mib','unlimited','--viewport','480x256','--trace-navigation','--frames','5',
                    '--dump',raw],capture_output=True,text=True,timeout=30)
            log=p.stderr+p.stdout
            (args.output/(case+'.log')).write_text(log)
            if p.returncode or 'closed_blocks=1' not in log: raise RuntimeError(log)
            pixels=raw.read_bytes()
            scale=isqrt(len(pixels)//(480*256*4))
            width,height=480*scale,256*scale
            if scale<1 or len(pixels)!=width*height*4:
                raise ValueError('Unexpected drawable size for 480x256 viewport')
            result['drawable']=[width,height]
            frame=Image.frombytes('RGBA',(width,height),pixels,'raw','BGRA').convert('RGB')
            frame.save(args.output/(case+'.png'))
            host=re.search(r' video=(\S+)',log)
            if not host or (args.window and host[1]=='headless'):
                raise RuntimeError(log)
            result['video']=host[1]
            label=re.search(r'^document nodes=.* title=(.*)$',log,re.M)
            colors=len(set(frame.crop((8*scale,8*scale,392*scale,159*scale)).resize((80,32)).getdata()))
            expected='load '+str(reference.width)+'x'+str(reference.height)
            result[case]=dict(title=label[1] if label else None,sampled_colors=colors,
                              decoded=bool(label and label[1]==expected and colors>20))
    with Image.open(args.output/'response.png') as response, Image.open(args.output/'png.png') as control:
        diff=ImageChops.difference(response,control)
        result['different_pixels']=sum(count for count, rgb in diff.getcolors(diff.width*diff.height)
                                       if rgb!=(0,0,0))
        result['compared_pixels']=diff.width*diff.height
    (args.output/'results.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result))
    if not result['png']['decoded']: raise SystemExit('PNG control did not display')
    return 0 if result['response']['decoded'] and result['different_pixels']==0 else 1


if __name__=='__main__':
    raise SystemExit(main())
