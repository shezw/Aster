# Aster | A S T E R | 2026-11-20
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify float layout, line fragments, paint order and live changes in an application."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
from key_replay import write_keys

PAGE="""<!doctype html><style>
html,body{margin:0;font-size:10px;line-height:16px;font-family:Test}section{position:absolute;width:180px;display:flow-root}
#wrap{left:10px;top:10px}#left{float:left;width:50px;height:40px;background:red}
#right{float:right;width:30px;height:18px;background:blue}#text{color:green}
#cleared{clear:both;height:6px;background:black}
#stack{left:230px;top:10px;width:120px}.f{float:left;width:70px;height:24px;margin:2px}#other{float:right;width:40px;height:16px}
#last{clear:left;height:8px}#nest{left:380px;top:10px}
#outer{float:left;width:48px;height:44px}.plain{margin:0;padding:0}
#nest b{float:right;width:30px;height:55px}#finish{clear:both;height:1px}
#bfc{left:10px;top:160px;width:180px}#bar{float:left;width:56px;height:48px}
#new{display:flow-root;height:22px;background:silver}#wide{width:160px;height:15px;overflow:hidden}
#auto{left:230px;top:160px;width:120px}#shrink{float:right;padding:2px}
#shrink em{display:block;width:32px;height:16px}#stretch{clear:both;height:3px}
#flex{left:380px;top:160px;display:flex}#item{float:right;width:30px;height:20px}#abs{position:absolute;float:left;width:12px;height:8px}
#negative{left:550px;top:160px;font-size:0;line-height:0}#nfloat{float:left;width:70px;height:30px;margin-left:-12px}
#negative i{display:inline-block;width:8px;height:8px}
#mid{left:10px;top:260px;width:140px}#mid .chunk{display:inline-block;width:45px;height:12px}
#midfloat{float:left;width:55px;height:25px}#midclear{clear:both;height:2px}
#midnext{left:230px;top:260px;width:100px}#firstline{display:inline-block;width:80px;height:12px}
#nextfloat{float:right;width:50px;height:30px}
#empty{left:400px;top:260px}#tower{float:left;height:55px;width:30px}#emptyclear{clear:left}
#afterempty{height:4px}
#intrinsic{left:550px;top:260px;width:180px}#shrinkgroup{float:left}
#shrinkgroup i{float:left;width:40px;height:25px}#shrinkgroup b{float:right;width:30px;height:10px}
#card{left:10px;top:340px;width:160px;font:0/0 Test}
#card p{margin:0}#cover{float:right;position:relative;width:48px;height:40px;padding:4px;margin:0 3px 2px 7px;background:#1263a8}
#excerpt{display:inline-block;width:80px;height:14px;background:#ebba57}
#cardfoot{clear:both;height:4px;background:black}
#mirror{left:220px;top:340px;width:160px;direction:rtl}#art{float:left;width:44px;height:20px;margin-inline:auto;background:#187656}
#oversize{left:420px;top:340px;width:80px}#big{float:right;width:100px;height:20px;background:#8044aa}
</style><section id=wrap><span id=left></span><div id=right></div><span id=text><em>A</em><br><em>B</em><br><em>C</em><br><em>D</em></span><div id=cleared></div></section>
<section id=stack><div class=f id=a></div><div class=f id=b></div><div id=other></div><div id=last></div></section>
<section id=nest><div id=outer></div><div class=plain><b id=inner></b><span id=inside><em>X</em><br><em>Y</em><br><em>Z</em><br><em>W</em></span></div><div id=finish></div></section>
<section id=bfc><div id=bar></div><div id=new></div><div id=wide></div></section>
<section id=auto><span id=shrink><em></em></span><div id=stretch></div></section>
<section id=flex><div id=item></div><div id=abs></div></section>
<section id=negative><div id=nfloat></div><i id=little></i></section>
<section id=mid><i class=chunk id=before></i><i id=midfloat></i><i class=chunk id=after></i><div id=midclear></div></section>
<section id=midnext><i id=firstline></i><i id=nextfloat></i></section>
<section id=empty><i id=tower></i><div id=emptyclear></div><div id=afterempty></div></section>
<section id=intrinsic><div id=shrinkgroup><i></i><b id=shrunkright></b></div></section>
<section id=card><p><img id=cover alt="" src="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII="></p><p><i id=excerpt></i></p><div id=cardfoot></div></section>
<section id=mirror><canvas id=art></canvas></section><section id=oversize><canvas id=big></canvas></section>
<script>
const el=id=>document.getElementById(id);
const box=id=>{const r=el(id).getBoundingClientRect();return [r.x,r.y,r.width,r.height]};
const lines=id=>Array.from(el(id).querySelectorAll("em"),n=>n.getBoundingClientRect().x);
const result={boxes:{},lines:{},styles:[],hits:[]};
for(const id of ['wrap','left','right','cleared','a','b','other','last','outer','inner','finish','new','wide','shrink','stretch','item','abs','nfloat','little','midfloat','midclear','nextfloat','emptyclear','afterempty','shrinkgroup','shrunkright'])result.boxes[id]=box(id);
for(const id of ['text','inside'])result.lines[id]=lines(id);
result.styles=[getComputedStyle(el('left')).display,getComputedStyle(el('left')).cssFloat,getComputedStyle(el('abs')).cssFloat];
result.hits=[document.elementFromPoint(20,20).id,document.elementFromPoint(175,16).id];
el('left').style.cssFloat='right';result.swapped=box('left');el('left').style.cssFloat='left';result.restored=box('left');
result.replaced={};
for(const id of ['cover','excerpt','cardfoot','art','big'])result.replaced[id]=box(id);
result.replaced.hits=[document.elementFromPoint(125,350).id,document.elementFromPoint(25,346).id];
el('cover').style.margin='0 auto';result.replaced.autoFloat=box('cover');
el('cover').style.cssFloat='none';el('cover').style.display='block';result.replaced.centeredBlock=box('cover');
el('cover').removeAttribute('style');
globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('FLOAT-RESULT='+JSON.stringify(result));
</script>"""

