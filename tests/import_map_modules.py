# Aster | Directory and package module identity, policy and integrity | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import base64
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

binary = Path(sys.argv[1]).resolve()
has_digest = sys.argv[2] == 'ON'
payload = b"\xef\xbb\xbfglobalThis.runs=(globalThis.runs||0)+1;export const token={};"
wrong = 'sha512-' + base64.b64encode(bytes(64)).decode()
def digest(name):
    return name + '-' + base64.b64encode(hashlib.new(name, payload).digest()).decode()

with tempfile.TemporaryDirectory() as directory:
    app = Path(directory) / 'app'
    app.mkdir()
    for name in ['ok','weak','mixed','invalid','override','explicit','shared','ignored','space']:
        (app/(name+'.js')).write_bytes(payload)
    for name,source in {'inner.js':"import {token} from 'leaf';export {token};",
                        'other.js':"export const token={other:true};",
                        'hint.js':"globalThis.hintRuns=(globalThis.hintRuns||0)+1;export const marker={}"}.items():
        (app/name).write_text(source)
    mapping = {'imports':{'first':'./shared.js','same':'./shared.js','leaf':'./other.js','deny':None},
               'scopes':{'./inner.js':{'leaf':'./shared.js'}},
               'integrity':{'./ok.js':digest('sha384'),'./weak.js':digest('sha256')+' '+wrong,
                            './mixed.js':wrong+' '+digest('sha512')+'?option',
                            './invalid.js':wrong,'./override.js':wrong}}
    page = '''<!doctype html><script type="importmap">MAP</script>
<script>const hintLoaded=new Promise(resolve=>{globalThis.hintDone=resolve})</script>
<link rel="modulepreload" href="./hint.js" onload="hintDone(true)" onerror="hintDone(false)">
<script type=" importmap ">{"imports":{"spaces":"./space.js"}}</script>
<script type="importmap">{"imports":{"rollback":"./ignored.js"},"scopes":[]}</script>
<script type="module" src="./override.js" integrity="GOOD"></script>
<script>let rejected=0</script>
<script type="module" src="./explicit.js" integrity="BAD" onerror="rejected++"></script>
<script type="module">
import {token} from 'first';
import {token as scoped} from './inner.js';
const inserted=document.createElement('script');inserted.type='importmap';
inserted.textContent=JSON.stringify({imports:{first:'./other.js',later:'./shared.js','./inner.js':'./other.js'}});
document.head.appendChild(inserted);
async function loads(name){try{await import(name);return true}catch(e){return false}}
const ns=await import('same');
const staged=await hintLoaded && !globalThis.hintRuns;
const firstHint=await import('./hint.js');
const reusedHint=(await import('./hint.js'))===firstHint && hintRuns===1;
console.log('MAPTEST='+JSON.stringify([ns.token===token,scoped===token,import.meta.url,
 import.meta.resolve('first'),(await import('later')).token===token,(await import('./inner.js')).token===token,
 await loads('spaces'),await loads('rollback'),await loads('deny'),await loads('./weak.js'),
 await loads('./invalid.js'),await loads('./ok.js'),await loads('./mixed.js'),await loads('./override.js'),
 rejected,await loads('./explicit.js'),globalThis.runs,import.meta.resolve.name,import.meta.resolve.length,staged,reusedHint]));
</script>'''.replace('MAP</script>',json.dumps(mapping)+'</script>').replace('GOOD',digest('sha256')).replace('BAD',wrong)
    (app/'index.html').write_text(page)
    package = app.parent/'app.astp'
    with zipfile.ZipFile(package,'w',zipfile.ZIP_DEFLATED) as archive:
        for path in app.iterdir():
            archive.write(path,path.name)
    for mount in (app, package):
        p = subprocess.run([str(binary),'--app',str(mount),'--run-ms','250','--stack-limit','4194304'],capture_output=True,text=True,timeout=10)
        records = [json.loads(line) for line in p.stdout.splitlines()]
        results = [json.loads(r['message'][8:]) for r in records if r['kind']=='console' and r['message'].startswith('MAPTEST=')]
        expected = [True,True,'file:///index.html','file:///shared.js',True,True,False,False,False,False,
                    False,has_digest,has_digest,has_digest,1,True,5 if has_digest else 2,'resolve',1,True,True]
        assert results == [expected], (mount, results, expected, [r for r in records if r['kind']=='exception'])
        final=next(r for r in records if r['kind']=='result')
        assert final['status']=='ok' and final['closed_live']==final['instance_live'],final
print('Pass: directory and .astp, static/dynamic identity, protected mappings, digests, teardown')
