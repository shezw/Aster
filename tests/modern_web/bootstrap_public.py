# Aster | A S T E R | Live Bootstrap form validation in Meditation
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import re
import subprocess

from govuk_task import packet, text_packet


URL = 'https://getbootstrap.com/docs/5.3/forms/validation/#custom-styles'
SELECTOR = '#validationCustom03,.needs-validation button,.was-validated .invalid-feedback'


def inspect(log, frames):
    assert 'status=ok' in log and 'video=meditation' in log and 'exceptions=0' in log, log
    results = []
    for i, error, expected in [(1,False,(222,226,230)), (4,True,(220,53,69)), (8,False,(25,135,84))]:
        group = re.search(rf'checkpoint-begin inputs={i}\n(.*?)checkpoint-end inputs={i}\n',log,re.S)
        assert group, i
        lines = group[1]
        assert ('Please provide a valid city.' in lines) == error, lines
        if i != 1:
            assert 'Please provide a valid zip.' in lines, lines
        box = re.search(r'tag=input x=([\d.]+) y=([\d.]+) w=([\d.]+) h=([\d.]+) center-hit=1',lines)
        assert box, lines
        x,y,width,height = map(float,box.groups())
        if i == 4:
            point = re.search(r'replay-click input=5 point=(\d+),(\d+) target=#validationCustom03',log)
            assert point, 'City click missing'
            px,py=map(int,point.groups())
            assert x <= px < x+width and y <= py < y+height, 'City click outside visible field'
        raw = (frames/f'{i}.argb').read_bytes()
        assert len(raw) == 880*950*4
        offset = (880*round(y)+round(x+100))*4
        color = tuple(raw[offset:offset+3][::-1])
        # The border sits on a fractional CSS pixel; AA blends it with white.
        assert max(abs(a-b) for a,b in zip(color,expected)) <= 18, (i,color)
        results.append(dict(checkpoint=i,city_y=y,border=color,city_error_visible=error))
    return results


if __name__ == '__main__':
    parser=argparse.ArgumentParser()
    for name in ('binary','fonts','ca','output'):
        parser.add_argument(name,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    parser.add_argument('--submit-ms',type=int,default=600,help='pointer-down time relative to first present')
    args=parser.parse_args()
    if args.submit_ms < 0:
        parser.error('--submit-ms must be nonnegative')
    args.output.mkdir(exist_ok=True,parents=True)
    frames=args.output/'frames'
    frames.mkdir(exist_ok=True)
    taps=args.output/'taps'
    t=args.submit_ms
    taps.write_bytes(packet(1,5,5,0)+packet(0,108,608,t)+packet(2,108,608,t+40)+packet(1,5,5,t+460)+
                     packet(0,170,537,t+800)+packet(2,170,537,t+840)+text_packet('Paris',t+990)+packet(1,5,5,t+1540))
    proc=subprocess.run([args.binary.resolve(),'--meditation','--app',args.fonts,'--entry',URL,
                         '--backend',args.backend,'--viewport','880x950','--ca',args.ca,'--budget-mib','unlimited',
                         '--cache-dir',args.output/'cache','--deny-remote-local','--trace-navigation',
                         '--trace-boxes',SELECTOR,'--replay-click-targets','.needs-validation button','#validationCustom03',
                         '--timed-replay',taps,'--replay-checkpoints',frames,
                         '--run-ms',str(t+2300)],capture_output=True,text=True,timeout=90+t/1000)
    log=proc.stdout+proc.stderr
    (args.output/'result.log').write_text(log)
    assert proc.returncode == 0, log
    results=inspect(log, frames)
    (args.output/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    print(f'{args.backend}: submitted the live form and corrected the City field')
