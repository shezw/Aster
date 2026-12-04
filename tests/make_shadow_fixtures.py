#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import shutil
import subprocess
import sys
from pathlib import Path

output,fonts=map(Path,sys.argv[1:3])
root=Path(__file__).resolve().parents[1]
app=output/'app'
app.mkdir(parents=True,exist_ok=True)
for path in (root/'examples'/(sys.argv[3] if len(sys.argv)>3 else 'css-shadows')).iterdir():
    if path.is_file():shutil.copy2(path,app/path.name)
for name in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
    shutil.copy2(fonts/name,app/name)
subprocess.run([sys.executable,str(root/'tools/pack.py'),str(app),str(output/'app.astp')],check=True)
