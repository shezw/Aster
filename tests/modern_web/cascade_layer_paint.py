# Aster | Check layer order in submitted pixels at the MCU target budget | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

binary, fonts, backend = sys.argv[1:]
with tempfile.TemporaryDirectory() as directory:
    app=Path(directory)
    for name in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
        shutil.copyfile(Path(fonts)/name,app/name)
    (app/'base.css').write_text('''
        #normal { background: red }
        #important { background: green !important }
        #rollback { background: green }
        @keyframes visibility { from, to { opacity: 0 } }
    ''')
    (app/'index.html').write_text('''<!doctype html><style>
        @layer base, theme;
        @import 'base.css' layer(base);
        html,body { margin:0; background:white }
        div { position:absolute; top:8px; width:20px; height:20px }
        #normal { left:8px } #important { left:36px }
        #rollback { left:64px } #motion { left:92px; background:green;
            animation:visibility 1s -0.5s linear paused }
        @layer theme {
            .tile { background:green }
            #important { background:red !important }
            #rollback { background:revert-layer !important }
            @keyframes visibility { from, to { opacity: 1 } }
        }
        @layer base { @keyframes visibility { from, to { opacity: 0 } } }
        #rollback { background:red !important }
    </style><div id=normal class=tile></div><div id=important></div>
    <div id=rollback></div><div id=motion></div>''')
    raw=app/'frame.argb'
    subprocess.run([binary,'--app',app,'--backend',backend,'--headless','--budget-mib','8',
                    '--viewport','128x40','--run-ms','140','--dump',raw],check=True,timeout=15)
    frame=raw.read_bytes()
    expected=bytearray(b'\xff\xff\xff\xff'*(128*40))
    for left in (8,36,64,92):
        for y in range(8,28):
            start=4*(128*y+left)
            expected[start:start+80]=b'\x00\x80\x00\xff'*20
    if frame!=expected:
        samples=[tuple(frame[4*(128*16+x):4*(128*16+x+1)]) for x in (16,44,72,100)]
        raise AssertionError(f'{backend} frame differs from the four 20px green squares: {samples}')

    def font_frame(styles):
        (app/'index.html').write_text('''<!doctype html><meta charset="utf-8"><style>
            body {margin:0;color:black;background:white}
            span {font:26px Probe}
            '''+styles+'</style><span>123456789</span>')
        subprocess.run([binary,'--app',app,'--backend',backend,'--headless','--budget-mib','8',
                        '--viewport','180x42','--run-ms','230','--dump',raw],check=True,timeout=15)
        return raw.read_bytes()

    def face(file):
        return '@font-face {font-family:Probe;src:url("'+file+'")}'

    sans=face('NotoSans-Regular.ttf')
    arabic=face('NotoNaskhArabic-Regular.ttf')
    sans_pixels=font_frame(sans)
    arabic_pixels=font_frame(arabic)
    assert sans_pixels!=arabic_pixels, 'The control fonts must produce distinguishable glyphs'
    layered=font_frame('@layer low, high; @layer high {'+arabic+'} @layer low {'+sans+'}')
    assert layered==arabic_pixels, 'Matching web fonts must respect layer order across source order'
