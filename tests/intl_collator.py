# Aster | Native collation regression | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

fixture = Path(__file__).parent / 'modern_web/intl_collation/index.html'
checks = r"""<script>
const eq = (a,b) => { if(JSON.stringify(a)!==JSON.stringify(b)) throw Error(JSON.stringify([a,b])); };
const rows = () => Array.from(document.querySelectorAll('li'),n=>n.textContent);
eq(rows(),['Ål 1','Älg 2','Issue 2','Issue 10','Örn 2','Örn 10','Zebra 2']);
document.getElementById('language').click();
eq(rows(),['Issue 2','Issue 10','Zebra 2','Ål 1','Älg 2','Örn 2','Örn 10']);
const c = new Intl.Collator('en',{numeric:true,sensitivity:'base'});
eq(c.compare('issue 2','Issue 10'),-1);
eq(c.compare('Å','A\u030a'),0);
eq(c.compare('\ud800','\ud801') === 0,false);
eq(c.compare('\ud800','\ufffd') === 0,false);
eq(c.compare('x'.repeat(250)+'2','x'.repeat(250)+'10'),-1);
eq(c.compare('x\0a','x\0b'),-1);
eq(c.compare(),0);
eq(c.compare===c.compare,true);
eq(Object.keys(c),[]);
const log=[];
const left={toString(){log.push('left');return 'a'}};
const right={toString(){log.push('right');return 'b'}};
eq(c.compare(left,right),-1); eq(log,['left','right']);
let threw=false;
try{c.compare(Symbol(),right)}catch(e){threw=e instanceof TypeError}
eq([threw,log.length],[true,2]);
const other=$262.createRealm().global;
const foreign=other.Intl.Collator('de-u-co-phonebk');
eq(Intl.Collator.prototype.resolvedOptions.call(foreign).collation,'phonebk');
const read=Object.getOwnPropertyDescriptor(other.Intl.Collator.prototype,'compare').get;
eq(read.call(c)===c.compare,true);
function Empty() {}
Empty.prototype=null;
eq(Object.getPrototypeOf(Reflect.construct(Intl.Collator,[],Empty))===Intl.Collator.prototype,true);
let hits=0;
const target=new Proxy(Empty,{get(t,k,r){if(k==='prototype')hits++;return Reflect.get(t,k,r)}});
Reflect.construct(Intl.Collator,[],target);eq(hits,1);
console.log('COLLATOR_OK');
</script>"""
with TemporaryDirectory() as directory:
    root = Path(directory)
    (root/'index.html').write_text(fixture.read_text()+checks)
    proc = subprocess.run([sys.argv[1],'--app',root,'--memory-limit','unlimited','--run-ms','0'],
                          capture_output=True,text=True,timeout=25)
    events = [json.loads(line) for line in proc.stdout.splitlines() if line.startswith('{')]
    errors = [v for v in events if v.get('kind')=='exception']
    assert proc.returncode == 0 and not errors and any(v.get('message')=='COLLATOR_OK' for v in events), (errors,proc.stderr)
