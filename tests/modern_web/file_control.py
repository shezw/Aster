# Aster | A S T E R | File input and file-selector-button on the presented surface
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet


def run(args, work):
    app = work/'app'
    frames = work/'frames'
    app.mkdir(parents=True, exist_ok=True)
    frames.mkdir(exist_ok=True)
    for font in args.fonts.glob('Noto*'):
        target = app/font.name
        if not target.exists():
            target.symlink_to(font.resolve())
    shutil.copyfile(Path(__file__).with_suffix('.html'),app/'index.html')
    taps = work/'taps'
    stream = packet(1,2,2,0)
    for ms in (100,240,380,520):
        stream += packet(0,1,1,ms) + packet(2,1,1,ms+40)
    taps.write_bytes(stream)
    proc = subprocess.run([args.binary.resolve(),'--meditation','--app',app,'--backend',args.backend,
                           '--viewport','340x204','--replay-click-targets','#receipt','#switch','#switch','#switch',
                           '--timed-replay',taps,'--replay-checkpoints',frames,
                           '--run-ms','750'],capture_output=True,text=True,timeout=25)
    log = proc.stdout + proc.stderr
    (work/'result.log').write_text(log)
    assert proc.returncode == 0 and 'video=meditation' in log and 'exceptions=0' in log, log
    checks = json.loads(next(line[7:] for line in log.splitlines() if line.startswith('ATTACH ')))
    assert checks == dict(tree=True,value=True,style=True,hit=True), checks
    states = [json.loads(line[5:]) for line in log.splitlines() if line.startswith('PART ')]
    assert states == [[1,'inline-block','rgb(118, 64, 99)',True,1],
                      [2,'none','rgb(35, 100, 72)',True,1],
                      [3,'inline-block','rgb(35, 100, 72)',True,1]], states
    # Separate the actual button paint and filename label from the input's outer border.
    for i,fill in [(1,'236448'),(5,'764063'),(7,None),(9,'236448')]:
        buf = (frames/f'{i}.argb').read_bytes()
        def color(x,y):
            offset = (y*340+x)*4
            return buf[offset:offset+3][::-1]
        assert len(buf) == 340*204*4
        colors = [color(x,y) for y in range(52,88) for x in range(14,315)]
        if fill:
            assert colors.count(bytes.fromhex(fill)) > 1600, (i,fill)
            assert sum(max(color(x,y))<150 for y in range(52,88) for x in range(131,300)) > 50, i
        else:
            assert bytes.fromhex('236448') not in colors and bytes.fromhex('764063') not in colors
            assert sum(max(color(x,y))<150 for y in range(52,88) for x in range(16,119)) > 50, i
    blocked = subprocess.run([args.binary.resolve(),'--meditation','--app',app,'--backend',args.backend,
                              '--viewport','340x204','--replay-click-targets','#covered','--timed-replay',taps,
                              '--run-ms','750'],capture_output=True,text=True,timeout=25)
    assert blocked.returncode != 0 and 'replay target #covered: not found' in blocked.stderr, blocked
    print(f'{args.backend}: DOM, CSSOM, native hits, obstruction and four file-control frames passed')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('binary',type=Path)
    parser.add_argument('fonts',type=Path)
    parser.add_argument('backend',choices=('roman','cairo','thorvg'))
    parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    with TemporaryDirectory() as tmp:
        run(args,args.output or Path(tmp))
