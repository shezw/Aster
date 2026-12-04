# Aster | Check viewport box observations and actual covered targets | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import shutil
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

binary,fonts,backend=sys.argv[1:]
with TemporaryDirectory() as temp:
    root=Path(temp)
    for font in Path(fonts).glob('*.?tf'): shutil.copy(font,root/font.name)
    (root/'index.html').write_text('''<!doctype html><style>
        body{margin:0} button,p,div{position:absolute;left:0;top:0;width:100px;height:35px;margin:0}
        button{top:50px} #other{top:200px} #cover{background:blue}section{position:absolute;top:90px}
        </style><p>Covered <span>text</span></p><button>Ready</button>
        <div id="cover"></div><button hidden>Hidden</button><p id="other">Outside</p>
        <section hidden>Expanded</section><script>
        const panel=document.querySelector('section');
        if('hidden' in panel)panel.hidden=false;else panel.setAttribute('hidden',false);
        </script>''')
    cmd=[binary,'--backend',backend,'--app',root,'--viewport','180x120','--headless','--run-ms','1',
         '--trace-boxes','button,p,section']
    proc=subprocess.run(cmd,capture_output=True,text=True,timeout=15,check=True)
    boxes=[row for row in proc.stderr.splitlines() if row.startswith('window-box')]
    assert len(boxes)==3 and any(row.endswith('text=Expanded') for row in boxes),boxes
    assert any('center-hit=0 point=-1,-1 text=Covered text' in row for row in boxes),boxes
    assert any('center-hit=1' in row and row.endswith('text=Ready') for row in boxes),boxes
    bad=subprocess.run([*cmd[:-1],'['],capture_output=True,text=True,timeout=15)
    assert bad.returncode!=0 and 'status=ok ' not in bad.stdout,bad.stdout
