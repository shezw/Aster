#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""SVG gradient author markup through native pages and actual browser images.
Uses the shared use witness harness; retains raw outputs and the same fixed
pixel tolerances. No computed-style freezing or implicit mismatch exclusions.
"""
import svg_use_reference as witness
import json
from pathlib import Path
import sys

STOPS='<stop offset="0" stop-color="#e14b28"/><stop offset="1" stop-color="#264cc7"/>'
RECT='<rect x="10" y="10" width="100" height="60" fill="url(#paint)"/>'

def case(name,kind='linearGradient',attrs='',stops=STOPS,shape=RECT,extra=''):
    return name,f'<defs>{extra}<{kind} id="paint" {attrs}>{stops}</{kind}></defs>{shape}'

witness.CASES=[
    case('linear-default'),
    case('linear-diagonal',attrs='x1="0" y1="0" x2="1" y2="1"'),
    case('linear-user',attrs='gradientUnits="userSpaceOnUse" x1="30" y1="10" x2="90" y2="60"'),
    case('linear-transform',attrs='gradientTransform="rotate(30 .5 .5)"'),
    case('linear-skew',attrs='gradientTransform="translate(.1 .1) skewX(20) scale(.8 .6)"'),
    case('linear-repeat',attrs='x1=".35" x2=".65" spreadMethod="repeat"'),
    case('linear-reflect',attrs='x1=".35" x2=".65" spreadMethod="reflect"'),
    case('radial-default','radialGradient'),
    case('radial-focus','radialGradient','fx="35%" fy="40%"'),
    case('radial-fr','radialGradient','fx="45%" fy="45%" fr="15%"'),
    case('radial-transform','radialGradient','gradientTransform="translate(.1 .05) scale(.8 1.3)"'),
    case('radial-repeat','radialGradient','r="25%" spreadMethod="repeat"'),
    case('radial-reflect','radialGradient','r="25%" spreadMethod="reflect"'),
    case('radial-user','radialGradient','gradientUnits="userSpaceOnUse" cx="45%" cy="55%" r="30%"'),
    case('alpha',stops='<stop offset="0" stop-color="red"/><stop offset="1" stop-color="transparent"/>'),
    case('stop-opacity',stops='<stop offset="0" stop-color="rgba(255,0,0,.4)" stop-opacity=".5"/><stop offset="1" stop-color="blue" stop-opacity=".7"/>',shape=RECT.replace('fill="','fill-opacity=".6" fill="')),
    case('stop-clamp',stops='<stop offset="-1" stop-color="red"/><stop offset=".7" stop-color="green"/><stop offset=".2" stop-color="blue"/><stop offset="2" stop-color="black"/>'),
    case('stop-duplicates',stops='<stop offset="0" stop-color="red"/><stop offset=".5" stop-color="red"/><stop offset=".5" stop-color="blue"/><stop offset="1" stop-color="blue"/>'),
    case('stop-css',stops='<style>.first{stop-color:green;stop-opacity:.8}</style><stop class="first" offset="0" stop-color="red"/><stop offset="1" style="stop-color:blue"/>'),
    case('empty',stops=''),case('single',stops='<stop offset=".5" stop-color="green"/>'),
    case('zero-linear',attrs='x1=".5" x2=".5"'),case('zero-radial','radialGradient','r="0"'),
    case('negative-radius','radialGradient','r="-1"'),
    case('zero-transform',attrs='gradientTransform="scale(0)"'),
    case('gradient-stroke',shape='<rect x="20" y="15" width="80" height="50" fill="none" stroke="url(#paint)" stroke-width="12"/>'),
    case('template',attrs='href="#base"',stops='',extra=f'<linearGradient id="base" x2="0" y2="1">{STOPS}</linearGradient>'),
    case('template-chain',attrs='href="#middle"',stops='',extra=f'<linearGradient id="base">{STOPS}</linearGradient><linearGradient id="middle" href="#base" x1=".2" x2=".8"/>'),
    case('template-color',attrs='href="#base" color="blue"',stops='',extra='<linearGradient id="base" color="red"><stop offset="0" stop-color="currentColor"/><stop offset="1" stop-color="white"/></linearGradient>'),
    case('template-cycle',attrs='href="#base"',extra='<linearGradient id="base" href="#paint"/>'),
    case('radial-outside','radialGradient','fx="1.2" fy=".5"'),
    case('radial-intersect','radialGradient','fx=".8" fy=".5" fr=".3"'),
    case('radial-disjoint','radialGradient','fx="1.3" fy=".5" fr=".15" spreadMethod="reflect"'),
    case('radial-reverse','radialGradient','fr=".8" r=".3"'),
    case('radial-identical','radialGradient','fr=".5" r=".5"'),
    case('radial-tangent','radialGradient','fx="1" fy=".5"'),
    case('radial-tangent-repeat','radialGradient','fx="1" fy=".5" spreadMethod="repeat"'),
    case('radial-near-tangent','radialGradient','fx=".99999" fy=".5" spreadMethod="repeat"'),
    case('radial-small','radialGradient','r=".01" spreadMethod="reflect"'),
    case('fallback-missing',shape=RECT.replace('url(#paint)','url(#missing) green')),
    case('template-siblings',attrs='href="#base" color="blue"',stops='',extra='<style>.fixtureStop:first-child{stop-color:currentColor}.fixtureStop+.fixtureStop{stop-color:green}</style><linearGradient id="base" color="red"><stop class="fixtureStop" offset="0"/><stop class="fixtureStop" offset="1"/></linearGradient>'),
    case('gradient-css-transform',attrs='gradientTransform="rotate(30 .5 .5)" style="transform:matrix(0,1,-1,0,1,0)"'),
    case('radial-tangent-outside','radialGradient','gradientUnits="userSpaceOnUse" cx="40" cy="40" r="20" fx="60" fy="40" spreadMethod="repeat"'),
    case('radial-tangent-outside-alpha','radialGradient','gradientUnits="userSpaceOnUse" cx="40" cy="40" r="20" fx="60" fy="40" spreadMethod="repeat"',stops='<stop offset="0" stop-color="red"/><stop offset="1" stop-color="blue" stop-opacity="0"/>'),
    case('radial-tangent-single','radialGradient','gradientUnits="userSpaceOnUse" cx="40" cy="40" r="20" fx="60" fy="40" spreadMethod="repeat"',stops='<stop offset=".5" stop-color="green" stop-opacity=".5"/>'),
]
# Keep the original comparisons. A divergence passes only when native output
# also matches the stated SVG2 result and the browser matches its explicit
# alternative. For WebKit's missing radial spread, Blink supplies the separate
# renderer oracle; this is recorded per row, never called WebKit agreement.
authored=dict(witness.CASES)
witness.ORACLES={
    'zero-linear': ('<rect x="10" y="10" width="100" height="60" fill="#264cc7"/>',
                    '<rect x="10" y="10" width="100" height="60" fill="#e14b28"/>',('webkit',)),
    'negative-radius': ('',{'webkit':case('oracle','radialGradient','r="1"')[1],
                            'blink':'<rect x="10" y="10" width="100" height="60" fill="#264cc7"/>'},('webkit','blink')),
    'template-color': (case('oracle',stops='<stop offset="0" stop-color="blue"/><stop offset="1" stop-color="white"/>')[1],
                       case('oracle',stops='<stop offset="0" stop-color="red"/><stop offset="1" stop-color="white"/>')[1],('webkit','blink')),
    'template-siblings': (case('oracle',stops='<stop offset="0" stop-color="blue"/><stop offset="1" stop-color="green"/>')[1],
                          case('oracle',stops='<stop offset="0" stop-color="red"/><stop offset="1" stop-color="green"/>')[1],('webkit','blink')),
    'radial-identical': ('','<rect x="10" y="10" width="100" height="60" fill="#264cc7"/><ellipse cx="60" cy="40" rx="50" ry="30" fill="#e14b28"/>',('webkit','blink')),
    'gradient-css-transform': (case('oracle',attrs='gradientTransform="matrix(0 1 -1 0 1 0)"')[1],
                               case('oracle',attrs='gradientTransform="rotate(30 .5 .5)"')[1],('webkit',)),
    'radial-tangent-single': ('<rect x="10" y="10" width="100" height="60" fill="rgba(0,128,0,.5)"/>',
                              '<rect x="10" y="10" width="50" height="60" fill="rgba(0,128,0,.5)"/>',('webkit','blink')),
}
for name in ('radial-repeat','radial-reflect','radial-disjoint','radial-tangent-repeat','radial-near-tangent','radial-small'):
    markup=authored[name]
    witness.ORACLES[name]=(markup,markup.replace('spreadMethod="repeat"','spreadMethod="pad"').replace('spreadMethod="reflect"','spreadMethod="pad"'),('webkit',),{'webkit':'blink'})
for name,color in (('radial-tangent-outside','rgb(132,76,120)'),('radial-tangent-outside-alpha','rgba(128,0,128,.5)')):
    markup=authored[name]
    # SVG2 14.2.3.2 specifies the offset-weighted average in this half-plane.
    # Neither captured browser applies it. The explicit rectangle supplies an
    # independent geometry/color witness; the rest uses Blink's repeat render.
    expected=markup+f'<rect x="60" y="10" width="50" height="60" fill="{color}"/>'
    legacy={'webkit':markup.replace('spreadMethod="repeat"','spreadMethod="pad"'),'blink':markup}
    witness.ORACLES[name]=(expected,legacy,('webkit','blink'),{'webkit':'blink'})
witness.__doc__=__doc__

def main():
    # Each fixed 800x480 witness holds at most 30 cells. Keep every case visible;
    # growing the suite must not silently compare blank off-screen rectangles.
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
