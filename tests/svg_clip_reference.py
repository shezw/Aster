#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Referenced SVG clipping through native pages and browser SVG image output.
Independent silhouettes, clip rules, transforms, references and degenerate cases.
"""
import svg_use_reference as witness
import json
from pathlib import Path
import sys

RECT='<rect x="10" y="10" width="100" height="60" fill="#ca482b" clip-path="url(#clip)"/>'
def case(name,children,attrs='',shape=RECT,extra=''):
    return name,f'<defs>{extra}<clipPath id="clip" {attrs}>{children}</clipPath></defs>{shape}'
witness.CASES=[
    case('rectangle','<rect x="20" y="20" width="60" height="40"/>'),
    case('circle','<circle cx="60" cy="40" r="28"/>'),
    case('bbox','<circle cx=".5" cy=".5" r=".45"/>','clipPathUnits="objectBoundingBox"'),
    case('bbox-percent','<rect x="10%" y="20%" width="70%" height="50%"/>','clipPathUnits="objectBoundingBox"'),
    case('group-bbox','<rect width=".5" height="1"/>','clipPathUnits="objectBoundingBox"',shape='<g clip-path="url(#clip)"><rect x="10" y="10" width="40" height="30" fill="red"/><rect x="70" y="40" width="40" height="30" fill="blue"/></g>'),
    case('union','<circle cx="40" cy="40" r="25"/><circle cx="75" cy="40" r="25"/>'),
    case('opposite-winding','<path d="M15 15H70V60H15Z"/><path d="M50 25V65H105V25Z"/>'),
    case('evenodd','<path d="M15 15H105V65H15Z M35 25H85V55H35Z" clip-rule="evenodd"/>'),
    case('mixed-rules','<path d="M15 15H105V65H15Z M35 25H85V55H35Z" clip-rule="evenodd"/><circle cx="60" cy="40" r="10"/>'),
    case('inherited-rule','<path d="M15 15H105V65H15Z M35 25H85V55H35Z"/>','clip-rule="evenodd"'),
    case('referencer-rule-ignored','<path d="M15 15H105V65H15Z M35 25H85V55H35Z"/>',shape=RECT.replace('fill="','clip-rule="evenodd" fill="')),
    case('clip-transform','<rect x="20" y="20" width="65" height="40"/>','transform="rotate(20 60 40)"'),
    case('child-transform','<rect x="20" y="20" width="65" height="40" transform="rotate(20 60 40)"/>'),
    case('referencer-transform','<rect x="20" y="20" width="65" height="40"/>',shape=RECT.replace('fill="','transform="rotate(15 60 40)" fill="')),
    case('clip-css-transform','<rect x="20" y="20" width="65" height="40"/>','transform="scale(.5)" style="transform:translate(10px,5px)"'),
    case('hidden-definition','<rect x="20" y="20" width="65" height="40"/>','display="none"'),
    case('hidden-children','<rect x="15" y="15" width="40" height="50" display="none"/><rect x="65" y="15" width="40" height="50" visibility="hidden"/>'),
    case('paint-ignored','<rect x="20" y="20" width="65" height="40" fill="none" stroke="blue" stroke-width="30" opacity="0"/>'),
    case('clip-intersection','<rect x="15" y="15" width="90" height="50"/>','clip-path="url(#other)"',extra='<clipPath id="other"><circle cx="60" cy="40" r="28"/></clipPath>'),
    case('child-intersection','<rect x="15" y="15" width="90" height="50" clip-path="url(#other)"/><rect x="95" y="25" width="15" height="25"/>',extra='<clipPath id="other"><circle cx="60" cy="40" r="28"/></clipPath>'),
    case('ancestor-intersection','<circle cx="60" cy="40" r="28"/>',shape='<g clip-path="url(#other)">'+RECT+'</g>',extra='<clipPath id="other"><rect x="20" y="15" width="55" height="50"/></clipPath>'),
    case('use-direct','<use href="#shape" x="10" y="5"/>',extra='<rect id="shape" x="15" y="15" width="65" height="40"/>'),
    case('use-indirect','<use href="#group"/>',extra='<g id="group"><rect x="15" y="15" width="65" height="40"/></g>'),
    case('use-clipped','<circle cx="60" cy="40" r="28"/>',shape='<use href="#shape" clip-path="url(#clip)"/>',extra='<rect id="shape" x="10" y="10" width="100" height="60" fill="#ca482b"/>'),
    case('missing-reference','',shape=RECT.replace('#clip','#missing')),
    case('wrong-reference','',shape=RECT.replace('#clip','#wrong'),extra='<rect id="wrong" width="20" height="20"/>'),
    case('empty',''),
    case('self-reference','<circle cx="60" cy="40" r="28"/>','clip-path="url(#clip)"'),
    case('zero-bbox','<rect width="1" height="1"/>','clipPathUnits="objectBoundingBox"',shape='<line x1="60" y1="10" x2="60" y2="70" stroke="blue" stroke-width="20" clip-path="url(#clip)"/>'),
    case('nested-viewport','<circle cx="30" cy="20" r="18"/>',shape='<svg x="10" y="10" width="100" height="60" viewBox="0 0 60 40" clip-path="url(#clip)"><rect width="60" height="40" fill="#ca482b"/></svg>'),
    case('cycle-indirect','<rect x="10" y="10" width="80" height="60"/>','clip-path="url(#other)"',extra='<clipPath id="other" clip-path="url(#clip)"><circle cx="60" cy="40" r="28"/></clipPath>'),
    case('cycle-child','<rect x="20" y="20" width="65" height="40" clip-path="url(#clip)"/>'),
    case('use-rule','<use href="#shape" clip-rule="evenodd"/>',extra='<path id="shape" d="M15 15H105V65H15Z M35 25H85V55H35Z"/>'),
    case('use-hidden','<use href="#shape" visibility="hidden"/>',extra='<rect id="shape" x="15" y="15" width="65" height="40"/>'),
    case('use-visibility-override','<use href="#shape" visibility="hidden"/>',extra='<rect id="shape" x="15" y="15" width="65" height="40" visibility="visible"/>'),
    case('use-own-clip','<use href="#shape" x="10" y="5" clip-path="url(#other)"/>',extra='<rect id="shape" x="15" y="15" width="65" height="40"/><clipPath id="other"><rect x="20" y="20" width="40" height="30"/></clipPath>'),
    case('definition-style','<rect class="silhouette" x="20" y="20" width="65" height="40"/>',extra='<style>clipPath .silhouette{transform:translate(8px,3px)}</style>'),
    case('bbox-transform','<rect x=".1" y=".2" width=".7" height=".5"/>','clipPathUnits="objectBoundingBox" transform="translate(.1 .1)"'),
    case('clip-fillbox','<rect x="20" y="20" width="65" height="40"/>','style="transform-box:fill-box;transform-origin:100% 100%;transform:scale(.7)"'),
    case('singular','<rect x="20" y="20" width="65" height="40"/>','transform="scale(0)"'),
    case('disjoint','<rect x="10" y="10" width="30" height="30"/>','clip-path="url(#other)"',extra='<clipPath id="other"><rect x="70" y="20" width="30" height="30"/></clipPath>'),
    case('open-line','<line x1="10" y1="10" x2="100" y2="60" stroke-width="40"/>'),
    case('partial-path','<path d="M20 20H80V60H20Z Lbad"/>'),
    case('nested-opacity','<circle cx="40" cy="40" r="25"/><circle cx="75" cy="40" r="25"/>',shape='<g opacity=".5">'+RECT+'<rect x="40" y="30" width="50" height="40" fill="blue" clip-path="url(#clip)"/></g>'),
    case('use-indirect-sibling','<rect x="10" y="10" width="20" height="30"/><use href="#group"/>',extra='<g id="group"><rect x="15" y="15" width="65" height="40"/></g>'),
    case('definition-viewport','',shape='<svg width="60" height="40"><defs><clipPath id="other"><rect width="50%" height="50%"/></clipPath></defs></svg>'+RECT.replace('#clip','#other')),
    case('cycle-sibling','<rect x="20" y="20" width="30" height="40" clip-path="url(#clip)"/><rect x="60" y="20" width="50" height="40" clip-path="url(#other)"/>',extra='<clipPath id="other"><rect x="70" y="10" width="20" height="60"/></clipPath>'),
]
witness.ORACLES={
    # CSS Masking 6.1: display does not disable a referenced clipPath;
    # indirect use invalidates the whole clip. Captured engines differ.
    'hidden-definition': ('<rect x="20" y="20" width="65" height="40" fill="#ca482b"/>',RECT.replace(' clip-path="url(#clip)"',''),('webkit','blink')),
    'use-indirect': (RECT.replace(' clip-path="url(#clip)"',''),'',('webkit','blink')),
    # SVG2 8.11 says to ignore object-bbox effects for zero-width/height
    # geometry. Both captured engines instead suppress the stroked line.
    'zero-bbox': ('<line x1="60" y1="10" x2="60" y2="70" stroke="blue" stroke-width="20"/>','',('webkit','blink')),
    'use-indirect-sibling': (RECT.replace(' clip-path="url(#clip)"',''),'<rect x="10" y="10" width="20" height="30" fill="#ca482b"/>',('webkit','blink')),
    'use-own-clip': ('<rect x="30" y="25" width="40" height="30" fill="#ca482b"/>','<rect x="25" y="20" width="65" height="40" fill="#ca482b"/>',('webkit',)),
    # CSS Transforms 6.4: this additional transform is in clip coordinates;
    # captured engines instead translate in the referencing object's units.
    'bbox-transform': ('<rect x="30" y="28" width="70" height="30" fill="#ca482b"/>','<rect x="20.1" y="22.1" width="70" height="30" fill="#ca482b"/>',('webkit','blink')),
    # CSS Transforms 5: clipPathUnits determines a clipPath reference box.
    'clip-fillbox': ('<rect x="50" y="38" width="45.5" height="28" fill="#ca482b"/>',{
        'webkit':'<rect x="14" y="14" width="45.5" height="28" fill="#ca482b"/>',
        'blink':'<rect x="39.5" y="32" width="45.5" height="28" fill="#ca482b"/>'},('webkit','blink')),
}
witness.__doc__=__doc__
def main():
    args=sys.argv[:];cases=witness.CASES[:];reports=[];result=0
    base=Path(args[args.index('--output')+1])
    for start in range(0,len(cases),30):
        part=f'part{start//30+1:02}';sys.argv=args[:]
        for option in ('--output','--references','--native-results'):
            if option in args:
                index=args.index(option)+1;sys.argv[index]=str(Path(args[index])/part)
        witness.CASES=cases[start:start+30];result |= witness.main()
        if '--native-only' not in args:
            report=json.loads((base/part/'comparison.json').read_text())
            for row in report['comparisons']:row['part']=part
            reports.extend(report['comparisons'])
    witness.CASES=cases;sys.argv=args
    if '--native-only' not in args:
        (base/'comparison.json').write_text(json.dumps({'passed':result==0,'comparisons':reports},indent=2))
    return result

if __name__=='__main__':raise SystemExit(main())
