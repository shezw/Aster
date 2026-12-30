# Aster | A S T E R | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Offline meditation comparison for default overlay vs explicit classic scrollbars (15/17 px)."""
from array import array
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

VIEW_W = 480
VIEW_H = 360

PAGE = """<!doctype html><meta charset=utf-8>
<style>
html, body { margin: 0; padding: 0; background: #ffffff; }
.lane {
  width: 150px; height: 56px; overflow: auto;
  display: flex; flex-wrap: wrap; align-content: flex-start;
  background: #ffffff;
}
.lane button {
  box-sizing: border-box; width: 72px; height: 24px;
  border: 0; margin: 0; padding: 0; color: transparent;
  font: 12px/24px Test;
}
.a { background: #16a34a; }
.b { background: #1d4ed8; }
.tail { flex: 0 0 100%; height: 90px; background: #fef08a; }
#normal { position: absolute; left: 0; top: 0; }
#none { position: absolute; left: 160px; top: 0; scrollbar-width: none; }
#thin { position: absolute; left: 320px; top: 0; scrollbar-width: thin; }
#stable { position: absolute; left: 0; top: 70px; scrollbar-gutter: stable; }
#both { position: absolute; left: 160px; top: 70px; scrollbar-gutter: both-edges stable; }
#rtl { position: absolute; left: 320px; top: 70px; direction: rtl; }
#dual { position: absolute; left: 0; top: 140px; width: 150px; height: 60px; overflow: auto; }
#dual > div { width: 140px; height: 80px; }
#dyn { position: absolute; left: 160px; top: 140px; }
#dyn .tail { height: 10px; }
#narrow { position: absolute; left: 320px; top: 140px; width: 10px; height: 10px; overflow: scroll; }
</style>
<div id=normal class=lane><button class=a>A</button><button class=b>B</button><div class=tail></div></div>
<div id=none class=lane><button class=a>A</button><button class=b>B</button><div class=tail></div></div>
<div id=thin class=lane><button class=a>A</button><button class=b>B</button><div class=tail></div></div>
<div id=stable class=lane><button class=a>A</button><button class=b>B</button></div>
<div id=both class=lane><button class=a>A</button><button class=b>B</button></div>
<div id=rtl class=lane><button class=a>A</button><button class=b>B</button><div class=tail></div></div>
<div id=dual><div></div></div>
<div id=dyn class=lane><button class=a>A</button><button class=b>B</button><div class=tail></div></div>
<div id=narrow></div>
<script>
function laneMetrics(id) {
  const el = document.getElementById(id);
  const btns = el.querySelectorAll('button');
  const ra = btns[0].getBoundingClientRect();
  const rb = btns[1].getBoundingClientRect();
  return {
    cw: el.clientWidth, ch: el.clientHeight, cl: el.clientLeft,
    ow: el.offsetWidth, oh: el.offsetHeight,
    dy: Math.round(rb.top - ra.top),
    bLeft: Math.round(rb.left), bTop: Math.round(rb.top)
  };
}
const dyn = document.getElementById('dyn');
const dynTail = dyn.querySelector('.tail');
const dynBefore = laneMetrics('dyn');
dynTail.style.height = '90px';
const dynGrown = laneMetrics('dyn');
dynTail.style.height = '10px';
const dynRestored = laneMetrics('dyn');
const dual = document.getElementById('dual');
const narrow = document.getElementById('narrow');
const payload = {
  viewportW: document.documentElement.clientWidth,
  normal: laneMetrics('normal'),
  none: laneMetrics('none'),
  thin: laneMetrics('thin'),
  stable: laneMetrics('stable'),
  both: laneMetrics('both'),
  rtl: laneMetrics('rtl'),
  dual: { cw: dual.clientWidth, ch: dual.clientHeight, sw: dual.scrollWidth, sh: dual.scrollHeight },
  dynBefore, dynGrown, dynRestored,
  narrow: { cw: narrow.clientWidth, ch: narrow.clientHeight, ow: narrow.offsetWidth, oh: narrow.offsetHeight }
};
console.log('CLASSIC_SB_JSON:' + JSON.stringify(payload));
</script>"""


def parse_summary(stdout):
    out = {}
    for line in stdout.splitlines():
        if line.startswith('status='):
            for tok in line.split():
                if '=' in tok:
                    k, v = tok.split('=', 1)
                    out[k] = v
    return out


def parse_metrics(stderr):
    for line in stderr.splitlines():
        idx = line.find('CLASSIC_SB_JSON:')
        if idx >= 0:
            return json.loads(line[idx + len('CLASSIC_SB_JSON:'):])
    raise RuntimeError(f'Missing CLASSIC_SB_JSON in stderr:\n{stderr}')


def pixel_rgb(data, x, y):
    v = data[y * VIEW_W + x]
    return ((v >> 16) & 255, (v >> 8) & 255, v & 255)


def near(rgb, target, tol=5):
    return all(abs(a - b) <= tol for a, b in zip(rgb, target))


