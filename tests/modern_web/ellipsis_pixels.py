# Aster | Text overflow pixel regression | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""The ellipsized row must match explicit ink and differ from ordinary clipping."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

HTML = """<!doctype html><meta charset=utf-8><style>
*{margin:0;padding:0}body{font:20px/32px Test;color:black;background:white}
.row{width:80px;height:32px;overflow:hidden;white-space:nowrap}
#actual{text-overflow:ellipsis}
</style>
<div class=row id=actual>HHHHHHHHHHHHHHHHHHHH</div>
<div class=row id=reference>HHHH…</div>
<div class=row id=control>HHHHHHHHHHHHHHHHHHHH</div>
<span id=measure>HHHH…</span><script>
const width=Math.ceil(document.querySelector('#measure').getBoundingClientRect().width)+2;
for(const e of document.querySelectorAll('.row'))e.style.width=width+'px';
</script>"""

def main():
    binary,fonts,backend=sys.argv[1:]
    with TemporaryDirectory() as tmp:
        root=Path(tmp)
        (root/'index.html').write_text(HTML,encoding='utf-8')
        for name in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
            font=Path(fonts)/name
            try:
                os.link(font,root/name)
            except OSError:
                shutil.copyfile(font,root/name)
        output=root/'frame.argb'
        p=subprocess.run([binary,'--app',root,'--backend',backend,'--viewport','160x144',
                          '--headless','--frames','1','--dump',output],capture_output=True,text=True,timeout=25)
        if p.returncode or 'exceptions=0' not in p.stdout:
            raise RuntimeError(p.stdout+p.stderr)
        frame=output.read_bytes()
    assert len(frame)==160*144*4
    stride=160*32*4
    actual,reference,control=[frame[i*stride:(i+1)*stride] for i in range(3)]
    assert actual==reference, 'ellipsized line differs from four glyphs followed by U+2026'
    assert sum(abs(a-b)>35 for a,b in zip(control,reference))>100, 'negative control failed to distinguish clipping'
    assert min(reference[0::4])<64, 'missing reference ink'

if __name__=='__main__':
    main()
