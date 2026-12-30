# Aster | Public Excalidraw drawing persistence task | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Commit text and immediately close, then inspect a separate process and profile."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sqlite3
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import urlsplit

from date_task import key
from govuk_task import packet, text_packet

URL = 'https://excalidraw.com/'
TEXT = 'Aster Web'
SIZE = (1024, 768)
CROP = (545, 360, 680, 412)


def crop(path):
    frame = path.read_bytes()
    width, height = SIZE
    assert len(frame) == width * height * 4
    x1, y1, x2, y2 = CROP
    return b''.join(frame[(y*width+x1)*4:(y*width+x2)*4] for y in range(y1, y2))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'app', 'ca', 'output'):
        p.add_argument(name, type=Path)
    p.add_argument('--entry', default=URL, help='original site or HTTP origin replaying identical files')
    p.add_argument('--cache-dir', type=Path, required=True)
    p.add_argument('--backend', default='cairo', choices=('roman','cairo','thorvg'))
    args = p.parse_args()
    out = args.output.resolve()
    out.mkdir(exist_ok=True, parents=True)
    common = [str(args.binary.resolve()), '--meditation', '--app', str(args.app.resolve()),
              '--entry', args.entry, '--ca', str(args.ca.resolve()), '--deny-remote-local',
              '--budget-mib', 'unlimited', '--viewport', '1024x768', '--backend', args.backend,
              '--cache-dir', str(args.cache_dir.resolve()), '--trace-navigation']
    def click(x, y, ms, duration=60):
        return packet(0,x,y,ms) + packet(2,x,y,ms+duration)
    events = (packet(1,24,100,0) + click(626,38,5500) + click(560,385,6900)
              + text_packet(TEXT,11600) + click(500,525,11650,40) + key('Escape',11740))
    replay = out/'immediate.ainp'
    replay.write_bytes(events)
    parts = urlsplit(args.entry)
    origin = (parts.scheme+'://'+parts.netloc).encode()
    stages = {}
    with TemporaryDirectory(dir=out) as tmp:
        profile = Path(tmp)/'drawing.sqlite'
        for stage, data in [('submitted',profile),('reopened',profile),('clean',Path(tmp)/'clean.sqlite')]:
            frame = out/(stage+'.argb')
            command = common + ['--storage-profile',str(data),'--dump',str(frame)]
            if stage == 'submitted':
                command += ['--timed-replay',str(replay),'--escape-quit','--run-ms','17500']
            else:
                command += ['--run-ms','12500']
            proc = subprocess.run(command,capture_output=True,text=True,timeout=120)
            log = proc.stderr + proc.stdout
            (out/(stage+'.log')).write_text(log)
            status = re.search(r'^status=(.*?) exceptions=(\d+) .*closed_blocks=(\d+) ',log,re.M)
            errors = re.findall(r'^JS: (.+)$',log,re.M)
            stages[stage] = dict(host_exit=proc.returncode,status=status[1] if status else None,
                                 errors=errors,orderly=bool(status and status[1]=='ok' and status[3]=='1' and
                                 proc.returncode==(1 if int(status[2]) else 0)))
            if not stages[stage]['orderly'] or not frame.is_file():
                break
            pixels = crop(frame)
            with sqlite3.connect(f'file:{data}?mode=ro',uri=True) as db:
                row = db.execute('select v from items where origin=? and k=?',
                                 (origin,b'excalidraw')).fetchone()
            entries = json.loads(row[0]) if row else []
            stages[stage].update(dark_pixels=sum(max(pixels[i:i+3])<150 for i in range(0,len(pixels),4)),
                                 crop_sha256=hashlib.sha256(pixels).hexdigest(),saved_bytes=len(row[0]) if row else 0,
                                 text=[e.get('text') for e in entries if not e.get('isDeleted') and e.get('type')=='text'])
    passed = len(stages)==3 and all('text' in s for s in stages.values())
    if passed:
        edit, restore, clean = stages.values()
        passed = (edit['dark_pixels']>100 and clean['dark_pixels']==0 and
                  edit['text']==restore['text']==[TEXT] and clean['text']==[] and
                  edit['crop_sha256']==restore['crop_sha256'])
    result = dict(url=args.entry,backend=args.backend,crop=CROP,stages=stages,drawing_pass=passed,
                  strict_page_pass=passed and not any(s['errors'] for s in stages.values()))
    (out/'result.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result))
    return int(not passed)


if __name__=='__main__':
    raise SystemExit(main())
