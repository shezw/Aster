# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Stage the full dashboard without reducing its resource or DOM baseline."""
import shutil, sys
from pathlib import Path
root, source, fonts = map(Path, sys.argv[1:])
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pack import pack
app = root / 'app'
app.mkdir(parents=True, exist_ok=True)
for file in source.iterdir():
    if file.suffix in ('.html', '.css', '.js', '.png'):
        shutil.copyfile(file, app / file.name)
for name in ['NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf', 'noto-fonts-LICENSE.txt', 'noto-cjk-LICENSE.txt']:
    shutil.copyfile(fonts / name, app / name)
pack(app, root / 'app.astp')
(root / 'ready').write_text('ready\n')
