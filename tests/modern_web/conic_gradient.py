# Aster | CSS conic-gradient & repeating-conic-gradient CSSOM + dual-backend pixel test | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify conic-gradient() / repeating-conic-gradient() parsing, serialization, background & mask rendering."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

HTML = """<!doctype html><meta charset=utf-8><style>
html, body { margin: 0; background: white; font: 20px/30px sans-serif; }
#pie {
  position: absolute; left: 10px; top: 10px; width: 80px; height: 80px;
  background-image: conic-gradient(rgb(220, 20, 20) 0 90deg, rgb(20, 170, 40) 90deg 180deg, rgb(20, 60, 220) 180deg 270deg, rgb(235, 200, 20) 270deg 360deg);
}
#rot {
  position: absolute; left: 100px; top: 10px; width: 80px; height: 80px;
  background-image: conic-gradient(from 90deg, rgb(220, 20, 20) 0 90deg, rgb(20, 60, 220) 90deg 360deg);
}
#rep {
  position: absolute; left: 190px; top: 10px; width: 80px; height: 80px;
  background-image: repeating-conic-gradient(rgb(220, 20, 20) 0 45deg, rgb(20, 60, 220) 45deg 90deg);
}
#masked {
  position: absolute; left: 10px; top: 100px; width: 80px; height: 80px;
  background: rgb(20, 140, 200);
  mask-image: conic-gradient(black 0 180deg, transparent 180deg 360deg);
}
#shorthand-mask {
  position: absolute; left: 100px; top: 100px; width: 80px; height: 80px;
  background: rgb(190, 50, 140);
  mask: conic-gradient(black 0 180deg, transparent 180deg 360deg) center / 100% 100% no-repeat content-box;
}
#probe { font: 20px/30px sans-serif; }
</style>
<div id="pie"></div><div id="rot"></div><div id="rep"></div><div id="masked"></div><div id="shorthand-mask"></div><div id="probe"></div>
<script>
const failed = [];
const probe = document.getElementById('probe');
function checkComputed(input, expected) {
  probe.style.maskImage = '';
  probe.style.maskImage = input;
  const got = getComputedStyle(probe).maskImage;
  if (got !== expected) failed.push(input + ' => ' + JSON.stringify(got) + ' !== ' + JSON.stringify(expected));
}
function checkInvalid(input) {
  probe.style.maskImage = '';
  probe.style.maskImage = input;
  if (probe.style.maskImage !== '') failed.push('invalid accepted: ' + input + ' => ' + probe.style.maskImage);
}

// All 28 WPT mask-image-computed.html conic-gradient & repeating-conic-gradient expectations
checkComputed('conic-gradient(rgb(255, 0, 0), rgb(0, 0, 255))', 'conic-gradient(rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(red, gold)', 'conic-gradient(rgb(255, 0, 0), rgb(255, 215, 0))');
checkComputed('conic-gradient(red 0%, gold 100%)', 'conic-gradient(rgb(255, 0, 0) 0%, rgb(255, 215, 0) 100%)');
checkComputed('conic-gradient(red 0deg, gold 1turn)', 'conic-gradient(rgb(255, 0, 0) 0deg, rgb(255, 215, 0) 360deg)');
checkComputed('conic-gradient(white -50%, black 150%)', 'conic-gradient(rgb(255, 255, 255) -50%, rgb(0, 0, 0) 150%)');
checkComputed('conic-gradient(white -180deg, black 540deg)', 'conic-gradient(rgb(255, 255, 255) -180deg, rgb(0, 0, 0) 540deg)');
checkComputed('conic-gradient(hsl(0,0%,75%), hsl(0,0%,25%))', 'conic-gradient(rgb(191, 191, 191), rgb(64, 64, 64))');
checkComputed('conic-gradient(at center, red, blue)', 'conic-gradient(rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(at 50%, red, blue)', 'conic-gradient(rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(at 25% 75%, red, gold)', 'conic-gradient(at 25% 75%, rgb(255, 0, 0), rgb(255, 215, 0))');
checkComputed('conic-gradient(at 10px 10px, rgb(255, 0, 0), rgb(0, 0, 255))', 'conic-gradient(at 10px 10px, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from 0deg, red, blue)', 'conic-gradient(rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from 0deg at center, red, blue)', 'conic-gradient(rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from 0deg at 50%, red, blue)', 'conic-gradient(rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from 0deg at 50% 50%, red, gold)', 'conic-gradient(rgb(255, 0, 0), rgb(255, 215, 0))');
checkComputed('conic-gradient(from 0deg at 10px 10px, red, blue)', 'conic-gradient(at 10px 10px, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from 45deg, rgb(255, 0, 0), rgb(0, 0, 255))', 'conic-gradient(from 45deg, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from 45deg, white, black, white)', 'conic-gradient(from 45deg, rgb(255, 255, 255), rgb(0, 0, 0), rgb(255, 255, 255))');
checkComputed('conic-gradient(from 45deg at center, red, blue)', 'conic-gradient(from 45deg, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from 45deg at 50%, red, blue)', 'conic-gradient(from 45deg, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from 45deg at 10px 10px, red, blue)', 'conic-gradient(from 45deg at 10px 10px, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from -45deg, rgb(255, 0, 0), rgb(0, 0, 255))', 'conic-gradient(from -45deg, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from -45deg at center, red, blue)', 'conic-gradient(from -45deg, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from -45deg at 50%, red, blue)', 'conic-gradient(from -45deg, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from -45deg at 10px 10px, red, blue)', 'conic-gradient(from -45deg at 10px 10px, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('conic-gradient(from 45deg at 1lh 1lh, red, blue)', 'conic-gradient(from 45deg at 30px 30px, rgb(255, 0, 0), rgb(0, 0, 255))');
checkComputed('repeating-conic-gradient(red, gold)', 'repeating-conic-gradient(rgb(255, 0, 0), rgb(255, 215, 0))');
checkComputed('repeating-conic-gradient(from 0deg at center, red, gold)', 'repeating-conic-gradient(rgb(255, 0, 0), rgb(255, 215, 0))');

// Invalid syntax must be rejected
checkInvalid('conic-gradient(red 10px, blue)');
checkInvalid('conic-gradient(at center from 45deg, red, blue)');
checkInvalid('conic-gradient(from, red, blue)');
checkInvalid('conic-gradient(from 10px, red, blue)');
checkInvalid('conic-gradient(at, red, blue)');

// mask & -webkit-mask shorthand expansion & serialization
probe.style.cssText = '';
probe.style.mask = 'linear-gradient(black, transparent) 10px 20px / 50% 60% no-repeat padding-box content-box';
if (probe.style.maskImage !== 'linear-gradient(black, transparent)') failed.push('mask.img=' + probe.style.maskImage);
if (probe.style.maskRepeat !== 'no-repeat') failed.push('mask.repeat=' + probe.style.maskRepeat);
if (probe.style.maskOrigin !== 'padding-box') failed.push('mask.origin=' + probe.style.maskOrigin);
if (probe.style.maskClip !== 'content-box') failed.push('mask.clip=' + probe.style.maskClip);
if (getComputedStyle(probe).maskSize !== '50% 60%') failed.push('mask.size=' + getComputedStyle(probe).maskSize);
probe.style.cssText = '';
probe.style.webkitMask = 'conic-gradient(red, blue) no-repeat';
if (getComputedStyle(probe).maskImage !== 'conic-gradient(rgb(255, 0, 0), rgb(0, 0, 255))') failed.push('webkitMask=' + getComputedStyle(probe).maskImage);
if (getComputedStyle(probe).maskOrigin !== 'border-box' || getComputedStyle(probe).maskClip !== 'border-box') failed.push('mask default boxes');
if (!CSS.supports('mask', 'conic-gradient(black, transparent) no-repeat')) failed.push('CSS.supports mask');

console.log(failed.length ? 'FAIL: ' + JSON.stringify(failed) : 'CONIC_GRADIENT_PASS');
</script>"""


