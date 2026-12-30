# Aster | Native dialog window interaction checks | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check visible top-layer stacking, modality, close requests and the focus return path."""
import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from PIL import Image
from effects import run

MARKUP = """
<style>
button{width:88px;height:32px;margin:0;padding:0}
#entry,#background{position:fixed;top:8px;left:8px}
#background{left:220px}
#blocker{position:fixed;left:151px;top:105px;width:18px;height:15px;background:#994420;z-index:2147483647}
#clip{width:5px;height:5px;overflow:hidden;transform:translate(180px,80px);opacity:.3}
dialog{box-sizing:border-box;position:fixed;inset:auto;left:36px;top:48px;margin:0;
width:156px;height:80px;padding:0;border:0;background:#338866}
dialog#inner{left:76px;top:60px;background:#8752af}
dialog::backdrop{background:rgba(48,60,76,.25)}
dialog#inner::backdrop{background:transparent}
</style>
<button id="entry">Open</button><button id="background">Behind</button><div id="blocker"></div>
<div id="clip"><dialog id="outer"><button id="child" autofocus>More</button></dialog></div>
<dialog id="inner"><form method="dialog"><button id="accept" value="accepted">Accept</button></form></dialog>
<script>
const outer=by('outer'),inner=by('inner');
window.addEventListener('load',()=>by('entry').focus());
by('entry').onclick=()=>{outer.showModal();note('open',document.activeElement.id)};
by('background').onclick=()=>note('leak');
by('child').onclick=()=>{inner.showModal();note('inner',document.activeElement.id)};
inner.onclose=()=>note('inner-close',[inner.returnValue,document.activeElement.id]);
outer.onclose=()=>note('outer-close',document.activeElement.id);
</script>
"""


def clicks(*actions):
    output=[(0,'move',355,240)]
    for t,*action in actions:
        if isinstance(action[0],str):
            output.append((t,'key',action[0]))
        else:
            output.extend([(t,'down',*action),(t+55,'up',*action)])
    return output


def variants():
    shared=dict(initial='clear',open='outer')
    return [
        ('nested-form', '', clicks((600,'Enter'),(1050,247,24),(1370,57,64),
             (1810,103,74),(2250,'Escape'),(2650,'Enter')),
         [(250,'initial'),(900,'open'),(1250,'blocked'),(1650,'stacked'),(2090,'returned'),(2490,'closed'),(2910,'again')],
         {**shared,'blocked':'outer','stacked':'inner','returned':'outer',
          'closed':'clear','again':'outer'},
         [['open','child'],['inner','accept'],['inner-close',['accepted','child']],['outer-close','entry'],['open','child']]),
        ('cancel-and-restore', """<script>let firstCancel=true;outer.addEventListener('cancel',e=>{note('cancel',e.cancelable);
        if(firstCancel){firstCancel=false;e.preventDefault()}});</script>""",
         clicks((600,'Enter'),(1000,'Escape'),(1440,'Escape'),(1860,'Enter')),
         [(250,'initial'),(850,'open'),(1250,'vetoed'),(1670,'closed'),(2110,'again')],
         {**shared,'vetoed':'outer','closed':'clear','again':'outer'},
         [['open','child'],['cancel',True],['cancel',False],['outer-close','entry'],['open','child']]),
        ('light-dismiss', """<script>outer.setAttribute('closedby','any');</script>""",
         clicks((600,'Enter'),(1050,247,24),(1550,247,24)),
         [(250,'initial'),(850,'open'),(1300,'dismissed'),(1810,'active-background')],
         {**shared,'dismissed':'clear','active-background':'clear'},
         [['open','child'],['outer-close','entry'],['leak','']])
    ]


def paint(path,stage):
    # The same point lies under an opaque high-z paint before opening, inside the
    # clipped ancestor's lifted dialog, and under the second dialog when stacked.
    # Sample below the buttons as well so text rasterization is irrelevant.
    with Image.open(path) as img:
        im=img.convert('RGB')
        samples=[im.getpixel(p) for p in [(165,114),(225,105),(315,145)]]
    expected={'clear':[(153,68,32),(255,255,255),(255,255,255)],'outer':[(51,136,102),(203,206,210),(203,206,210)],
              'inner':[(135,82,175),(135,82,175),(203,206,210)]}[stage]
    return samples,all(max(abs(a-b) for a,b in zip(actual,ref))<=2 for actual,ref in zip(samples,expected))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=('roman','cairo','thorvg','blink','webkit'))
    p.add_argument('binary',type=Path);p.add_argument('output',type=Path)
    for flag in ('fonts','regular','bold'):p.add_argument('--'+flag,type=Path,required=True)
    p.add_argument('--headless',action='store_true')
    args=p.parse_args();args.binary=args.binary.resolve();args.motion=args.inject=False
    results={}
    with TemporaryDirectory() as td:
        root=Path(td);app=root/'app';app.mkdir();run.assets(app,args)
        for name,addition,actions,shots,colors,events in variants():
            args.out=args.output/name
            replay=run.run(args,app,root,27,MARKUP+addition,(800,480),(actions,shots))
            frames={s:paint(args.out/'27-800'/(s+'.png'),state) for s,state in colors.items()}
            observed=replay['observed']['events']
            results[name]=dict(expected=events,observed=observed,frames=frames,
                               passed=observed==events and all(ok for _,ok in frames.values()) and not replay['page_errors'],
                               errors=replay['page_errors'])
    (args.output/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    print({k:r['passed'] for k,r in results.items()})
    return any(not row['passed'] for row in results.values())


if __name__=='__main__':
    raise SystemExit(main())
