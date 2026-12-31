#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Canvas DOM/pixels remain usable without a linked graphics backend."""
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()
symbols = subprocess.check_output(['nm', str(binary)], text=True)
assert not re.search(r'\b_?(?:roman_|xfont_|cairo_|pixman_|tvg_|SDL_|FT_|hb_|fribidi_|ubidi_(?!getClass_|props_)|aster_graphics_create|aster_text_create)[A-Za-z0-9_]*\b', symbols)
with tempfile.TemporaryDirectory(prefix='aster-canvas-no-renderer-') as temporary:
    app = Path(temporary)
    (app/'index.html').write_text('''<!doctype html><body><canvas id=c></canvas><script>
    const c=document.getElementById('c');
    if(!(c instanceof HTMLCanvasElement)||c.width!==300||c.height!==150)throw Error('Canvas DOM');
    c.width=32;c.height=24;
    if(c.getContext('2d')!==null||c.getContext('webgl')!==null)throw Error('Renderer must be absent');
    const clone=c.cloneNode();if(clone.width!==32||clone.height!==24)throw Error('clone dimensions');
    const image=new ImageData(2,3);image.data[0]=255;
    const p=new Path2D('M0 0L8 0L8 8Z'),q=new Path2D(p);q.addPath(q,{e:10});q.roundRect(0,0,12,8,2);
    if(!(q instanceof Path2D))throw Error('Path2D without renderer');
    if(image.width!==2||image.height!==3||image.data.length!==24||image.data[0]!==255)throw Error('pixel object');
    const other=document.implementation.createHTMLDocument();other.body.append(c);
    if(c.getContext('2d')!==null)throw Error('adoption should not create renderer');
    console.log('CANVAS_NO_RENDERER_PASS');
    </script>''')
    run = subprocess.run([str(binary), '--app', str(app), '--run-ms', '0', '--stack-limit', '4194304'],
                         capture_output=True, text=True, timeout=45)
    assert run.returncode == 0, run.stdout+run.stderr
    rows = [json.loads(line) for line in run.stdout.splitlines()]
    assert any(r.get('message') == 'CANVAS_NO_RENDERER_PASS' for r in rows), rows
    assert rows[-1]['status'] == 'ok' and rows[-1]['exceptions'] == 0, rows
print('PASS Canvas without renderer: dimensions, pixels, adoption; no graphics, font engine or SDL linkage')
