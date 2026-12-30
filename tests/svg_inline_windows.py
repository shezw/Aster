#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Windowed local/package SVG icon application, both backends, 8 MiB heap cap.
This is an incremental demo check, not the full Alpha 8 MiB acceptance app.
"""
from pathlib import Path
import json
from host_memory import closed_memory_matches
import os
import subprocess
import sys

binary,fixtures,output=map(lambda s:Path(s).resolve(),sys.argv[1:]);output.mkdir(parents=True,exist_ok=True)
if sys.platform.startswith('linux'):os.environ.setdefault('SDL_FRAMEBUFFER_ACCELERATION','0')
for backend in ('roman','cairo','thorvg'):
    for source in ('app','app.astp'):
        cmd=[str(binary),'--app',str(fixtures/source),'--backend',backend,'--frames','30','--budget-mib','8','--deny-network',
             '--dump',str(output/f'{backend}-{source}.argb')]
        run=subprocess.run(cmd,text=True,capture_output=True,timeout=45)
        row={'backend':backend,'source':source,'command':cmd,'returncode':run.returncode,'stdout':run.stdout,'stderr':run.stderr}
        (output/f'{backend}-{source}.json').write_text(json.dumps(row,indent=2))
        assert run.returncode==0 and 'SVG_ICONS_PASS' in run.stderr,row
        assert 'exceptions=0' in run.stdout and closed_memory_matches(run.stdout),row
        assert 'video=' in run.stdout and 'video=headless' not in run.stdout and 'video=dummy' not in run.stdout,row
        print(json.dumps(row),flush=True)
print('PASS windowed SVG icons: Cairo/ThorVG, directory/package, standard button callbacks, inherited theme and path mutation')
