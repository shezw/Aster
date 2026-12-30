# Aster | Verify the item hit after scrolling a nested list to its boundary | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image

from effects import run as effects


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=('roman','cairo','thorvg', 'blink', 'webkit'))
    parser.add_argument('binary', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--fonts', type=Path, required=True)
    parser.add_argument('--regular', type=Path, required=True)
    parser.add_argument('--bold', type=Path, required=True)
    args = parser.parse_args()
    args.binary = args.binary.resolve()
    args.inject = args.motion = args.headless = False
    args.output.mkdir(parents=True, exist_ok=True)
    template = Path(__file__).with_suffix('.html').read_text()
    actions = [(0,'move',355,240), (500,'wheel',65,55,72), (1550,'wheel',65,55,80),
               (2440,'down',65,63), (2505,'up',65,63)]
    shots = [(370,'initial'), (1270,'last-row'), (2150,'boundary'), (2860,'clicked')]
    results = {}
    with TemporaryDirectory() as temp:
        root = Path(temp)
        app = root/'app'
        app.mkdir()
        effects.assets(app,args)
        for policy in ('auto','contain','none','none auto','auto contain'):
            args.out = args.output/policy.replace(' ','-')
            row = effects.run(args,app,root,28,template.replace('VAR_POLICY',policy),(800,480),(actions,shots))
            controls = row['observed']['controls']
            isolated = policy.split()[-1] in ('none','contain')
            expected_pixel = (211,175,121) if isolated else (177,189,206)
            colors = []
            for _, phase in shots:
                with Image.open(args.out/'28-800'/(phase+'.png')) as img:
                    colors.append(img.convert('RGB').getpixel((65,63)))
            row['click_point_rgb'] = colors
            pixels_match = colors == [(166,204,193), (211,175,121), expected_pixel, expected_pixel]
            row['passed'] = (pixels_match and not row['page_errors'] and controls['pane']==72
                             and controls['outer']==(0 if isolated else 80)
                             and controls['status']==('four' if isolated else 'outside'))
            results[policy] = row
            print(policy, controls, row['passed'], flush=True)
        # Exercise the original frozen two-scroll sequence, then click the
        # small visible strip of the last row. The copy preserves both inputs.
        _, original = effects.cases()[28]
        probe = """<script>
          by('pane').addEventListener('click',e=>note('row',e.target.textContent));
          setTimeout(()=>note('widths',[by('pane').offsetWidth,by('pane').clientWidth,
            by('inner-end').getBoundingClientRect().width].join(',')),1200);
        </script>"""
        actions, shots = effects.scenario(28)
        actions.extend([(1600,'down',50,17),(1665,'up',50,17)])
        shots.append((2040,'after-hit'))
        for name,style in [('original',''),('without-scrollbar-width','<style>*{scrollbar-width:none}</style>')]:
            args.out = args.output/name
            row = effects.run(args,app,root,28,original+style+probe,(800,480),(actions,shots))
            state = row['observed']
            row['passed'] = (not row['page_errors'] and state['controls']['pane']==62
                             and state['controls']['outer']==55 and ['row','Four'] in state['events'])
            results[name] = row
            print(name, state, row['passed'], flush=True)
    (args.output/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    return int(any(not row['passed'] for row in results.values()))


if __name__ == '__main__':
    raise SystemExit(main())
