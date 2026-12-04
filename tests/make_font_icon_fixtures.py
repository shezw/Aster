# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
from pathlib import Path
import shutil
import subprocess
import sys
root, fonts = map(Path, sys.argv[1:])
project = Path(__file__).resolve().parents[1]
app = root / 'app'
shutil.copytree(project / 'examples/font-icons', app, dirs_exist_ok=True)
(app / 'fonts').mkdir(exist_ok=True)
for font in fonts.iterdir():
    if font.suffix in ('.ttf', '.otf'):
        shutil.copyfile(font, app / ('fonts' if font.name.startswith('AsterIcons') else '.') / font.name)
subprocess.run([sys.executable, str(project / 'tools/pack.py'), str(app), str(root / 'app.astp')], check=True)
(root / 'ready').write_text('ready\n')
