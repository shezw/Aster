#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Actual SDL-window network demo, both backends and directory/package sources."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

if sys.platform.startswith('linux'):os.environ.setdefault('SDL_FRAMEBUFFER_ACCELERATION','0')
binary=Path(sys.argv[1]).resolve();fonts=Path(sys.argv[2]).resolve();root=Path(__file__).resolve().parents[1]
server=subprocess.Popen([sys.executable,str(root/'tools/network_demo_server.py'),'--port','0'],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True)
try:
    endpoint=server.stdout.readline().strip();assert endpoint.startswith('http://127.0.0.1:')
    with tempfile.TemporaryDirectory(prefix='aster-network-view-') as temp:
        app=Path(temp)/'app';shutil.copytree(root/'examples/network-services',app)
        imported='--css-imports' in sys.argv[3:]
        if imported:
            (app/'styles').mkdir();(app/'app.css').rename(app/'styles/application.css')
            (app/'app.css').write_text("/* Aster CSS import window fixture */\n@import 'styles/application.css';\n")
            with (app/'demo.js').open('a') as f:
                f.write("\nif(getComputedStyle(document.querySelector('h1')).color!=='rgb(142, 217, 199)' || document.querySelector('input').getBoundingClientRect().width!==340)throw Error('imported view styles/layout');console.log('CSS_IMPORT_VIEW_PASS');\n")
        (app/'config.json').write_text(json.dumps({'endpoint':endpoint,'autoRun':True}))
        for path in fonts.iterdir():
            if path.suffix in ('.ttf','.otf') or 'OFL' in path.name or 'LICENSE' in path.name:shutil.copy(path,app/path.name)
        archive=Path(temp)/'app.astp'
        subprocess.run([sys.executable,str(root/'tools/pack.py'),str(app),str(archive)],check=True,capture_output=True)
        for backend in ('roman','cairo','thorvg'):
            for source in (app,archive):
                result=subprocess.run([str(binary),'--app',str(source),'--backend',backend,'--budget-mib','16','--frames','160'],capture_output=True,text=True,timeout=35)
                assert result.returncode==0 and 'NETWORK_DEMO_PASS' in result.stderr and 'Cancellation: aborted' in result.stderr,(result.returncode,result.stdout,result.stderr)
                if imported:assert 'CSS_IMPORT_VIEW_PASS' in result.stderr,result.stderr
                assert 'video=dummy' not in result.stdout and 'video=headless' not in result.stdout,result.stdout
                print(json.dumps({'backend':backend,'source':source.name,'stdout':result.stdout,'events':result.stderr}),flush=True)
finally:server.terminate();server.wait(timeout=5)
print('PASS: two actual-window backends, directory and package network demo')
