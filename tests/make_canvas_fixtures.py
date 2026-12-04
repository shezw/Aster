# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Prepare the Canvas demo with the standard host fonts and an equivalent package."""
from pathlib import Path
import shutil
import sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from pack import pack

output,font_source=map(Path,sys.argv[1:]);app=output/'app';app.mkdir(parents=True,exist_ok=True)
for name in ('index.html','app.js'):
    shutil.copyfile(ROOT/'examples/canvas-basic'/name,app/name)
for name in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
    shutil.copyfile(font_source/name,app/name)
pack(app,output/'app.astp')
