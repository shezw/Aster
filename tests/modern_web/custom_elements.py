# Aster | Rendered custom element lifecycle on the public window API | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from math import isqrt
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from govuk_task import packet


def main():
    p=argparse.ArgumentParser()
    for key in ('binary','fonts','output'):p.add_argument(key,type=Path)
    p.add_argument('--backend',required=True,choices=('roman','cairo','thorvg'))
    p.add_argument('--window',action='store_true')
    opt=p.parse_args()
    opt.output.mkdir(exist_ok=True,parents=True)
    results=[]
    with tempfile.TemporaryDirectory() as directory:
        app=Path(directory)
        shutil.copyfile(Path(__file__).with_suffix('.html'),app/'index.html')
        for font in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
            shutil.copyfile(opt.fonts/font,app/font)
        replay=app/'tap.ainp'
        replay.write_bytes(packet(1,65,142,0)+packet(0,65,142,240)+packet(2,65,142,300))
        for stock,rgb in ((4,(35,108,80)),(3,(49,93,156))):
            frame=app/'frame.argb'
            cmd=[opt.binary,'--app',app,'--backend',opt.backend,'--viewport','320x192',
                 '--run-ms','650','--trace-navigation','--dump',frame]
            if stock==3:cmd.extend(['--timed-replay',replay])
            if not opt.window:cmd.append('--headless')
            run=subprocess.run(cmd,capture_output=True,text=True,timeout=20)
            log=run.stdout+run.stderr
            (opt.output/f'{stock}.log').write_text(log)
            if run.returncode:raise RuntimeError(log)
            raw=frame.read_bytes()
            scale=isqrt(len(raw)//(320*192*4))
            if not scale or len(raw)!=320*192*4*scale**2:raise ValueError('Unexpected drawable dimensions')
            width=320*scale
            pixel=bytes((*reversed(rgb),255))
            area=0
            for y in range(58*scale,88*scale):
                row=raw[(y*width+32*scale)*4:(y*width+248*scale)*4]
                area+=sum(row[i:i+4]==pixel for i in range(0,len(row),4))
            title=re.search(r'^document nodes=.* title=(.*)$',log,re.M)
            video=re.search(r' video=(\S+)',log)
            expected=216*30*scale**2
            passed=bool(title and title[1]==f'{stock} available' and 'exceptions=0' in log and
                        area==expected and (not opt.window or video and video[1]!='headless'))
            results.append(dict(stock=stock,title=title[1] if title else None,matched=area,
                                expected=expected,scale=scale,passed=passed))
            if opt.window:
                from PIL import Image
                Image.frombytes('RGBA',(width,192*scale),raw,'raw','BGRA').convert('RGB').save(opt.output/f'{stock}.png')
    (opt.output/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    print(json.dumps(results))
    return int(not all(row['passed'] for row in results))


if __name__=='__main__':
    raise SystemExit(main())
