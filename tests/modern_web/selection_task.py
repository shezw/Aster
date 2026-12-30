# Aster | Document selection under native window input | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay reading gestures and compare the selected text and author-highlighted pixels."""
import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from PIL import Image
from effects import run as effects
from effects.assess import selection_pixels

PASSAGE = """<style>
:root {--ink:#345f86}
:root::selection {background-color:var(--ink);color:white}
#article {font:20px/32px Latin;white-space:pre;width:250px}
</style><p id="article">Line A
Line B</p>"""
BIDI = effects.cases()[25][1]


def gestures(start, finish):
    return ([(0,'move',355,240),(440,'down',*start),(740,'drag',*finish),(1150,'up',*finish)],
            [(310,'initial'),(1020,'drag'),(1480,'final')])


def run_cases(args):
    runs = [
        ('bidi-forward', BIDI, (19,30),(179,30),'Gate 4 باب رقم 12','#5a86b6'),
        ('bidi-digit-edge', BIDI, (19,30),(110,30),'Gate 4 باب رقم 12','#5a86b6'),
        ('bidi-reverse', BIDI, (179,30),(19,30),'Gate 4 باب رقم 12','#5a86b6'),
        ('article-forward', PASSAGE, (12,26),(180,60),'Line A\nLine B','#345f86'),
        ('article-reverse', PASSAGE, (180,60),(12,26),'Line A\nLine B','#345f86'),
        ('cancel-mousedown', PASSAGE + "<script>by('article').addEventListener('mousedown', e=>e.preventDefault())</script>",
         (12,26),(180,60),'','#345f86'),
        ('cancel-selectstart', PASSAGE + "<script>document.addEventListener('selectstart', e=>e.preventDefault())</script>",
         (12,26),(180,60),'','#345f86')
    ]
    results={}
    with TemporaryDirectory() as temp:
        root=Path(temp);app=root/'app';app.mkdir();effects.assets(app,args)
        for slug,markup,start,finish,expected,color in runs:
            args.out=args.output/slug
            observed=effects.run(args,app,root,25,markup,(800,480),gestures(start,finish))
            prefix=args.out/'25-800'
            def rgb(stage):
                with Image.open(prefix/(stage+'.png')) as im:return im.convert('RGB')
            initial=rgb('initial')
            key=tuple(bytes.fromhex(color[1:]))
            lines=([(12,12,179,52)] if slug.startswith('bidi') else
                   [(12,12,74,44),(12,44,69,76)] if slug.startswith('article') else [])
            stages={stage:selection_pixels(initial,rgb(stage),key,lines) for stage in ('drag','final')}
            actual=observed['observed']['selection']
            result=dict(text=actual,logical_pass=actual==expected,stages=stages,
                        pixels_pass=all(s['passed'] for s in stages.values()),
                        host_errors=observed['page_errors'])
            results[slug]=result
    args.output.mkdir(parents=True,exist_ok=True)
    (args.output/'results.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
    print(json.dumps({k:[v['logical_pass'],v['pixels_pass']] for k,v in results.items()}))
    return any(not r['logical_pass'] or not r['pixels_pass'] or r['host_errors'] for r in results.values())


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine',choices=('roman','cairo','thorvg','blink','webkit'))
    parser.add_argument('binary',type=Path);parser.add_argument('output',type=Path)
    for arg in ('fonts','regular','bold'):parser.add_argument('--'+arg,type=Path,required=True)
    parser.add_argument('--headless',action='store_true')
    args=parser.parse_args();args.binary=args.binary.resolve()
    args.motion=False;args.inject=False
    raise SystemExit(run_cases(args))
