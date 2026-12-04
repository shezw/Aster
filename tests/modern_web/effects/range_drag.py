# Aster | Native range drag checkpoints | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare real pointer events on slider thumbs and an optional published MDN price sample."""
import argparse
from html.parser import HTMLParser
import json
from pathlib import Path
import tempfile

from run import assets, run


def edge_probe():
    markup = ['<style>.s{position:fixed;left:20px;width:200px;height:32px;margin:0;border:0;padding:0}</style>']
    actions = [(0, 'move', 355, 240)]
    shots = [(320, 'initial')]
    starts = [('left', 'ltr', -6, 0), ('right', 'ltr', 6, 0),
              ('rtl', 'rtl', 6, 0), ('track', 'ltr', 6, -13)]
    for i, (name, direction, dx, dy) in enumerate(starts):
        y, t = 10 + i * 40, 420 + i * 640
        markup.append(f'<input class="s" data-box type="range" id="{name}" dir="{direction}" value="50" style="top:{y}px">')
        actions.extend([(t, 'down', 120 + dx, y + 16 + dy), (t + 180, 'drag', 163, y + 16),
                        (t + 330, 'up', 163, y + 16)])
        shots.extend([(t + 110, name + '-down'), (t + 430, name + '-up')])
    markup.append("""<script>for(const n of document.querySelectorAll('.s'))for(const t of ['input','change'])n.addEventListener(t,()=>note(n.id+'.'+t,n.value));</script>""")
    return ''.join(markup), (800, 480), (actions, shots)


class SampleReader(HTMLParser):
    def __init__(self):
        super().__init__()
        self.parts = {}
        self.language = None

    def handle_starttag(self, tag, attrs):
        classes = dict(attrs).get('class', '').split()
        if tag == 'pre' and 'live-sample---slider_controls' in classes:
            self.language = next(s for s in classes if s in ('html', 'css', 'js'))
            if self.language in self.parts:
                raise ValueError('duplicate MDN sample block')
            self.parts[self.language] = ''

    def handle_endtag(self, tag):
        if tag == 'pre':
            self.language = None

    def handle_data(self, data):
        if self.language:
            self.parts[self.language] += data


def price_probe(article):
    reader = SampleReader()
    reader.feed(article.read_text())
    reader.close()
    css, html, js = (reader.parts[k] for k in ('css', 'html', 'js'))
    markup = '<style>#surface{position:static;width:auto}' + css + '</style>' + html + '<script>' + js + '</script>'
    markup += """<script>
const priceField=by('price'),priceOutput=document.querySelector('.price-output');
priceOutput.id='value';priceField.setAttribute('data-box','');priceOutput.setAttribute('data-box','');
for(const type of ['pointerdown','input','change'])
 priceField.addEventListener(type,()=>note(type,[priceField.value,priceOutput.textContent]));
</script>"""
    actions = [(0, 'move', 355, 240), (480, 'down', 189, 38), (770, 'drag', 285, 38),
               (900, 'up', 285, 38), (1250, 'down', 253, 38), (1500, 'drag', 85, 38), (1640, 'up', 85, 38)]
    return markup, (390, 844), (actions, [(300, 'initial'), (1060, 'maximum'), (1900, 'minimum')])


def verify(name, row):
    assert not row.get('page_errors'), row
    events = row['observed']['events']
    if name == 'price':
        expected = [('pointerdown','250000'), ('input','500000'), ('change','500000'),
                    ('pointerdown','500000'), ('input','50000'), ('change','50000')]
        assert events == [[event, [price, price]] for event, price in expected], events
    else:
        left = events[0][1]
        assert left in ('73', '74'), events
        mirror = str(100 - int(left))
        expected = [(name + '.' + event, value) for name, value in [('left', left), ('right', left), ('rtl', mirror)]
                    for event in ('input', 'change')]
        expected.extend([('track.input', '53'), ('track.input', left), ('track.change', left)])
        assert events == [list(item) for item in expected], events


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine', choices=('cairo', 'thorvg', 'blink', 'webkit'))
    p.add_argument('binary', type=Path)
    p.add_argument('out', type=Path)
    for name in ('fonts', 'regular', 'bold'):
        p.add_argument('--' + name, required=True, type=Path)
    p.add_argument('--mdn-article', type=Path, help='HTML5_input_types article with the slider_controls sample')
    args = p.parse_args()
    args.binary = args.binary.resolve()
    dest = args.out
    args.host, args.inject, args.motion = 'meditation', False, False
    probes = [('edges', edge_probe())]
    if args.mdn_article:
        probes.append(('price', price_probe(args.mdn_article)))
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        app = root / 'app'
        app.mkdir()
        assets(app, args)
        for name, (markup, size, sequence) in probes:
            args.out = dest / name
            row = run(args, app, root, 29, markup, size, sequence)
            (args.out / 'capture.json').write_text(json.dumps(row, indent=2) + '\n')
            verify(name, row)


if __name__ == '__main__':
    main()
