# Aster | Replay the WICG visual viewport toolbar in Meditation | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run an unmodified fixed-to-viewport.html with a native display resize and capture its toolbar."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import time
from govuk_task import packet


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','fonts','source','output'):
        parser.add_argument(name,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    args=parser.parse_args()
    output=args.output.resolve()
    output.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory() as temp:
        app=Path(temp)
        for path in args.fonts.glob('Noto*'):
            (app/path.name).symlink_to(path.resolve())
        shutil.copyfile(args.source,app/'index.html')
        replay=packet(13,0,0,750)
        struct.pack_into('<II',replay,64,320,180)
        (app/'resize').write_bytes(packet(1,0,0,0)+replay)
        log=output/'task.log'
        frame=app/'final.argb'
        with log.open('w') as stream:
            proc=subprocess.Popen([args.binary,'--console','--meditation','--app',app,'--viewport','320x240',
                '--budget-mib','8','--backend',args.backend,'--timed-replay',app/'resize','--run-ms','15000','--dump',frame],
                stdin=subprocess.PIPE,stdout=stream,stderr=subprocess.STDOUT,text=True)
            def send(line):
                proc.stdin.write(line+'\n')
                proc.stdin.flush()
            def wait_for(marker):
                deadline=time.monotonic()+8
                while time.monotonic()<deadline and proc.poll() is None:
                    if marker in log.read_text(errors='replace'):
                        return
                    time.sleep(.02)
                raise RuntimeError(f'{marker} missing in {log}')
            try:
                send("""function observe(){let b=document.getElementById('bottombar'),r=b.getBoundingClientRect();
                    return {width:innerWidth,height:innerHeight,top:r.top,bottom:r.bottom,
                    transform:b.style.transform,hit:document.elementFromPoint(300,innerHeight-4)===b}}""".replace('\n',' '))
                send('console.log("VISUAL_BEFORE "+JSON.stringify(observe()))')
                wait_for('VISUAL_BEFORE {')
                # Waiting on rAF verifies that the native resize reached the document.
                send('requestAnimationFrame(function check(){if(innerHeight!==180)return requestAnimationFrame(check);console.log("VISUAL_AFTER "+JSON.stringify(observe()));})')
                wait_for('VISUAL_AFTER {')
                image=output/'toolbar.png'
                send('aster.capture({path:'+json.dumps(str(image))+'})')
                wait_for('Captured 320x180 PNG:')
                send('.exit')
                proc.wait(8)
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    proc.wait(5)
                proc.stdin.close()
        text=log.read_text(errors='replace')
        rows={k:json.loads(v) for k,v in re.findall(r'^VISUAL_(BEFORE|AFTER) (.+)$',text,re.M)}
        status=re.search(r'^status=(\w+) exceptions=(\d+)',text,re.M)
        pixels=frame.read_bytes()
        red=bytes.fromhex('0000ffff')
        red_rows=[y for y in range(180) if pixels[4*(320*y+310):4*(320*y+311)]==red]
        pixels_ok=len(pixels)==320*180*4 and red_rows==list(range(158,180))
        ok=(pixels_ok and status is not None and status[1]=='ok' and status[2]=='0' and proc.returncode==0 and
            rows['BEFORE']['height']==240 and rows['AFTER']['bottom']==180 and
            rows['AFTER']['hit'] and bool(rows['AFTER']['transform']))
        result={'source_sha256':sha256(args.source.read_bytes()).hexdigest(),'passed':ok,
                'script_exceptions':int(status[2]) if status else None,'red_rows_at_x310':red_rows,**rows}
        (output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result))
        return int(not ok)


if __name__=='__main__':
    raise SystemExit(main())
