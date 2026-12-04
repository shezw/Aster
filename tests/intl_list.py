# Aster | Native list formatting, iterators and Unicode | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

fixture = Path(__file__).parent/'modern_web/intl_labels/index.html'
checks = r"""<script>
const eq=(a,b)=>{if(JSON.stringify(a)!==JSON.stringify(b))throw Error(JSON.stringify([a,b]))};
const labelText=()=>[document.querySelector('#labels').textContent,document.querySelector('#choice').textContent];
eq(labelText(),['audio, vídeo, and interfaz','siete or ocho']);
document.querySelector('#switch').click();
eq(labelText(),['audio, vídeo e interfaz','siete u ocho']);
eq(Array.from(document.querySelectorAll('.label'),n=>n.textContent),items);
const f=new Intl.ListFormat('en');
const long='long'.repeat(260), values=['a\0b','\ud800','\udfff','🥕',long,'e\u0301','漢字','Å','A','B','C'];
eq(f.formatToParts(values).filter(v=>v.type==='element').map(v=>v.value),values);
eq(f.format(values),f.formatToParts(new Set(values)).map(v=>v.value).join(''));
eq(f.format('🍓猫'),'🍓 and 猫');
eq(f.formatToParts(),[]);eq(f.format([]),'');eq(f.format(['solo']),'solo');
const events=[];
function* invalid(){try{yield '1';yield 2;events.push('continued')} finally {events.push('closed')}}
try{f.format(invalid());throw Error('accepted number')}catch(e){if(!(e instanceof TypeError))throw e}
eq(events,['closed']);
const poisoned={get [Symbol.iterator](){throw Error('iterator observed before brand check')}};
try{Intl.ListFormat.prototype.formatToParts.call({},poisoned);throw Error('accepted receiver')}catch(e){if(!(e instanceof TypeError))throw e}
const foreign=$262.createRealm().global;
const instance=new foreign.Intl.ListFormat('en',{type:'disjunction',style:'long'});
eq(Intl.ListFormat.prototype.format.call(instance,['x','y']),'x or y');
eq(Object.keys(instance),[]);
const resolved=instance.resolvedOptions();resolved.type='unit';eq(instance.resolvedOptions().type,'disjunction');
console.log('LIST_FORMAT_OK');
</script>"""
with TemporaryDirectory() as temp:
    app = Path(temp)
    (app/'index.html').write_text(fixture.read_text()+checks)
    proc = subprocess.run([sys.argv[1],'--app',app,'--memory-limit','unlimited','--run-ms','0'],
                          text=True,capture_output=True,timeout=30)
    rows = [json.loads(line) for line in proc.stdout.splitlines() if line.startswith('{')]
    errors = [row for row in rows if row.get('kind')=='exception']
    assert proc.returncode == 0 and not errors and any(row.get('message')=='LIST_FORMAT_OK' for row in rows), (errors,proc.stderr)
