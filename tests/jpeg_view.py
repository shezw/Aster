# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Actual SDL-window format demo, both backends and directory/package."""
from pathlib import Path
import json
from host_memory import closed_memory_matches
import os
import subprocess
import sys
if sys.platform.startswith('linux'):os.environ.setdefault('SDL_FRAMEBUFFER_ACCELERATION','0')
binary=Path(sys.argv[1]).resolve();fixtures=Path(sys.argv[2]).resolve()
for backend in ('roman','cairo','thorvg'):
    for source in ('app','app.astp'):
        result=subprocess.run([str(binary),'--app',str(fixtures/source),'--backend',backend,
                               '--frames','60','--budget-mib','8','--deny-network'],capture_output=True,text=True,timeout=30)
        assert result.returncode==0 and 'JPEG_VIEW_PASS' in result.stderr,(result.stdout,result.stderr)
        assert 'exceptions=0' in result.stdout and closed_memory_matches(result.stdout),result.stdout
        assert 'video=' in result.stdout and 'video=dummy' not in result.stdout and 'video=headless' not in result.stdout,result.stdout
        print(json.dumps({'backend':backend,'source':source,'stdout':result.stdout,'stderr':result.stderr}),flush=True)
print('PASS JPEG windows: Cairo/ThorVG,directory/package,PNG/JPEG/progressive/EXIF,GIF rejected')
