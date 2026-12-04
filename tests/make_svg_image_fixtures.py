#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Same SVG application from a directory and STORE/DEFLATE packages."""
from pathlib import Path
import shutil
import sys
import zipfile

root = Path(__file__).resolve().parents[1]
font_root, output = map(Path, sys.argv[1:])
app = output / 'app'
app.mkdir(parents=True, exist_ok=True)
for source in (root / 'examples/svg-images').glob('*'):
    if source.is_file():
        shutil.copy2(source, app / source.name)
shutil.copy2(font_root / 'NotoSans-Regular.ttf', app / 'NotoSans-Regular.ttf')
fixtures = {
    'broken.svg': '<svg xmlns="http://www.w3.org/2000/svg"><path>',
    'wrong-root.svg': '<html xmlns="http://www.w3.org/1999/xhtml"/>',
    'wrong-ns.svg': '<svg><rect width="20" height="20"/></svg>',
    'square.svg': '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100"><rect width="100" height="100"/></svg>',
    'forbidden.css': 'rect,use {fill:red!important}',
    'deep.svg': '<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20">' + '<g>'*160 + '<rect width="20" height="20"/>' + '</g>'*160 + '</svg>',
    'oversize.svg': '<svg xmlns="http://www.w3.org/2000/svg">' + ' '*(256*1024) + '</svg>',
    'whitespace.svg': ' '*(256*1024+1),
}
for name, source in fixtures.items():
    (app / name).write_text(source)
isolation = (app / 'badge.svg').read_text().replace('</svg>', '''
  <style>@import "forbidden.css"; @keyframes forbidden { from { color:red } to { color:red } } .ink { animation:forbidden 1s both }</style>
  <script>throw new Error('An SVG image must never run this script')</script>
  <foreignObject width="40" height="20"><template xmlns="http://www.w3.org/1999/xhtml"><img src="forbidden.png"/></template></foreignObject>
</svg>''')
(app / 'isolation.svg').write_text(isolation)
for name, method in [('store.astp', zipfile.ZIP_STORED), ('deflate.astp', zipfile.ZIP_DEFLATED)]:
    with zipfile.ZipFile(output / name, 'w') as package:
        for source in sorted(app.iterdir()):
            package.write(source, source.name, compress_type=zipfile.ZIP_STORED if source.suffix == '.ttf' else method)
(output / 'ready').write_text('SVG image fixtures\n')
