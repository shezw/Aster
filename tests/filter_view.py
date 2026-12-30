# Aster | A S T E R | 2026-11-20
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check grouped filter pixels, halo clipping, tile boundaries and CSSOM."""
from array import array
import argparse
import json
from pathlib import Path
from key_replay import write_keys
import subprocess
import sys
import tempfile


PAGE = """<!doctype html><meta charset=utf-8>
<style>
body { margin:0; background:white } div {position:absolute}
#shape {left:20px;top:20px;width:300px;height:100px;background:red;filter:blur(3px)}
#group {left:30px;top:170px;width:100px;height:70px;filter:opacity(50%)}
#group div {width:60px;height:60px;background:blue}
#nested {left:170px;top:170px;width:80px;height:70px;filter:invert(1)}
#nested div {width:80px;height:70px;background:red;filter:grayscale(1)}
#clip {left:360px;top:20px;width:80px;height:80px;overflow:hidden}
#clip div {left:60px;top:10px;width:30px;height:60px;background:blue;filter:blur(4px)}
#fixed {left:300px;top:170px;width:90px;height:70px;filter:brightness(0.5)}
#fixed div {position:fixed;left:10px;top:10px;width:50px;height:50px;background:lime}
#scaled {left:450px;top:160px;width:80px;height:60px;transform-origin:0 0;transform:scale(2);
         filter:invert(1) contrast(200%);background:blue}
#drop {left:50px;top:300px;width:25px;height:30px;background:red;color:teal;filter:drop-shadow(50px 0px) invert(1)}
#far {left:-100000px;top:400px;width:25px;height:30px;background:red;filter:drop-shadow(100500px 0 2px blue)}
#double {left:220px;top:300px;width:16px;height:16px;background:red;
         filter:drop-shadow(25px 0 lime) drop-shadow(0 25px blue)}
#rotated {left:680px;top:90px;width:60px;height:24px;transform-origin:0 0;
          transform:rotate(90deg);background:blue;filter:drop-shadow(16px 0 0 red) invert(1)}
