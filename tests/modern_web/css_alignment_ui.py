# Aster | CSS Box Alignment shorthands, Text Decoration L4, isolation & UI colors | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PAGE = """<!doctype html>
<style>
html, body { margin: 0; background: #ffffff; font: 16px/1 Noto Sans; }
#grid {
  position: absolute; left: 0; top: 0; width: 100px; height: 60px;
  display: grid; grid-template-columns: 100px; grid-template-rows: 60px;
  place-items: center;
}
#g1 { width: 40px; height: 20px; background: rgb(10, 10, 10); }
#g2 { width: 20px; height: 20px; place-self: end start; background: rgb(40, 40, 40); }
#iso-parent {
  position: absolute; left: 10px; top: 70px; width: 60px; height: 40px;
  background: rgb(30, 120, 210); isolation: isolate;
}
#iso-child {
  position: relative; z-index: -1; width: 30px; height: 20px;
  background: rgb(220, 40, 40);
}
#noiso-parent {
  position: absolute; left: 80px; top: 70px; width: 60px; height: 40px;
  background: rgb(30, 120, 210); isolation: auto;
}
#noiso-child {
  position: relative; z-index: -1; width: 30px; height: 20px;
  background: rgb(220, 40, 40);
}
#dec-wrap {
  position: absolute; left: 10px; top: 120px;
  color: rgb(20, 20, 20);
  text-underline-offset: 6px;
}
#dec-text {
  font: 16px/24px Noto Sans;
  text-decoration: underline 5px rgb(0, 170, 0);
}
#ui-wrap {
  position: absolute; left: 150px; top: 10px;
  color: rgb(0, 0, 0);
  accent-color: rgb(220, 30, 110);
  caret-color: rgb(15, 140, 220);
}
#prog { display: block; width: 80px; height: 16px; border: 0; padding: 0; }
#chk {
  display: block; margin-top: 8px; width: 20px; height: 20px;
  accent-color: rgb(20, 170, 90);
}
#rng {
  display: block; margin-top: 8px; width: 80px; height: 20px;
  accent-color: rgb(230, 120, 10);
}
#caret-auto { color: rgb(80, 40, 120); caret-color: auto; }
</style>
<div id="grid"><div id="g1"></div></div>
<div id="grid2" style="position:absolute;left:0;top:0;width:100px;height:60px;display:grid;grid-template-columns:100px;grid-template-rows:60px;place-items:center"><div id="g2"></div></div>
<div id="iso-parent"><div id="iso-child"></div></div>
<div id="noiso-parent"><div id="noiso-child"></div></div>
<div id="dec-wrap"><span id="dec-text">Hello</span><span id="dec-inh">Plain</span></div>
<div id="ui-wrap">
  <progress id="prog" value="0.7" max="1"></progress>
  <input id="chk" type="checkbox" checked>
  <input id="rng" type="range" min="0" max="100" value="50">
  <input id="caret-inh" type="text" value="ab">
  <input id="caret-auto" type="text" value="cd">
</div>
<script>
const failed = [];
function check(name, cond, detail) {
  if (!cond) failed.push(name + (detail !== undefined ? ' => ' + JSON.stringify(detail) : ''));
}
const g = el => getComputedStyle(el);

// 1. CSS.supports & place-* shorthands
check('supports-place-items', CSS.supports('place-items', 'center') && CSS.supports('place-items', 'start end') && CSS.supports('place-items', 'safe center'));
check('supports-place-items-invalid', !CSS.supports('place-items', 'auto') && !CSS.supports('place-items', 'left') && !CSS.supports('place-items', 'start center end'));
check('supports-place-content', CSS.supports('place-content', 'space-between center') && CSS.supports('place-content', 'baseline'));
check('supports-place-self', CSS.supports('place-self', 'auto') && CSS.supports('place-self', 'end start'));
check('supports-isolation', CSS.supports('isolation', 'isolate') && !CSS.supports('isolation', 'bogus'));
check('supports-decoration-l4', CSS.supports('text-underline-offset', '6px') && CSS.supports('text-underline-offset', '-2px') && CSS.supports('text-decoration-thickness', '4px') && CSS.supports('text-decoration-thickness', 'from-font'));
check('supports-ui-colors', CSS.supports('accent-color', 'red') && CSS.supports('accent-color', 'auto') && CSS.supports('caret-color', 'blue') && CSS.supports('caret-color', 'auto'));

const probe = document.createElement('div');
probe.style.placeContent = 'baseline';
check('place-content-baseline', probe.style.alignContent === 'baseline' && probe.style.justifyContent === 'start', [probe.style.alignContent, probe.style.justifyContent]);
probe.style.placeItems = 'safe center';
check('place-items-safe-center', probe.style.alignItems === 'safe center' && probe.style.justifyItems === 'safe center' && probe.style.placeItems === 'safe center', [probe.style.alignItems, probe.style.justifyItems, probe.style.placeItems]);
probe.style.placeSelf = 'end start';
check('place-self-end-start', probe.style.alignSelf === 'end' && probe.style.justifySelf === 'start' && probe.style.placeSelf === 'end start', [probe.style.alignSelf, probe.style.justifySelf, probe.style.placeSelf]);

