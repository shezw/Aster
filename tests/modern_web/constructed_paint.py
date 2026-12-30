# Aster | Three submitted colors from CSSOM-only mutations | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import math
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image
from govuk_task import packet


def main():
    p=argparse.ArgumentParser()
    for key in ('binary','fonts','output'):
        p.add_argument(key,type=Path)
    p.add_argument('--backend',choices=('roman','cairo','thorvg'),required=True)
    p.add_argument('--associated',action='store_true',help='Exercise a stylesheet owned by a style element')
    p.add_argument('--range-contents',action='store_true',help='Replace visible content using two DOM ranges')
    args=p.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory() as tmp:
        work=Path(tmp)
        scene='associated_paint.html' if args.associated else 'constructed_sheets.html'
        if args.range_contents:scene='range_paint.html'
        shutil.copyfile(Path(__file__).with_name(scene),work/'index.html')
        for font in ('NotoSans-Regular.ttf','NotoSansCJKsc-Regular.otf','NotoNaskhArabic-Regular.ttf'):
            shutil.copyfile(args.fonts/font,work/font)
        stream=packet(1,12,12,0)
        for ms in (550,1350):
            stream+=packet(0,40,30,ms)+packet(2,40,30,ms+50)
        stream+=packet(1,42,30,2000)
        events=work/'input'
        events.write_bytes(stream)
        run=subprocess.run([args.binary,'--app',work,'--backend',args.backend,'--viewport','208x80',
            '--run-ms','2400','--trace-navigation','--timed-replay',events,'--replay-checkpoints',work],
            capture_output=True,text=True,timeout=40)
        log=run.stdout+run.stderr
        (args.output/'session.log').write_text(log)
        if run.returncode or 'exceptions=0' not in log:raise RuntimeError(log[-1800:])
        states=[]
        for index,expected in [(1,(20,180,60)),(3,(20,60,200)),(6,(210,20,30))]:
            raw=(work/f'{index}.argb').read_bytes()
            scale=math.isqrt(len(raw)//(4*208*80))
            frame=Image.frombytes('RGBA',(208*scale,80*scale),raw,'raw','BGRA').convert('RGB')
            area=frame.crop((8*scale,8*scale,90*scale,52*scale))
            ink=sum(count for count,color in area.getcolors(area.width*area.height) if color==expected)
            states.append(dict(input=index,expected=expected,pixels=ink,area=area.width*area.height,scale=scale))
            frame.save(args.output/f'{index}.png')
    print(json.dumps(states))
    return int(any(s['pixels']!=s['area'] for s in states))


if __name__=='__main__':
    raise SystemExit(main())