def replaced_pixels(path):
    # The independent references use these integer-aligned, opaque shapes.
    # Read the center of each logical pixel for both 1x and Retina targets.
    raw=path.read_bytes()
    scale=math.isqrt(len(raw)//(800*480*4))
    if not scale or len(raw)!=800*480*4*scale*scale:raise AssertionError('Unexpected draw target size')
    rgb=bytearray()
    for y in range(338,398):
        row=(y*scale+scale//2)*800*scale
        for x in range(8,524):
            offset=(row+x*scale+scale//2)*4
            argb=int.from_bytes(raw[offset:offset+4],sys.byteorder)
            rgb.extend(((argb>>16)&255,(argb>>8)&255,argb&255))
    return hashlib.sha256(rgb).hexdigest()

def run(host,fonts,backend,window):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp);(root/'index.html').write_text(PAGE)
        subprocess.run([sys.executable,str(Path(__file__).with_name('make_view_fixtures.py')),str(root/'fixture'),tmp,str(fonts)],check=True)
        for name in ('app','app.astp'):
            pixels=root/'frame.argb'
            cmd=[str(host.resolve()),'--app',str(root/'fixture'/name),'--frames','2','--backend',backend,
                 '--viewport','800x480','--dump',str(pixels)]
            if not window: cmd.append('--headless')
            test=subprocess.run(cmd,text=True,capture_output=True,timeout=60)
            if test.returncode or 'exceptions=0' not in test.stdout: raise RuntimeError(test.stdout+test.stderr)
            result=next(json.loads(l[len('FLOAT-RESULT='):]) for l in test.stderr.splitlines() if l.startswith('FLOAT-RESULT='))
            result['replacedPixelsSHA256']=replaced_pixels(pixels)
            print(json.dumps(dict(backend=backend,app=name,result=result,host=test.stdout.strip())),flush=True)
            reference=json.loads(Path(__file__).with_name('float-reference.json').read_text())
            for field in reference:
                if result[field]!=reference[field]: raise AssertionError((field,result[field],reference[field]))

        if window:
            interactive(host,fonts,backend,root)


def interactive(host,fonts,backend,root):
    tests=Path(__file__).resolve().parent
    demo=(tests.parent/'examples/float-view/index.html').read_text()
    probe="""<script>
    let pressed=0;side.addEventListener('click',e=>{if(e.isTrusted)pressed++});
    const pos=()=>[figure.getBoundingClientRect().x,document.getElementById('copy').getClientRects()[0].width,
        document.getElementById('foot').getBoundingClientRect().y];
    const initial=pos();
    document.addEventListener('keydown',e=>{if(e.key==='F12')
        console.log('FLOAT-INPUT='+JSON.stringify([pressed,getComputedStyle(figure).cssFloat,initial,pos()]))});
    </script>"""
    (root/'index.html').write_text(demo+probe)
    subprocess.run([sys.executable,str(tests/'make_view_fixtures.py'),str(root/'fixture'),str(root),str(fonts)],check=True)
    keys=root/'keys.ainp';write_keys(keys,('Tab','Enter','F12'))
    for app in ('app','app.astp'):
        t=subprocess.run([str(host.resolve()),'--app',str(root/'fixture'/app),'--frames','10',
                          '--backend',backend,'--replay',str(keys)],text=True,capture_output=True,timeout=60)
        rows=[json.loads(s[12:]) for s in t.stderr.splitlines() if s.startswith('FLOAT-INPUT=')]
        if t.returncode or 'video=headless' in t.stdout or len(rows)!=1: raise RuntimeError(t.stdout+t.stderr)
        presses,side,before,after=rows[0]
        if presses!=1 or side!='right' or after[0]-before[0]!=378 or before[1:]!=after[1:]:
            raise AssertionError(rows)
        print(json.dumps(dict(app=app,backend=backend,interaction=rows[0],host=t.stdout.strip())),flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('host',type=Path);p.add_argument('fonts',type=Path)
    p.add_argument('backend',choices=('roman','cairo','thorvg'));p.add_argument('--window',action='store_true')
    a=p.parse_args();run(a.host,a.fonts,a.backend,a.window)