#hidden {left:650px;top:290px;width:90px;height:80px;filter:invert(1);visibility:hidden}
#hidden input {width:75px;height:22px}
#hidden div {visibility:visible;top:40px;width:24px;height:20px;background:blue}
</style><div id=shape></div>
<div id=group><div></div><div style="left:35px"></div></div>
<div id=nested><div></div></div><div id=clip><div></div></div>
<div id=fixed><div></div></div><div id=scaled></div>
<div id=drop></div><div id=far></div><div id=double></div><div id=rotated></div>
<div id=hidden><input type=range><div></div></div>
<script>
function check(v,label){if(!v)throw Error(label)}
check(CSS.supports('filter','blur(0) opacity(50%)'),'supported chain');
check(!CSS.supports('filter','blur(-1px)') && !CSS.supports('filter','unknown(2)'),'invalid functions');
const shape=document.getElementById('shape'), scaled=document.getElementById('scaled');
check(getComputedStyle(shape).filter==='blur(3px)','computed length');
check(getComputedStyle(scaled).filter==='invert(1) contrast(2)','computed chain');
check(!CSS.supports('filter','drop-shadow()') && !CSS.supports('filter','drop-shadow(0 1px 2px 3px)'),'invalid drop shadow');
check(getComputedStyle(document.getElementById('drop')).filter==='drop-shadow(rgb(0, 128, 128) 50px 0px 0px) invert(1)','shadow computed color');
const f=document.querySelector('#fixed div').getBoundingClientRect();
check(f.left===310 && f.top===180,'filter establishes fixed containing block');
check(document.elementFromPoint(17,65)!==shape,'blur halo is outside hit area');
console.log('FILTER-VIEW-PASS');
</script>"""


def run(host, fonts, backend, window):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root/'index.html').write_text(PAGE)
        subprocess.run([sys.executable, str(Path(__file__).with_name('make_view_fixtures.py')),
                        str(root/'fixture'), str(root), str(fonts)], check=True)
        for name in ('app', 'app.astp'):
            pixels = root/'view.argb'
            command = [str(host.resolve()), '--app', str(root/'fixture'/name), '--frames', '2',
                       '--backend', backend, '--dump', str(pixels)]
            if not window:
                command.append('--headless')
            trial = subprocess.run(command, capture_output=True, text=True, timeout=90)
            if trial.returncode or 'FILTER-VIEW-PASS' not in trial.stderr:
                raise RuntimeError(trial.stdout+trial.stderr)
            data = array('I')
            with pixels.open('rb') as stream:
                data.fromfile(stream, 800*480)
            def pixel(x, y):
                return data[y*800+x]
            def rgb(x, y, expected, tolerance=1):
                value = pixel(x,y)
                actual = [(value>>n)&255 for n in (16,8,0)]
                if any(abs(a-b)>tolerance for a,b in zip(actual,expected)):
                    raise AssertionError((backend, name, x, y, actual, expected))
            rgb(15,65,(255,238,238),7)
            rgb(20,65,(255,110,110),8)
            for x in range(35,306):
                rgb(x,65,(255,0,0))
                if abs((pixel(x,19)&255)-(pixel(50,19)&255))>1:
                    raise AssertionError(('vertical tile seam',x))
            rgb(45,195,(127,127,255));rgb(76,195,(127,127,255))
            rgb(205,200,(201,201,201))
            rgb(322,198,(0,128,0));rgb(500,200,(255,255,0))
            rgb(60,310,(0,255,255));rgb(110,310,(255,127,127));rgb(512,413,(0,0,255))
            rgb(223,303,(255,0,0));rgb(248,303,(0,255,0));rgb(248,328,(0,0,255))
            rgb(667,102,(255,255,0));rgb(667,157,(0,255,255));rgb(688,105,(255,255,255))
            rgb(660,340,(255,255,0))
            if any(pixel(x,y)!=0xffffffff for y in range(290,315) for x in range(650,728)):
                raise AssertionError('hidden input painted inside filter')
            rgb(441,60,(255,255,255))
            if not 5 < ((pixel(416,60)>>16)&255) < 251:
                raise AssertionError('clipped child blur lost its halo')
            print(json.dumps(dict(backend=backend, app=name, host=trial.stdout.strip())))
        if window:
            interactive(host, fonts, backend, root)


def interactive(host, fonts, backend, root):
    tests = Path(__file__).resolve().parent
    demo = (tests.parent/'examples/filter-view/index.html').read_text()
    probe = """<script>
let trusted=[];
for (const type of ['input','click']) document.addEventListener(type,e=>{
    if (e.isTrusted) trusted.push(e.type+' '+e.target.id);
});
document.addEventListener('keydown',e=>{if(e.key==='F12')
    console.log('FILTER-INPUT='+JSON.stringify([find('reading').textContent,
        getComputedStyle(find('soft')).filter, getComputedStyle(find('ink')).filter,
        CSS.supports('backdrop-filter','blur(0)') ? getComputedStyle(find('lens')).backdropFilter : 'off', trusted]));
});
</script>"""
    (root/'index.html').write_text(demo + probe)
    subprocess.run([sys.executable,str(tests/'make_view_fixtures.py'),str(root/'fixture'),
                    str(root),str(fonts)],check=True)
    replay = root/'input.ainp'
    write_keys(replay, ('Tab','End','Tab','Enter','F12'))
    expected = ['10 px','blur(10px)','none','blur(10px)',['input radius','click colors']]
    for name in ('app','app.astp'):
        trial = subprocess.run([str(host.resolve()),'--app',str(root/'fixture'/name),
                                '--backend',backend,'--frames','15','--replay',str(replay)],
                               capture_output=True,text=True,timeout=90)
        seen = [json.loads(line.removeprefix('FILTER-INPUT=')) for line in trial.stderr.splitlines()
                if line.startswith('FILTER-INPUT=')]
        if trial.returncode or 'video=headless' in trial.stdout or (seen != [expected] and seen != [[*expected[:3],'off',expected[4]]]):
            raise RuntimeError(f'{name} {backend} {trial.stdout} {trial.stderr}')
        print(json.dumps(dict(backend=backend,app=name,events=seen[0],host=trial.stdout.strip())))


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('host',type=Path);p.add_argument('fonts',type=Path)
    p.add_argument('backend',choices=('roman','cairo','thorvg'));p.add_argument('--window',action='store_true')
    a=p.parse_args()
    run(a.host,a.fonts,a.backend,a.window)
