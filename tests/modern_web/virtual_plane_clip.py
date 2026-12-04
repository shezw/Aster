# Aster | Nested overflow clipping on a virtual editing surface | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

binary, fonts, backend = sys.argv[1:]
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for font in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
        shutil.copyfile(Path(fonts)/font, root/font)
    frames = []
    for size in (320, 16777216):
        (root/'index.html').write_text(f"""<!doctype html><style>
            body {{ margin:0; background:white }}
            .port {{ position:absolute; left:30px; top:38px; width:150px; height:110px; overflow:hidden }}
            .plane {{ position:absolute; left:12px; top:9px; width:{size}px; height:{size}px; overflow:hidden }}
            .row {{ position:absolute; left:-8px; top:7px; width:190px; height:30px;
                    background:#06a050; color:white; font:18px sans-serif }}
            </style><div class="port"><div class="plane"><div class="row">Line 8</div></div></div>""")
        raw = root/'frame.argb'
        subprocess.run([binary, '--app', tmp, '--backend', backend, '--headless', '--viewport', '360x240',
                        '--run-ms', '80', '--dump', raw], check=True, timeout=20)
        frames.append(raw.read_bytes())
    assert frames[0] == frames[1], 'visible rectangle changed with virtual surface extent'
    def rgb(x, y):
        start = 4*(360*y+x)
        blue, green, red, alpha = frames[1][start:start+4]
        return red, green, blue
    assert rgb(160,68) == (6,160,80), 'visible row missing'
    assert rgb(39,68) == (255,255,255), 'inner clip leaked'
    assert rgb(184,68) == (255,255,255), 'outer clip leaked'
