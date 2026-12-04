# Aster | Wave 10: delayed keyframe motion, synthetic bold & HTML*Element interfaces | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify delayed keyframe visual motion, synthetic bold rasterization, and standard HTML*Element subclasses."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile


def rgb_at(raw, width, x, y):
    i = (y * width + x) * 4
    return raw[i + 2], raw[i + 1], raw[i]


def copy_fonts(fonts_dir, app):
    for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
        src = Path(fonts_dir) / name
        if src.exists():
            shutil.copyfile(src, app / name)


def run_dom_test(view_bin, fonts_dir, backend):
    html = """<!doctype html>
<html><head><title>Initial</title></head><body>
<span id="sp"></span><p id="pa"></p><pre id="pr"></pre>
<ul id="ul"></ul><ol id="ol" reversed start="5" type="a"></ol><dl id="dl"></dl>
<hr id="hr"><blockquote id="bq" cite="https://a.example"></blockquote><q id="q" cite="https://b.example"></q>
<time id="tm" datetime="2026-11-28"></time><data id="da" value="42"></data>
<ins id="ins" cite="https://c.example" datetime="2026-01-01"></ins><del id="del"></del>
<meter id="mt" min="0" max="10" value="7" low="2" high="8" optimum="5"></meter>
<menu id="mn"></menu>
<datalist id="dlst"><option value="A"><option value="B"></datalist>
<form id="fm"><fieldset id="fs"><legend id="lg">Title</legend></fieldset></form>
<map id="mp" name="m1"><area href="#a"><area href="#b"></map>
<table id="tb">
  <colgroup id="cg" span="2"><col id="cl" span="3"></colgroup>
  <thead id="th"><tr><th id="h1" scope="col" colspan="2">H</th></tr></thead>
  <tbody id="tbd"><tr id="r1"><td id="c1" rowspan="2" abbr="A" headers="h1">1</td><td id="c2">2</td></tr></tbody>
  <tfoot id="tf"><tr><td>F</td></tr></tfoot>
</table>
<script>
const checks = [];
const assertEq = (name, a, b) => { if (a !== b) checks.push(name + ': ' + JSON.stringify(a) + ' !== ' + JSON.stringify(b)); };
const assertTrue = (name, v) => { if (!v) checks.push(name + ': falsy'); };

const pairs = [
  [document.documentElement, HTMLHtmlElement, 'HTMLHtmlElement'],
  [document.head, HTMLHeadElement, 'HTMLHeadElement'],
  [document.querySelector('title'), HTMLTitleElement, 'HTMLTitleElement'],
  [sp, HTMLSpanElement, 'HTMLSpanElement'],
  [pa, HTMLParagraphElement, 'HTMLParagraphElement'],
  [pr, HTMLPreElement, 'HTMLPreElement'],
  [ul, HTMLUListElement, 'HTMLUListElement'],
  [ol, HTMLOListElement, 'HTMLOListElement'],
  [dl, HTMLDListElement, 'HTMLDListElement'],
  [hr, HTMLHRElement, 'HTMLHRElement'],
  [bq, HTMLQuoteElement, 'HTMLQuoteElement'],
  [q, HTMLQuoteElement, 'HTMLQuoteElement'],
  [tm, HTMLTimeElement, 'HTMLTimeElement'],
  [da, HTMLDataElement, 'HTMLDataElement'],
  [ins, HTMLModElement, 'HTMLModElement'],
  [del, HTMLModElement, 'HTMLModElement'],
  [mt, HTMLMeterElement, 'HTMLMeterElement'],
  [mn, HTMLMenuElement, 'HTMLMenuElement'],
  [dlst, HTMLDataListElement, 'HTMLDataListElement'],
  [lg, HTMLLegendElement, 'HTMLLegendElement'],
  [tb, HTMLTableElement, 'HTMLTableElement'],
  [th, HTMLTableSectionElement, 'HTMLTableSectionElement'],
  [tbd, HTMLTableSectionElement, 'HTMLTableSectionElement'],
  [tf, HTMLTableSectionElement, 'HTMLTableSectionElement'],
  [r1, HTMLTableRowElement, 'HTMLTableRowElement'],
  [c1, HTMLTableCellElement, 'HTMLTableCellElement'],
  [h1, HTMLTableCellElement, 'HTMLTableCellElement'],
  [cg, HTMLTableColElement, 'HTMLTableColElement'],
  [cl, HTMLTableColElement, 'HTMLTableColElement'],
  [mp, HTMLMapElement, 'HTMLMapElement'],
];
for (const [el, ctor, tag] of pairs) {
  assertTrue(tag + ' instanceof', el instanceof ctor && el instanceof HTMLElement);
  assertEq(tag + ' toStringTag', Object.prototype.toString.call(el), '[object ' + tag + ']');
}

const titleEl = document.querySelector('title');
assertEq('title.text', titleEl.text, 'Initial');
titleEl.text = 'Updated';
assertEq('title.text set', titleEl.textContent, 'Updated');
assertEq('ol.reversed', ol.reversed, true);
assertEq('ol.start', ol.start, 5);
assertEq('ol.type', ol.type, 'a');
assertEq('bq.cite', bq.cite, 'https://a.example');
assertEq('tm.dateTime', tm.dateTime, '2026-11-28');
assertEq('da.value', da.value, '42');
assertEq('ins.cite', ins.cite, 'https://c.example');
assertEq('ins.dateTime', ins.dateTime, '2026-01-01');
assertEq('mt.value', mt.value, 7);
assertEq('mt.max', mt.max, 10);
assertEq('dlst.options.length', dlst.options.length, 2);
assertEq('lg.form', lg.form, fm);
assertEq('mp.name', mp.name, 'm1');
assertEq('mp.areas.length', mp.areas.length, 2);
assertEq('cl.span', cl.span, 3);
assertEq('h1.colSpan', h1.colSpan, 2);
assertEq('c1.rowSpan', c1.rowSpan, 2);
assertEq('c1.cellIndex', c1.cellIndex, 0);
assertEq('c2.cellIndex', c2.cellIndex, 1);
assertEq('r1.rowIndex', r1.rowIndex, 1);
assertEq('r1.sectionRowIndex', r1.sectionRowIndex, 0);
assertEq('tb.rows.length', tb.rows.length, 3);
assertEq('tb.tBodies.length', tb.tBodies.length, 1);
assertEq('tb.tHead', tb.tHead, th);
assertEq('tb.tFoot', tb.tFoot, tf);

const cap = tb.createCaption();
assertTrue('caption instanceof', cap instanceof HTMLTableCaptionElement);
assertEq('tb.caption', tb.caption, cap);
const nr = tb.insertRow(1);
assertTrue('insertRow tr', nr instanceof HTMLTableRowElement);
const nc = nr.insertCell(0);
assertTrue('insertCell td', nc instanceof HTMLTableCellElement);
assertEq('tb.rows after insert', tb.rows.length, 4);
tb.deleteRow(1);
assertEq('tb.rows after delete', tb.rows.length, 3);
tb.deleteCaption();
assertEq('tb.caption deleted', tb.caption, null);

console.log('RESULT ' + (checks.length ? 'FAIL ' + checks.join('; ') : 'PASS'));
</script></body></html>"""
    with tempfile.TemporaryDirectory() as tmp:
        app = Path(tmp) / 'app'
        app.mkdir()
        copy_fonts(fonts_dir, app)
        (app / 'index.html').write_text(html)
        res = subprocess.run([
            str(view_bin), '--meditation', '--app', str(app), '--viewport', '200x100',
            '--backend', backend, '--run-ms', '80'
        ], capture_output=True, text=True, check=True)
        out = res.stdout + res.stderr
        if 'exceptions=0' not in out or 'RESULT PASS' not in out:
            raise AssertionError(f'HTML*Element test failed:\n{out}')


