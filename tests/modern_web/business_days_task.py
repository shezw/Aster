# Aster | Exercise the date calculator's business-day controls | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import os
from pathlib import Path
import re
import struct
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image

from blog_task import checkpoint, marker, snapshot
from govuk_task import packet

URL = 'https://www.calculator.net/date-calculator.html#addsubtractdate'
SELECTORS = ('label[for=usebusinessday],label[for=usebusinessday] .cbmark,#c2daysspan,#c2yeardiv,#settings2,'
             'label[for=useholiday21],#today2_Month_ID,#c2op,#c2year,#c2day')


def main():
    parser = argparse.ArgumentParser()
    for name in ('binary','app','ca','output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), default='cairo')
    args = parser.parse_args()
    out = args.output
    out.mkdir(parents=True, exist_ok=True)
    result = dict(url=URL, backend=args.backend, states=[], passed=False)
    with TemporaryDirectory() as temp:
        work = Path(temp)
        events = work/'events'
        os.mkfifo(events)
        cmd = [args.binary.resolve(), '--app', args.app.resolve(), '--ca', args.ca.resolve(), '--entry', URL,
               '--viewport', '1366x768', '--budget-mib', 'unlimited', '--deny-remote-local', '--backend',
               args.backend, '--trace-boxes', SELECTORS, '--trace-navigation', '--timed-replay', events,
               '--replay-checkpoints', work, '--run-ms', '20000']
        log = out/'task.log'
        with events.open('r+b', buffering=0) as pipe, log.open('w') as dest:
            proc = subprocess.Popen(cmd, stdout=dest, stderr=subprocess.STDOUT)
            try:
                ms, count = 1500, 1
                pipe.write(packet(1,30,30,0) + marker(ms)[:156])
                visible = checkpoint(proc, log, count)
                def label(boxes):
                    return next((b for b in boxes if b['tag']=='label' and 'calculate in business days' in b['text'] and b['hit']), None)
                for _ in range(6):
                    if label(visible):
                        break
                    wheel = packet(4,560,490,ms+190)
                    struct.pack_into('<f',wheel,56,200)
                    pipe.write(marker(ms)[156:] + wheel + marker(ms+630)[:156])
                    ms += 630
                    count += 3
                    visible = checkpoint(proc,log,count)
                for state, text in [('calendar','days'),('business','business days'),('restored','days')]:
                    target = label(visible)
                    caption = next((b for b in visible if b['tag']=='span' and b['text'].strip()==text),None)
                    if not target or not caption:
                        raise ValueError(f'{state}: visible checkbox label or "{text}" missing')
                    settings = any(b['tag']=='div' and 'Exclude weekend' in b['text'] for b in visible)
                    years = any(b['tag']=='div' and b['text'].strip()=='years' for b in visible)
                    frame = snapshot(work/f'{count}.argb',caption,out/f'{state}.png',1366)
                    mark = next(b for b in visible if b['tag']=='span' and not b['text'].strip())
                    mx,my,mw,mh=mark['rect']
                    with Image.open(out/f'{state}.png') as image:
                        sample=image.crop((int(mx+.2*mw),int(my+.2*mh),int(mx+.8*mw),int(my+.8*mh))).convert('RGB')
                        blue=sum(n for n,(r,g,b) in sample.getcolors(sample.width*sample.height) if b-r>50 and r<120 and g<165)
                    fill=blue/(sample.width*sample.height)
                    record = dict(state=state, unit=text, settings=settings, years=years, label=target['point'],
                                  checkbox_blue_fraction=round(fill,3), frame=frame)
                    operator = next(b['rect'] for b in visible if b['tag']=='select' and '+' in b['text'])
                    fields = sorted((b['rect'] for b in visible if b['tag']=='input' and b['rect'][3]>0), key=lambda r:r[1])
                    if len(fields)!=(2 if years else 1):
                        raise ValueError(f'{state}: missing visible date fields')
                    top, bottom = fields[0][1], fields[-1][1]+fields[-1][3]
                    offset = operator[1]+operator[3]/2-(top+bottom)/2
                    record.update(operator=operator, field_bounds=[top,bottom], center_error=round(offset,3))
                    result['states'].append(record)
                    if abs(offset)>1:
                        raise ValueError(f'{state}: operator center differs from input stack by {offset} CSS px')
                    if (fill<.35 if state=='business' else fill>.12):
                        raise ValueError(f'{state}: checkbox fill differs from expected state')
                    if settings != (state=='business') or years != (state!='business') or frame['ink'] < 3:
                        raise ValueError(f'{state}: amount fields, holiday settings or text pixels differ')
                    if state=='restored':
                        break
                    x,y=target['point']
                    pipe.write(marker(ms)[156:]+packet(0,x,y,ms+200)+packet(2,x,y,ms+280)+marker(ms+660)[:156])
                    ms+=660
                    count+=4
                    visible=checkpoint(proc,log,count)
                pipe.write(marker(ms)[156:])
                pipe.close()
                proc.wait(timeout=90)
                result['passed']=proc.returncode==0 and bool(re.search(r'^status=ok exceptions=0 .*closed_blocks=1 ',log.read_text(errors='replace'),re.M))
            except (RuntimeError,ValueError,OSError,StopIteration,subprocess.TimeoutExpired) as exc:
                result['diagnostic']=str(exc)
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
    (out/'result.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    print(json.dumps(result,ensure_ascii=False))
    return int(not result['passed'])


if __name__=='__main__':
    raise SystemExit(main())
