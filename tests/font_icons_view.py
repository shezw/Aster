# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Actual application font windows; GUI environments are supplied by the caller."""
from pathlib import Path
import json
from host_memory import closed_memory_matches
import os
import subprocess
import sys
if sys.platform.startswith('linux'): os.environ.setdefault('SDL_FRAMEBUFFER_ACCELERATION', '0')
binary, fixtures = (Path(value).resolve() for value in sys.argv[1:])
for backend in ('roman','cairo','thorvg'):
    for source in ('app', 'app.astp'):
        run = subprocess.run([str(binary), '--app', str(fixtures/source), '--backend', backend,
                              '--frames', '90', '--budget-mib', '8', '--deny-network'], capture_output=True, text=True, timeout=40)
        assert run.returncode == 0 and 'FONT_ICONS_PASS' in run.stderr, (run.stdout, run.stderr)
        assert 'exceptions=0' in run.stdout and closed_memory_matches(run.stdout), run.stdout
        assert 'video=' in run.stdout and 'video=dummy' not in run.stdout and 'video=headless' not in run.stdout, run.stdout
        print(json.dumps(dict(backend=backend, source=source, stdout=run.stdout, stderr=run.stderr)), flush=True)
print('PASS font windows: Cairo/ThorVG, directory/package, imported CSS, TTF/OTF, PUA/ligatures/composite ranges')
