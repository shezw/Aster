# Aster | Inspect TypeScript quick information in submitted windows | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from blog_task import boxes, checkpoint, marker
from govuk_task import packet
from excalidraw_text import text_packet
from typescript_task import URL, SOURCE, normal_frame, select_all_key, leading_ink

def text_lines(frame, rect):
    """Count horizontal ink bands inside the card, excluding its border."""
    x,y,w,h=rect
    start=None
    bands=[]
    for row in range(int(y)+4,int(y+h)-3):
        hist=frame.crop((int(x)+5,row,int(x+w)-5,row+1)).convert('L').histogram()
        paper=max(range(256),key=hist.__getitem__)
        if sum(hist[:max(0,paper-40)])<4:continue
        if start is None or row>bands[-1][1]+2:
            start=row
            bands.append([start,row])
        else:bands[-1][1]=row
    return sum(end-start>=2 for start,end in bands)


def assess(states):
    shown=any(card['ink']>=16 for card in states['hover'])
    single=shown and all(card['lines']==1 and re.fullmatch(r'const\s+x\s*:\s*number',card['text'].strip())
                         for card in states['hover'])
    return dict(appeared=shown,singleVisibleLine=single,disappeared=not states['away'],
                passed=not states['edited'] and single and not states['away'])


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','fonts','ca','output'): p.add_argument(key,type=Path)
    p.add_argument('--backend',choices=('roman','cairo','thorvg'),required=True)
    p.add_argument('--point',type=int,nargs=2,help='Override the initial editor click in CSS pixels')
    p.add_argument('--verify-clipboard',action='store_true',help='Also copy edited source to a dedicated Xvfb clipboard')
    a=p.parse_args()
    copied=None
    if a.verify_clipboard:
        from clipboard_window import require_isolated_xvfb, read_clipboard, xdo
        require_isolated_xvfb()
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
    log=out/'session.log'
    selectors='#monaco-editor-embed .view-line span, .monaco-hover, .monaco-hover .hover-row'
    with TemporaryDirectory() as tmp:
        work=Path(tmp);events=work/'events';os.mkfifo(events)
        with events.open('r+b',buffering=0) as pipe, log.open('w') as stream:
            command=[a.binary,'--app',a.fonts,'--entry',URL,'--ca',a.ca,'--deny-remote-local',
                     '--budget-mib','unlimited','--viewport','1366x768','--backend',a.backend,
                     '--trace-boxes',selectors,'--replay-checkpoints',work,'--timed-replay',events,'--run-ms','85000']
            proc=subprocess.Popen(command,stdout=stream,stderr=subprocess.STDOUT)
            try:
                pipe.write(packet(1,22,20,0))
                count=1
                for ms in range(4000,65000,2500):
                    pipe.write(marker(ms))
                    initial=checkpoint(proc,log,count)
                    count+=2
                    source=next((r for r in initial if r['tag']=='span' and r['hit'] and r['text'].strip()),None)
                    if source:
                        break
                else:
                    raise RuntimeError('No hittable code appeared in the public editor within 64 seconds')
                x,y=a.point or source['point']
                pipe.write(packet(0,x,y,ms+500)+packet(2,x,y,ms+600)+select_all_key(5,ms+800)
                           +select_all_key(6,ms+900)+text_packet(SOURCE,ms+1100)+packet(1,22,20,ms+1250))
                edited_count=count+6
                pipe.write(marker(ms+4600))
                edited=checkpoint(proc,log,edited_count)
                spans=[s for s in edited if s['tag']=='span' and re.search(r'\bx\b',s['text']) and s['rect'][2]>0]
                if not spans:
                    raise RuntimeError('Edited x token is missing; see submitted editor frame and boxes')
                token=spans[0]
                left,top,width,height=token['rect']
                tx=round(left+(token['text'].index('x')+.5)*width/len(token['text']));ty=round(top+height/2)
                # The first keydown captures the submitted surface before delivery.
                shown_count=edited_count+3
                away_count=shown_count+3
                pipe.write(packet(1,tx,ty,ms+5100)+marker(ms+11100))
                shown=checkpoint(proc,log,shown_count)
                pipe.write(packet(1,22,20,ms+11500)+marker(ms+13500))
                if a.verify_clipboard:
                    win=xdo('search','--onlyvisible','--pid',str(proc.pid)).splitlines()[0]
                    xdo('windowfocus','--sync',win)
                    for kind,delay in ((5,14000),(6,14100),(5,14500),(6,14600)):
                        key=select_all_key(kind,ms+delay)
                        if delay>=14500:
                            key[92:93]=b'c';key[124:128]=b'KeyC'
                        pipe.write(key)
                    pipe.write(marker(ms+15300))
                pipe.close()
                if a.verify_clipboard:
                    checkpoint(proc,log,away_count+6)
                    copied=read_clipboard()
                proc.wait(timeout=95)
            finally:
                if proc.poll() is None:proc.kill();proc.wait()
        rawlog=log.read_text(errors='replace')
        away=boxes(rawlog.split(f'checkpoint-begin inputs={away_count}\n')[-1].split('checkpoint-end')[0])
        states={}
        for name,count,rows in [('edited',edited_count,edited),('hover',shown_count,shown),('away',away_count,away)]:
            frame=normal_frame(work/f'{count}.argb')
            if frame is None:raise RuntimeError('missing checkpoint '+name)
            frame.save(out/(name+'.png'))
            cards=[b for b in rows if b['tag']!='span' and re.search(r'const\s+x\s*:\s*number',b['text'])
                   and b['rect'][2]>0 and b['rect'][3]>0]
            states[name]=[dict(rect=b['rect'],text=b['text'],ink=leading_ink(frame,b),lines=text_lines(frame,b['rect'])) for b in cards]
        result=dict(editorReadyMs=ms,editPoint=[x,y],point=[tx,ty],token=token,states=states,hostExit=proc.returncode,
                    **assess(states),
                    exceptions=re.findall(r'^JS: (.+)$',rawlog,re.M))
        if a.verify_clipboard:
            result['externalClipboard']=copied
            result['passed']=result['passed'] and copied==SOURCE
        print(json.dumps(result,ensure_ascii=False));(out/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        raise SystemExit(int(not result['passed']))


if __name__ == "__main__":
    main()
