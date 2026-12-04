# Aster | Window-reflecting content handler regression | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check the presented load result and the ordinary JS/C event paths at 8 MiB."""
from pathlib import Path
from tempfile import TemporaryDirectory
import shutil
import subprocess
import sys


def main():
    binary,fonts,backend=sys.argv[1:]
    with TemporaryDirectory() as tmp:
        root=Path(tmp)
        for font in Path(fonts).iterdir():
            if font.suffix in ('.ttf','.otf'):
                shutil.copyfile(font,root/font.name)
        shutil.copyfile(Path(__file__).with_suffix('.html'),root/'index.html')
        pixels=root/'frame.argb'
        proc=subprocess.run([binary,'--meditation','--app',tmp,'--viewport','200x112',
                             '--backend',backend,'--budget-mib','8','--run-ms','250',
                             '--trace-navigation','--dump',str(pixels)],capture_output=True,text=True,timeout=20)
        log=proc.stderr+proc.stdout
        if proc.returncode or 'WINDOW_HANDLERS_PASS' not in log or 'title=Handlers verified' not in log or 'status=ok exceptions=0' not in log or 'closed_blocks=1' not in log:
            raise SystemExit(log)
        buf=pixels.read_bytes()
        for y in range(40,80):
            row=buf[(200*y+12)*4:(200*y+148)*4]
            if row!=bytes.fromhex('4a7318ff')*136:
                raise SystemExit('load handler did not paint the ready panel')
        print(f'{backend}: trusted document load, handler order, target, scope and Window.onerror passed; 5440 ready pixels.')


if __name__=='__main__':
    main()
