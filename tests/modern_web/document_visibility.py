# Aster | Document visibility during presentation and dismissal | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify trusted visibility changes using only the meditation host and local files."""
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from govuk_task import packet


def page(name, body):
    return '''<!doctype html><style>*{margin:0;padding:0}a,button{display:block;width:120px;height:40px}</style>''' + body + '''
<script>
const name=''' + repr(name) + ''';
function verify(result,message){if(!result)throw Error(message)}
verify(document.visibilityState==="visible" && document.hidden===false,"initial presentation");
const inert=document.implementation.createHTMLDocument("");
verify(inert.hidden && inert.visibilityState==="hidden","inert document");
const getter=Object.getOwnPropertyDescriptor(Document.prototype,"hidden").get;
let rejected=false;try{getter.call(document.body)}catch(e){rejected=e instanceof TypeError}
verify(rejected && document.onvisibilitychange===null,"Document properties");
document.onvisibilitychange=function(e){
  verify(this===document && e.target===document && e.currentTarget===document && e.isTrusted &&
         e.bubbles && !e.cancelable && !e.composed,"Document event");
  verify(document.hidden===(document.visibilityState==="hidden"),"state agreement");
  console.log("VIS "+name+" "+document.visibilityState);
};
window.addEventListener("visibilitychange",e=>{
  verify(e.target===document && e.currentTarget===window && e.eventPhase===3,"Window bubble");
  console.log("BUBBLE "+name+" "+document.visibilityState);
});
</script>'''


def main():
    binary, fonts, backend = sys.argv[1:]
    with TemporaryDirectory() as tmp:
        root=Path(tmp)
        for font in Path(fonts).glob('*'):
            if font.suffix in ('.otf','.ttf'):
                shutil.copyfile(font,root/font.name)
        (root/'index.html').write_text(page('parent','<a href="#here">Fragment</a><a href="missing.html">Missing</a>'
            '<a target="_blank" href="child.html">Open</a><a href="next.html">Next</a><i id="here"></i>'))
        (root/'child.html').write_text(page('child','<button onclick="window.close()">Close</button>'))
        (root/'next.html').write_text(page('next','<p>Next</p><script>document.addEventListener("visibilitychange",()=>{'
            'if(document.hidden){alert("Closing");location.assign("discarded.html")}})</script>'))
        def run(actions,expected):
            events=bytearray(packet(1,200,170,0))
            for i,item in enumerate(actions,1):
                at=i*110
                if isinstance(item,tuple):
                    y=item[0]
                    events+=packet(0,50,y,at)+packet(2,50,y,at+35)
                else:
                    events+=packet(item,0,0,at)
            replay=root/'events.ainp'
            replay.write_bytes(events)
            proc=subprocess.run([binary,'--meditation','--app',tmp,'--backend',backend,
                '--budget-mib','8','--viewport','240x180','--timed-replay',str(replay),
                '--trace-navigation','--run-ms',str(len(actions)*110+280)],capture_output=True,text=True,timeout=30)
            log=proc.stderr+proc.stdout
            observed=[line for line in log.splitlines() if line.startswith(('VIS ','BUBBLE '))]
            wanted=[prefix+' '+state for state in expected for prefix in ('VIS','BUBBLE')]
            if proc.returncode or observed!=wanted or 'status=ok exceptions=0 ' not in log or 'closed_blocks=1 ' not in log:
                raise SystemExit(f'{log}\nExpected {wanted}, observed {observed}')
            return log
        # Visibility input is independent of focus. Repeated states, a fragment and
        # a failed replacement leave the presented document and its listeners intact.
        log=run([12,11,16,16,17,17,(20,),(60,),(100,),(20,),(140,)],
                ['parent hidden','parent visible','parent hidden','child hidden','parent visible','parent hidden','next hidden'])
        if 'target=file:///missing.html' not in log or 'target=file:///next.html' not in log:
            raise SystemExit(log)
        # Dismissing a stack must never flash the background parent visible.
        run([(100,)],['parent hidden','child hidden'])
        # A replacement made while the host is hidden starts hidden. The next
        # document uses a tailored bootstrap assertion for this run.
        successor=root/'next.html'
        successor.write_text(successor.read_text().replace('document.visibilityState==="visible" && document.hidden===false',
                                                         'document.visibilityState==="hidden" && document.hidden===true'))
        run([16,(140,),17],['parent hidden','next visible','next hidden'])
    print(f'{backend}: focus/visibility, idempotence, event flags and propagation, navigation, nested close, hidden replacement passed')


if __name__=='__main__':
    main()
