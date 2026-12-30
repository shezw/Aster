# Aster | CSSOM, border pattern, corner and motion pixel checks | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
from itertools import groupby
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet


def run(binary, fonts, backend, work):
    for font in fonts.glob('Noto*'):
        (work/font.name).symlink_to(font.resolve())
    shutil.copyfile(Path(__file__).with_suffix('.html'), work/'index.html')
    frames = work/'frames'
    frames.mkdir()
    taps = work/'taps'
    taps.write_bytes(packet(1,0,0,0)+packet(0,408,165,100)+packet(2,408,165,140)+
                     packet(0,3,3,440)+packet(2,3,3,490))
    proc = subprocess.run([binary.resolve(),'--meditation','--app',work,'--backend',backend,
                           '--viewport','472x200','--timed-replay',taps,'--replay-checkpoints',frames,
                           '--run-ms','950'],capture_output=True,text=True,timeout=25)
    log = proc.stdout + proc.stderr
    assert proc.returncode == 0 and 'status=ok exceptions=0' in log and 'BORDER_CHANGE' in log, log
    styles = json.loads(next(x[14:] for x in log.splitlines() if x.startswith('BORDER_STYLES ')))
    assert styles == [[s,t,t,'0px' if t=='hidden' else '9px'] for s,t in [
        ('dash','dashed'),('dot','dotted'),('double','double'),('none','hidden'),('groove','groove'),
        ('ridge','ridge'),('inset','inset'),('outset','outset')]] + [
        ['mixed','double','dashed','9px'],['thin','double','double','2px'],
        ['logical','solid','double','0px'],['single','dashed','solid','7px']], styles

    def image(i):
        buf = (frames/f'{i}.argb').read_bytes()
        assert len(buf) == 472*200*4
        def rgb(x,y):
            start = 4*(472*y+x)
            return tuple(buf[start:start+3][::-1])
        return rgb

    px = image(1)
    white,blue,dark,light = (255,255,255),(96,144,192),(64,96,128),(149,181,213)
    def runs(x1,x2,y):
        return [len(list(g)) for k,g in groupby(px(x,y)[0]<175 for x in range(x1,x2)) if k]
    dash = runs(18,101,12)
    dots = runs(143,211,12)
    tips = runs(143,211,8)
    assert len(dash)>=2 and max(dash)>20 and sum(dash)<75, dash
    assert len(dots)>=3 and 7<=max(dots)<=10 and max(tips)<max(dots), (dots,tips)
    assert [px(290,y) for y in range(8,17)] == [blue]*3+[white]*3+[blue]*3
    assert [px(54,y) for y in range(136,145)] == [blue]*3+[white]*3+[blue]*3
    assert [px(175,y) for y in range(136,139)] == [blue,blue,white]
    for x,y in [(240,8),(240,10),(8,136),(10,137),(360,8),(410,9),(460,139),(241,155)]:
        assert px(x,y)==white, (x,y,px(x,y))
    for x,outer,inner in [(55,dark,light),(173,light,dark),(291,dark,dark),(409,light,light)]:
        assert (px(x,73),px(x,79))==(outer,inner)
        assert (px(x,124),px(x,118))==tuple(light if c==dark else dark for c in (outer,inner))
    assert px(338,160)==px(343,160) and all(abs(a-b)<=1 for a,b in zip(px(338,160),(132,152,172)))
    assert px(340,160)==white and px(341,160)==white
    # A CSS color transition must preserve the alternating coverage of the stroke.
    middle,final = image(3),image(5)
    hit = next(x for x in range(370,450) if px(x,139)==blue)
    gap = next(x for x in range(370,450) if px(x,139)==white)
    assert final(hit,139)==(189,54,37) and final(gap,139)==white
    assert final(55,73)==(136,68,34) and final(55,79)==(221,153,119)
    assert blue[0] < middle(hit,139)[0] < final(hit,139)[0], middle(hit,139)
    # Giving only the bottom side a new color must not reset the dash phase.
    for y in (12,57):
        assert [px(x,y)==white for x in range(24,94)] == [final(x,y)==white for x in range(24,94)]
    assert any(final(x,57)==(189,54,37) for x in range(24,94))
    print(f'{backend}: 12 styled boxes, pattern, corners, alpha and color transition verified')


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('binary',type=Path)
    p.add_argument('fonts',type=Path)
    p.add_argument('backend',choices=('roman','cairo','thorvg'))
    args = p.parse_args()
    with TemporaryDirectory() as tmp:
        run(args.binary,args.fonts,args.backend,Path(tmp))
