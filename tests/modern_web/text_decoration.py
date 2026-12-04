# Aster | CSS text-decoration CSSOM and dual-backend pixel regression | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ICON_SVG = (
    '<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18" viewBox="0 0 18 18">'
    '<rect width="18" height="18" fill="#cccccc"/></svg>'
)

PAGE = """<!doctype html>
<style>
@font-face { font-family: Latin; src: url(NotoSans-Regular.ttf); }
html, body { margin: 0; background: #ffffff; font: 24px/40px Latin; color: #111111; }
.row { position: absolute; left: 16px; margin: 0; }
#r1 { top: 0px; }
#r2 { top: 44px; }
#r3 { top: 88px; }
#r4 { top: 132px; }
#r5 { top: 176px; }
#r6 { top: 220px; }
#link-ua { color: rgb(20, 90, 180); }
#link-none { color: rgb(20, 90, 180); text-decoration: none; }
#link-img { color: rgb(20, 90, 180); }
#link-prop { color: rgb(220, 30, 30); }
#ib { display: inline-block; color: rgb(17, 17, 17); margin-left: 8px; }
#abs { position: absolute; left: 200px; top: 0; color: rgb(17, 17, 17); }
#strike { color: rgb(17, 17, 17); text-decoration: overline line-through rgb(220, 20, 20); }
#dyn { color: rgb(20, 90, 180); }
#toggle { color: rgb(20, 90, 180); text-decoration: none; }
</style>
<div id="r1" class="row"><a id="link-ua" href="#docs">Read docs</a></div>
<div id="r2" class="row"><a id="link-none" href="#docs">Read docs</a></div>
<div id="r3" class="row"><a id="link-img" href="#docs"><img id="ic" width="18" height="18" src="icon.svg" alt="">Read</a></div>
<div id="r4" class="row"><a id="link-prop" href="#p"><span id="child">in</span><span id="ib">ib</span><span id="abs">abs</span></a></div>
<div id="r5" class="row"><span id="strike">Strike</span> <u id="u-el">U</u> <del id="del-el">D</del> <a id="nohref">NoHref</a></div>
<div id="r6" class="row"><a id="dyn" href="#d">Hover</a> <span id="toggle">Flip</span></div>
<script>
const failed = [];
function check(name, cond, detail) {
  if (!cond) failed.push(name + (detail !== undefined ? ' => ' + JSON.stringify(detail) : ''));
}
const g = id => getComputedStyle(document.getElementById(id));
check('ua-a-href', g('link-ua').textDecorationLine === 'underline', g('link-ua').textDecorationLine);
check('ua-a-href-style', g('link-ua').textDecorationStyle === 'solid', g('link-ua').textDecorationStyle);
check('ua-a-href-color', g('link-ua').textDecorationColor === 'rgb(20, 90, 180)', g('link-ua').textDecorationColor);
check('ua-a-href-shorthand', g('link-ua').textDecoration === 'underline solid rgb(20, 90, 180)', g('link-ua').textDecoration);
check('ua-a-nohref', g('nohref').textDecorationLine === 'none', g('nohref').textDecorationLine);
check('ua-u', g('u-el').textDecorationLine === 'underline', g('u-el').textDecorationLine);
check('ua-del', g('del-el').textDecorationLine === 'line-through', g('del-el').textDecorationLine);
check('none-override', g('link-none').textDecorationLine === 'none', g('link-none').textDecorationLine);
check('non-inherited-line', g('child').textDecorationLine === 'none', g('child').textDecorationLine);
check('multi-line-computed', g('strike').textDecorationLine === 'overline line-through', g('strike').textDecorationLine);
check('multi-color-computed', g('strike').textDecorationColor === 'rgb(220, 20, 20)', g('strike').textDecorationColor);

const probe = document.createElement('span');
probe.style.textDecoration = 'rgb(0, 128, 0) solid line-through underline';
check('specified-line', probe.style.textDecorationLine === 'underline line-through', probe.style.textDecorationLine);
check('specified-style', probe.style.textDecorationStyle === 'solid', probe.style.textDecorationStyle);
check('specified-color', probe.style.textDecorationColor === 'rgb(0, 128, 0)', probe.style.textDecorationColor);
check('specified-shorthand', probe.style.textDecoration === 'underline line-through rgb(0, 128, 0)', probe.style.textDecoration);

check('supports-underline', CSS.supports('text-decoration', 'underline'));
check('supports-shorthand', CSS.supports('text-decoration', 'underline solid #22599b'));
check('supports-multi', CSS.supports('text-decoration-line', 'underline overline line-through'));
check('supports-solid', CSS.supports('text-decoration-style', 'solid'));
check('rejects-wavy', !CSS.supports('text-decoration-style', 'wavy'));
check('rejects-dotted', !CSS.supports('text-decoration-style', 'dotted'));
check('rejects-dashed', !CSS.supports('text-decoration-style', 'dashed'));
check('rejects-double', !CSS.supports('text-decoration-style', 'double'));
check('rejects-shorthand-wavy', !CSS.supports('text-decoration', 'underline wavy red'));

const r = id => {
  const b = document.getElementById(id).getBoundingClientRect();
  return [Math.round(b.left), Math.round(b.top), Math.round(b.right), Math.round(b.bottom)];
};
console.log('RECTS:' + JSON.stringify({
  r1: r('link-ua'),
  r2: r('link-none'),
  ic: r('ic'),
  linkImg: r('link-img'),
  child: r('child'),
  ib: r('ib'),
  abs: r('abs'),
  strike: r('strike'),
  dyn: r('dyn'),
  toggle: r('toggle'),
}));
setTimeout(() => {
  document.getElementById('dyn').style.color = 'rgb(200, 20, 20)';
  document.getElementById('toggle').style.textDecoration = 'underline rgb(20, 150, 40)';
  check('dyn-color-updated', g('dyn').textDecorationColor === 'rgb(200, 20, 20)', g('dyn').textDecorationColor);
  check('toggle-updated', g('toggle').textDecorationLine === 'underline', g('toggle').textDecorationLine);
  console.log(failed.length ? 'FAIL:' + JSON.stringify(failed) : 'TEXT_DECORATION_PASS');
}, 40);
</script>
"""


