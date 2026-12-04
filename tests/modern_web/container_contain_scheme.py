# Aster | CSS contain, color-scheme / light-dark(), @container queries & cqw/cqi | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PAGE = """<!doctype html>
<style id="st">
html, body { margin: 0; background: #ffffff; }
#card {
  position: absolute; left: 0; top: 0; width: 200px; height: 80px;
  container: card / inline-size;
}
#badge {
  width: 50cqi; height: 30px;
  background: rgb(180, 180, 180);
}
@container card (width >= 180px) {
  #badge { background: rgb(25, 160, 75); }
}
@container card (max-width: 120px) {
  #badge { background: rgb(210, 45, 45); }
}
@container card (min-height: 40px) {
  /* inline-size container must NOT match height queries */
  #badge { background: rgb(255, 255, 0); }
}
#sized {
  position: absolute; left: 0; top: 90px; width: 120px; height: 60px;
  container-type: size;
}
#sized-inner {
  width: 40px; height: 30px; background: rgb(100, 100, 100);
}
@container (width >= 100px) and (height >= 50px) {
  #sized-inner { background: rgb(35, 95, 210); }
}
#light-box {
  position: absolute; left: 130px; top: 90px; width: 40px; height: 40px;
  color-scheme: light;
  background: light-dark(rgb(240, 200, 30), rgb(30, 30, 60));
}
#dark-box {
  position: absolute; left: 180px; top: 90px; width: 40px; height: 40px;
  color-scheme: dark;
  background: light-dark(rgb(240, 200, 30), rgb(90, 40, 170));
}
#contain-paint {
  position: absolute; left: 10px; top: 160px; width: 40px; height: 30px;
  contain: paint; background: rgb(200, 200, 200);
}
#contain-overflow {
  width: 90px; height: 30px; background: rgb(220, 30, 30);
}
#contain-layout {
  position: absolute; left: 120px; top: 160px; width: 60px; height: 30px;
  contain: layout; background: rgb(40, 130, 210);
}
#contain-fixed {
  position: fixed; left: 5px; top: 5px; width: 20px; height: 20px;
  background: rgb(230, 140, 20);
}
</style>
<div id="card"><div id="badge"></div></div>
<div id="sized"><div id="sized-inner"></div></div>
<div id="light-box"></div>
<div id="dark-box"></div>
<div id="contain-paint"><div id="contain-overflow"></div></div>
<div id="contain-layout"><div id="contain-fixed"></div></div>
<script>
const failed = [];
function check(name, cond, detail) {
  if (!cond) failed.push(name + (detail !== undefined ? ' => ' + JSON.stringify(detail) : ''));
}
const g = el => getComputedStyle(el);

// 1. CSS.supports for contain, color-scheme, light-dark, container-*
check('supports-contain', CSS.supports('contain', 'layout paint') && CSS.supports('contain', 'strict') && !CSS.supports('contain', 'size inline-size'));
check('supports-scheme', CSS.supports('color-scheme', 'light dark') && CSS.supports('color-scheme', 'only dark') && !CSS.supports('color-scheme', 'only'));
check('supports-light-dark', CSS.supports('color', 'light-dark(white, black)') && !CSS.supports('color', 'light-dark(white)'));
check('supports-container', CSS.supports('container-type', 'inline-size') && CSS.supports('container', 'card / size') && !CSS.supports('container-name', 'and'));

// 2. CSSContainerRule CSSOM
const sheet = document.getElementById('st').sheet;
const cRules = [...sheet.cssRules].filter(r => r instanceof CSSContainerRule);
check('css-container-rule', cRules.length === 4 && cRules[0] instanceof CSSConditionRule && cRules[0].containerName === 'card' && cRules[0].containerQuery.includes('180px') && cRules[3].containerName === '', cRules.map(r => [r.containerName, r.containerQuery]));