def run_pixel_tests(view_bin, fonts_dir, backend):
    with tempfile.TemporaryDirectory() as tmp:
        app = Path(tmp) / 'app'
        app.mkdir()
        copy_fonts(fonts_dir, app)
        shutil.copyfile(Path(fonts_dir) / 'NotoSans-Regular.ttf', app / 'regular.ttf')

        # 1) Delayed @keyframes transform (fill-mode: both) & delayed background-color (fill-mode: none)
        #    NEVER calls getBoundingClientRect() mid-animation; verifies visual pixels actually move & recolor!
        html_motion = """<!doctype html><meta charset=utf-8><style>
        body{margin:0;background:white}
        @keyframes slide{from{transform:translateX(0)}to{transform:translateX(140px)}}
        @keyframes tint{from{background-color:#cc2233}to{background-color:#cc2233}}
        #runner{position:absolute;left:10px;top:10px;width:40px;height:40px;background:#2266aa}
        #swatch{position:absolute;left:10px;top:70px;width:40px;height:40px;background:#22aa44}
        .go #runner{animation:slide .4s linear .15s 1 both}
        .go #swatch{animation:tint .4s linear .15s 1 none}
        </style><div id="runner"></div><div id="swatch"></div>
        <script>setTimeout(()=>{document.documentElement.className='go'}, 50);</script>"""
        (app / 'index.html').write_text(html_motion)
        dump = Path(tmp) / 'motion.argb'
        res = subprocess.run([
            str(view_bin), '--meditation', '--app', str(app), '--viewport', '260x140',
            '--backend', backend, '--dump', str(dump), '--run-ms', '420'
        ], capture_output=True, text=True, check=True)
        out = res.stdout + res.stderr
        if 'exceptions=0' not in out:
            raise AssertionError(out)
        raw = dump.read_bytes()
        assert len(raw) == 260 * 140 * 4
        # At t=420ms: class applied at 50ms + 150ms delay = 200ms -> 220ms into 400ms linear slide = +77px (left ~87px)
        blue_xs = [x for x in range(260) for y in range(15, 45)
                   if rgb_at(raw, 260, x, y)[2] > 140 and rgb_at(raw, 260, x, y)[0] < 60]
        if not blue_xs or min(blue_xs) < 40:
            raise AssertionError(f'{backend}: delayed keyframe runner did not move visually (blue_xs={min(blue_xs) if blue_xs else None}..{max(blue_xs) if blue_xs else None})')
        r, g, b = rgb_at(raw, 260, 25, 85)
        if not (r > 160 and g < 80):
            raise AssertionError(f'{backend}: delayed background-color keyframe did not recolor visually (pixel={(r,g,b)})')

        # 2) Synthetic bold on single-weight regular font
        html_bold = """<!doctype html><meta charset=utf-8><style>
        @font-face{font-family:Single;src:url('regular.ttf');font-weight:400}
        body{margin:0;background:white;font:24px/32px Single;color:black}
        p{margin:0;padding:4px 8px}
        .b{font-weight:700}
        </style><p>Fieldtone 400</p><p class="b">Fieldtone 400</p>"""
        (app / 'index.html').write_text(html_bold)
        dump_bold = Path(tmp) / 'bold.argb'
        res = subprocess.run([
            str(view_bin), '--meditation', '--app', str(app), '--viewport', '260x96',
            '--backend', backend, '--dump', str(dump_bold), '--run-ms', '150'
        ], capture_output=True, text=True, check=True)
        out = res.stdout + res.stderr
        if 'exceptions=0' not in out:
            raise AssertionError(out)
        rawb = dump_bold.read_bytes()
        assert len(rawb) == 260 * 96 * 4
        reg_ink = sum(1 for y in range(0, 40) for x in range(260) if rgb_at(rawb, 260, x, y)[0] < 200)
        bold_ink = sum(1 for y in range(40, 80) for x in range(260) if rgb_at(rawb, 260, x, y)[0] < 200)
        if not (bold_ink > reg_ink * 1.08):
            raise AssertionError(f'{backend}: synthetic bold did not thicken regular font (reg={reg_ink}, bold={bold_ink})')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('view_bin')
    ap.add_argument('fonts_dir')
    ap.add_argument('backend', nargs='?', default='cairo')
    args = ap.parse_args()
    run_dom_test(args.view_bin, args.fonts_dir, args.backend)
    run_pixel_tests(args.view_bin, args.fonts_dir, args.backend)
    print(f'OK motion-bold-html-interfaces ({args.backend})')


if __name__ == '__main__':
    main()
