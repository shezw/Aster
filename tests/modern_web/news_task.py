# Aster | An article opened from a news list in a separate context | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise the foreground window; stream submitted frames without retaining uncompressed video."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Thread
from PIL import Image

from govuk_task import packet
from history_task import changed, snapshots

URL = 'https://www.news.cn/'
ARTICLE = 'https://www.news.cn/politics/leaders/20261124/b8a2245bb4a64325b1a61a4c042c4870/c.html'
LABEL = '王毅同英国外交大臣米利班德通电话'
PARENT = """<!doctype html><meta charset="utf-8"><title>Source</title><base target="_blank">
<style>body{margin:0;height:2400px;background:#e4ebf0}a{position:absolute;left:90px;top:1530px;
width:470px;height:80px;background:#facc62;color:#101010;font:32px sans-serif}</style>
<a id="story" href="article.html">Open article</a><script>window.privateValue=37;
document.getElementById('story').click();</script>"""
CHILD = """<!doctype html><meta charset="utf-8"><title>Article</title><style>
body{margin:0;height:2200px;background:#ffedd1}p{margin:0;background:#317957;height:140px;color:white}
footer{position:absolute;top:900px;background:#2e5096;width:400px;height:80px}
button{position:fixed;left:15px;top:12px;width:100px;height:50px}</style>
<p>First paragraph</p><canvas width="90" height="50"></canvas><footer>Last paragraph</footer>
<button>Close</button><script>document.querySelector('button').addEventListener('click',()=>window.close());onload=()=>{
const c=document.querySelector('canvas').getContext('2d');c.fillStyle='#f83b28';c.fillRect(0,0,90,50);
if(opener===null && window.privateValue===undefined && history.length===1) document.title='Independent article';
history.back();};</script>"""


def wheel(y, amount, at):
    data = packet(4, 860, y, at)
    struct.pack_into('<f', data, 56, amount)
    return data


def close_shortcut(at):
    data = bytearray()
    for kind, dt in [(5, 0), (6, 80)]:
        p = packet(kind, 0, 0, at + dt)
        struct.pack_into('<I', p, 12, 8 if sys.platform == 'darwin' else 2)
        p[92:93], p[124:128] = b'w', b'KeyW'
        data.extend(p)
    return data


