# Aster | A S T E R | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from math import isqrt
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from PIL import Image

from blog_task import boxes
from govuk_task import packet

W, H = 500, 240
EXPECTED = [('1.234,50', '00:00 UTC', (233,238,245)), ('1,235', '09:00 Asia/Tokyo', (216,239,217))]


def main():
    p = argparse.ArgumentParser()
    for field in ('binary','fonts','output'):
        p.add_argument(field,type=Path)
    p.add_argument('--backend',choices=('roman','cairo','thorvg'),required=True)
    args = p.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        shutil.copyfile(Path(__file__).with_name('intl_receipt')/'index.html',root/'index.html')
        for f in [*args.fonts.glob('*.ttf'),*args.fonts.glob('*.otf')]:
            shutil.copyfile(f,root/f.name)
        replay=root/'input'
        replay.write_bytes(packet(1,10,10,0)+packet(0,80,154,400)+packet(2,80,154,470)+packet(1,81,155,950))
        run=subprocess.run([args.binary,'--app',root,'--budget-mib','unlimited','--backend',args.backend,
            '--viewport',f'{W}x{H}','--trace-boxes','#amount,#issued,button','--timed-replay',replay,
            '--replay-checkpoints',root,'--run-ms','1150'],capture_output=True,text=True,timeout=35)
        log=run.stdout+'\n'+run.stderr
        (args.output/'session.log').write_text(log)
        states=[]
        for (num,name),(money,time,color) in zip(((1,'before'),(4,'after')),EXPECTED):
            data=(root/f'{num}.argb').read_bytes()
            scale=isqrt(len(data)//(4*W*H))
            img=Image.frombytes('RGBA',(W*scale,H*scale),data,'raw','BGRA').convert('RGB').resize((W,H), Image.Resampling.LANCZOS)
            img.save(args.output/(name+'.png'))
            segment=log.split(f'checkpoint-begin inputs={num}\n')[1].split('checkpoint-',1)[0]
            lines=[r for r in boxes(segment) if r['tag']=='p']
            ink=[]
            for r in lines:
                x,y,w,h=r['rect']
                ink.append(sum(img.crop((int(x),int(y),int(x+w),int(y+h))).convert('L').histogram()[:130]))
            labels=[r['text'] for r in lines]
            background=img.getpixel((420,110))
            ok=(len(ink)==2 and min(ink)>15 and money in labels[0] and labels[1]==time and background==color)
            if num==1: ok=ok and '€' in labels[0]
            if num==4: ok=ok and any(s in labels[0] for s in ('¥','￥'))
            states.append(dict(stage=name,text=labels,ink=ink,background=background,passed=ok))
        result=dict(backend=args.backend,states=states,passed=run.returncode==0 and all(s['passed'] for s in states))
        (args.output/'result.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
        print(result)
        return int(not result['passed'])


if __name__=='__main__':
    raise SystemExit(main())
