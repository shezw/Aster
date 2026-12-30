# Aster | Read the live Vue guide from a 1366x768 Aster window | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Capture actual presented frames following the guide's outline and adjacent chapter."""
import argparse
import json
import re
import sqlite3
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
from PIL import Image, ImageChops
from govuk_task import packet

URL = 'https://cn.vuejs.org/guide/essentials/reactivity-fundamentals.html'
SIZE = (1366, 768)


BOX = re.compile(r'^window-box tag=(\w+) x=([-.0-9e+]+) y=([-.0-9e+]+) w=([-.0-9e+]+) h=([-.0-9e+]+) center-hit=([01]) point=(-?\d+),(-?\d+) text=(.*)$', re.M)


def observations(log):
    result=[]
    for tag,x,y,w,h,hit,px,py,text in BOX.findall(log):
        result.append(dict(tag=tag, x=float(x), y=float(y), w=float(w), h=float(h), center_hit=hit=='1', point=[int(px),int(py)] if int(px)>=0 else None, text=text))
    return result


def preference(profile):
    # Read without creating a new DB if the selected provider failed to open it.
    with sqlite3.connect(profile.resolve().as_uri()+'?mode=ro',uri=True) as db:
        query='SELECT v FROM items WHERE app=0 AND origin=? AND k=?'
        row=db.execute(query,(b'https://cn.vuejs.org',b'vue-docs-prefer-composition')).fetchone()
        return row[0].decode('utf-8') if row else None


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('binary','app','ca','output'):
        p.add_argument(name, type=Path)
    p.add_argument('--backend', choices=['roman','cairo','thorvg'], required=True)
    p.add_argument('--storage-profile', type=Path)
    p.add_argument('--preference', action='store_true', help='Observe a switch and reopen the plain chapter with the same profile.')
    p.add_argument('--dismiss-tip', action='store_true', help='Use the visible first-visit acknowledgement before toggling the preference.')
    p.add_argument('--settle-ms', type=int, default=9000,
                   help='Time after the first frame for late scripts and header layout before measuring the entry.')
    args = p.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    # The public site's late header/banner can move the outline after first paint.
    if args.preference and not args.storage_profile:
        p.error('--preference needs a durable profile across launches')
    if args.dismiss_tip and not args.preference:p.error('--dismiss-tip needs --preference')
    if args.settle_ms<0: p.error('settle time must be nonnegative')
    actions = ([('switch',args.settle_ms+500,124,134), ('reopened',0,0,0)] if args.preference else
               [('ref', args.settle_ms+500, 1115, 181), ('adjacent', args.settle_ms+3000, 63, 412)])
    failures=[]
    states={}
    boxes_query='main pre, button.api-switch'
    if args.preference and args.storage_profile.exists() and preference(args.storage_profile) is not None:
        p.error('Use a profile without an existing Vue API preference')
    with TemporaryDirectory() as scratch:
        raw = Path(scratch)/'frame.argb'
        stream = bytearray(packet(1, 20, 20, 0))
        for stage, ms, x, y in [('entry', 0, 0, 0), *actions]:
            if stage=='reopened':
                stream=bytearray(packet(1,20,20,0))
            if stage=='switch':
                buttons=[b for b in states['entry']['boxes'] if b['tag']=='button' and b['point']]
                if len(buttons)!=1:
                    reason=f'found {len(buttons)} hittable API switches at entry'
                    failures.append(reason)
                    states[stage]={'blocked':reason}
                    continue
                button=buttons[0]
                x,y=button['point']
                if args.dismiss_tip:
                    # At this viewport both observed header layouts expose the green
                    # acknowledgement here. Confirm its painted pixels on the entry frame.
                    with Image.open(args.output/'entry.png') as im:
                        painted=[(px,py) for py in range(226,239) for px in range(239,260)
                                 if im.getpixel((px,py))==(66,184,131)]
                    if not painted:
                        reason='First-visit acknowledgement has not appeared on the entry frame'
                        failures.append(reason);states[stage]={'blocked':reason};continue
                    px,py=painted[len(painted)//2]
                    stream.extend(packet(0,px,py,ms));stream.extend(packet(2,px,py,ms+65))
                    ms+=900
                    # Intersection of the two measured switch tracks after acknowledgement.
                    x,y=124,138
            if ms:
                stream.extend(packet(0,x,y,ms))
                stream.extend(packet(2,x,y,ms+65))
            replay = args.output/(stage+'.ainp')
            replay.write_bytes(stream)
            raw.unlink(missing_ok=True)
            profile=['--storage-profile',args.storage_profile] if args.storage_profile else []
            run = subprocess.run([args.binary, '--app', args.app,'--entry',URL,'--ca',args.ca,*profile,
                                  '--backend',args.backend,'--viewport','1366x768','--budget-mib','unlimited',
                                  '--trace-navigation','--trace-fragment','ref','--trace-boxes',boxes_query,'--deny-remote-local','--timed-replay',replay,
                                  '--run-ms',str(ms+3500 if ms else args.settle_ms),'--dump',raw],
                                 capture_output=True,timeout=65+args.settle_ms/1000)
            (args.output/(stage+'.log')).write_bytes(run.stderr+run.stdout)
            if not raw.is_file() or raw.stat().st_size != SIZE[0]*SIZE[1]*4:
                raise RuntimeError('No full window frame at '+stage)
            Image.frombytes('RGBA',SIZE,raw.read_bytes(),'raw','BGRA').convert('RGB').save(args.output/(stage+'.png'))
            if not re.search(rb'\bclosed_blocks=1\b',run.stdout) or not re.search(rb'^status=ok ',run.stdout,re.M):
                raise RuntimeError('Window exited before completing '+stage)
            boxes=observations(run.stderr.decode(errors='replace'))
            texts=[b['text'] for b in boxes if b['tag']=='pre']
            state=dict(boxes=boxes,ref=any(re.search(r'\bref\s*\(0\)',t) for t in texts),
                       options=any(re.search(r'\bdata\s*\(',t) for t in texts))
            if args.preference:
                state['stored']=preference(args.storage_profile)
            states[stage]=state
            if stage=='ref' and not state['ref']:
                failures.append('expected ref(0) code in a viewport code box')
            if stage=='ref' and not re.search(rb'viewport inputs=3 .*fragment=match',run.stderr):
                failures.append('click did not navigate to #ref')
            if stage=='adjacent' and 'title=计算属性' not in run.stderr.decode(errors='replace'):
                failures.append('adjacent chapter did not open')
            print(stage,run.returncode,flush=True)
    if args.preference:
        region=(320,180,1010,750)
        with Image.open(args.output/'entry.png') as im:
            initial=im.crop(region)
        for name in ('switch','reopened'):
            if 'blocked' in states[name]: continue
            with Image.open(args.output/(name+'.png')) as im:
                diff=ImageChops.difference(initial,im.crop(region))
            states[name]['changed_article_pixels']=sum(count for count,rgb in diff.getcolors(diff.width*diff.height) if any(rgb))
            if not (states[name]['stored']=='false' and states[name]['options'] and not states[name]['ref']
                    and states[name]['changed_article_pixels']):
                failures.append(name+': missing visible options example, saved choice, or changed content')
        if not states['entry']['ref'] or states['entry']['options'] or states['entry']['stored'] is not None:
            failures.append('expected composition example on a fresh visit')
    (args.output/'task.json').write_text(json.dumps(dict(passed=not failures,failures=failures,states=states),
                                                    ensure_ascii=False,indent=2)+'\n')
    if failures: raise SystemExit(', '.join(failures))


if __name__ == '__main__':
    main()
