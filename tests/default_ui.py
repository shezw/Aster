# Aster | A S T E R | 2026-11-21
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise blocking, asynchronous and built-in controls using real host input."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from key_replay import write_keys

PAGE="""<!doctype html><meta charset=utf-8><style>body{background:#eef3f6}</style>
<button id=focus>Focus</button><script>
const events=[],el=document.getElementById('focus');let timer=false,pending=true;
el.focus();setTimeout(()=>{timer=pending},0);
events.push(alert('Start')===undefined,confirm('Accept'),confirm('Cancel'),
            prompt('Name','Default'),prompt('Cancel edit','Keep'),timer);
const api=aster.ui;
const first=api.confirm('First');const second=api.prompt('Second','Initial');
first.then(x=>{events.push('first:'+x,'async-timer:'+timer);pending=false;});second.then(x=>events.push('second:'+x));
document.addEventListener('keydown',e=>{
 if(e.key==='F2'){events.push('focus:'+document.activeElement.id);
    const toast=api.toast('Saved',{duration:0});events.push(toast.close(),toast.close());
    toast.closed.then(x=>events.push('toast:'+x));
    const job=api.progress({message:'Reading',value:1,max:4,cancellable:true,onCancel:()=>events.push('onCancel')});
    events.push(job.update({message:'Complete',value:4}),job.cancel(),job.update(0));job.closed.then(x=>events.push('job:'+x));}
 if(e.key==='F3'){events.push('nested:'+confirm('Nested decision'));}
 if(e.key==='F4'){console.log('UI='+JSON.stringify(events));api.progress({message:'Visible progress',value:.5});}
});
</script>"""

def packet(kind, text='', x=None, y=None, pointer=1):
    raw=text.encode();data=bytearray(156+len(raw));data[:4]=b'AIN1'
    struct.pack_into('<II',data,4,len(data),kind)
    if x is not None:
        struct.pack_into('<QIIIff',data,24,pointer,1,1 if kind==0 else 0,0,x,y)
    struct.pack_into('<I',data,88,len(raw));data[156:]=raw
    return data

def trial(args,root):
    source=root/'index.html';source.write_text(PAGE)
    tests=Path(__file__).resolve().parent
    subprocess.run([sys.executable,str(tests/'make_view_fixtures.py'),str(root/'fixture'),str(root),str(args.fonts)],check=True)
    replay=root/'events.ainp'
    def keys(*names):
        f=root/'keys';write_keys(f,names);return f.read_bytes()
    # Use the standard input codec for two contacts plus IME preedit/commit.
    replay.write_bytes(keys('Enter','Enter','Escape')+
        packet(8)+packet(9,'测')+packet(10,'测试')+keys('Enter','Escape')+
        packet(0,x=515,y=280)+packet(0,x=400,y=280,pointer=2)+
        packet(2,x=400,y=280,pointer=2)+packet(2,x=515,y=280)+
        packet(7,'A👩‍🔬Z')+keys('ArrowLeft','Backspace','Home')+packet(7,'X')+keys('Delete','End','Enter','F2','F3','Enter','F4'))
    expected=[True,True,False,'测试',None,False,'first:true','async-timer:true','second:XZ','focus:focus',
              True,False,True,True,False,'toast:closed','onCancel','job:cancelled','nested:true']
    for app in ('app','app.astp'):
        path=root/'target.argb'
        cmd=[str(args.host.resolve()),'--app',str(root/'fixture'/app),'--backend',args.backend,
             '--frames','4','--replay',str(replay),'--dump',str(path)]
        if not args.window:cmd.append('--headless')
        r=subprocess.run(cmd,text=True,capture_output=True,timeout=50)
        lines=[json.loads(l[3:]) for l in r.stderr.splitlines() if l.startswith('UI=')]
        if r.returncode or len(lines)!=1:raise RuntimeError((r.returncode,r.stdout,r.stderr))
        actual=lines[0]
        assert actual==expected,(actual,expected)
        pixels=path.read_bytes()
        sample=lambda x,y:struct.unpack_from('=I',pixels,(800*y+x)*4)[0]&0xffffff
        assert sample(350,445)==0x20568c and sample(540,445)==0xdfe6ed,(hex(sample(350,445)),hex(sample(540,445)))
        print(json.dumps(dict(backend=args.backend,app=app,events=actual,host=r.stdout.strip()),ensure_ascii=False))
    # Exercise the same shipped page an application author runs from the README.
    source.write_text((tests.parent/'examples/default-ui/index.html').read_text()+"""
<script>document.addEventListener('keydown',e=>{if(e.key==='F12')
console.log('APP-UI='+document.getElementById('output').textContent);});</script>""")
    subprocess.run([sys.executable,str(tests/'make_view_fixtures.py'),str(root/'fixture'),str(root),str(args.fonts)],check=True)
    replay.write_bytes(keys('Tab','Enter')+packet(7,'Station 2')+keys('Enter','F12','Tab','Tab','Enter','Enter','F12'))
    for app in ('app','app.astp'):
        cmd=[str(args.host.resolve()),'--app',str(root/'fixture'/app),'--backend',args.backend,
             '--frames','4','--replay',str(replay)]
        if not args.window:cmd.append('--headless')
        run=subprocess.run(cmd,text=True,capture_output=True,timeout=50)
        values=[l[7:] for l in run.stderr.splitlines() if l.startswith('APP-UI=')]
        if run.returncode or values!=['Station 2','Counter reset']:raise RuntimeError((run.stdout,run.stderr,values))
        print(json.dumps(dict(backend=args.backend,app=app,example=values,host=run.stdout.strip())))
if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('host',type=Path);parser.add_argument('fonts',type=Path)
    parser.add_argument('backend');parser.add_argument('--window',action='store_true');args=parser.parse_args()
    with tempfile.TemporaryDirectory() as temporary:trial(args,Path(temporary))
