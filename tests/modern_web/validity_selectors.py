# Aster | A S T E R | Check actual control, fieldset and form validity paint
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet, text_packet

CHECKS = {'syntax','external','disabled','custom','cleared','readonly','fieldset','legend',
          'disabledTree','detached','shadow','radio','noEvents'}
BAD, GOOD = '9e3540', '1d7051'


def run(binary, fonts, backend, work):
    app = work/'app'
    app.mkdir(parents=True, exist_ok=True)
    for font in fonts.glob('Noto*'):
        path = app/font.name
        if not path.exists():
            path.symlink_to(font.resolve())
    shutil.copyfile(Path(__file__).with_suffix('.html'), app/'index.html')
    taps = work/'taps'
    taps.write_bytes(packet(1,1,1,0) + packet(0,48,93,100) + packet(2,48,93,140) +
                     text_packet('H3',220) + packet(0,22,165,340) + packet(2,22,165,380) +
                     packet(0,65,199,470) + packet(2,65,199,510))
    frames = work/'frames'
    frames.mkdir(exist_ok=True)
    proc = subprocess.run([binary,'--app',app,'--meditation','--backend',backend,'--viewport','340x232',
                           '--run-ms','660','--timed-replay',taps,'--replay-checkpoints',frames],
                          capture_output=True,text=True,timeout=20)
    log = proc.stdout+proc.stderr
    (work/'result.log').write_text(log)
    assert proc.returncode==0 and 'video=meditation' in log and 'exceptions=0' in log, log
    checks=json.loads(next(line[9:] for line in log.splitlines() if line.startswith('VALIDITY ')))
    assert set(checks)==CHECKS and all(v is True for v in checks.values()), checks
    for i, field, order in [(1,BAD,BAD),(4,GOOD,BAD),(6,GOOD,GOOD),(8,BAD,BAD)]:
        raw=(frames/f'{i}.argb').read_bytes()
        assert len(raw)==340*232*4
        def rgb(x,y):
            start=(y*340+x)*4
            return raw[start:start+3][::-1].hex()
        assert (rgb(307,103),rgb(319,208))==(field,order), (backend,i,rgb(307,103),rgb(319,208))
        # The adjacent instruction uses :has() and appears only for the invalid field.
        ink=sum(rgb(x,y)=='833135' for y in range(118,147) for x in range(20,155))
        assert (ink>12)==(field==BAD),(backend,i,ink)
    print(f'{backend}: 13 selector checks and 4 submitted validity states passed')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('binary',type=Path)
    parser.add_argument('fonts',type=Path)
    parser.add_argument('backend',choices=['roman','cairo','thorvg'])
    parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    with TemporaryDirectory() as tmp:
        run(args.binary.resolve(),args.fonts,args.backend,args.output or Path(tmp))
