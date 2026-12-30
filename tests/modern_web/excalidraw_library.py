# Aster | Public editor library persistence and insertion | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Drive the original editor through pointer input. Reopen the same isolated profile."""
import argparse
import json
from pathlib import Path
import re
import sqlite3
import struct
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import urlsplit
from PIL import Image
from govuk_task import packet


def mouse(kind, x, y, ms, buttons=0):
    data = packet(kind, x, y, ms)
    struct.pack_into('<I', data, 36, buttons)
    return data


def click(x, y, ms):
    return mouse(0,x,y,ms,1) + mouse(2,x,y,ms+65)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('binary','app','ca','output'):
        cli.add_argument(name,type=Path)
    cli.add_argument('--backend',default='cairo',choices=['roman','cairo','thorvg'])
    cli.add_argument('--entry',default='https://excalidraw.com/')
    cli.add_argument('--cache-dir',type=Path,required=True)
    args = cli.parse_args()
    out = args.output.resolve()
    out.mkdir(exist_ok=True, parents=True)
    parts = urlsplit(args.entry)
    origin = (parts.scheme+'://'+parts.netloc).encode()
    stages = {}
    with TemporaryDirectory() as tmp:
        profile = Path(tmp)/'editor.sqlite'
        command = [args.binary.resolve(),'--app',args.app.resolve(),'--entry',args.entry,
                   '--meditation','--viewport','1366x768','--budget-mib','unlimited',
                   '--deny-remote-local','--ca',args.ca.resolve(),'--backend',args.backend,
                   '--cache-dir',args.cache_dir.resolve(),'--storage-profile',profile]
        def run(stage, events, selector, targets=()):
            frame = Path(tmp)/(stage+'.argb')
            replay = Path(tmp)/(stage+'.ainp')
            replay.write_bytes(mouse(1,25,100,0)+events)
            proc = subprocess.run([*command,'--timed-replay',replay,'--trace-boxes',selector,
                                   *(['--replay-click-targets',*targets] if targets else []),
                                   '--run-ms','13000','--dump',frame],capture_output=True,text=True,timeout=100)
            log = proc.stderr+proc.stdout
            (out/(stage+'.log')).write_text(log)
            if not frame.exists(): raise RuntimeError(stage+': missing frame')
            img = Image.frombytes('RGBA',(1366,768),frame.read_bytes(),'raw','BGRA').convert('RGB')
            img.save(out/(stage+'.png'))
            with sqlite3.connect(f'file:{profile}?mode=ro',uri=True) as db:
                value = db.execute('select v from items where origin=? and k=?',(origin,b'excalidraw')).fetchone()
            scene = json.loads(value[0]) if value else []
            info = dict(errors=re.findall(r'^JS: (.+)$',log,re.M),exit=proc.returncode,
                        orderly=bool(re.search(r'^status=ok .*closed_blocks=1 ',log,re.M)),
                        visible_boxes=len(re.findall(r'^window-box ',log,re.M)),
                        rectangles=[{key:e[key] for key in ('id','x','y','width','height')}
                                    for e in scene if e['type']=='rectangle' and not e.get('isDeleted')])
            stages[stage] = info
            return img,info
        save = (click(563,38,4500)+mouse(0,885,450,5500,1)+mouse(1,940,485,5700,1)+
                mouse(1,1070,555,5900,1)+mouse(2,1070,555,6100)+click(1332,34,7200)+click(1112,214,9000))
        item = '.library-unit__dragger:not(.library-unit__pulse)'
        _, saved = run('saved',save,item+' svg')
        _, probe = run('reopened',b'', '.layer-ui__library')
        sidebar = 'button.sidebar-trigger__label-element'
        targets = [] if probe['visible_boxes'] else [sidebar]
        steps = b'' if not targets else click(0,0,6000)
        initial, library = run('library',steps,item+' svg',targets)
        passed = False
        if library['visible_boxes']:
            final, inserted = run('inserted',steps+click(0,0,8500),item,[*targets,item])
            before, after = saved['rectangles'], inserted['rectangles']
            if len(before)==1 and len(after)==2:
                ids = {r['id'] for r in before}
                copies = [r for r in after if r['id'] not in ids]
                if len(copies)==1 and before[0] in after:
                    r = copies[0]
                    # The persisted scene uses CSS pixels at default zoom, away from the sidebar.
                    x,y,w,h=(round(r[k]) for k in ('x','y','width','height'))
                    box=(x-3,y-3,x+w+4,y+h+4)
                    dark=lambda im: sum(max(c)<140 for c in im.crop(box).getdata())
                    inserted['new_canvas_ink']=dark(final)-dark(initial)
                    passed = (saved['visible_boxes'] == library['visible_boxes'] == 1
                              and (before[0]['width'], before[0]['height']) == (r['width'], r['height']) == (185, 105)
                              and inserted['new_canvas_ink'] > 100)
        result=dict(entry=args.entry,backend=args.backend,stages=stages,
                    library_pass=passed and all(s['orderly'] for s in stages.values()))
        result['strict_page_pass']=result['library_pass'] and all(s['exit']==0 and not s['errors'] for s in stages.values())
        (out/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result))
        return int(not result['strict_page_pass'])


if __name__=='__main__':
    raise SystemExit(main())
