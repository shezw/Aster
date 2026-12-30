# Aster | Verify displayed issue ordering before and after a real pointer click | 2026-11-26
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

W, H = 420, 300
COLLATION = {
    'de': ['Ål 1','Älg 2','Issue 2','Issue 10','Örn 2','Örn 10','Zebra 2'],
    'sv': ['Issue 2','Issue 10','Zebra 2','Ål 1','Älg 2','Örn 2','Örn 10'],
}


LABELS = {
    'en': ['audio, vídeo, and interfaz','siete or ocho'],
    'es': ['audio, vídeo e interfaz','siete u ocho'],
}


def main():
    parser = argparse.ArgumentParser()
    for key in ('binary','fonts','output'):
        parser.add_argument(key,type=Path)
    parser.add_argument('--backend',choices=['roman','cairo','thorvg'],required=True)
    parser.add_argument('--fixture',choices=['intl_collation','intl_labels'],default='intl_collation')
    args = parser.parse_args()
    labels_fixture = args.fixture == 'intl_labels'
    expected = LABELS if labels_fixture else COLLATION
    tag = 'p' if labels_fixture else 'li'
    args.output.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory() as temp:
        app = Path(temp)
        shutil.copyfile(Path(__file__).with_name(args.fixture)/'index.html',app/'index.html')
        for font in [*args.fonts.glob('*.ttf'),*args.fonts.glob('*.otf')]:
            shutil.copyfile(font,app/font.name)
        events = app/'input'
        events.write_bytes(packet(1,10,10,0)+packet(0,80,66,600)+packet(2,80,66,710)+packet(1,81,65,1600))
        proc = subprocess.run([args.binary,'--app',app,'--budget-mib','unlimited','--backend',args.backend,
                               '--viewport',f'{W}x{H}','--timed-replay',events,'--replay-checkpoints',app,
                               '--trace-boxes',tag+',button','--run-ms','2300'],capture_output=True,text=True,timeout=55)
        log = proc.stdout+'\n'+proc.stderr
        (args.output/'window.log').write_text(log)
        states = {}
        for number,lang in zip((1,4),expected):
            data=(app/f'{number}.argb').read_bytes()
            scale=isqrt(len(data)//(4*W*H))
            image=Image.frombytes('RGBA',(W*scale,H*scale),data,'raw','BGRA').convert('RGB').resize((W,H))
            image.save(args.output/(lang+'.png'))
            part=log.split(f'checkpoint-begin inputs={number}\n',1)[1].split('checkpoint-',1)[0]
            rows=sorted((r for r in boxes(part) if r['tag']==tag),key=lambda r:r['rect'][1])
            ink=[]
            for r in rows:
                x,y,w,h=map(int,r['rect'])
                ink.append(sum(image.crop((x,y,x+min(135,w),min(H,y+h))).convert('L').histogram()[:135]))
            labels=[r['text'] for r in rows]
            passed = labels==expected[lang] and all(n>15 for n in ink)
            if labels_fixture:
                # Only the element spans receive this background.
                colored = sum(count for count,rgb in image.getcolors(W*H) if rgb==(211,235,234))
                states[lang]=dict(labels=labels,ink=ink,element_background=colored,passed=passed and colored>100)
            else:
                states[lang]=dict(labels=labels,ink=ink,passed=passed)
    result=dict(backend=args.backend,states=states,passed=proc.returncode==0 and all(s['passed'] for s in states.values()))
    (args.output/'result.json').write_text(json.dumps(result,indent=2,ensure_ascii=False)+'\n')
    return int(not result['passed'])


if __name__=='__main__':
    raise SystemExit(main())
