# Aster | Observe a Vue reading session without relaunching between actions | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops
from govuk_task import packet
from history_task import shortcut
from vue_task import observations, SIZE, URL


def run(args):
    args.output.mkdir(parents=True, exist_ok=True)
    stream = bytearray(packet(1, 20, 20, 0))
    for x, y, time in [(1115, 181, args.settle_ms), (63, 412, args.settle_ms+3500)]:
        stream.extend(packet(0, x, y, time))
        stream.extend(packet(2, x, y, time+65))
    stream.extend(shortcut(-1, args.settle_ms+14000, dedicated=True))
    replay = args.output/'session.ainp'
    replay.write_bytes(stream)
    selector = 'main #ref, main #ref + p, main h1, main p:first-of-type, main pre'
    states, failures = {}, []
    with TemporaryDirectory() as temp:
        proc = subprocess.run([args.binary,'--app',args.app,'--entry',URL,'--ca',args.ca,
            '--viewport','1366x768','--backend',args.backend,'--budget-mib','unlimited',
            '--timed-replay',replay,'--replay-checkpoints',temp,'--run-ms',str(args.settle_ms+24000),
            '--deny-remote-local','--trace-boxes',selector,'--trace-fragment','ref'],
            capture_output=True,timeout=args.settle_ms/1000+110)
        log = (proc.stderr+proc.stdout).decode(errors='replace')
        (args.output/'session.log').write_text(log)
        for label, index in [('entry',1),('ref',3),('adjacent',5),('back',7)]:
            region = re.search(rf'^checkpoint-begin inputs={index}\n(.*?)^checkpoint-end inputs={index}$',log,re.M|re.S)
            raw = Path(temp)/f'{index}.argb'
            if not region or not raw.exists():
                failures.append(label+': no presented checkpoint')
                continue
            frame=Image.frombytes('RGBA',SIZE,raw.read_bytes(),'raw','BGRA').convert('RGB')
            frame.save(args.output/(label+'.png'))
            boxes = observations(region[1])
            viewport = re.search(r'viewport inputs=\d+ x=\S+ y=(\S+)',region[1])
            visible = [b for b in boxes if b['point']]
            heading = next((b for b in visible if b['tag']=='h3' and 'ref()' in b['text']),None)
            states[label] = dict(boxes=boxes, scroll_y=float(viewport[1]) if viewport else None,
                ref_y=heading['y'] if heading else None,
                ref_text=any(b['tag']=='p' and '组合式 API' in b['text'] for b in visible),
                ref_code=any(b['tag']=='pre' and 'ref(0)' in b['text'] for b in visible),
                computed=any(b['tag']=='h1' and '计算属性' in b['text'] for b in visible),
                paragraph=any(b['tag']=='p' and len(b['text'])>=10 for b in visible))
        if proc.returncode not in (0,1) or not re.search(r'^status=ok .*\bclosed_blocks=1\b',log,re.M):
            failures.append('window did not close cleanly')
    if len(states)==4:
        entry,ref,adjacent,back=(states[k] for k in ('entry','ref','adjacent','back'))
        if not all(x['ref_y'] is not None and x['ref_text'] and x['ref_code'] for x in (ref,back)):
            failures.append('section heading, explanation or example not visible after navigating')
        if ref['scroll_y'] is None or entry['scroll_y'] is None or ref['scroll_y']-entry['scroll_y']<80:
            failures.append('outline click did not move the section into reading position')
        if entry['computed'] or not (adjacent['computed'] and adjacent['paragraph']) or back['computed']:
            failures.append('wrong chapter on screen')
        for metric in ('ref_y','scroll_y'):
            if back[metric] is None or ref[metric] is None or abs(back[metric]-ref[metric])>3:
                failures.append('Back did not restore '+metric)
        with Image.open(args.output/'entry.png') as a, Image.open(args.output/'ref.png') as b:
            area=(330,270,1000,740)
            diff=ImageChops.difference(a.crop(area),b.crop(area))
            ref['changed_body_pixels']=sum(n for n,pixel in diff.getcolors(diff.width*diff.height) if any(pixel))
            if not ref['changed_body_pixels']: failures.append('article pixels unchanged after outline click')
    count=re.search(r'^status=\S+ exceptions=(\d+)',log,re.M)
    result=dict(passed=not failures,failures=failures,states=states,process_exit=proc.returncode,
                script_exceptions=int(count[1]) if count else None)
    (args.output/'result.json').write_text(json.dumps(result,indent=2,ensure_ascii=False)+'\n')
    print('PASS' if not failures else failures)
    return bool(failures)


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    for name in ('binary','app','ca','output'): parser.add_argument(name,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),required=True)
    parser.add_argument('--settle-ms',type=int,default=24000)
    raise SystemExit(run(parser.parse_args()))
