# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
from pathlib import Path
import shutil
import subprocess
import sys
root,images,fonts=map(Path,sys.argv[1:]);project=Path(__file__).resolve().parents[1]
app=root/'app';shutil.copytree(project/'examples/image-formats',app,dirs_exist_ok=True)
for name in ('baseline.jpg','progressive.jpg','subsample420.jpg','gray.jpg','orient-6-le.jpg','image-0.png','image.gif'):
    shutil.copyfile(images/name,app/name)
for font in fonts.iterdir():
    if font.suffix in ('.ttf','.otf') or 'LICENSE' in font.name or 'OFL' in font.name:shutil.copyfile(font,app/font.name)
subprocess.run([sys.executable,str(project/'tools/pack.py'),str(app),str(root/'app.astp')],check=True)
(root/'ready').write_text('ready\n')
