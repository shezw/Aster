# Aster | MacBook Air detail hero in Meditation | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare the actual presented hero pixels with the image selected by the site."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
from urllib.parse import urlsplit

from PIL import Image, ImageChops


PROBE = """
(function() {
    function inspect() {
        const root=document.querySelector('.section-hero');
        if(!root)return;
        const frames=Array.from(root.querySelectorAll('picture img'),img=>{
            const box=img.getBoundingClientRect();
            let opacity=1, hidden=false;
            for(let n=img;n;n=n.parentElement){
                const style=getComputedStyle(n);
                opacity*=Number(style.opacity);
                if(style.display==='none')hidden=true;
            }
            return {role:img.closest('picture').className,source:img.currentSrc,
                natural:[img.naturalWidth,img.naturalHeight],rect:[box.left,box.top,box.right,box.bottom],
                visible:!hidden && getComputedStyle(img).visibility==='visible' && opacity>.99};
        });
        console.log('AIR_HERO '+JSON.stringify(frames));
    }
    for(const delay of [4000,12000,21000,25000])setTimeout(inspect,delay);
})();
"""


TRACK_PROBE = """
(function() {
    function inspect() {
        const media=Array.from(document.querySelectorAll('video,audio'),element=>{
            const tracks=element.textTracks;
            return {tag:element.localName, declared:element.querySelectorAll(':scope > track').length,
                live:tracks?.length, same:!!tracks && element.textTracks===tracks,
                target:typeof TextTrackList!=='undefined' && tracks instanceof TextTrackList && tracks instanceof EventTarget};
        });
        const module=Array.from(document.scripts,s=>s.src).concat(performance.getEntriesByType('resource').map(e=>e.name))
            .some(url=>url.includes('/ac-films/') && url.includes('autofilms.built.js'));
        console.log('AIR_TRACKS '+JSON.stringify({module,media}));
    }
    for(const delay of [12000,25000])setTimeout(inspect,delay);
})();
"""


REJECTION_PROBE = """
for(const type of ['unhandledrejection','rejectionhandled'])
    addEventListener(type,e=>console.log('AIR_REJECTION '+JSON.stringify({type,undefinedReason:e.reason===undefined,
        trusted:e.isTrusted,win:e.target===window,interface:e instanceof PromiseRejectionEvent})));
console.log('AIR_REJECTION_OBSERVER_READY');
"""


def analyze(output, assets, backend, exit_code):
    log = (output/'run.log').read_text()
    samples = [json.loads(row) for row in re.findall(r'^AIR_HERO (.+)$', log, re.M)]
    assert samples and 'video=meditation' in log and 'status=ok ' in log, log[-1000:]
    screen = Image.frombytes('RGBA', (1366, 768), (output/'screen.argb').read_bytes(),
                             'raw', 'BGRA').convert('RGB')
    screen.save(output/'screen.png')
    frames = samples[-1]
    matches = []
    for frame in frames:
        if not frame['visible'] or min(frame['natural']) <= 0:
            continue
        filename = Path(urlsplit(frame['source']).path).name
        source = assets/filename
        if not source.is_file():
            raise FileNotFoundError(f'Provide the selected original image in --assets: {filename}')
        box = tuple(round(v) for v in frame['rect'])
        with Image.open(source) as image:
            image = image.convert('RGBA')
            assert image.size == tuple(frame['natural']) == (box[2]-box[0], box[3]-box[1]), frame
            assert 0 <= box[0] < box[2] <= screen.width and 0 <= box[1] < box[3] <= screen.height
            background = Image.new('RGBA',image.size,'white')
            reference = Image.alpha_composite(background,image).convert('RGB')
        crop = screen.crop(box)
        delta = ImageChops.difference(reference,crop)
        colored = sum(max(pixel)-min(pixel)>22 for pixel in crop.getdata())
        exact = sum(pixel==(0,0,0) for pixel in delta.getdata())
        total = crop.width*crop.height
        # White margins alone should never satisfy the check.
        matches.append(dict(role=frame['role'],url=frame['source'],box=box,
                            source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                            colored_pixels=colored,exact_pixels=exact,total_pixels=total,
                            visible_match=colored>1000 and exact/total>=.998))
    visible = [row['role'] for row in matches if row['visible_match']]
    report = dict(backend=backend,samples=len(samples),final=frames,matches=matches,
                  visible_artwork=bool(visible),
                  settled_hero=any({'end-frame','static-frame'} & set(role.split()) for role in visible),
                  runtime_exit=exit_code,script_errors=re.findall(r'^JS: (.+)$',log,re.M))
    if 'AIR_REJECTION_OBSERVER_READY' in log:
        report['rejection_events']=[json.loads(row) for row in re.findall(r'^AIR_REJECTION (.+)$',log,re.M)]
    tracks=[json.loads(row) for row in re.findall(r'^AIR_TRACKS (.+)$',log,re.M)]
    if tracks:
        report['text_tracks']=tracks[-1]
    (output/'result.json').write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n')
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','app','output'):
        parser.add_argument(arg,type=Path)
    parser.add_argument('--assets',type=Path,required=True,help='Original 1x hero PNGs with their site filenames')
    parser.add_argument('--entry',default='https://www.apple.com.cn/macbook-air/')
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),default='cairo')
    parser.add_argument('--ca',type=Path)
    parser.add_argument('--require-settled',action='store_true')
    parser.add_argument('--require-text-tracks',action='store_true',help='Verify the film module loaded and live native track lists exist on the real page')
    parser.add_argument('--trace-rejections',action='store_true',help='Record Window notifications without canceling their default reporting')
    args = parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    frame = args.output/'screen.argb'
    frame.unlink(missing_ok=True)
    cmd = [args.binary.resolve(),'--meditation','--console','--app',args.app.resolve(),'--entry',args.entry,
           '--backend',args.backend,'--viewport','1366x768','--budget-mib','unlimited','--deny-remote-local',
           '--cache-dir',str(args.output/'cache'),'--run-ms','27000','--dump',frame.resolve()]
    if args.ca:
        cmd.extend(('--ca',args.ca.resolve()))
    with (args.output/'run.log').open('w') as log, subprocess.Popen(
            cmd,stdin=subprocess.PIPE,stdout=log,stderr=subprocess.STDOUT,text=True) as proc:
        try:
            if args.trace_rejections:
                proc.stdin.write(' '.join(REJECTION_PROBE.splitlines())+'\n')
            proc.stdin.write(' '.join(PROBE.splitlines())+'\n')
            if args.require_text_tracks:
                proc.stdin.write(' '.join(TRACK_PROBE.splitlines())+'\n')
            proc.stdin.flush()
            proc.wait(timeout=180)
        finally:
            if proc.poll() is None:
                proc.kill()
    report = analyze(args.output,args.assets,args.backend,proc.returncode)
    print(json.dumps({k:report[k] for k in ('visible_artwork','settled_hero','matches','script_errors')}))
    assert report['visible_artwork']
    if args.require_settled:
        assert report['settled_hero']
    if args.require_text_tracks:
        probe=report.get('text_tracks',{})
        assert probe.get('module') and probe.get('media'),probe
        assert all(m['target'] and m['same'] and m['live']>=m['declared'] for m in probe['media']),probe
        assert not any('addEventListener' in error for error in report['script_errors']),report['script_errors']


if __name__=='__main__':
    main()