def run_case(host, app_dir, backend, extra_args, env_override, dump_path):
    cmd = [
        str(host.resolve()), '--meditation', '--app', str(app_dir),
        '--backend', backend, '--viewport', f'{VIEW_W}x{VIEW_H}',
        '--frames', '2', '--budget-mib', '8', '--dump', str(dump_path),
        *extra_args,
    ]
    env = os.environ.copy()
    env.pop('ASTER_SCROLLBAR_MODE', None)
    env.pop('ASTER_CLASSIC_SCROLLBAR_WIDTH', None)
    if env_override:
        env.update(env_override)
    proc = subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=90)
    if proc.returncode != 0:
        raise RuntimeError(f'host failed ({proc.returncode}):\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}')
    summary = parse_summary(proc.stdout)
    if summary.get('status') != 'ok' or summary.get('exceptions') != '0':
        raise AssertionError(('bad summary', summary, proc.stderr))
    if summary.get('video') != 'meditation':
        raise AssertionError(('expected meditation mode', summary))
    if summary.get('closed_blocks') != '1':
        raise AssertionError(('memory leak detected', summary))
    if int(summary.get('heap_peak', '0')) > 8 * 1024 * 1024:
        raise AssertionError(('exceeded 8 MiB budget', summary))
    data = array('I')
    with dump_path.open('rb') as stream:
        data.fromfile(stream, VIEW_W * VIEW_H)
    return parse_metrics(proc.stderr), data


def main():
    if len(sys.argv) != 4:
        sys.exit('usage: classic_scrollbars.py <aster_view_demo> <fonts_app_dir> <roman|cairo|thorvg>')
    host = Path(sys.argv[1])
    fonts_dir = Path(sys.argv[2])
    backend = sys.argv[3]
    with tempfile.TemporaryDirectory() as tmp:
        app_dir = Path(tmp) / 'app'
        app_dir.mkdir()
        (app_dir / 'index.html').write_text(PAGE, encoding='utf-8')
        font_src = fonts_dir / 'NotoSans-Regular.ttf'
        if font_src.exists():
            shutil.copy2(font_src, app_dir / 'NotoSans-Regular.ttf')

        # 1. Default overlay mode: completely unchanged
        m_ov, px_ov = run_case(host, app_dir, backend, [], None, Path(tmp) / 'ov.argb')
        assert m_ov['viewportW'] == VIEW_W
        assert m_ov['normal']['cw'] == 150 and m_ov['normal']['dy'] == 0
        assert m_ov['stable']['cw'] == 150 and m_ov['both']['cw'] == 150
        assert m_ov['rtl']['cl'] == 0 and m_ov['rtl']['cw'] == 150
        assert near(pixel_rgb(px_ov, 108, 12), (29, 78, 216)), ('overlay B row 1', pixel_rgb(px_ov, 108, 12))

        # 2. Classic 15 px (CLI)
        m15, px15 = run_case(host, app_dir, backend,
                             ['--scrollbar-mode', 'classic', '--classic-scrollbar-width', '15'],
                             None, Path(tmp) / 'c15.argb')
        assert m15['viewportW'] == VIEW_W
        assert m15['normal']['cw'] == 135 and m15['normal']['ow'] == 150 and m15['normal']['dy'] == 24
        assert m15['none']['cw'] == 150 and m15['none']['dy'] == 0
        assert m15['thin']['cw'] == 142 and m15['thin']['dy'] == 24
        assert m15['stable']['cw'] == 135 and m15['stable']['cl'] == 0
        assert m15['both']['cw'] == 120 and m15['both']['cl'] == 15
        assert m15['rtl']['cw'] == 135 and m15['rtl']['cl'] == 15
        assert m15['dual'] == {'cw': 135, 'ch': 45, 'sw': 140, 'sh': 80}
        assert m15['dynBefore']['cw'] == 150 and m15['dynBefore']['dy'] == 0
        assert m15['dynGrown']['cw'] == 135 and m15['dynGrown']['dy'] == 24
        assert m15['dynRestored']['cw'] == 150 and m15['dynRestored']['dy'] == 0
        assert m15['narrow'] == {'cw': 0, 'ch': 0, 'ow': 10, 'oh': 10}
        assert near(pixel_rgb(px15, 20, 36), (29, 78, 216)), ('classic 15 B row 2', pixel_rgb(px15, 20, 36))
        assert near(pixel_rgb(px15, 108, 12), (255, 255, 255)), ('classic 15 old row 1 empty', pixel_rgb(px15, 108, 12))
        assert not near(pixel_rgb(px15, 142, 12), (255, 255, 255)), ('classic 15 gutter visible', pixel_rgb(px15, 142, 12))

        # 3. Classic 17 px (CLI)
        m17, px17 = run_case(host, app_dir, backend,
                             ['--scrollbar-mode', 'classic', '--classic-scrollbar-width', '17'],
                             None, Path(tmp) / 'c17.argb')
        assert m17['normal']['cw'] == 133 and m17['normal']['ow'] == 150 and m17['normal']['dy'] == 24
        assert m17['none']['cw'] == 150 and m17['none']['dy'] == 0
        assert m17['thin']['cw'] == 141 and m17['thin']['dy'] == 24
        assert m17['both']['cw'] == 116 and m17['both']['cl'] == 17
        assert m17['rtl']['cw'] == 133 and m17['rtl']['cl'] == 17
        assert near(pixel_rgb(px17, 20, 36), (29, 78, 216)), ('classic 17 B row 2', pixel_rgb(px17, 20, 36))
        assert not near(pixel_rgb(px17, 141, 12), (255, 255, 255)), ('classic 17 gutter visible', pixel_rgb(px17, 141, 12))

        # 4. Classic via POSIX environment variables (default 15 px when width omitted)
        m_env, _ = run_case(host, app_dir, backend, [], {'ASTER_SCROLLBAR_MODE': 'classic'}, Path(tmp) / 'env.argb')
        assert m_env['normal'] == m15['normal']
        assert m_env['both'] == m15['both']

    print(f'PASS: classic scrollbars meditation comparison ({backend})')


if __name__ == '__main__':
    main()