def rgba_at(raw, width, x, y):
    i = (y * width + x) * 4
    # Framebuffer dump is BGRA (little-endian ARGB32).
    return raw[i + 2], raw[i + 1], raw[i], raw[i + 3]


def count_matching(raw, width, x0, x1, y0, y1, pred):
    total = 0
    for y in range(y0, y1):
        for x in range(x0, x1):
            if pred(*rgba_at(raw, width, x, y)):
                total += 1
    return total


def is_blue(r, g, b, a):
    return a == 255 and b > 140 and r < 70 and g < 130


def is_red(r, g, b, a):
    return a == 255 and r > 170 and g < 70 and b < 70


def is_green(r, g, b, a):
    return a == 255 and g > 120 and r < 70 and b < 80


def main():
    binary, fonts, backend, *extra = sys.argv[1:]
    width, height = 340, 280
    with tempfile.TemporaryDirectory() as temp:
        app = Path(temp)
        for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
            shutil.copyfile(Path(fonts) / name, app / name)
        (app / 'icon.svg').write_text(ICON_SVG)
        (app / 'index.html').write_text(PAGE)
        dump = app / 'screen.argb'
        proc = subprocess.run(
            [binary, *extra, '--meditation', '--app', app, '--viewport', f'{width}x{height}',
             '--backend', backend, '--dump', dump, '--run-ms', '140'],
            capture_output=True, text=True, timeout=20,
        )
        output = proc.stdout + proc.stderr
        if proc.returncode or 'exceptions=0' not in output or 'TEXT_DECORATION_PASS' not in output:
            raise RuntimeError(output)

        import json
        rects = None
        for line in output.splitlines():
            if 'RECTS:' in line:
                rects = json.loads(line.split('RECTS:', 1)[1])
                break
        assert rects is not None, output

        raw = dump.read_bytes()
        assert len(raw) == width * height * 4

        # 1. UA a[href] underline vs text-decoration: none suppression
        # Row 1 (top=0, line-height=40): baseline is ~28, 2px underline sits at y=31..32
        ua_x0, _, ua_x1, _ = rects['r1']
        ua_ul = count_matching(raw, width, ua_x0, ua_x1, 30, 35, is_blue)
        none_ul = count_matching(raw, width, ua_x0, ua_x1, 44 + 30, 44 + 35, is_blue)
        assert ua_ul >= 200, f'{backend}: expected UA link underline pixels, got {ua_ul}'
        assert none_ul == 0, f'{backend}: expected 0 underline pixels with text-decoration:none, got {none_ul}'

        # 2. Inline replaced <img> inside <a> must NOT be underlined under image box, while sibling text IS underlined
        ic_x0, _, ic_x1, _ = rects['ic']
        li_x0, _, li_x1, _ = rects['linkImg']
        img_ul = count_matching(raw, width, ic_x0, ic_x1, 88 + 30, 88 + 35, is_blue)
        txt_ul = count_matching(raw, width, ic_x1 + 1, li_x1, 88 + 30, 88 + 35, is_blue)
        assert img_ul == 0, f'{backend}: replaced <img> must not be underlined, got {img_ul}'
        assert txt_ul >= 90, f'{backend}: text after <img> inside <a> must be underlined, got {txt_ul}'

        # 3. Propagation into child <span>, stopped by inline-block and position:absolute
        ch_x0, _, ch_x1, _ = rects['child']
        ib_x0, _, ib_x1, _ = rects['ib']
        ab_x0, _, ab_x1, _ = rects['abs']
        child_ul = count_matching(raw, width, ch_x0, ch_x1, 132 + 30, 132 + 35, is_red)
        ib_ul = count_matching(raw, width, ib_x0, ib_x1, 132 + 30, 132 + 35, is_red)
        abs_ul = count_matching(raw, width, ab_x0, ab_x1, 132 + 30, 132 + 35, is_red)
        assert child_ul >= 30, f'{backend}: expected propagated red underline under child span, got {child_ul}'
        assert ib_ul == 0, f'{backend}: inline-block must stop decoration propagation, got {ib_ul}'
        assert abs_ul == 0, f'{backend}: position:absolute must stop decoration propagation, got {abs_ul}'

        # 4. Overline + line-through with custom red text-decoration-color painted over dark text
        st_x0, _, st_x1, _ = rects['strike']
        overline_px = count_matching(raw, width, st_x0, st_x1, 176 + 0, 176 + 12, is_red)
        linethrough_px = count_matching(raw, width, st_x0, st_x1, 176 + 16, 176 + 26, is_red)
        assert overline_px >= 90, f'{backend}: expected red overline pixels, got {overline_px}'
        assert linethrough_px >= 90, f'{backend}: expected red line-through pixels over text, got {linethrough_px}'

        # 5. Dynamic JS repaint: #dyn switched from blue to red (0 stale blue pixels), #toggle gained green underline
        dy_x0, _, dy_x1, _ = rects['dyn']
        tg_x0, _, tg_x1, _ = rects['toggle']
        dyn_red = count_matching(raw, width, dy_x0, dy_x1, 220 + 30, 220 + 35, is_red)
        dyn_blue = count_matching(raw, width, dy_x0, dy_x1, 220 + 30, 220 + 35, is_blue)
        toggle_green = count_matching(raw, width, tg_x0, tg_x1, 220 + 30, 220 + 35, is_green)
        assert dyn_red >= 100, f'{backend}: expected red underline after dynamic color update, got {dyn_red}'
        assert dyn_blue == 0, f'{backend}: expected 0 stale blue underline pixels after repaint, got {dyn_blue}'
        assert toggle_green >= 60, f'{backend}: expected green underline after dynamic toggle, got {toggle_green}'

    print(
        f'{backend} text-decoration passed: ua={ua_ul} none={none_ul} img={img_ul} txt={txt_ul} '
        f'child={child_ul} ib={ib_ul} abs={abs_ul} over={overline_px} through={linethrough_px} '
        f'dyn_red={dyn_red} dyn_blue={dyn_blue} toggle_green={toggle_green}'
    )


if __name__ == '__main__':
    main()
