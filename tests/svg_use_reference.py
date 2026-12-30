#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Authored SVG use markup through each browser's SVG image renderer.

The fixture is also loaded as an actual native HTML page. Unlike the basic
inline witness, this retains authored styles in definitions: freezing source
computed styles would invalidate the instance-inheritance test. This is a
paint witness, not a browser screenshot or an SVG child DOM/hit-test audit.
"""
import argparse
import base64
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CASES = [
    ('inherit', '<defs><g id="icon"><rect x="5" y="5" width="35" height="45"/></g></defs><use href="#icon" fill="red"/><use href="#icon" x="60" fill="blue"/>'),
    ('current-color', '<defs><rect id="icon" x="5" y="5" width="35" height="45" fill="currentColor"/></defs><use href="#icon" color="red"/><use href="#icon" x="60" color="blue"/>'),
    ('variables', '<defs><rect id="icon" x="5" y="5" width="35" height="45" style="fill:var(--paint,currentColor)"/></defs><use href="#icon" style="--paint:green"/><use href="#icon" x="60" color="blue"/>'),
    ('selector-boundary', '<style>.outside .leaf{fill:green}.leaf{fill:currentColor}#icon:only-child .leaf{stroke:blue;stroke-width:4}</style><defs><g class="outside" color="green"><circle/><g id="icon"><rect class="leaf" x="5" y="5" width="35" height="45"/></g><path/></g></defs><use href="#icon" color="red"/><use href="#icon" x="60" color="blue"/>'),
    ('source-presentation', '<defs><g id="icon" fill="green"><rect x="5" y="5" width="35" height="45"/></g></defs><use href="#icon" fill="red"/><use href="#icon" x="60" fill="blue"/>'),
    ('symbol-override', '<defs><symbol id="tile" width="10" height="10" viewBox="0 0 10 10"><rect width="10" height="10" fill="currentColor"/></symbol></defs><use href="#tile" x="5" y="5" width="40" height="30" color="green"/><use href="#tile" x="60" y="5" width="40" height="60" color="blue"/>'),
    ('symbol-defaults', '<defs><symbol id="tile" width="35" height="50" viewBox="0 0 10 10"><circle cx="5" cy="5" r="5"/></symbol></defs><use href="#tile" x="5" y="5" fill="green"/><use href="#tile" x="65" y="5" fill="blue"/>'),
    ('symbol-forced-inline', '<defs><symbol id="tile" viewBox="0 0 10 10" style="display:none!important"><rect width="10" height="10"/></symbol></defs><use href="#tile" x="10" y="10" width="80" height="50" fill="green"/>'),
    ('symbol-auto', '<defs><symbol id="tile" viewBox="0 0 120 80"><rect x="10" y="10" width="80" height="50"/></symbol></defs><use href="#tile" fill="blue"/>'),
    ('symbol-zero', '<defs><symbol id="tile" viewBox="0 0 10 10"><rect width="10" height="10"/></symbol></defs><use href="#tile" width="0" height="50" fill="red"/><use href="#tile" x="60" width="40" height="50" fill="green"/>'),
    ('svg-override', '<defs><svg id="tile" x="5" y="5" width="10" height="10" viewBox="0 0 10 10"><rect width="10" height="10"/></svg></defs><use href="#tile" x="10" y="10" width="80" height="50" fill="green"/>'),
    ('group-size-ignored', '<defs><g id="icon"><rect x="10%" y="10%" width="60%" height="60%"/></g></defs><use href="#icon" width="10" height="10" fill="blue"/>'),
    ('href-precedence', '<defs><rect id="icon" width="40" height="50" fill="red"/><circle id="tile" cx="20" cy="25" r="18" fill="green"/></defs><use href="#tile" xlink:href="#icon" x="5" y="5"/><use href="" xlink:href="#icon" x="65" y="5"/>'),
    ('xlink', '<defs><rect id="icon" width="40" height="50" fill="green"/></defs><use xlink:href="#icon" x="15" y="15"/>'),
    ('utf8-fragment', '<defs><rect id="世界" width="40" height="50" fill="green"/></defs><use href="#%E4%B8%96%E7%95%8C" x="15" y="15"/>'),
    ('nested-use', '<defs><g id="icon"><rect width="20" height="20" fill="currentColor"/></g><use id="tile" href="#icon" x="5" y="5" transform="scale(2)"/></defs><use href="#tile" x="10" y="10" color="blue"/>'),
    ('transform-order', '<defs><rect id="icon" width="20" height="20" fill="green"/></defs><use href="#icon" x="10" y="5" transform="translate(10 10) scale(2)"/>'),
    ('opacity', '<defs><g id="icon"><rect x="5" y="5" width="65" height="50"/><rect x="35" y="15" width="65" height="50"/></g></defs><use href="#icon" fill="red" opacity=".5"/>'),
    ('nested-clipping', '<defs><symbol id="tile" viewBox="0 0 10 10"><circle cx="5" cy="5" r="8"/></symbol></defs><use href="#tile" x="20" y="20" width="60" height="40" fill="green"/>'),
    ('overflow-visible', '<defs><symbol id="tile" viewBox="0 0 10 10" overflow="visible"><circle cx="5" cy="5" r="8"/></symbol></defs><use href="#tile" x="20" y="20" width="60" height="40" fill="blue"/>'),
    ('css-size', '<defs><symbol id="tile" viewBox="0 0 10 10"><rect width="10" height="10"/></symbol></defs><use href="#tile" x="5" y="5" width="10" height="10" style="width:80px;height:50px;fill:green"/>'),
    ('duplicate-id', '<defs><rect id="icon" width="40" height="50" fill="green"/><rect id="icon" width="40" height="50" fill="red"/></defs><use href="#icon" x="15" y="15"/>'),
    ('cycle-direct', '<defs><g id="icon"><rect x="10" y="10" width="60" height="40" fill="green"/><use href="#icon"/></g></defs><use href="#icon"/>'),
    ('cycle-indirect', '<defs><g id="icon"><rect x="5" y="5" width="35" height="45" fill="green"/><use href="#tile"/></g><g id="tile"><rect x="60" y="5" width="35" height="45" fill="blue"/><use href="#icon"/></g></defs><use href="#icon"/>'),
    ('source-hidden', '<defs><g id="icon" display="none"><rect width="120" height="80" fill="red"/></g><rect id="tile" x="20" y="15" width="60" height="40" fill="green"/></defs><use href="#icon" display="inline"/><use href="#tile"/>'),
    ('use-fillbox', '<defs><rect id="icon" x="20" y="15" width="40" height="35" fill="green"/></defs><use href="#icon" style="transform-box:fill-box;transform-origin:50% 50%;transform:rotate(20deg)"/>'),
]
# Independent, explicitly expanded geometry for documented implementation
# differences. Native must match the SVG2 oracle AND the browser must match
# its recorded alternative. A changed browser cannot silently keep an xfail.
ORACLES = {
    'selector-boundary': ('<rect x="5" y="5" width="35" height="45" fill="red" stroke="blue" stroke-width="4"/><rect x="65" y="5" width="35" height="45" fill="blue" stroke="blue" stroke-width="4"/>',
                          '<rect x="5" y="5" width="35" height="45" fill="green"/><rect x="65" y="5" width="35" height="45" fill="green"/>', ('webkit',)),
    'symbol-forced-inline': ('<rect x="25" y="10" width="50" height="50" fill="green"/>', '', ('webkit','blink')),
    'symbol-zero': ('<rect x="60" y="5" width="40" height="40" fill="green"/>',
                    '<rect x="35" y="0" width="50" height="50" fill="red"/><rect x="60" y="5" width="40" height="40" fill="green"/>', ('webkit',)),
    'utf8-fragment': ('<rect x="15" y="15" width="40" height="50" fill="green"/>', '', ('webkit',)),
    'css-size': ('<rect x="20" y="5" width="50" height="50" fill="green"/>',
                 '<rect x="5" y="5" width="10" height="10" fill="green"/>', ('webkit','blink')),
}
SCRIPT = r'''
(async()=>{try{
 const canvas=document.createElement('canvas');canvas.width=800;canvas.height=480;
 const ctx=canvas.getContext('2d');ctx.fillStyle='white';ctx.fillRect(0,0,800,480);
 const rectangles={},sources={};
 for(const root of document.querySelectorAll('svg[data-case]')){
  const r=root.getBoundingClientRect();rectangles[root.id]=[r.x,r.y,r.width,r.height];
  const clone=root.cloneNode(true);clone.style.position='static';clone.style.left='0';clone.style.top='0';
  const source=new XMLSerializer().serializeToString(clone);sources[root.id]=source;
  const im=new Image();await new Promise((resolve,reject)=>{im.onload=resolve;im.onerror=reject;im.src='data:image/svg+xml;charset=utf-8,'+encodeURIComponent(source)});
  ctx.drawImage(im,r.x,r.y,r.width,r.height);
 }
 globalThis.__wptResults={rectangles,sources,png:canvas.toDataURL()};
}catch(e){globalThis.__wptResults={error:String(e),stack:e.stack}}globalThis.__wptFinished=true;})();
'''

def generate(output,suite='use'):
    nodes=[]
    for i,(name,markup) in enumerate(CASES):
        if suite!='use' and name in ORACLES:markup=ORACLES[name][0 if suite=='expected' else 1]
        if isinstance(markup,dict):markup=markup.get(suite.removeprefix('legacy-'),next(iter(markup.values())))
        # HTML IDs are document-wide, including IDs in another SVG root.
        for id_ in set(re.findall(r'id="([^"]+)"',markup)):
            if id_=='世界':continue
            prefixed=f'c{i}-{id_}'
            markup=markup.replace(f'id="{id_}"',f'id="{prefixed}"')
            markup=re.sub('#'+re.escape(id_)+r'(?=[^\w-]|$)','#'+prefixed,markup)
        nodes.append(f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" data-case="use" id="{name}" width="120" height="80" style="position:absolute;left:{i%6*128}px;top:{i//6*96}px">{markup}</svg>')
    (output/(suite+'.html')).write_text('<!doctype html><style>html,body{margin:0;background-color:white}</style>'+''.join(nodes)+'<script>'+SCRIPT+'</script>')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('runtime','output'):p.add_argument('--'+key,type=Path,required=True)
    for key in ('webkit','chrome','references','native-results'):p.add_argument('--'+key,type=Path)
    p.add_argument('--native-only',action='store_true');args=p.parse_args();args.output.mkdir(parents=True,exist_ok=True)
    for suite in ('use','expected','legacy'):generate(args.output,suite)
    split_legacy=any(isinstance(oracle[1],dict) for oracle in ORACLES.values())
    if split_legacy:
        for name in ('webkit','blink'):generate(args.output,'legacy-'+name)
    if not args.native_only:
        from PIL import Image,ImageChops
    if not args.native_only and not args.references:
        for suite in ('use','expected','legacy'):
            url=(args.output/(suite+'.html')).resolve().as_uri()
            commands={'webkit':[str(args.webkit.resolve()),url],'blink':['node',str(ROOT/'tools/chromium_reference.mjs'),str(args.chrome.resolve()),url]}
            for name,cmd in commands.items():
                if suite=='legacy' and split_legacy:cmd[-1]=(args.output/f'legacy-{name}.html').resolve().as_uri()
                run=subprocess.run(cmd,text=True,capture_output=True,timeout=90);assert run.returncode==0,run.stderr
                raw=json.loads(run.stdout);data=raw['results'];assert 'error' not in data,data
                prefix='' if suite=='use' else suite+'-'
                (args.output/f'{prefix}{name}.png').write_bytes(base64.b64decode(data.pop('png').split(',',1)[1]))
                (args.output/f'{prefix}{name}.json').write_text(json.dumps(raw,indent=2))
    report={'scope':__doc__,'passed':True,'comparisons':[],'tolerance':{'root_geometry':.03,'rgb_mean':1.8,'rgb_fraction_over_64':.015}}
    for backend in ('roman','cairo','thorvg'):
        capture=args.native_results or args.output;target=capture/f'{backend}.argb'
        if not args.native_results:
            cmd=[str((args.runtime/'aster_view_runner').resolve()),str((args.runtime/'text-fixtures/app').resolve()),str((args.output/'use.html').resolve()),backend,str(target.resolve())]
            run=subprocess.run(cmd,text=True,capture_output=True,timeout=60);(args.output/f'{backend}-stderr.log').write_text(run.stderr)
            assert run.returncode==0,run.stderr;(args.output/f'{backend}.json').write_text(json.dumps(json.loads(run.stdout),indent=2))
        if args.native_only:continue
        native=json.loads((capture/f'{backend}.json').read_text());im=Image.frombytes('RGBA',(800,480),target.read_bytes(),'raw','BGRA').convert('RGB');im.save(args.output/f'{backend}.png')
        for browser in ('webkit','blink'):
            refs=args.references or args.output;witness=json.loads((refs/f'{browser}.json').read_text())['results'];ref=Image.open(refs/f'{browser}.png').convert('RGB')
            for i,(name,_) in enumerate(CASES):
                x,y=i%6*128,i//6*96;rect=(x,y,x+128,y+96);hist=ImageChops.difference(im.crop(rect),ref.crop(rect)).histogram();count=sum(hist)
                mean=sum((j%256)*n for j,n in enumerate(hist))/count;fraction=sum(n for j,n in enumerate(hist) if j%256>64)/count
                geometry=max(abs(a-b) for a,b in zip(native['rectangles'][name],witness['rectangles'][name]))
                match=mean<=1.8 and fraction<=.015 and geometry<=.03
                row={'backend':backend,'browser':browser,'id':name,'rgb_mean':mean,'rgb_fraction_over_64':fraction,'geometry_error':geometry,'matches_browser':match,'pass':match}
                if name in ORACLES and browser in ORACLES[name][2]:
                    def difference(left,right):
                        h=ImageChops.difference(left.crop(rect),right.crop(rect)).histogram();n=sum(h)
                        return {'rgb_mean':sum((j%256)*v for j,v in enumerate(h))/n,'rgb_fraction_over_64':sum(v for j,v in enumerate(h) if j%256>64)/n}
                    oracle_browser=ORACLES[name][3].get(browser,browser) if len(ORACLES[name])>3 else browser
                    oracle=Image.open(refs/f'expected-{oracle_browser}.png').convert('RGB');legacy=Image.open(refs/f'legacy-{browser}.png').convert('RGB')
                    expected=difference(im,oracle);alternative=difference(ref,legacy)
                    verified=not match and geometry<=.03 and all(d['rgb_mean']<=1.8 and d['rgb_fraction_over_64']<=.015 for d in (expected,alternative))
                    row.update(verified_divergence=verified,native_vs_expanded=expected,browser_vs_recorded_alternative=alternative,oracle_browser=oracle_browser,pass_=verified)
                    row['pass']=row.pop('pass_')
                report['comparisons'].append(row);report['passed'] &= row['pass']
    if args.native_only:print('Native use artifacts captured; comparison not run');return 0
    report['documented_divergences']=sum(r.get('verified_divergence',False) for r in report['comparisons'])
    (args.output/'comparison.json').write_text(json.dumps(report,indent=2));print(json.dumps({'passed':report['passed'],'comparisons':len(report['comparisons']),'documented_divergences':report['documented_divergences'],'failures':[r for r in report['comparisons'] if not r['pass']]},indent=2))
    return 0 if report['passed'] else 1

if __name__=='__main__':raise SystemExit(main())
