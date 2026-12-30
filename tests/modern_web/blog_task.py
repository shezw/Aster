# Aster | Actual-window technical article reading task | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Click the observed non-sticky post, read its body, then use host Back."""
import argparse
import json
import math
import os
import time
from pathlib import Path
import re
import struct
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image
from govuk_task import marker, packet
from history_task import shortcut

HOME = 'https://www.zhangxinxu.com/wordpress/'
TITLE = '继textarea之后，iframe也自适应大小啦！'
FIRST = '多行文本域输入框基于内容高度自适应'
LAST = '（本篇完）'
SELECTORS = ('.sticky, .sticky .entry p:nth-child(2), .sticky .entry img, '
             '#content .post:not(.sticky) h2 a.entry-title, h2.single-h, '
             'article > h3:first-of-type + p, article > p:last-of-type, '
             'article .ins_txt a, #entryNav a.title-nav-li, article > h3:nth-of-type(2)')
BOX = re.compile(r'^window-box tag=(\S+) x=(\S+) y=(\S+) w=(\S+) h=(\S+) center-hit=(\d+) point=(-?\d+),(-?\d+) text=(.*)$', re.M)


def boxes(log):
    result = []
    for tag, x, y, w, h, hit, px, py, label in BOX.findall(log):
        result.append(dict(tag=tag, rect=list(map(float, (x, y, w, h))),
                           hit=bool(int(hit)), point=[int(px), int(py)], text=label))
    return result


def snapshot(raw, box, output, width):
    scale = math.isqrt(raw.stat().st_size // (4 * width * 768))
    image = Image.frombytes('RGBA', (width*scale, 768*scale), raw.read_bytes(), 'raw', 'BGRA').convert('RGB')
    frame = image.resize((width, 768), Image.Resampling.LANCZOS)
    x,y,w,h = box['rect']
    area = frame.crop((max(0,int(x)),max(0,int(y)),min(width,math.ceil(x+w)),min(768,math.ceil(y+h))))
    frame.save(output)
    return dict(dpr=scale, ink=sum(area.convert('L').histogram()[:150]), box=box)


def checkpoint(proc, log, count, timeout=95):
    deadline=time.monotonic()+timeout
    while proc.poll() is None and time.monotonic()<deadline:
        observed=log.read_text(errors='replace')
        start=f'checkpoint-begin inputs={count}\n'
        end=f'checkpoint-end inputs={count}\n'
        if end in observed:return boxes(observed.split(start)[-1].split(end)[0])
        time.sleep(.06)
    raise RuntimeError(f'No submitted checkpoint at input {count}; see task.log')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('binary','app','ca','output'):
        parser.add_argument(key,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    parser.add_argument('--width',type=int,choices=(1366,1720),default=1366)
    args=parser.parse_args()
    out=args.output
    out.mkdir(parents=True,exist_ok=True)
    cmd=[str(args.binary.resolve()),'--app',str(args.app.resolve()),'--ca',str(args.ca.resolve()),
         '--entry',HOME,'--backend',args.backend,'--budget-mib','unlimited','--viewport',f'{args.width}x768',
         '--deny-remote-local','--trace-navigation','--trace-fragment','none','--trace-boxes',SELECTORS]
    with TemporaryDirectory() as tmp:
        work=Path(tmp)
        events=work/'events.ainp'
        os.mkfifo(events)
        # Keep the view in its normal event loop until the pre-key checkpoint.
        # The next input is chosen from THIS window while its submitted frame is stable.
        with events.open('r+b',buffering=0) as fifo, (out/'task.log').open('w') as log:
            proc=subprocess.Popen(cmd+['--timed-replay',str(events),'--replay-checkpoints',
                                      str(work),'--run-ms','45500'],stdout=log,stderr=subprocess.STDOUT)
            try:
                first_marker=marker(5500)
                fifo.write(packet(1,40,40,0)+first_marker[:156])
                initial=checkpoint(proc,out/'task.log',1)
                target=next((b for b in initial if b['tag']=='a' and b['text']==TITLE and b['hit']),None)
                if not target:
                    raise RuntimeError('First ordinary post has no visible hit point; see task.log')
                x,y=target['point']
                stream=first_marker[156:]+packet(0,x,y,5700)+packet(2,x,y,5780)
                stream+=marker(12500)
                for i in range(10):
                    ms=14000+i*1100
                    wheel=packet(4,540,520,ms)
                    struct.pack_into('<f',wheel,56,490)
                    stream+=wheel+marker(ms+470)
                if args.width==1720:
                    probe=marker(26100)
                    fifo.write(stream+probe[:156])
                    bottom=checkpoint(proc,out/'task.log',37)
                    link=next((b for b in bottom if b['tag']=='a' and b['text']=='iframe高度自适应' and b['hit']),None)
                    if not link:raise RuntimeError('Second chapter has no visible hit point; see task.log')
                    cx,cy=link['point']
                    stream=probe[156:]+packet(0,cx,cy,26400)+packet(2,cx,cy,26480)+marker(27500)
                stream+=shortcut(-1,28700 if args.width==1720 else 26500,dedicated=True)
                fifo.write(stream)
                fifo.close()
                proc.wait(timeout=115)
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
        observed=(out/'task.log').read_text(errors='replace')
        states={}
        chapter_labels=set()
        for count,group in re.findall(r'checkpoint-begin inputs=(\d+)\n(.*?)checkpoint-end',observed,re.S):
            idx=int(count)
            visible=boxes(group)
            for b in visible:
                if b['tag']=='a' and b['text'] in ('textarea高度自适应','iframe高度自适应','兼容性以及其他'):
                    chapter_labels.add(b['text'])
                stage=None
                if b['tag']=='a' and b['text']==TITLE and b['hit']:
                    if idx==3 and b['point']==[x,y]:stage='list'
                    if idx>=38:stage='back'
                if b['tag']=='h2' and TITLE in b['text']:stage='article'
                if b['tag']=='p' and FIRST in b['text']:stage='first'
                if b['tag']=='p' and LAST in b['text']:stage='last'
                if b['tag']=='a' and b['text']=='分享到微信' and b['hit']:stage='share'
                if b['tag']=='a' and b['text']=='textarea高度自适应' and b['hit']:stage='chapters'
                if idx>=41 and b['tag']=='h3' and '二、iframe高度自适应' in b['text'] and abs(b['rect'][1])<=1:
                    stage='chapterTarget'
                if not stage or stage in states:continue
                _,by,_,bh=b['rect']
                if by<0 or by+bh>768:continue
                data=snapshot(work/(count+'.argb'),b,out/(stage+'.png'),args.width)
                if stage in ('list','back'):
                    # All three boxes come from the same submitted frame as the link.
                    data['pinnedCard']={name:next((item['rect'] for item in visible if item['tag']==tag),None)
                                        for name,tag in [('card','div'),('cover','img'),('excerpt','p')]}
                if data['ink']>15:states[stage]=dict(input=idx,**data)
    required=['list','article','first','last','share','back']
    if args.width==1720:required+=['chapters','chapterTarget']
    status=re.search(r'^status=(.*?) exceptions=(\d+)',observed,re.M)
    result=dict(passed=all(k in states for k in required) and bool(status and status[1]=='ok'),
                states=states,missing=[k for k in required if k not in states],visible_chapters=sorted(chapter_labels),
                host_status=status[1] if status else None,exceptions=int(status[2]) if status else None)
    (out/'result.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    print(json.dumps(result,ensure_ascii=False))
    return int(not result['passed'])


if __name__=='__main__':
    raise SystemExit(main())
