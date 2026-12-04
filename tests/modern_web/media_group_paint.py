# Aster | CSS group conditions across a live viewport resize | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

from govuk_task import packet


def resize(width, height, ms):
    event = packet(13,0,0,ms)
    struct.pack_into('<II',event,64,width,height)
    return event


binary, fonts, backend = sys.argv[1:]
with TemporaryDirectory() as tmp:
    work = Path(tmp)
    for f in Path(fonts).glob('Noto*'):
        (work/f.name).symlink_to(f.resolve())
    (work/'index.html').write_text('''<!doctype html><meta charset=utf-8>
    <style>
    html, body { margin:0; background:white }
    #badge, #motion { position:absolute; top:10px; width:24px; height:24px; background:#a72c33 }
    #badge { left:10px } #motion { left:54px; animation: highlight 1s linear -0.5s paused both }
    @layer base, theme;
    @layer base { #badge::after { content:""; position:absolute; width:8px; height:8px; background:#a72c33 } }
    @keyframes highlight { from, to { background-color:#a72c33 } }
    @media (min-width:300px) {
      @supports (display:block) {
        #badge { background:#15804c }
        @layer theme { #badge::after { background:#163db9 } }
        @keyframes highlight { from, to { background-color:#15804c } }
      }
      @supports (unknown:none) { #badge { background:black } }
    }
    </style><div id=badge></div><div id=motion></div>''')
    events = packet(1,0,0,0)+packet(0,90,45,70)+packet(2,90,45,95)
    events += resize(330,60,160)+packet(0,90,45,280)+packet(2,90,45,305)
    events += resize(220,60,380)+packet(0,90,45,510)+packet(2,90,45,535)
    (work/'inputs').write_bytes(events)
    cmd = [binary,'--meditation','--app',work,'--backend',backend,'--viewport','220x60',
           '--budget-mib','8','--timed-replay',work/'inputs','--replay-checkpoints',work,'--run-ms','650']
    result = subprocess.run(cmd,capture_output=True,text=True,timeout=25)
    assert result.returncode==0 and 'status=ok exceptions=0' in result.stdout+result.stderr,result.stderr
    red='a72c33'
    for index,width,expected in [(1,220,[red]*3),(4,330,['15804c','163db9','15804c']),(7,220,[red]*3)]:
        buf=(work/f'{index}.argb').read_bytes()
        assert len(buf)==width*60*4,(index,len(buf))
        colors=[]
        for x,y in [(22,24),(13,13),(60,20)]:
            offset=4*(y*width+x)
            colors.append(buf[offset:offset+3][::-1].hex())
        assert colors==expected,(backend,index,colors,expected)
