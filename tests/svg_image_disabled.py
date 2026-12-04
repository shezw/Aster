#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""A valid SVG file must fail as an image when SVG or XML is compiled out."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(prefix='aster-svg-image-off-') as directory:
    app = Path(directory)
    (app / 'valid.svg').write_text('<svg xmlns="http://www.w3.org/2000/svg" width="20" height="10"><rect width="20" height="10"/></svg>')
    interface_check = """
for(const name of ['SVGGraphicsElement','SVGGeometryElement','SVGSVGElement','SVGRect','SVGPoint','SVGMatrix'])
 if(typeof globalThis[name]!=='undefined')throw Error('Compiled-out SVG interface present: '+name);
const node=document.createElementNS('http://www.w3.org/2000/svg','rect');
if(!(node instanceof SVGElement))throw Error('SVG DOM/capability boundary');
for(const name of ['getBBox','getCTM','getScreenCTM','isPointInFill','isPointInStroke'])
 if(typeof node[name]!=='undefined')throw Error('Compiled-out SVG method present: '+name);
console.log('SVG_INTERFACES_DISABLED_PASS');
""" if '--no-svg-interfaces' in sys.argv else ''
    (app / 'index.html').write_text('<!doctype html><script>'+interface_check+'''

const image=new Image();image.onload=()=>console.error('SVG unexpectedly available');
image.onerror=()=>{if(!image.complete||image.naturalWidth!==0||image.naturalHeight!==0)console.error('invalid unavailable image state');else console.log('SVG_IMAGE_DISABLED_PASS')};
image.src='valid.svg';</script>''')
    run = subprocess.run([sys.argv[1], '--app', str(app), '--run-ms', '500', '--stack-limit', '2097152'], capture_output=True, text=True, timeout=20)
    rows = [json.loads(line) for line in run.stdout.splitlines()]
    result = next(row for row in rows if row.get('kind') == 'result')
    assert run.returncode == 0 and result['status'] == 'ok' and not result['exceptions'], run.stdout + run.stderr
    assert result['closed_live'] == result['instance_live'], result
    assert any(row.get('message') == 'SVG_IMAGE_DISABLED_PASS' for row in rows), run.stdout
    if interface_check:
        assert any(row.get('message') == 'SVG_INTERFACES_DISABLED_PASS' for row in rows), run.stdout
    print('PASS: valid SVG rejected as an image; error event and zero natural size; all application memory released')
