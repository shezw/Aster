# Aster | Submitted SVG frames after native DOM replacement | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import math
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from PIL import Image, ImageChops, ImageDraw

from govuk_task import packet

SIZE = (200, 72)
COLORS = {'initial': ('#217a45','#d67b16','#264db3'),
          'changed': ('#264db3','#963579','#217a45')}


def check_frame(frame, state, scale):
    width, height = SIZE
    crop = frame.convert('RGB').crop((0, 0, width*scale, height*scale))
    expected = Image.new('RGB', crop.size, 'white')
    draw = ImageDraw.Draw(expected)
    for left, color in zip((8,76,144), COLORS[state]):
        draw.rectangle((left*scale,12*scale,(left+48)*scale-1,56*scale-1), fill=color)
    delta = ImageChops.difference(crop, expected)
    colors = delta.getcolors(crop.width*crop.height)
    return dict(scale=scale, pixels=crop.width*crop.height,
                different=sum(n for n,rgb in colors if max(rgb)),
                outsideTolerance=sum(n for n,rgb in colors if max(rgb)>1))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('binary','fonts','output'):
        p.add_argument(name, type=Path)
    p.add_argument('--backend', choices=('roman','cairo','thorvg'), required=True)
    p.add_argument('--fixture',choices=('child_node','shadow_paint'),default='child_node')
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory() as tmp:
        app = Path(tmp)
        shutil.copyfile(Path(__file__).with_name(args.fixture+'.html'), app/'index.html')
        for font in ('NotoSans-Regular.ttf','NotoSansCJKsc-Regular.otf','NotoNaskhArabic-Regular.ttf'):
            shutil.copyfile(args.fonts/font, app/font)
        stream = packet(1,14,15,0) + packet(0,100,32,500) + packet(2,100,32,560) + packet(1,102,33,950)
        (app/'input').write_bytes(stream)
        run = subprocess.run([args.binary,'--app',app,'--backend',args.backend,'--budget-mib','8',
                              '--viewport','200x72','--run-ms','1400','--trace-navigation',
                              '--timed-replay',app/'input','--replay-checkpoints',app],
                             capture_output=True,text=True,timeout=35)
        log = run.stdout + run.stderr
        (args.output/'session.log').write_text(log)
        title = 'Shadow changed' if args.fixture=='shadow_paint' else 'SVG changed'
        if run.returncode or 'title='+title not in log or 'exceptions=0' not in log or 'CHILD_FAILURE' in log:
            raise ValueError(log)
        result = {}
        for index,state in [(1,'initial'),(4,'changed')]:
            raw = (app/f'{index}.argb').read_bytes()
            scale = math.isqrt(len(raw)//(4*SIZE[0]*SIZE[1]))
            size = (SIZE[0]*scale,SIZE[1]*scale)
            if len(raw)!=size[0]*size[1]*4:
                raise ValueError('Unexpected surface size')
            frame = Image.frombytes('RGBA',size,raw,'raw','BGRA').convert('RGB')
            frame.save(args.output/(state+'.png'))
            result[state] = check_frame(frame,state,scale)
        print(json.dumps(result))
        return int(any(row['outsideTolerance'] for row in result.values()))


if __name__=='__main__':
    raise SystemExit(main())
