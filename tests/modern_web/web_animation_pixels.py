# Aster | Web Animations intermediate pixels on both drawing backends | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PAGE = """<!doctype html><style>
html,body{margin:0;background:white}
#box{position:absolute;left:32px;top:8px;width:16px;height:12px;
background:black;transform-origin:0 0;transform:scaleX(2)}
</style><div id="box"></div><script>
const motion=document.querySelector('#box').animate({translate:['-100%','0%'],opacity:[0,1]},
    {duration:1000,fill:'both'});
motion.pause();motion.currentTime=TIME;
</script>"""


def main():
    binary, fonts, backend = sys.argv[1:]
    with tempfile.TemporaryDirectory() as temp:
        app=Path(temp)
        for name in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
            shutil.copyfile(Path(fonts)/name,app/name)
        dump=app/'screen.argb'
        for ms,left,shade in [(250,20,191),(500,24,127),(750,28,64)]:
            (app/'index.html').write_text(PAGE.replace('TIME',str(ms)))
            proc=subprocess.run([binary,'--meditation','--app',app,'--viewport','96x40','--backend',backend,
                                 '--dump',dump,'--run-ms','120'],capture_output=True,text=True,timeout=10)
            if proc.returncode or 'exceptions=0' not in proc.stdout+proc.stderr:
                raise RuntimeError(proc.stdout+proc.stderr)
            raw=dump.read_bytes()
            assert len(raw)==96*40*4
            for y in range(40):
                for x in range(96):
                    expected=shade if left<=x<left+32 and 8<=y<20 else 255
                    i=(y*96+x)*4
                    if any(abs(v-expected)>1 for v in raw[i:i+3]):
                        raise AssertionError((backend,ms,x,y,expected,list(raw[i:i+3])))
    print(f'{backend} passed 3 intermediate frames, 11,520 pixels')


if __name__=='__main__':
    main()
