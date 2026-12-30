# Aster | Can I use public search, first visual checkpoint | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Send CSS Grid through host input, save the actual frame and first application exceptions."""
import argparse
import json
import math
import re
import struct
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image
from blog_task import boxes
from excalidraw_text import text_packet
from govuk_task import packet


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','fonts','ca','output'):
        p.add_argument(key,type=Path)
    p.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    p.add_argument('--scroll',type=int,default=0,help='Wheel displacement after results appear')
    p.add_argument('--click-result',type=int,nargs=2,metavar=('X','Y'),help='Visible result link in CSS pixels')
    p.add_argument('--expect-url',help='Check the final URL after the requested input sequence')
    args=p.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory() as tmp:
        work=Path(tmp)
        stream=packet(1,22,20,0)+packet(0,756,122,6800)+packet(2,756,122,6860)
        # The final character gets normal key events as well as text input.
        for kind,ms in ((5,7100),(6,7300)):
            event=packet(kind,0,0,ms)
            event[92:93]=b'd'
            event[124:128]=b'KeyD'
            if kind==6:stream+=text_packet('CSS Grid',7200)
            stream+=event
        if args.scroll:
            wheel=packet(4,500,360,15500)
            struct.pack_into('<f',wheel,56,args.scroll)
            stream+=wheel
        if args.click_result:
            x,y=args.click_result
            stream+=packet(1,x,y,17300)+packet(0,x,y,17700)+packet(2,x,y,17770)
        replay=work/'input.ainp'
        replay.write_bytes(stream)
        surface=work/'search.argb'
        run=subprocess.run([args.binary,'--app',args.fonts,'--entry','https://caniuse.com/','--ca',args.ca,
            '--backend',args.backend,'--deny-remote-local','--budget-mib','unlimited','--viewport','1366x768',
            '--trace-fragment','','--timed-replay',replay,'--run-ms',str(24000 if args.click_result else 17200 if args.scroll else 15800),'--trace-navigation','--trace-boxes',
            '#feat_search,ciu-feature-list,ciu-feature,ciu-support-table,.permalink,h3.title',
            '--dump',surface],capture_output=True,text=True,errors='replace',timeout=85)
        log=run.stdout+'\n'+run.stderr
        (args.output/'task.log').write_text(log)
        if not surface.is_file():raise RuntimeError('Missing submitted frame; see task.log')
        data=surface.read_bytes()
        scale=math.isqrt(len(data)//(4*1366*768))
        if len(data)!=4*1366*768*scale*scale:raise ValueError('Incomplete frame')
        frame=Image.frombytes('RGBA',(1366*scale,768*scale),data,'raw','BGRA').convert('RGB')
        frame=frame.resize((1366,768),Image.Resampling.LANCZOS)
        frame.save(args.output/'search.png')
        controls=[box for box in boxes(log) if box['tag']=='input']
        if not (args.scroll or args.click_result) and not any(b['rect'][0]<=756<b['rect'][0]+b['rect'][2] and
                   b['rect'][1]<=122<b['rect'][1]+b['rect'][3] and b['hit'] for b in controls):
            raise RuntimeError('Replay location did not match the visible search control')
        for box in controls[:1]:
            x,y,w,h=box['rect']
            frame.crop((int(x),int(y),math.ceil(x+w),math.ceil(y+h))).save(args.output/'query.png')
        urls=re.findall(r'^document-url (.+)$',log,re.M)
        result=dict(documentURL=urls[-1] if urls else None,backend=args.backend,dpr=scale,hostExit=run.returncode,
                    exceptions=re.findall(r'^JS: (.+)$',log,re.M),observed=boxes(log))
        (args.output/'search.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result))
        if args.expect_url and result['documentURL']!=args.expect_url:
            raise RuntimeError('Final document URL differs from the expected route')
        return run.returncode


if __name__=='__main__':
    raise SystemExit(main())
