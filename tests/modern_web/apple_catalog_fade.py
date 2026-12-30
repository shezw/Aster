# Aster | Apple catalog product card in Meditation | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Scroll to the MacBook Air card. Check the image pixels, CTA and ancestor opacity."""
import argparse
import json
import re
import subprocess
from pathlib import Path

from PIL import Image


def run():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'app', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--entry', default='https://www.apple.com.cn/mac/')
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), default='cairo')
    parser.add_argument('--ca', type=Path)
    args = parser.parse_args()
    args.output.mkdir(exist_ok=True, parents=True)
    frame = args.output/'catalog.argb'
    frame.unlink(missing_ok=True)
    script = """
    (function() {
        function inspect() {
            const link=Array.from(document.querySelectorAll('a[href="/macbook-air/"]')).find(
                a=>a.className.includes('ProductTileLinks_button') && a.getBoundingClientRect().width>0);
            if(!link)return;
            const card=link.closest('li'), img=card && card.querySelector('picture img');
            if(!img)return;
            const rect=link.getBoundingClientRect();
            if(rect.top<0 || rect.bottom>innerHeight)scrollBy(0,rect.top-innerHeight*.8);
            const bounds=img.getBoundingClientRect(), button=link.getBoundingClientRect();
            const hit=document.elementFromPoint(button.x+button.width/2,button.y+button.height/2);
            let opacity=1;
            for(let n=link;n;n=n.parentElement)opacity*=Number(getComputedStyle(n).opacity);
            const facts={opacity,hit:!!hit && link.contains(hit),text:link.textContent.trim(),source:img.currentSrc,
                naturalWidth:img.naturalWidth,image:[bounds.x,bounds.y,bounds.right,bounds.bottom],scrollY};
            console.log('APPLE_CARD '+JSON.stringify(facts));
        }
        for(const delay of [9000,15000,23000,29000])setTimeout(inspect,delay);
    })();
    """
    command = [args.binary.resolve(), '--app', args.app.resolve(), '--entry', args.entry,
               '--backend', args.backend, '--meditation', '--console', '--viewport', '1366x768',
               '--budget-mib', 'unlimited', '--cache-dir', '', '--deny-remote-local',
               '--run-ms', '31000', '--dump', frame.resolve()]
    if args.ca:
        command.extend(('--ca', args.ca.resolve()))
    log_path = args.output/'run.log'
    # The console exits on EOF. Keep the input open while the site's own
    # timers, scroll observers and animation frames run.
    with log_path.open('w') as output, subprocess.Popen(command, stdin=subprocess.PIPE,
            stdout=output, stderr=subprocess.STDOUT, text=True) as proc:
        try:
            proc.stdin.write(' '.join(script.splitlines())+'\n')
            proc.stdin.flush()
            proc.wait(timeout=150)
        finally:
            if proc.poll() is None:
                proc.kill()
    log = log_path.read_text()
    rows = [json.loads(line) for line in re.findall(r'^APPLE_CARD (.+)$', log, re.M)]
    assert rows and 'video=meditation' in log and 'status=ok ' in log, log[-2000:]
    image = Image.frombytes('RGBA', (1366, 768), frame.read_bytes(), 'raw', 'BGRA').convert('RGB')
    image.save(args.output/'catalog.png')
    final = rows[-1]
    left,top,right,bottom = (round(v) for v in final['image'])
    bounds = (max(0,left),max(0,top),min(image.width,right),min(image.height,bottom))
    assert bounds[2]>bounds[0] and bounds[3]>bounds[1], final
    colors = image.crop(bounds).getdata()
    colorful = sum(max(rgb)-min(rgb)>30 for rgb in colors)
    report = dict(backend=args.backend, samples=rows, colored_image_pixels=colorful,
                  runtime_exit=proc.returncode, script_errors=re.findall(r'^JS: (.+)$', log, re.M))
    (args.output/'results.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n')
    assert final['opacity']==1 and final['hit'] and final['naturalWidth']>0, final
    assert final['text'] and 'mba_13_15' in final['source'] and colorful>200, report
    assert 'InternalError: interrupted' not in log, report
    print(f'{args.backend} product card visible, CTA hit and {colorful} colored source pixels')


if __name__ == '__main__':
    run()
