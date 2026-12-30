# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay the fixed GOV.UK holiday-calculator task on Aster's 1366x768 window."""
import argparse
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile


SIZE=(1366,768)
URL='https://www.gov.uk/calculate-your-holiday-entitlement'
# Timings are relative to first present. Each group is a mouse down/up pair.
ACTIONS=[(1500,1570,268,570),(7600,7700,225,469),(8500,8600,253,540),
         (14700,14800,225,323),(15600,15700,254,611)]
STAGES={
    'irregular-selected':(2,'Does the employee work irregular hours',(225,469)),
    'basis-selected':(4,'Is the holiday entitlement based on',(225,323)),
    'next':(5,'Do you want to work out holiday',None),
}


def packet(kind,x,y,ms):
    buf=bytearray(156)
    struct.pack_into('<4sIIIQQIIiff',buf,0,b'AIN1',156,kind,0,ms*1000000,1,0,int(kind==0),0,x,y)
    return buf


def marker(ms):
    # Shift alone takes a before-input frame without moving focus or clicking a control.
    data = bytearray()
    for kind, offset in ((5, 0), (6, 50)):
        event = packet(kind, 0, 0, ms+offset)
        event[92:97],event[124:133] = b'Shift',b'ShiftLeft'
        data.extend(event)
    return data


def text_packet(value, ms):
    encoded = value.encode('utf-8')
    event = packet(7, 0, 0, ms)
    struct.pack_into('<I', event, 4, len(event) + len(encoded))
    struct.pack_into('<I', event, 88, len(encoded))
    return event + encoded


def main():
    from PIL import Image
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary');p.add_argument('app');p.add_argument('ca');p.add_argument('output',type=Path)
    p.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    p.add_argument('--stage',choices=STAGES,action='append')
    args=p.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    rows=[]
    for stage in args.stage or STAGES:
        count,title,point=STAGES[stage]
        with tempfile.TemporaryDirectory() as temp:
            work=Path(temp);raw=work/'frame.argb';stream=packet(1,30,30,0)
            for down,up,x,y in ACTIONS[:count]:
                stream.extend(packet(0,x,y,down));stream.extend(packet(2,x,y,up))
            path=work/'input.ainp';path.write_bytes(stream)
            proc=subprocess.run([args.binary,'--app',args.app,'--entry',URL,'--ca',args.ca,'--backend',args.backend,
                '--deny-remote-local','--trace-navigation','--viewport','1366x768','--budget-mib','unlimited',
                '--timed-replay',str(path),'--run-ms',str(ACTIONS[count-1][1]+3500),'--dump',str(raw)],
                capture_output=True,text=True,errors='replace',timeout=65)
            observed=re.search(r'^document nodes=.*? title=(.*)$',proc.stderr,re.M)
            pixel=None
            if raw.exists():
                frame=Image.frombytes('RGBA',SIZE,raw.read_bytes(),'raw','BGRA').convert('RGB')
                frame.save(args.output/(stage+'.png'))
                if point:pixel=frame.getpixel(point)
            rows.append(dict(stage=stage,title=observed[1] if observed else None,pixel=pixel,host=proc.stdout.strip(),
                             passed=bool(observed and observed[1].startswith(title) and raw.exists()
                                         and 'status=ok ' in proc.stdout and (not point or pixel==(11,12,12)))))
    (args.output/'actions.json').write_text(json.dumps(rows,indent=2)+'\n')
    print(json.dumps(rows))
    return int(not all(r['passed'] for r in rows))


if __name__=='__main__':
    raise SystemExit(main())
