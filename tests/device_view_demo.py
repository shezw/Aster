#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run device methods and state updates in actual SDL windows, both backends."""
import json
from host_memory import closed_memory_matches
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
if sys.platform.startswith('linux'):os.environ.setdefault('SDL_FRAMEBUFFER_ACCELERATION','0')
binary=Path(sys.argv[1]).resolve();fonts=Path(sys.argv[2]).resolve();root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='aster-device-view-') as temp:
    app=Path(temp)/'app';shutil.copytree(root/'examples/device-access',app)
    for path in fonts.iterdir():
        if path.suffix in ('.ttf','.otf') or 'OFL' in path.name or 'LICENSE' in path.name:shutil.copy(path,app/path.name)
    package=Path(temp)/'app.astp'
    subprocess.run([sys.executable,str(root/'tools/pack.py'),str(app),str(package)],check=True,capture_output=True)
    for backend in ('cairo','thorvg'):
        for source in (app,package):
            run=subprocess.run([str(binary),'--app',str(source),'--backend',backend,'--budget-mib','16',
                '--frames','120','--mock-devices','--deny-network'],capture_output=True,text=True,timeout=35)
            assert run.returncode==0 and 'DEVICE_DEMO_PASS' in run.stderr,(run.returncode,run.stdout,run.stderr)
            assert 'video=dummy' not in run.stdout and 'video=headless' not in run.stdout,run.stdout
            assert closed_memory_matches(run.stdout),run.stdout
            print(json.dumps({'backend':backend,'source':source.name,'stdout':run.stdout,'events':run.stderr}),flush=True)
print('PASS: actual device windows, both backends, directory/package, network denied')
