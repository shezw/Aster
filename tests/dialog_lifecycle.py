# Aster | Dialog lifecycle and author event reentrancy | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
import shutil
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

PAGE = """<!doctype html><button id="launch">Launch</button><dialog id="panel"><button>Inside</button></dialog>
<script>
const d=document.querySelector('dialog'), launch=document.querySelector('#launch'), log=[];
function check(value,label){if(!value)throw Error(label);log.push(label)}
function veto(e){check(e instanceof ToggleEvent && e.oldState==='closed' && e.newState==='open' && e.source===null,'beforetoggle');e.preventDefault()}
d.addEventListener('beforetoggle',veto,{once:true});d.showModal();check(!d.open,'vetoed opening');
let toggles=[],closed=0;
d.ontoggle=e=>toggles.push([e.oldState,e.newState]);
d.onclose=()=>{++closed};
d.show();check(d.open && !d.matches(':modal'),'nonmodal');launch.focus();check(document.activeElement===launch,'nonmodal permits background focus');
d.close();check(!closed && !toggles.length,'events asynchronous');
setTimeout(()=>{
 check(closed===1 && JSON.stringify(toggles)==='[["closed","closed"]]','coalesced toggle and close');
 d.closedBy='none';d.showModal();check(d.matches(':modal'),'modal selector');
 d.addEventListener('cancel',e=>{check(e.cancelable,'requestClose cancelable');d.requestClose('recursive');e.preventDefault()},{once:true});
 d.requestClose('ignored');check(d.open && d.returnValue==='','reentrant cancel');
 d.requestClose('done');check(!d.open && d.returnValue==='done','programmatic close despite closedby none');
 launch.focus();d.showModal();d.remove();check(!d.matches(':modal') && d.open,'detach unblocks document');
 launch.focus();check(document.activeElement===launch,'background operational after detach');
 document.body.appendChild(d);check(!d.matches(':modal'),'reattaches as nonmodal');
 const source=document.createElementNS('http://www.w3.org/2000/svg','svg');
 check(new ToggleEvent('toggle',{source}).source===source,'arbitrary Element source');
 console.log('DIALOG_PASS '+JSON.stringify(log))
},20)
</script>"""

with TemporaryDirectory() as folder:
    app=Path(folder)
    for font in Path(sys.argv[2]).glob('*.ttf'):
        shutil.copyfile(font,app/font.name)
    (app/'index.html').write_text(PAGE)
    p=subprocess.run([sys.argv[1],'--app',app,'--run-ms','125','--stack-limit','4194304'],capture_output=True,text=True,timeout=30)
    rows=[json.loads(line) for line in p.stdout.splitlines() if line.startswith('{')]
    logs=[r for r in rows if r.get('kind')=='console' and r.get('message','').startswith('DIALOG_PASS ')]
    final=next((r for r in rows if r.get('kind')=='result'),{})
    if p.returncode or len(logs)!=1 or final.get('status')!='ok' or final.get('exceptions')!=0 or final.get('closed_live')!=final.get('instance_live'):
        raise SystemExit(p.stdout[-4500:]+p.stderr[-2000:])
    assert len(json.loads(logs[0]['message'].split(' ',1)[1]))==14
    print(logs[0]['message'])
