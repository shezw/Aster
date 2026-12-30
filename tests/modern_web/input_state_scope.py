# Aster | Native pointer state and visible selector dependencies | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check self, ancestor, sibling, :has(), pseudo, SVG and table colors on each submitted state."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import marker, packet

HERE = Path(__file__).resolve().parent
SIZE = (360, 80)
ACTIONS = [(0,'move',350,60), (400,'move',17,17), (450,'move',18,18),
           (800,'down',18,18), (1250,'up',18,18), (1700,'move',350,60),
           (2150,'move',14,57), (2350,'down',14,57), (2750,'up',14,57)]
SHOTS = [(220,'idle'), (650,'hover'), (1050,'pressed'), (1500,'released'), (1950,'left'),
         (2580,'shadow-pressed'), (2980,'shadow-released')]
POINTS = [(37,24), (18,18), (18,33), (65,24), (105,24), (145,24),
          (185,24), (225,24), (265,24), (305,24), (35,66), (14,57), (65,66)]
OFF, ON = (70,89,103), (35,132,91)
STATES = ['0000001000000','0000001100000','1111110111000','0000001100000',
          '0000001000000','0000001000111','0000001000000']


def encode(colors):
    return ''.join('1' if color==ON else '0' if color==OFF else '?' for color in colors)


def check(engine, binary, output, fonts, save_png=True):
    out = output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    html = HERE/'input_state_scope.html'
    native = engine in ('roman','cairo','thorvg')
    if save_png or not native:
        from PIL import Image
    stages = {}
    with TemporaryDirectory() as name:
        app = Path(name)
        if native:
            shutil.copyfile(html, app/'index.html')
            for font in fonts.glob('Noto*'):
                shutil.copyfile(font, app/font.name)
            frames = app/'frames'
            frames.mkdir()
            # Before-input checkpoints give the last submitted frame for the preceding state.
            markers = [(ms,'key','Shift') for ms,_ in SHOTS]
            sequence = sorted(ACTIONS+markers)
            replay = app/'input'
            replay.write_bytes(b''.join(marker(t) if kind=='key' else
                packet({'down':0,'move':1,'up':2}[kind],args[0],args[1],t)
                for t,kind,*args in sequence))
            cmd = [binary,'--meditation','--app',app,'--backend',engine,'--viewport','360x80',
                   '--timed-replay',replay,'--replay-checkpoints',frames,'--run-ms','3250']
        else:
            from effects.run import reference_inputs
            steps = app/'actions'
            steps.write_text(json.dumps(reference_inputs(engine,ACTIONS,SHOTS)))
            cmd = ([binary,html.as_uri(),'--actions',steps,'--background'] if engine=='webkit' else
                   ['node',HERE.parents[1]/'tools/chromium_reference.mjs',binary,html.as_uri(),steps])
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=40, env=dict(
            os.environ, ASTER_REFERENCE_VIEWPORT='360x80', ASTER_REFERENCE_FRAMES=str(out)))
        (out/'session.log').write_text(proc.stdout+proc.stderr)
        assert proc.returncode==0 and (not native or 'exceptions=0 ' in proc.stdout), proc.stdout+proc.stderr
        if native:
            index = 0
            labels = dict(SHOTS)
            for event in sequence:
                if event[1]=='key':
                    raw = (frames/(str(index)+'.argb')).read_bytes()
                    assert len(raw)==SIZE[0]*SIZE[1]*4
                    label = labels[event[0]]
                    colors = [tuple(raw[(y*SIZE[0]+x)*4:(y*SIZE[0]+x)*4+3][::-1]) for x,y in POINTS]
                    stages[label] = encode(colors)
                    if save_png:
                        Image.frombytes('RGBA',SIZE,raw,'raw','BGRA').convert('RGB').save(out/(label+'.png'))
                    index += 2
                else:
                    index += 1
    if not native:
        for _,label in SHOTS:
            image = Image.open(out/(label+'.png')).convert('RGB').resize(SIZE, Image.Resampling.NEAREST)
            stages[label] = encode(image.getpixel(p) for p in POINTS)
    passed = list(stages.values())==STATES
    (out/'results.json').write_text(json.dumps(dict(observed=stages,passed=passed),indent=2)+'\n')
    print(engine, stages, flush=True)
    return passed


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('engine',choices=['roman','cairo','thorvg','blink','webkit'])
    cli.add_argument('binary',type=Path)
    cli.add_argument('output',type=Path)
    cli.add_argument('--fonts',type=Path, default=HERE.parents[1]/'build-alpha-release-net/runtime/form-fixtures/app')
    cli.add_argument('--no-png',action='store_true', help='Score native BGRA checkpoints using only the standard library')
    args=cli.parse_args()
    raise SystemExit(int(not check(args.engine,args.binary.resolve(),args.output,args.fonts,not args.no_png)))
