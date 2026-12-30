# Aster | Sticky section headings | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay section handoff, stacking and pointer hits in one scrolling window."""
import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from PIL import Image
from effects import run

MARKUP = """
<style>
#pane{width:220px;height:88px;overflow:auto;scrollbar-width:none;position:relative}
#pane section{height:110px;position:relative;background:#e8e7df}
.heading{position:sticky;top:0;height:24px;background:#38769c}
#second{background:#40925e}
#front,.inside{position:absolute;left:65px;width:30px;height:14px}
.inside{top:0;z-index:999;background:#38769c}
#front{top:62px;z-index:2;background:#d67933}
</style>
<div id="pane"><section><div class="heading" id="first">A<i class="inside"></i></div>
<div id="front"></div></section><section><div class="heading" id="second">B</div></section>
<section></section></div><script>
by('pane').addEventListener('click',event=>{
 const hit=event.target.closest('[id]');
 note(hit.id,[by('pane').scrollTop,Math.round(hit.getBoundingClientRect().top)]);
});
</script>
"""
BLUE=(56,118,156)
GREEN=(64,146,94)
ORANGE=(214,121,51)
PAPER=(232,231,223)
STATES={
    'initial':[BLUE,BLUE,PAPER],
    'pinned':[BLUE,ORANGE,PAPER],
    'handoff':[BLUE,BLUE,GREEN],
    'second':[GREEN,GREEN,PAPER],
    'reverse':[BLUE,BLUE,PAPER],
}
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=('roman','cairo','thorvg','blink','webkit'))
    p.add_argument('binary',type=Path);p.add_argument('out',type=Path)
    for key in ('fonts','regular','bold'):p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--headless',action='store_true')
    args=p.parse_args();args.binary=args.binary.resolve();args.motion=args.inject=False
    actions=[(0,'move',355,240),(550,'wheel',100,61,62),
             (950,'down',43,18),(995,'up',43,18),(1180,'down',86,18),(1225,'up',86,18),
             (1450,'wheel',100,61,36),(1850,'wheel',100,61,34),
             (2190,'down',43,18),(2240,'up',43,18),(2500,'wheel',100,61,-132)]
    shots=[(330,'initial'),(850,'pinned'),(1730,'handoff'),(2120,'second'),(2820,'reverse')]
    with TemporaryDirectory() as td:
        root=Path(td);app=root/'app';app.mkdir();run.assets(app,args)
        result=run.run(args,app,root,22,MARKUP,(800,480),(actions,shots))
    samples={}
    for name in STATES:
        im=Image.open(args.out/'22-800'/(name+'.png')).convert('RGB')
        samples[name]=[im.getpixel(pos) for pos in ((42,16),(87,16),(42,40))]
    expected=[['first',[62,12]],['front',[62,12]],['second',[132,12]]]
    passed=samples==STATES and result['observed']['events']==expected and not result['page_errors']
    record=dict(passed=passed,pixels=samples,expected_pixels=STATES,expected_hits=expected,**result)
    (args.out/'results.json').write_text(json.dumps(record,indent=2)+'\n')
    print('PASS' if passed else 'FAIL',args.engine,result['observed']['events'],samples)
    return 0 if passed else 1

if __name__=='__main__':
    raise SystemExit(main())