// 2. Grid placement geometry via place-items & place-self
const g1 = document.getElementById('g1').getBoundingClientRect();
const g2 = document.getElementById('g2').getBoundingClientRect();
check('grid-place-items-center', g1.left === 30 && g1.top === 20, { left: g1.left, top: g1.top });
check('grid-place-self-end-start', g2.left === 0 && g2.top === 40, { left: g2.left, top: g2.top });

// 3. isolation computed
check('isolation-computed', g(document.getElementById('iso-parent')).isolation === 'isolate' && g(document.getElementById('noiso-parent')).isolation === 'auto');

// 4. text-underline-offset & text-decoration-thickness CSSOM + inheritance
const decText = document.getElementById('dec-text');
const decInh = document.getElementById('dec-inh');
check('underline-offset-inherited', g(decText).textUnderlineOffset === '6px' && g(decInh).textUnderlineOffset === '6px', [g(decText).textUnderlineOffset, g(decInh).textUnderlineOffset]);
check('decoration-thickness-noninherited', g(decText).textDecorationThickness === '5px' && g(decInh).textDecorationThickness === 'auto', [g(decText).textDecorationThickness, g(decInh).textDecorationThickness]);
probe.style.textDecoration = 'underline 3px rgb(10, 20, 30)';
check('text-decoration-shorthand-thickness', probe.style.textDecorationThickness === '3px' && probe.style.textDecoration === 'underline rgb(10, 20, 30) 3px', probe.style.textDecoration);

// 5. accent-color & caret-color CSSOM + inheritance
const prog = document.getElementById('prog');
const caretInh = document.getElementById('caret-inh');
const caretAuto = document.getElementById('caret-auto');
check('accent-color-inherited', g(prog).accentColor === 'rgb(220, 30, 110)' && g(document.getElementById('chk')).accentColor === 'rgb(20, 170, 90)' && g(document.body).accentColor === 'auto', [g(prog).accentColor, g(document.body).accentColor]);
check('caret-color-inherited-and-auto', g(caretInh).caretColor === 'rgb(15, 140, 220)' && g(caretAuto).caretColor === 'rgb(80, 40, 120)', [g(caretInh).caretColor, g(caretAuto).caretColor]);

console.log(failed.length ? 'FAIL:' + JSON.stringify(failed) : 'CSS_ALIGNMENT_UI_PASS');
</script>
"""


def rgba_at(raw, width, x, y):
    i = (y * width + x) * 4
    return raw[i + 2], raw[i + 1], raw[i], raw[i + 3]


def count_color(raw, width, x0, y0, x1, y1, pred):
    n = 0
    for y in range(y0, y1):
        for x in range(x0, x1):
            if pred(*rgba_at(raw, width, x, y)):
                n += 1
    return n


def main():
    binary, fonts, backend, *extra = sys.argv[1:]
    width, height = 260, 180
    with tempfile.TemporaryDirectory() as temp:
        app = Path(temp)
        for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
            shutil.copyfile(Path(fonts) / name, app / name)
        (app / 'index.html').write_text(PAGE)
        dump = app / 'screen.argb'
        proc = subprocess.run(
            [binary, *extra, '--meditation', '--app', app, '--viewport', f'{width}x{height}',
             '--backend', backend, '--dump', dump, '--run-ms', '80'],
            capture_output=True, text=True, timeout=20,
        )
        output = proc.stdout + proc.stderr
        if proc.returncode or 'exceptions=0' not in output or 'CSS_ALIGNMENT_UI_PASS' not in output:
            raise RuntimeError(output)
        raw = dump.read_bytes()
        assert len(raw) == width * height * 4
        # isolation: isolate keeps z-index:-1 child (red) above parent background (blue)
        iso_px = rgba_at(raw, width, 20, 80)
        assert iso_px == (220, 40, 40, 255), f'{backend}: isolation:isolate child expected red, got {iso_px}'
        # isolation: auto lets z-index:-1 child paint behind parent background (blue)
        noiso_px = rgba_at(raw, width, 90, 80)
        assert noiso_px == (30, 120, 210, 255), f'{backend}: isolation:auto parent expected blue, got {noiso_px}'
        # text-decoration-thickness: 5px + text-underline-offset: 6px -> 5 rows of green underline
        green_rows = 0
        for y in range(135, 165):
            if count_color(raw, width, 10, y, 80, y + 1, lambda r, g, b, a: g > 140 and r < 40 and b < 40) >= 25:
                green_rows += 1
        assert green_rows == 5, f'{backend}: expected 5px thick green underline, got {green_rows} rows'
        # accent-color on progress (magenta), checkbox (green), range (orange)
        prog_px = count_color(raw, width, 150, 10, 230, 30, lambda r, g, b, a: r > 200 and g < 50 and b > 90)
        chk_px = count_color(raw, width, 150, 30, 180, 60, lambda r, g, b, a: g > 140 and r < 50 and b > 60)
        rng_px = count_color(raw, width, 150, 58, 240, 90, lambda r, g, b, a: r > 200 and g > 90 and b < 40)
        assert prog_px >= 200, f'{backend}: expected magenta progress accent pixels, got {prog_px}'
        assert chk_px >= 20, f'{backend}: expected green checkbox accent pixels, got {chk_px}'
        assert rng_px >= 120, f'{backend}: expected orange range accent pixels, got {rng_px}'
    print(f'{backend} css alignment/ui passed: iso={iso_px} noiso={noiso_px} green_rows={green_rows} prog={prog_px} chk={chk_px} rng={rng_px}')


if __name__ == '__main__':
    main()
