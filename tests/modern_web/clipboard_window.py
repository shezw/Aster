# Aster | Desktop copying and cutting across two isolated Linux processes | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run under a fresh xvfb-run display; never touch the desktop session clipboard."""
import argparse
import json
import os
import shutil
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import time

SAMPLE = """<!doctype html><meta charset="utf-8"><title>Clipboard witness</title>
<style>body{font:20px sans-serif;background:white;color:black}textarea{width:280px;height:40px}
output{display:block;font:20px sans-serif}</style>
<textarea>North 😀 South</textarea><output>Ready</output><script>
const field=document.querySelector("textarea"),out=document.querySelector("output");
field.focus();field.setSelectionRange(6,8);
field.addEventListener('copy',()=>out.textContent='Copied');
field.addEventListener('input',e=>{out.textContent=e.inputType+' | '+field.value;
console.log('clipboard-result='+out.textContent)});
</script>"""
READER = """
import ctypes, ctypes.util
sdl=ctypes.CDLL(ctypes.util.find_library('SDL2') or 'libSDL2-2.0.so.0')
assert sdl.SDL_Init(0x20)==0
sdl.SDL_GetClipboardText.restype=ctypes.c_void_p
sdl.SDL_free.argtypes=[ctypes.c_void_p]
p=sdl.SDL_GetClipboardText();assert p
try: print(ctypes.string_at(p).decode('utf-8'))
finally: sdl.SDL_free(p);sdl.SDL_Quit()
"""

def read_clipboard():
    return subprocess.check_output([sys.executable,'-c',READER],text=True,timeout=4).rstrip('\n')

def xdo(*args):
    return subprocess.check_output(['xdotool',*args],text=True,timeout=5).strip()

def require_isolated_xvfb():
    display=os.environ.get('DISPLAY','')
    # A caller might have Xvfb and a personal X server running simultaneously.
    # Match the exact display argument to a live Xvfb before sending shortcuts.
    server=display.split('.')[0]
    safe=False
    for cmd in Path('/proc').glob('[0-9]*/cmdline'):
        try: argv=cmd.read_bytes().split(b'\0')
        except OSError: continue
        if argv and Path(os.fsdecode(argv[0])).name=='Xvfb' and server.encode() in argv[1:]:
            safe=True;break
    if not safe:raise SystemExit('A dedicated Xvfb display is required')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path);p.add_argument('fonts',type=Path)
    p.add_argument('backend',choices=('roman','cairo','thorvg'));p.add_argument('output',type=Path)
    args=p.parse_args()
    require_isolated_xvfb()
    args.output.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory() as tmp:
        app=Path(tmp);(app/'index.html').write_text(SAMPLE)
        for f in args.fonts.iterdir():
            if f.suffix in ('.ttf','.otf'):shutil.copyfile(f,app/f.name)
        cmd=[str(args.binary.resolve()),'--app',str(app),'--backend',args.backend,'--budget-mib','8','--viewport','320x160']
        initial=subprocess.run(cmd+['--frames','2','--dump',str(args.output/'before.argb')],capture_output=True,text=True,timeout=15)
        assert initial.returncode==0,initial.stdout+initial.stderr
        with (args.output/'host.log').open('w') as log:
            proc=subprocess.Popen(cmd+['--run-ms','6500','--dump',str(args.output/'after.argb')],stdout=log,stderr=log)
            try:
                win=xdo('search','--sync','--onlyvisible','--pid',str(proc.pid)).splitlines()[0]
                xdo('windowfocus','--sync',win)
                deadline=time.monotonic()+4;copied=''
                while time.monotonic()<deadline and not copied:
                    xdo('key','ctrl+c')
                    copied=read_clipboard()
                    if not copied:time.sleep(.05)
                assert copied=='😀',repr(copied)
                xdo('key','ctrl+x');status=proc.wait(timeout=12)
            finally:
                if proc.poll() is None:proc.kill();proc.wait()
        log=(args.output/'host.log').read_text()
        expected='clipboard-result=deleteByCut | North  South'
        assert status==0 and expected in log and 'exceptions=0' in log,log
        from PIL import Image,ImageChops
        frames=[]
        for name in ('before','after'):
            frame=Image.frombytes('RGBA',(320,160),(args.output/(name+'.argb')).read_bytes(),'raw','BGRA').convert('RGB')
            frame.save(args.output/(name+'.png'));frames.append(frame)
        delta=ImageChops.difference(*frames).getbbox();assert delta,delta
        result=dict(externalProcessRead=copied,inputType='deleteByCut',value='North  South',changedBounds=delta,hostExit=status)
        (args.output/'result.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
        print(json.dumps(result,ensure_ascii=False))

if __name__=='__main__':main()
