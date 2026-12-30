# Aster | Vue preference from a live Linux window with the first-visit tip | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Open the public Vue chapter, dismiss its visible tip, switch API and reopen the chapter."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import time

from PIL import Image, ImageChops, ImageGrab
from vue_task import URL, SIZE, observations, preference
from window_session import find_window, xdo


def wait_for(predicate, process, seconds=85):
    end=time.monotonic()+seconds
    while time.monotonic()<end and process.poll() is None:
        result=predicate()
        if result: return result
        time.sleep(.25)
    raise RuntimeError('Window did not reach '+predicate.__name__+' within the observation interval')


def run(args,stage,events):
    output=args.output
    command=[args.binary,'--app',args.app,'--entry',URL,'--backend',args.backend,'--ca',args.ca,
             '--viewport','1366x768','--budget-mib','unlimited','--storage-profile',args.storage_profile,
             '--trace-boxes','button.api-switch,main pre','--escape-quit','--deny-remote-local',
             '--record',output/(stage+'.ainp')]
    logpath=output/(stage+'.log')
    with logpath.open('w') as log, subprocess.Popen(command,stdout=log,stderr=log,
            env=dict(os.environ,SDL_VIDEODRIVER='x11',SDL_FRAMEBUFFER_ACCELERATION='0')) as proc:
        try:
            window=find_window(proc)
            xdo('windowfocus','--sync',window)
            geom=dict(line.split('=',1) for line in xdo('getwindowgeometry','--shell',window).splitlines())
            x,y=int(geom['X']),int(geom['Y'])
            def screenshot():
                return ImageGrab.grab(bbox=(x,y,x+SIZE[0],y+SIZE[1])).convert('RGB')
            def tip():
                im=screenshot()
                # A visible patch of the green 知道了 button, within the clipped sidebar.
                pts=[(i,j) for j in range(187,260,2) for i in range(236,260,2)
                     if im.getpixel((i,j))==(66,184,131)]
                if len(pts)<30: return None
                return im,pts[len(pts)//2]
            def click(point):
                xdo('mousemove','--window',window,*point);xdo('click',1)
                events.append(dict(stage=stage,ms=round((time.monotonic()-start)*1000),point=point))
            start=time.monotonic()
            if stage=='switch':
                frame,point=wait_for(tip,proc)
                frame.save(output/'entry.png')
                click(point)
                def dismissed():
                    return tip() is None
                wait_for(dismissed,proc,8)
                frame=screenshot()
                frame.save(output/'dismissed.png')
                # The round white thumb inside the first switch is surrounded by gray.
                candidates=[]
                for row in range(103,171):
                    sample=frame.getpixel((110,row))
                    if max(sample)-min(sample)<10 and 175<sample[0]<252:
                        candidates.append(row)
                if not candidates: raise RuntimeError('Visible switch track was not found after dismissing the tip')
                click((124,candidates[len(candidates)//2]))
                def stored():
                    return preference(args.storage_profile)=='false'
                wait_for(stored,proc,10)
                time.sleep(.5)
            else:
                target=Image.open(output/'switch.png').convert('RGB').crop((330,365,990,733))
                def article_visible():
                    current=screenshot().crop((330,365,990,733))
                    hist=ImageChops.difference(target,current).convert('L').histogram()
                    return sum(hist[12:]) < .025*current.width*current.height
                wait_for(article_visible,proc)
            screenshot().save(output/(stage+'.png'))
            xdo('key','Escape');proc.wait(timeout=12)
        finally:
            if proc.poll() is None: proc.terminate();proc.wait(timeout=8)
    log=logpath.read_text(errors='replace')
    boxes=observations(log)
    code=[b['text'] for b in boxes if b['tag']=='pre']
    status=re.search(r'^status=(\S+) exceptions=(\d+)',log,re.M)
    passed=(proc.returncode in (0,1) and status is not None and status[1]=='ok'
            and 'closed_blocks=1' in log and preference(args.storage_profile)=='false'
            and any('data()' in s for s in code) and not any('ref(0)' in s for s in code))
    return dict(passed=passed,exit=proc.returncode,exceptions=int(status[2]) if status else None,
                stored=preference(args.storage_profile),code=code,boxes=boxes)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','app','ca','output','storage_profile'):p.add_argument(key,type=Path)
    p.add_argument('--backend',required=True,choices=('roman','cairo','thorvg'))
    args=p.parse_args()
    if args.storage_profile.exists():p.error('Use a fresh storage profile')
    args.output.mkdir(parents=True,exist_ok=True)
    result=dict(stages={},events=[],passed=False)
    try:
        for stage in ('switch','reopened'):
            result['stages'][stage]=run(args,stage,result['events'])
            if not result['stages'][stage]['passed']:raise RuntimeError('Missing visible Options example after '+stage)
        result['passed']=True
    except (RuntimeError,subprocess.SubprocessError) as exc:
        result['error']=str(exc)
    finally:
        (args.output/'task.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    if not result['passed']:raise SystemExit(result.get('error','Task failed'))
if __name__=='__main__':main()
