# Aster | GitHub repository navigation, issues and discussion | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay repository navigation on the Meditation display using visible, hittable links."""
import argparse
import json
import math
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import time

from PIL import Image
from blog_task import boxes, checkpoint, marker
from govuk_task import packet

ENTRY = 'https://github.com/facebook/react'
SELECTORS = ('h1, h2, nav[aria-label="Repository"], nav[aria-label="Repository"] a[href="/react/react"], '
             'a[href="/react/react/issues"], a[data-testid="issue-listitem-title-link"], '
             '[data-testid="issue-title"], .markdown-body p, [data-testid="issue-body"] p')


def save_frame(work, index, path):
    pixels = (work/f'{index}.argb').read_bytes()
    scale = math.isqrt(len(pixels)//(1366*768*4))
    if not scale or len(pixels) != 1366*768*4*scale**2:
        raise RuntimeError(f'Incomplete checkpoint {index}')
    image = Image.frombytes('RGBA', (1366*scale, 768*scale), pixels, 'raw', 'BGRA')
    image.convert('RGB').resize((1366,768), Image.Resampling.LANCZOS).save(path)


def final_checkpoint(work, count, trace, out):
    # The viewer can submit a later frame after the last timed input.
    # Keep that visual evidence separate from the timed task verdict.
    start = f'checkpoint-begin inputs={count}\n'
    end = f'checkpoint-end inputs={count}\n'
    _, found, final = trace.rpartition(start)
    if not found or end not in final:
        return None
    visible = [b for b in boxes(final.partition(end)[0]) if b['hit'] and b['text'].strip()]
    save_frame(work, count, out/'final.png')
    return {
        'image': 'final.png',
        'headings': [b['text'] for b in visible if b['tag']=='h1'],
        'paragraphs': [b['text'] for b in visible if b['tag']=='p'][:1],
    }


def contains(box, point):
    x,y,width,height=box['rect']
    return x<=point[0]<x+width and y<=point[1]<y+height


def confirmed_link(previous, current):
    # Use the hit-tested point from the latest frame. A shift may leave the
    # same link covering both points; a different row moving in must settle.
    return (previous is not None and contains(previous,current['point'])
            and contains(current,previous['point']))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary', 'app', 'ca', 'output'):
        parser.add_argument(arg, type=Path)
    parser.add_argument('--backend', choices=['roman','cairo','thorvg'], default='cairo')
    parser.add_argument('--window', action='store_true', help='Use an SDL window for desktop host acceptance')
    start = parser.add_mutually_exclusive_group()
    start.add_argument('--start-at',choices=('repository','issues'),default='repository')
    start.add_argument('--issue',type=int,help='Open a specific issue directly and verify its visible title and body')
    parser.add_argument('--click-issue',type=int,help='Select this visible issue row during the navigation task')
    args = parser.parse_args()
    if args.click_issue is not None and (args.click_issue<1 or args.issue is not None):
        parser.error('--click-issue requires a positive number and a list or repository entry')
    if args.issue is not None and args.issue<1:
        parser.error('--issue requires a positive issue number')
    direct = args.issue is not None
    from_repository = not direct and args.start_at=='repository'
    entry = ENTRY if from_repository else 'https://github.com/react/react/issues'
    traced = SELECTORS if from_repository else ('h1,h2,a[data-testid="issue-listitem-title-link"],'
        '[data-testid="issue-title"],.markdown-body p,[data-testid="issue-body"] p')
    if direct:
        entry += f'/{args.issue}'
        traced = 'h1,.markdown-body p,[data-testid="issue-body"] p'
    if args.click_issue:
        anchor='a[data-testid="issue-listitem-title-link"]'
        traced=traced.replace(anchor,anchor+f'[href$="/issues/{args.click_issue}"]')
    out = args.output
    out.mkdir(parents=True, exist_ok=True)
    log = out/'task.log'
    result = {'entry': entry, 'navigation': False, 'index': False, 'issue_title': False, 'body': False}
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        events = work/'events'
        os.mkfifo(events)
        with events.open('r+b', buffering=0) as fifo, log.open('w') as stream:
            display = [] if args.window else ['--meditation']
            proc = subprocess.Popen([str(args.binary.resolve()), *display, '--app', str(args.app.resolve()),
                '--ca', str(args.ca.resolve()), '--entry', entry, '--backend', args.backend,
                '--budget-mib', 'unlimited', '--viewport', '1366x768', '--trace-navigation',
                '--deny-remote-local', '--trace-boxes', traced, '--timed-replay', str(events),
                '--replay-checkpoints', str(work), '--run-ms', '125000'], stdout=stream, stderr=subprocess.STDOUT)
            count = 0
            started = time.monotonic()
            result['actions']=[]

            def send(data):
                nonlocal count
                fifo.write(data)
                count += len(data)//156

            def capture(name, ms):
                data = marker(ms)
                send(data[:156])
                idx = count-1
                observed = checkpoint(proc, log, idx)
                save_frame(work, idx, out/(name+'.png'))
                send(data[156:])
                return observed

            def click(box, ms):
                result['actions'].append(dict(action='click',target=box['text'],point=box['point'],
                    replay_ms=ms,elapsed_ms=round((time.monotonic()-started)*1000)))
                x,y = box['point']
                send(packet(1,x,y,ms)+packet(0,x,y,ms+70)+packet(2,x,y,ms+145))

            try:
                send(packet(1,40,40,0))
                ms=8000
                issues = None
                if from_repository:
                    for _ in range(8):
                        home=capture('repository',ms)
                        if (any(b['tag']=='a' and b['text'].startswith('Issues') and b['hit'] for b in home)
                            and any(b['text']=='Repository navigation' and b['rect'][2:]==[1,1] for b in home)):break
                        ms+=5000
                    code = next((b for b in home if b['text']=='Code' and b['hit']), None)
                    issues = next((b for b in home if b['tag']=='a' and b['text'].startswith('Issues') and b['hit']), None)
                    title = next((b for b in home if b['text']=='Repository navigation'), None)
                    result.update(code=code, issues=issues, title=title)
                    result['navigation'] = bool(issues and code and title and title['rect'][2:] == [1,1]
                        and abs(code['point'][1]-issues['point'][1])<=1 and code['point'][0]<issues['point'][0])
                    if issues:
                        click(issues,ms+400)
                if direct:
                    for step in range(12):
                        at=ms+step*6500
                        detail=capture(f'detail-{step}',at)
                        titles=[b['text'] for b in detail if b['tag']=='h1' and b['hit'] and b['text'].strip()]
                        # The committed document title below must also identify this visible heading.
                        if titles:
                            result['headings']=list(dict.fromkeys(result.get('headings',[])+titles))
                        paragraphs=[b['text'] for b in detail if b['tag']=='p' and b['hit'] and b['text'].strip()]
                        if titles and paragraphs:
                            result['body_frame']=dict(image=f'detail-{step}.png',headings=titles)
                            result['first_paragraph']=paragraphs[:1]
                            break
                        if titles and step>2 and not paragraphs:
                            wheel=packet(4,640,570,at+300)
                            struct.pack_into('<f',wheel,56,360)
                            send(wheel)
                elif issues or not from_repository:
                    index_start=ms+18000 if from_repository else ms
                    previous={}
                    attempts = 12 if from_repository else 32
                    for attempt in range(attempts):
                        ms=index_start+attempt*(1300 if from_repository else 2100)
                        listing=capture('issues' if not attempt else f'issues-scroll-{attempt}',ms)
                        rows=[b for b in listing if b['tag']=='a' and b['hit'] and b['text']
                              and (not from_repository or b['text'] not in ('react','Code',issues['text']))]
                        result['index'] |= bool(rows)
                        stable=[r for r in rows if confirmed_link(previous.get(r['text']),r)]
                        previous={r['text']:r for r in rows}
                        if stable:
                            row=stable[0]
                            result['row']=row
                            click(row,ms+300)
                            result['first_paragraph']=[]
                            for step in range(11):
                                at=ms+4500+step*3400
                                detail=capture(f'discussion-{step}',at)
                                title_visible=any(row['text'] in b['text'] for b in detail if b['tag']=='h1' and b['hit'])
                                result['issue_title'] |= title_visible
                                paragraphs=[b['text'] for b in detail if b['tag']=='p' and b['text'].strip() and b['hit']]
                                if title_visible and paragraphs:
                                    result['body_frame']=dict(image=f'discussion-{step}.png',heading=row['text'])
                                    result['first_paragraph']=paragraphs[:1]
                                    break
                                # A pending client-side route keeps the old list on screen.
                                # Only scroll once there is actual detail content to inspect.
                                if (title_visible or paragraphs) and step<10:
                                    wheel=packet(4,640,570,at+300)
                                    struct.pack_into('<f',wheel,56,460 if title_visible else -520)
                                    send(wheel)
                            break
                        if not rows and attempt in (4,8) and any(
                            b['tag']=='h1' and b['text']=='Issues' and b['hit'] for b in listing):
                            wheel=packet(4,640,570,ms+300)
                            struct.pack_into('<f',wheel,56,480)
                            send(wheel)
                fifo.close()
                proc.wait(timeout=125)
                final = final_checkpoint(work, count, log.read_text(errors='replace'), out)
                if final:
                    result['final_frame'] = final
            except (RuntimeError, subprocess.TimeoutExpired, BrokenPipeError) as err:
                result['diagnostic']=str(err)
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
    trace=log.read_text(errors='replace')
    status=re.search(r'^status=(.+?) exceptions=(\d+)',trace,re.M)
    urls=re.findall(r'^document-url (\S+)$',trace,re.M)
    result['final_url']=urls[-1] if urls else None
    if direct:
        titles=re.findall(r'^document nodes=.*? title=(.*)$',trace,re.M)
        document_title=titles[-1] if titles else ''
        def normalized(label):
            return ' '.join(label.replace(chr(96),'').split()).casefold()
        wanted=normalized(document_title.split(' · Issue #')[0])
        result['issue_title']=bool(wanted and result['final_url']==entry and
            any(wanted==normalized(re.sub(r'\s*#'+str(args.issue)+r'\s*$','',h)) for h in result.get('headings',[])))
    result['body']=bool(result['issue_title'] and result.get('first_paragraph') and
                        re.fullmatch(r'https://github.com/react/react/issues/\d+',result['final_url'] or ''))
    if direct and result['body']:
        result['body']=any(wanted==normalized(re.sub(r'\s*#'+str(args.issue)+r'\s*$','',h))
            for h in result['body_frame']['headings'])
    if args.click_issue:
        result['body'] &= result['final_url']==f'https://github.com/react/react/issues/{args.click_issue}'
    result['host_status']=status[1] if status else None
    result['exceptions']=int(status[2]) if status else None
    driver = re.search(r'^status=.*? video=(\S+)', trace, re.M)
    result['video'] = driver[1] if driver else None
    (out/'result.json').write_text(json.dumps(result,indent=2,ensure_ascii=False)+'\n')
    print(json.dumps(result,ensure_ascii=False))
    required=('navigation','index','issue_title','body') if from_repository else ('index','issue_title','body')
    if direct:required=('issue_title','body')
    if args.window:
        display_ok = result['video'] not in (None, 'meditation', 'headless', 'unavailable', 'dummy', 'offscreen')
    else:
        display_ok = result['video'] == 'meditation'
    return int(not all(result[k] for k in required) or result['host_status']!='ok' or not display_ok)


if __name__=='__main__':
    raise SystemExit(main())
