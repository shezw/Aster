# Aster | Scrollport CSSOM, layout and input replay | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory

from effects import run as effects


def main():
    parser = argparse.ArgumentParser(description='Compare scrollbar geometry and clipped-axis navigation')
    parser.add_argument('engine', choices=('roman','cairo','thorvg', 'blink', 'webkit'))
    parser.add_argument('binary', type=Path)
    parser.add_argument('out', type=Path)
    for name in ('fonts', 'regular', 'bold'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    args.host = 'meditation'
    args.inject = args.motion = False
    args.binary = args.binary.resolve()
    actions = [(0,'move',340,200)]
    for t,x,y in [(370,108,24),(550,250,24),(760,80,112),(935,199,104)]:
        actions.extend([(t,'down',x,y),(t+40,'up',x,y)])
    shots = [(240,'initial'),(1100,'clicked')]
    with TemporaryDirectory() as temp:
        root = Path(temp)
        app = root/'app'
        app.mkdir()
        effects.assets(app,args)
        row = effects.run(args,app,root,28,Path(__file__).with_suffix('.html').read_text(),(800,480),(actions,shots))
    events = row['observed']['events']
    data = {k:v for k,v in events if k!='click'}
    normal,free = data['layout']
    checks = {'layout': free==[150,0] and normal[1]==(24 if normal[0]<144 else 0)}
    expected = (['freeB'] if normal[1] else ['normalB','freeB']) + ['tools']
    checks['clicked'] = [v for k,v in events if k=='click']==expected
    checks['axes'] = []
    for x,y,cx,cy,left,top in data['axes']:
        def resolved(value):
            if value=='visible' and (x not in ('visible','clip') or y not in ('visible','clip')):
                return 'auto'
            return value
        ax,ay = resolved(x),resolved(y)
        if (cx,cy,left,top)!=(ax,ay,0 if ax in ('clip','visible') else 120,0 if ay in ('clip','visible') else 32):
            checks['axes'].append([x,y])
    valid = {'auto':'auto','stable':'stable','stable both-edges':'stable both-edges','both-edges stable':'stable both-edges'}
    checks['gutter'] = []
    for value,support,specified,computed,width in data['gutter']:
        canonical = valid.get(value,'')
        gap = 150-normal[0]
        expected_width = normal[0]-(gap if canonical=='stable both-edges' else 0)
        if (support,specified,computed,width)!=(bool(canonical),canonical,canonical or 'auto',expected_width):
            checks['gutter'].append(value)
    row['checks'] = checks
    row['passed'] = checks['layout'] and checks['clicked'] and not (row['page_errors'] or checks['axes'] or checks['gutter'])
    (args.out/'result.json').write_text(json.dumps(row,indent=2)+'\n')
    print(args.engine, data['layout'], checks, flush=True)
    return int(not row['passed'])


if __name__=='__main__':
    raise SystemExit(main())
