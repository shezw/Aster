# Aster | A S T E R | 2026-11-20
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise backdrop capture using independent reference colors and blur edges."""
from array import array
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

PAGE = """<!doctype html><style>
html,body{margin:0;background:white}div{position:absolute}
#base{width:760px;height:425px;background:red}
#glass{left:25px;top:25px;width:175px;height:100px;border-radius:18px;backdrop-filter:invert(1)}
#glass b{display:block;width:25px;height:25px;background:blue}
#late{left:120px;top:40px;width:25px;height:25px;background:orange}
#stripe{left:340px;top:20px;width:70px;height:90px;background:blue}
#blur{left:280px;top:20px;width:130px;height:90px;backdrop-filter:blur(4px)}
#isolated{left:20px;top:175px;width:120px;height:75px;opacity:.5}
#isolated b{display:block;width:60px;height:75px;background:blue}
#isolated div{left:20px;top:10px;width:90px;height:40px;backdrop-filter:invert(1)}
#tilt{left:600px;top:35px;transform-origin:0 0;transform:rotate(90deg);width:120px;height:45px;backdrop-filter:invert(1)}
#both{left:210px;top:160px;width:100px;height:65px;backdrop-filter:invert(1);filter:grayscale(1)}
#nested{left:370px;top:160px;width:110px;height:80px;backdrop-filter:invert(1)}
#nested div{left:20px;top:15px;width:45px;height:38px;backdrop-filter:invert(1)}
#hidden{left:580px;top:190px;width:70px;height:45px;backdrop-filter:invert(1);visibility:hidden}
#cut{left:680px;top:170px;width:40px;height:65px;overflow:hidden}
#cut div{width:60px;height:65px;backdrop-filter:invert(1)}
#island{left:40px;top:280px;width:140px;height:72px;opacity:.8}
#island b{display:block;width:40px;height:50px;background:blue}
#island div{left:20px;top:0;width:100px;height:60px;
            backdrop-filter:drop-shadow(44px 0 lime) blur(1px)}
</style>
<div id=base></div><div id=glass><b></b></div><div id=late></div><div id=stripe></div><div id=blur></div>
<div id=isolated><b></b><div></div></div><div id=tilt></div><div id=both></div>
<div id=nested><div></div></div><div id=hidden></div><div id=cut><div></div></div>
<div id=island><b></b><div></div></div>
<script>
if(!CSS.supports('backdrop-filter','blur(4px) brightness(1)') ||
   !CSS.supports('backdrop-filter','drop-shadow(1px 2px blue)') ||
   getComputedStyle(document.getElementById('glass')).backdropFilter!=='invert(1)')
   throw Error('backdrop CSSOM');
console.log('BACKDROP-PASS');
</script>
"""


def run(host, fonts, backend, window):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root/'index.html').write_text(PAGE)
        subprocess.run([sys.executable, str(Path(__file__).with_name('make_view_fixtures.py')),
                        str(root/'fixture'), str(root), str(fonts)], check=True)
        for name in ('app', 'app.astp'):
            path = root/'frame.argb'
            args = [str(host.resolve()), '--backend', backend,'--app',str(root/'fixture'/name),
                    '--frames','2','--dump',str(path)]
            if not window:
                args.append('--headless')
            trial = subprocess.run(args,capture_output=True,text=True,timeout=90)
            if trial.returncode or 'BACKDROP-PASS' not in trial.stderr or 'exceptions=0' not in trial.stdout:
                raise RuntimeError(trial.stdout+trial.stderr)
            pixels=array('I',path.read_bytes())
            def rgb(x,y):
                p=pixels[y*800+x]
                return tuple((p>>s)&255 for s in (16,8,0))
            red,cyan,blue,yellow=(255,0,0),(0,255,255),(0,0,255),(255,255,0)
            cases = [(60,60,cyan),(28,30,blue),(26,124,red),(131,48,(255,165,0)),
                     (280,58,red),(408,58,blue),(560,75,cyan),(610,75,red),
                     (50,203,(255,128,0)),(104,203,red),(245,180,(201,201,201)),
                     (380,168,cyan),(405,185,red),(590,205,red),(702,195,cyan),(725,195,red),
                     (68,300,(51,0,204)),(112,300,(51,204,0)),(92,300,red)]
            for x,y,want in cases:
                seen=rgb(x,y)
                if max(abs(a-b) for a,b in zip(seen,want))>2:
                    raise AssertionError((name,backend,x,y,seen,want))
            a,b=rgb(338,60),rgb(341,60)
            if not (255>a[0]>130>b[0]>0 and 0<a[2]<130<b[2]<255 and a[1]==b[1]==0):
                raise AssertionError(('blur transition',a,b))
            print(json.dumps(dict(app=name,backend=backend,host=trial.stdout.strip())))


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('host',type=Path);p.add_argument('fonts',type=Path)
    p.add_argument('backend',choices=('roman','cairo','thorvg'));p.add_argument('--window',action='store_true')
    a=p.parse_args();run(a.host,a.fonts,a.backend,a.window)
