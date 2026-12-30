# Aster | Observe keyboard and pointer focus with actual submitted pixels | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops
from effects import run as effects
from effects.assess import max_channel


# Pixel bounds (exclusive right/bottom) of the authored three-pixel outline.
EXPECTED_RINGS = {
    'initial': [], 'tab': [13, 13, 84, 47], 'plain': [], 'checkbox': [],
    'text': [173, 13, 244, 47], 'editable': [253, 13, 324, 47],
    'readonly': [93, 59, 164, 93], 'radio': [], 'button': [], 'transfer': [],
    'label': [173, 13, 244, 47], 'range': [],
}

EVENTS = [
    ('tab', 'first', True), ('plain-click', 'plain', False),
    ('check-click', 'check', False), ('field-click', 'field', True),
    ('editable-click', 'editable', True), ('read-click', 'read', True),
    ('radio-click', 'radio', False), ('action-click', 'action', False),
    ('pointer-source', 'handoff', False), ('pointer-transfer', 'destination', False),
    ('field-click', 'field', True), ('label-default', 'field', True),
    ('rangeField-click', 'rangeField', False),
]


def check(result, engine):
    failures = list(result['errors'])
    for name, expected in EXPECTED_RINGS.items():
        actual = result['rings'][name]
        if len(actual) != len(expected) or any(abs(a-b) > 1 for a, b in zip(actual, expected)):
            failures.append(f'{name}: outline {actual}, expected {expected}')
    expected_events = []
    for index, (name, target, visible) in enumerate(EVENTS):
        # macOS WebKit leaves pointer-activated buttons unfocused. Its label
        # forwards the click before focusing the field in the default action.
        if engine == 'webkit' and (target in ('check', 'radio', 'action', 'rangeField') or index == 10):
            target, visible = '', False
        expected_events.append([name, [target, visible, 'solid' if visible else 'none']])
    if result['events'] != expected_events:
        failures.append('focus target, selector, outline style or event order differed')
    return failures


def indicator(image):
    # A narrow CSS outline occupies several coverage values after Retina
    # downsampling. Only count its distinctive blue ink outside each control.
    tint = Image.new('RGB',image.size,(22,108,152))
    mask = max_channel(ImageChops.difference(image,tint)).point(lambda d:255 if d<=14 else 0)
    bounds = mask.getbbox()
    if not bounds or mask.histogram()[255]<40:
        return []
    return list(bounds)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('engine', choices=('roman','cairo','thorvg', 'blink', 'webkit'))
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('out', type=Path)
    args = parser.parse_args()
    if args.engine == 'webkit':
        os.environ['ASTER_REFERENCE_TAB_NAVIGATION'] = 'all-controls'
    args.regular = args.bold = args.fonts/'NotoSans-Regular.ttf'
    args.inject = args.motion = False
    sequence = [(0,'move',350,160),(300,'key','Tab')]
    shots = [(200,'initial'),(490,'tab')]
    targets = [
        ('plain',40,75),('checkbox',125,30),('text',205,30),('editable',280,26),
        ('readonly',126,75),('radio',204,75),('button',279,75),
        ('transfer',40,123),('label',204,122),('range',280,123)]
    for i,(name,x,y) in enumerate(targets):
        time = 570+i*200
        sequence.extend([(time,'down',x,y),(time+30,'up',x,y)])
        shots.append((time+135,name))
    with TemporaryDirectory() as temp:
        root = Path(temp)
        app = root/'app'
        app.mkdir()
        effects.assets(app,args)
        row = effects.run(args,app,root,23,Path(__file__).with_suffix('.html').read_text(),
                          (800,480),(sequence,shots))
    stamps = {}
    for _,name in shots:
        with Image.open(args.out/'23-800'/(name+'.png')) as image:
            stamps[name] = indicator(image.convert('RGB'))
    result = {'events': row['observed']['events'], 'rings': stamps, 'errors': row['page_errors']}
    result['failures'] = check(result, args.engine)
    result['passed'] = not result['failures']
    (args.out/'result.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result))
    return int(not result['passed'])


if __name__ == '__main__':
    raise SystemExit(main())
