#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Actual inline HTML/CSS/SVG page output against WebKit and Blink.

Each browser computes the original DOM cascade and root layout. For the pixel
witness it serializes each SVG with its computed presentation values, then
uses its SVG image renderer on a canvas. This is not a browser screenshot;
HTML paint, text, root CSS transforms and child hit testing are outside this
witness. Original markup, computed values and raw browser results are kept.
"""
import argparse
import base64
import html
import json
from pathlib import Path
import subprocess
import shutil

ROOT = Path(__file__).resolve().parents[1]
CASES = [
    ('inherit', 'fill="#1256a0"', '<g><rect x="8" y="8" width="42" height="52"/><circle cx="85" cy="35" r="22"/></g>'),
    ('author-cascade', '', '<style>.chosen{fill:#138853;stroke:#263044;stroke-width:4}</style><rect class="chosen" fill="red" x="15" y="12" width="75" height="55"/>'),
    ('current-color', 'fill="currentColor" color="red"', '<g color="#6d35ab"><rect x="10" y="10" width="42" height="52"/><circle color="#ba7330" cx="82" cy="40" r="25"/></g>'),
    ('inline-important', '', '<style>.special{fill:blue!important}</style><rect class="special" style="fill:red" x="15" y="15" width="80" height="50"/>'),
    ('injection', 'fill="#157a80"', '<rect fill="red;stroke:blue" x="10" y="10" width="80" height="50"/><path d="M10 70H90" stroke="black!important"/>'),
    ('nested-viewbox', '', '<svg x="15" y="8" width="90" height="64" viewBox="0 0 30 16"><rect width="100%" height="100%" fill="#ca7134"/><circle cx="50%" cy="50%" r="20%" fill="#236ba0"/></svg>'),
    ('viewbox-meet', 'viewBox="0 0 50 50"', '<rect width="100%" height="100%" fill="#29778a"/><circle cx="25" cy="25" r="15" fill="#e3ae46"/>'),
    ('viewbox-none', 'viewBox="0 0 50 50" preserveAspectRatio="none"', '<circle cx="25" cy="25" r="20" fill="#18598e"/>'),
    ('viewbox-slice', 'viewBox="0 0 80 40" preserveAspectRatio="xMaxYMin slice"', '<rect width="80" height="40" fill="#5e357e"/><circle cx="20" cy="20" r="18" fill="#dd9143"/>'),
    ('transform-attribute', '', '<g transform="translate(60 40) rotate(35) scale(1.4 .7)"><rect x="-25" y="-25" width="50" height="50" fill="#337f50"/></g>'),
    ('transform-css', '', '<rect transform="translate(100 100)" style="transform:translate(25px,15px) rotate(20deg)" width="60" height="40" fill="#c25337"/>'),
    ('transform-fillbox', '', '<rect x="20" y="20" width="60" height="40" style="transform-box:fill-box;transform-origin:50% 50%;transform:rotate(25deg)" fill="#356caf"/>'),
    ('group-opacity', 'opacity=".8"', '<g opacity=".5" fill="#d03620"><rect x="10" y="12" width="65" height="55"/><rect x="45" y="20" width="65" height="55"/></g>'),
    ('paint-opacity', '', '<rect x="15" y="15" width="80" height="50" fill="#d03620" fill-opacity=".4" stroke="#204cce" stroke-opacity=".7" stroke-width="10"/>'),
    ('nested-clipping', '', '<svg x="20" y="20" width="60" height="40"><circle cx="30" cy="20" r="40" fill="#26775e"/></svg>'),
    ('overflow-visible', '', '<svg x="30" y="25" width="60" height="30" overflow="visible"><circle cx="30" cy="15" r="35" fill="#a74070"/></svg>'),
    ('visibility', 'visibility="hidden"', '<g visibility="hidden" fill="#137b88"><rect width="120" height="80"/><circle visibility="visible" cx="60" cy="40" r="30"/></g>'),
    ('definitions', '', '<defs style="display:block!important"><rect width="120" height="80" fill="red"/></defs><title>hidden</title><rect x="25" y="15" width="65" height="50" fill="#383fa0"/>'),
    ('invalid-prefix', '', '<path d="M10 10H90V65H10Z M bad" fill="#b48823"/>'),
    ('rounded', '', '<rect x="10" y="10" width="95" height="60" rx="15" fill="#556bb5"/>'),
    ('ellipses', '', '<ellipse cx="60" cy="40" rx="45" ry="25" fill="#28775c" stroke="#7f3029" stroke-width="5"/>'),
    ('linecaps', '', '<g stroke="#3677aa" stroke-width="12"><line x1="15" y1="15" x2="95" y2="15"/><line x1="15" y1="40" x2="95" y2="40" stroke-linecap="round"/><line x1="15" y1="65" x2="95" y2="65" stroke-linecap="square"/></g>'),
    ('miter-zero', '', '<path d="M15 65L60 15L105 65" fill="none" stroke="#a5396a" stroke-width="15" stroke-miterlimit="0"/>'),
    ('fill-evenodd', '', '<path d="M10 10H110V70H10Z M35 25H85V55H35Z" fill="#4b65a9" fill-rule="evenodd"/>'),
    ('percent-stroke', 'viewBox="0 0 60 40"', '<rect x="10" y="10" width="40" height="20" fill="none" stroke="#276d4f" stroke-width="5%"/>'),
    ('url-fallback', '', '<rect x="15" y="15" width="90" height="50" fill="url(#missing) #966029"/>'),
    ('css-geometry', '', '<rect width="15" height="15" x="15" y="15" style="width:75px;height:50px" fill="#247e92"/>'),
    ('zero-viewport', '', '<svg width="0" height="80"><rect width="120" height="80" fill="red"/></svg><circle cx="60" cy="40" r="25" fill="#334a80"/>'),
    ('nested-percent', 'viewBox="0 0 60 40"', '<svg x="25%" y="25%" width="50%" height="50%" viewBox="0 0 10 10"><rect width="10" height="10" fill="#8b3c50"/></svg>'),
    ('stroke-join', '', '<polyline points="10,65 30,15 60,65 90,15 110,65" fill="none" stroke="#32765c" stroke-width="10" stroke-linejoin="round"/>'),
]
SIZES = [{}, {'viewBox':'0 0 24 24'}, {'viewBox':'0 0 48 24'}, {'width':'80'}, {'height':'60'},
         {'width':'80','viewBox':'0 0 48 24'}, {'height':'60','viewBox':'0 0 48 24'},
         {'width':'50%','viewBox':'0 0 48 24'}, {'height':'50%','viewBox':'0 0 48 24'},
         {'width':'0','viewBox':'0 0 48 24'}, {'viewBox':'0 0 0 0'}, {'width':'80','height':'60'},
         {'style':'width:80px','viewBox':'0 0 48 24'}, {'style':'width:auto;height:auto','width':'80','height':'60'},
         {'width':'50%','height':'50%'}]

SCRIPT = r'''
(async()=>{try{
await document.fonts.ready;
const canvas=document.createElement('canvas');canvas.width=800;canvas.height=480;
const ctx=canvas.getContext('2d');ctx.fillStyle='white';ctx.fillRect(0,0,800,480);
const roots=[...document.querySelectorAll('svg[data-case]')],rectangles={},styles={};
const props=['fill','stroke','fill-opacity','stroke-opacity','fill-rule','stroke-width','stroke-linecap','stroke-linejoin','stroke-miterlimit','color','opacity','display','visibility','overflow','transform','transform-origin','transform-box','width','height','font-size'];
for(const root of roots){
 const r=root.getBoundingClientRect();rectangles[root.id]=[r.x,r.y,r.width,r.height];
 const clone=root.cloneNode(true),originals=[root,...root.querySelectorAll('*')],copies=[clone,...clone.querySelectorAll('*')];
 styles[root.id]=[];
 for(let i=0;i<originals.length;i++){
  const c=getComputedStyle(originals[i]),values={};
  for(const p of props){values[p]=c.getPropertyValue(p);copies[i].style.setProperty(p,values[p],'important');}
  styles[root.id].push({tag:originals[i].tagName,values});
 }
 clone.style.position='static';clone.style.left='0';clone.style.top='0';
 // The SVG image viewport itself is always visible. Every descendant already
 // has its resolved visibility, including inherited hidden and visible
 // overrides. This avoids WebKit's image-root visibility suppression hiding
 // the whole raster, which is distinct from inline SVG subtree visibility.
 clone.style.setProperty('visibility','visible','important');
 if(!r.width || !r.height)continue;
 const data=new XMLSerializer().serializeToString(clone),im=new Image();
 await new Promise((resolve,reject)=>{im.onload=resolve;im.onerror=reject;im.src='data:image/svg+xml;charset=utf-8,'+encodeURIComponent(data)});
 ctx.drawImage(im,r.x,r.y,r.width,r.height);
}
globalThis.__wptResults={rectangles,styles,png:canvas.toDataURL()};
}catch(e){globalThis.__wptResults={error:String(e),stack:e.stack}}globalThis.__wptFinished=true;})();
'''

def generate(output):
    nodes=[]
    for i,(name,attrs,markup) in enumerate(CASES):
        nodes.append(f'<svg xmlns="http://www.w3.org/2000/svg" data-case="paint" id="{name}" width="120" height="80" style="position:absolute;left:{i%6*128}px;top:{i//6*96}px" {attrs}>{markup}</svg>')
    paint='<!doctype html><style>html,body{margin:0;background-color:white}</style>'+''.join(nodes)
    (output/'paint.html').write_text(paint+'<script>'+SCRIPT+'</script>')
    nodes=[]
    for i,attrs in enumerate(SIZES):
        attr=' '.join(f'{k}="{html.escape(v,quote=True)}"' for k,v in attrs.items())
        nodes.append(f'<div class="host"><svg data-case="size" id="size-{i}" {attr}></svg></div>')
    size='<!doctype html><style>@font-face{font-family:Test;src:url(NotoSans-Regular.ttf)}html,body{margin:0;background-color:white;font-family:Test;font-size:16px}.host{position:absolute;left:0;top:0;width:400px;height:300px}</style>'+''.join(nodes)
    (output/'size.html').write_text(size+'<script>'+SCRIPT+'</script>')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('runtime','output'):p.add_argument('--'+key,type=Path,required=True)
    for key in ('webkit','chrome','references'):p.add_argument('--'+key,type=Path)
    p.add_argument('--native-only',action='store_true',help='Capture native artifacts without Pillow or browser tools')
    p.add_argument('--native-results',type=Path,help='Compare native JSON/ARGB captured on another OS')
    args=p.parse_args();args.output.mkdir(parents=True,exist_ok=True);generate(args.output)
    shutil.copyfile(args.runtime/'text-fixtures/app/NotoSans-Regular.ttf',args.output/'NotoSans-Regular.ttf')
    report={'scope':__doc__,'passed':True,'comparisons':[],'tolerance':{'root_geometry':.03,'rgb_mean':1.8,'rgb_fraction_over_64':.015}}
    if not args.native_only:
        from PIL import Image, ImageChops
    for suite in ('paint','size'):
        if not args.references and not args.native_only:
            url=(args.output/(suite+'.html')).resolve().as_uri()
            for name,cmd in {'webkit':[str(args.webkit.resolve()),url],'blink':['node',str(ROOT/'tools/chromium_reference.mjs'),str(args.chrome.resolve()),url]}.items():
                run=subprocess.run(cmd,text=True,capture_output=True,timeout=60)
                (args.output/f'{suite}-{name}-stderr.log').write_text(run.stderr)
                if run.returncode:raise RuntimeError(run.stderr)
                raw=json.loads(run.stdout);data=raw['results'];assert 'error' not in data,data
                (args.output/f'{suite}-{name}.png').write_bytes(base64.b64decode(data.pop('png').split(',',1)[1]))
                (args.output/f'{suite}-{name}.json').write_text(json.dumps(raw,indent=2))
        for backend in ('roman','cairo','thorvg'):
            target=(args.native_results or args.output)/f'{suite}-{backend}.argb'
            if args.native_results:
                native=json.loads((args.native_results/f'{suite}-{backend}.json').read_text())
            else:
                cmd=[str((args.runtime/'aster_view_runner').resolve()),str((args.runtime/'text-fixtures/app').resolve()),str((args.output/(suite+'.html')).resolve()),backend,str(target.resolve())]
                run=subprocess.run(cmd,text=True,capture_output=True,timeout=60)
                (args.output/f'{suite}-{backend}-stderr.log').write_text(run.stderr)
                if run.returncode:raise RuntimeError(run.stderr)
                native=json.loads(run.stdout);(args.output/f'{suite}-{backend}.json').write_text(json.dumps(native,indent=2))
            if args.native_only:continue
            im=Image.frombytes('RGBA',(800,480),target.read_bytes(),'raw','BGRA').convert('RGB');im.save(args.output/f'{suite}-{backend}.png')
            for browser in ('webkit','blink'):
                refdir=args.references or args.output
                witness=json.loads((refdir/f'{suite}-{browser}.json').read_text())['results']
                ref=Image.open(refdir/f'{suite}-{browser}.png').convert('RGB')
                for i,(name,expected) in enumerate(witness['rectangles'].items()):
                    actual=native['rectangles'][name];error=max(abs(a-b) for a,b in zip(actual,expected)) if actual else float('inf')
                    row={'suite':suite,'backend':backend,'browser':browser,'id':name,'actual':actual,'expected':expected,'geometry_error':error,'pass':error<=.03}
                    if suite=='paint':
                        x,y=i%6*128,i//6*96;rect=(x,y,x+128,y+96)
                        histogram=ImageChops.difference(im.crop(rect),ref.crop(rect)).histogram();total=sum(histogram)
                        mean=sum((j%256)*n for j,n in enumerate(histogram))/total
                        fraction=sum(n for j,n in enumerate(histogram) if j%256>64)/total
                        row.update(rgb_mean=mean,rgb_fraction_over_64=fraction);row['pass'] &= mean<=1.8 and fraction<=.015
                    report['comparisons'].append(row);report['passed'] &= row['pass']
    if args.native_only:
        print('Native page artifacts captured; comparison not run');return 0
    (args.output/'comparison.json').write_text(json.dumps(report,indent=2))
    failures=[r for r in report['comparisons'] if not r['pass']]
    print(json.dumps({'passed':report['passed'],'comparisons':len(report['comparisons']),'failures':failures},indent=2))
    return 0 if report['passed'] else 1

if __name__=='__main__':raise SystemExit(main())
