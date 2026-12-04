# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check glyph metrics/outlines/rasters against the pinned eager FreeType."""
from pathlib import Path
import hashlib
import json
import subprocess
import sys
import zipfile

exe,root,name,step=sys.argv[1:]
cases=json.loads(Path(__file__).with_name('cff_stream_expected.json').read_text())['cases']
case=next(c for c in cases if c['name']==name and c['step']==int(step))
if Path(root).is_dir():
    content=(Path(root)/name).read_bytes()
else:
    with zipfile.ZipFile(root) as package:content=package.read(name)
assert hashlib.sha256(content).hexdigest()==case['font_sha256'], 'reference font changed'
output=subprocess.check_output([exe,root,name,step],text=True)
print(output,end='')
actual=[line for line in output.splitlines() if line.startswith('GLYPHS ')]
assert actual==case['glyphs'], (actual,case['glyphs'])
print('PASS: all reported glyph metrics, outlines and pixels equal eager reference')