def locate_text(frame, template):
    """Find previously read glyphs anywhere in the submitted viewport."""
    frame = frame.convert('RGB')
    width, height = template.size
    rows = [template.crop((0, y, width, y + 1)).tobytes() for y in range(height)]
    line = max(range(height), key=lambda y: len(set(rows[y])))
    pixels, offset = frame.tobytes(), 0
    while (position := pixels.find(rows[line], offset)) >= 0:
        offset = position + 1
        if position % 3:
            continue
        y, x = divmod(position // 3, frame.width)
        y -= line
        if x + width <= frame.width and 0 <= y <= frame.height - height:
            if frame.crop((x, y, x + width, y + height)).tobytes() == template.tobytes():
                return [x, y, width, height]
    return None


def reading_regions(frames, backend):
    # Templates from the original article were read against the reference
    # engine's actual headline and first/last paragraphs. A different font or
    # line break requires reviewing the reading evidence again.
    with Image.open(Path(__file__).with_name('news_reading.png')) as atlas:
        headline_y = 0 if backend == 'cairo' else 45
        regions = [('headline','first',(0,headline_y,600,headline_y+45)),
                   ('lead','first',(0,90,840,119)), ('end','last',(0,119,436,150))]
        return {key:locate_text(frames[stage], atlas.crop(box)) for key,stage,box in regions}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=['fixture', 'xinhua'])
    parser.add_argument('binary', type=Path)
    parser.add_argument('app', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--ca', type=Path)
    parser.add_argument('--backend', choices=['roman','cairo','thorvg'], default='cairo')
    parser.add_argument('--headless', action='store_true')
    parser.add_argument('--inline-close', action='store_true', help='Exercise the HTML onclick content attribute')
    parser.add_argument('--budget', default='unlimited')
    args = parser.parse_args()
    live = args.mode == 'xinhua'
    if live and not args.ca: parser.error('Xinhua needs a CA bundle')
    if live and args.headless: parser.error('The public task requires native window input')
    if live and args.inline_close: parser.error('Inline close is a local fixture variant')
    out = args.output
    out.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory() as tmp:
        app = args.app.resolve()
        if not live:
            root = Path(tmp)
            for path in app.iterdir():
                if path.suffix in ['.otf','.ttf']: shutil.copy(path,root)
            (root/'index.html').write_text(PARENT)
            child = CHILD
            if args.inline_close:
                child = child.replace('<button>', '<button onclick="window.close()">').replace(
                    "document.querySelector('button').addEventListener('click',()=>window.close());", '')
            (root/'article.html').write_text(child)
            app = root
        ts = ([0,1300,2100,2450,3200,3275,9300,11500,11900,13500] if live else
              [0,180,320,470,700,780,1600,2200,2350,3000])
        moves = packet(1,800,550,ts[0]) + wheel(620,650,ts[1]) + wheel(620,650,ts[2]) + packet(1,180,267,ts[3])
        moves += packet(0,180,267,ts[4])+packet(2,180,267,ts[5])+wheel(600,460,ts[6])
        moves += close_shortcut(ts[7]) if live else packet(0,48,32,ts[7])+packet(2,48,32,ts[7]+80)
        moves += packet(1,180,267,ts[8])
        inp=out/'input.ainp'
        inp.write_bytes(moves)
        stages={1:'front',4:'list',6:'first',7:'last',10:'returned'}
        pipe=Path(tmp)/'frames.fifo'
        os.mkfifo(pipe)
        ready=os.open(pipe,os.O_RDONLY|os.O_NONBLOCK)
        keepalive=os.open(pipe,os.O_WRONLY)
        os.close(ready)
        cmd=[str(args.binary.resolve()),'--app',str(app),'--backend',args.backend,'--budget-mib',args.budget,
             '--viewport','1366x768','--trace-navigation','--trace-fragment','-','--timed-replay',str(inp),
             '--frame-trace',str(pipe),'--run-ms',str(ts[-1])]
        if live: cmd.extend(['--entry',URL,'--ca',str(args.ca),'--deny-remote-local'])
        if args.headless:cmd.append('--headless')
        frames={}; errors=[]
        def collect():
            try:frames.update(snapshots(pipe,stages,out))
            except Exception as exc:errors.append(str(exc))
        worker=Thread(target=collect)
        with (out/'host.log').open('w') as log:
            worker.start()
            proc=subprocess.Popen(cmd,stdout=log,stderr=log)
            try:code=proc.wait(timeout=95)
            except subprocess.TimeoutExpired:
                proc.kill();proc.wait();raise
            finally:os.close(keepalive);worker.join()
        if errors:raise RuntimeError(errors)
    log=(out/'host.log').read_text(errors='replace')
    titles=[s.strip() for s in re.findall(r'^document nodes=.*? title=(.*)$',log,re.M)]
    opened=re.findall(r'^navigation status=ok target=(.*?) context=isolated$',log,re.M)
    view={int(n):float(y) for n,y in re.findall(r'^viewport inputs=(\d+) x=\S+ y=(\S+)',log,re.M)}
    # The query/hover bar and live ticker can change independently of the list.
    region=(80,224,1275,534)
    result=dict(mode=args.mode,backend=args.backend,exit=code,opened=opened,titles=titles,
                scroll_y=view,exceptions=log.count('JS: '),restored_region=region,
                restored_pixels=changed(frames['list'],frames['returned'],region),
                article_change=changed(frames['first'],frames['last'],(130,120,1140,740)),
                article_vs_list=changed(frames['list'],frames['first'],region))
    result['actual_window']=re.search(r' video=(\S+)',log)[1]
    match=(opened==[ARTICLE] and titles and LABEL in titles[0] and '新华网_' in titles[-1]) if live else (
           opened==['file:///article.html'] and titles==['Independent article','Source'] and
           frames['first'].getpixel((20,160))==(248,59,40))
    result['reading_regions']=reading_regions(frames,args.backend) if live else {}
    result['navigation_passed']=bool('status=ok ' in log and match and 'context closed; restored source document' in log and
                          view.get(4)==view.get(10)==1300 and view.get(6)==0 and view.get(7,0)>0 and
                          result['restored_pixels']==0 and result['article_change']>2000 and result['article_vs_list']>10000)
    result['process_clean']=(code==0 and not result['exceptions'])
    result['read_and_return_passed']=bool(result['navigation_passed'] and all(result['reading_regions'].values())
        and (result['process_clean'] or (live and code==1 and result['exceptions']>0))
        and 'closed_blocks=1 ' in log)
    (out/'result.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    print(json.dumps(result,ensure_ascii=False))
    return 0 if result['read_and_return_passed'] else 1

if __name__=='__main__':raise SystemExit(main())