def rgb_at(raw, width, x, y):
    i = (y * width + x) * 4
    return raw[i + 2], raw[i + 1], raw[i]


def close(got, exp, tol=8):
    return all(abs(a - b) <= tol for a, b in zip(got, exp))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('view_bin')
    ap.add_argument('fonts_dir')
    ap.add_argument('backend', nargs='?', default='cairo')
    args = ap.parse_args()
    w, h = 290, 200
    with tempfile.TemporaryDirectory() as tmp:
        app = Path(tmp) / 'app'
        app.mkdir()
        for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
            src = Path(args.fonts_dir) / name
            if src.exists():
                shutil.copyfile(src, app / name)
        (app / 'index.html').write_text(HTML)
        dump = Path(tmp) / 'out.argb'
        res = subprocess.run([
            args.view_bin, '--meditation', '--app', str(app), '--viewport', f'{w}x{h}',
            '--backend', args.backend, '--dump', str(dump), '--run-ms', '80'
        ], capture_output=True, text=True, check=True)
        out = res.stdout + res.stderr
        if 'exceptions=0' not in out or 'CONIC_GRADIENT_PASS' not in out:
            raise AssertionError(out)
        raw = dump.read_bytes()
        assert len(raw) == w * h * 4
        # #pie (10..90, 10..90), center (50, 50): TR=red, BR=green, BL=blue, TL=yellow
        assert close(rgb_at(raw, w, 70, 30), (220, 20, 20)), rgb_at(raw, w, 70, 30)
        assert close(rgb_at(raw, w, 70, 70), (20, 170, 40)), rgb_at(raw, w, 70, 70)
        assert close(rgb_at(raw, w, 30, 70), (20, 60, 220)), rgb_at(raw, w, 30, 70)
        assert close(rgb_at(raw, w, 30, 30), (235, 200, 20)), rgb_at(raw, w, 30, 30)
        # #rot (100..180, 10..90), center (140, 50): from 90deg -> BR=red, TR/BL/TL=blue
        assert close(rgb_at(raw, w, 160, 70), (220, 20, 20)), rgb_at(raw, w, 160, 70)
        assert close(rgb_at(raw, w, 160, 30), (20, 60, 220)), rgb_at(raw, w, 160, 30)
        assert close(rgb_at(raw, w, 120, 70), (20, 60, 220)), rgb_at(raw, w, 120, 70)
        # #rep (190..270, 10..90), center (230, 50): 0..45=red, 45..90=blue, 90..135=red, 135..180=blue
        assert close(rgb_at(raw, w, 240, 20), (220, 20, 20)), rgb_at(raw, w, 240, 20)
        assert close(rgb_at(raw, w, 260, 40), (20, 60, 220)), rgb_at(raw, w, 260, 40)
        assert close(rgb_at(raw, w, 260, 60), (220, 20, 20)), rgb_at(raw, w, 260, 60)
        assert close(rgb_at(raw, w, 240, 80), (20, 60, 220)), rgb_at(raw, w, 240, 80)
        # #masked (10..90, 100..180): right half visible blue-teal, left half transparent -> white
        assert close(rgb_at(raw, w, 70, 140), (20, 140, 200)), rgb_at(raw, w, 70, 140)
        assert close(rgb_at(raw, w, 30, 140), (255, 255, 255)), rgb_at(raw, w, 30, 140)
        # #shorthand-mask (100..180, 100..180): right half magenta, left half white
        assert close(rgb_at(raw, w, 160, 140), (190, 50, 140)), rgb_at(raw, w, 160, 140)
        assert close(rgb_at(raw, w, 120, 140), (255, 255, 255)), rgb_at(raw, w, 120, 140)
    print(f'OK conic-gradient ({args.backend})')


if __name__ == '__main__':
    main()
