# Aster | Rendered observer-driven variant change | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Click the swatch in the actual player window; verify both render and selection."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from govuk_task import packet

HTML = """<!doctype html><meta charset=utf-8><title>Sand</title>
<style>
body{margin:0;background:#fff;color:#202830;font:18px sans-serif}
h1{position:absolute;left:16px;top:12px;margin:0;font-size:22px}
#item{position:absolute;top:58px;left:16px;width:280px;height:74px;background:#c19a6b}
#select{position:absolute;top:152px;left:16px;width:180px;height:50px}
#item[data-painted=blue]{background:#3976b7}
</style><h1 id=label>Shade: Sand</h1><div id=item></div><button id=select>Choose blue</button>
<script>
const item=document.getElementById('item'),label=document.getElementById('label');
new MutationObserver(([change])=>{
  item.setAttribute('data-painted',change.target.getAttribute('data-shade'));
  label.textContent='Shade: Blue';
  document.title='Blue';
}).observe(item,{attributeFilter:['data-shade']});
document.getElementById('select').addEventListener('click',()=>item.setAttribute('data-shade','blue'));
</script>"""


def main():
    from PIL import Image
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('binary','fonts','output'):
        p.add_argument(name,type=Path)
    p.add_argument('--backend',choices=('roman','cairo','thorvg'),required=True)
    args=p.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    results=[]
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        for font in args.fonts.iterdir():
            if font.suffix in ('.ttf','.otf'): shutil.copy(font,root)
        (root/'index.html').write_text(HTML)
        replay=root/'action.ainp'
        replay.write_bytes(packet(1,60,175,0)+packet(0,60,175,300)+packet(2,60,175,390))
        for name,color in [('Sand',(193,154,107)),('Blue',(57,118,183))]:
            raw=root/'frame.argb'
            cmd=[str(args.binary),'--app',tmp,'--backend',args.backend,'--viewport','320x224',
                 '--budget-mib','unlimited','--trace-navigation','--run-ms','850','--dump',str(raw)]
            if name=='Blue': cmd.extend(['--timed-replay',str(replay)])
            run=subprocess.run(cmd,capture_output=True,text=True,timeout=30,check=True)
            log=run.stdout+run.stderr
            frame=Image.frombytes('RGBA',(320,224),raw.read_bytes(),'raw','BGRA').convert('RGB')
            frame.save(args.output/(name+'.png'))
            title=re.search(r'^document nodes=.* title=(.*)$',log,re.M)
            inside=frame.crop((20,62,288,124))
            passed=bool(title and title[1]==name and inside.getcolors(1)==[(inside.width*inside.height,color)]
                        and 'exceptions=0' in log)
            results.append(dict(state=name,title=title[1] if title else None,
                                pixel=frame.getpixel((150,95)),passed=passed))
    (args.output/'states.json').write_text(json.dumps(results,indent=2)+'\n')
    return 0 if all(r['passed'] for r in results) else 1


if __name__=='__main__':
    raise SystemExit(main())