// 3. @container initial match + cqi unit + inline-size rejects height query
const card = document.getElementById('card');
const badge = document.getElementById('badge');
check('container-initial-wide', g(badge).backgroundColor === 'rgb(25, 160, 75)', g(badge).backgroundColor);
check('container-cqi-width', badge.getBoundingClientRect().width === 100, badge.getBoundingClientRect().width);
check('container-shorthand-computed', g(card).containerName === 'card' && g(card).containerType === 'inline-size' && g(card).container === 'card / inline-size', [g(card).containerName, g(card).containerType, g(card).container]);

// 4. Dynamic container resize re-evaluates @container & cqi
card.style.width = '100px';
check('container-resized-narrow', g(badge).backgroundColor === 'rgb(210, 45, 45)', g(badge).backgroundColor);
check('container-resized-cqi', badge.getBoundingClientRect().width === 50, badge.getBoundingClientRect().width);
// Restore wide for pixel check
card.style.width = '200px';
check('container-restored-wide', g(badge).backgroundColor === 'rgb(25, 160, 75)', g(badge).backgroundColor);

// 5. size container matches both width and height
check('container-size-2d', g(document.getElementById('sized-inner')).backgroundColor === 'rgb(35, 95, 210)', g(document.getElementById('sized-inner')).backgroundColor);

// 6. color-scheme + light-dark()
check('light-dark-light', g(document.getElementById('light-box')).backgroundColor === 'rgb(240, 200, 30)', g(document.getElementById('light-box')).backgroundColor);
check('light-dark-dark', g(document.getElementById('dark-box')).backgroundColor === 'rgb(90, 40, 170)', g(document.getElementById('dark-box')).backgroundColor);

// 7. contain: layout creates containing block for position:fixed
const fixedRect = document.getElementById('contain-fixed').getBoundingClientRect();
check('contain-layout-fixed-cb', fixedRect.left === 125 && fixedRect.top === 165, { left: fixedRect.left, top: fixedRect.top });

console.log(failed.length ? 'FAIL:' + JSON.stringify(failed) : 'CONTAINER_CONTAIN_SCHEME_PASS');
</script>
"""


def rgba_at(raw, width, x, y):
    i = (y * width + x) * 4
    return raw[i + 2], raw[i + 1], raw[i], raw[i + 3]


def main():
    binary, fonts, backend, *extra = sys.argv[1:]
    width, height = 240, 210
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
        if proc.returncode or 'exceptions=0' not in output or 'CONTAINER_CONTAIN_SCHEME_PASS' not in output:
            raise RuntimeError(output)
        raw = dump.read_bytes()
        assert len(raw) == width * height * 4
        # #badge inside 200px wide card: 50cqi = 100px wide, green from @container
        assert rgba_at(raw, width, 50, 15) == (25, 160, 75, 255), rgba_at(raw, width, 50, 15)
        assert rgba_at(raw, width, 110, 15) == (255, 255, 255, 255), rgba_at(raw, width, 110, 15)
        # #sized-inner inside size container: blue
        assert rgba_at(raw, width, 20, 105) == (35, 95, 210, 255), rgba_at(raw, width, 20, 105)
        # light-dark() light vs dark boxes
        assert rgba_at(raw, width, 150, 110) == (240, 200, 30, 255), rgba_at(raw, width, 150, 110)
        assert rgba_at(raw, width, 200, 110) == (90, 40, 170, 255), rgba_at(raw, width, 200, 110)
        # contain: paint clips 90px red child at x=10+40=50
        assert rgba_at(raw, width, 30, 175) == (220, 30, 30, 255), rgba_at(raw, width, 30, 175)
        assert rgba_at(raw, width, 65, 175) == (255, 255, 255, 255), rgba_at(raw, width, 65, 175)
        # contain: layout contains position:fixed orange box at (125, 165)
        assert rgba_at(raw, width, 135, 175) == (230, 140, 20, 255), rgba_at(raw, width, 135, 175)
    print(f'{backend} container/contain/scheme passed')


if __name__ == '__main__':
    main()
