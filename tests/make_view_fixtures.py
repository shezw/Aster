# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Local document demo and equivalent STORE-font/DEFLATE-source package."""
from pathlib import Path
import shutil
import sys
import zipfile
out,source,fonts=map(Path,sys.argv[1:]);app=out/'app';app.mkdir(parents=True,exist_ok=True)
shutil.copyfile(source/'index.html',app/'index.html')
for name in ('app.css','app.js'):
    if (source/name).is_file():
        shutil.copyfile(source/name,app/name)
    else:
        (app/name).unlink(missing_ok=True)
for name in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'): shutil.copyfile(fonts/name,app/name)
with zipfile.ZipFile(out/'app.astp','w') as package:
    for file in sorted(app.iterdir()):
        package.write(file,file.name,compress_type=zipfile.ZIP_STORED if file.suffix in ('.ttf','.otf') else zipfile.ZIP_DEFLATED)
(out/'ready').write_text('ready\n')
