# Aster | Run pinned WPT URL data through public constructor and setter bindings | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare public URL behavior across document hosts. An incomplete run exits nonzero."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from urllib.request import urlopen

REVISION = '049a18c650baf0c98541fa043188514f7452c08b'
FILES = {
    'urltestdata': 'f11f7dc444cc9dcb01fd5c1de13720cdc55e579d0f0412e760c081403e3c4684',
    'urltestdata-javascript-only': '3597833f263eb61c66e1b910205994e1f7349b095be46025b366bd514f00b5dd',
    'setters_tests': '662918385b1998218f8bf3df324662bb61d3efa1d74f65b4777579f410126972',
    'IdnaTestV2': '84de621e5239676e59e5a3e68ef3e2b1acde9da5480a633d2ef446ef03238b76',
    'IdnaTestV2-removed': '921d56cc415159e36883e26eeb6f9924f399c5fbb24645a9c661aa790e3f8e94',
    'toascii': '644eba9d5b593df8095cfa307222f3014542ff9cc02d555f8e5660059d80470f',
}
ROOT=Path(__file__).resolve().parents[2]


def data(name,cache):
    url=f'https://raw.githubusercontent.com/web-platform-tests/wpt/{REVISION}/url/resources/{name}.json'
    path=cache/(name+'.json')
    if path.exists(): raw=path.read_bytes()
    else:
        with urlopen(url,timeout=30) as response: raw=response.read()
    if hashlib.sha256(raw).hexdigest()!=FILES[name]: raise ValueError('Unverified URL corpus: '+name)
    if not path.exists(): path.write_bytes(raw)
    return json.loads(raw)


SCRIPT=r"""
const props=['href','protocol','username','password','host','hostname','port','pathname','search','hash','origin','searchParams'];
const results=[];
const parse=(text,base)=>base===null?new URL(text):new URL(text,base);
function record(kind,index,check){
    let mismatch;
    try{
        if(typeof URL!=='function') mismatch='missing URL constructor';
        else mismatch=check();
    }catch(e){mismatch=e.name+': '+e.message;}
    results.push({kind,index,mismatch:mismatch??null});
}
function compare(url,row){
    for(const k of props)if(Object.hasOwn(row,k)){
        const value=k==='searchParams'?String(url.searchParams):url[k];
        if(value!==row[k])return k+': '+JSON.stringify(value)+' != '+JSON.stringify(row[k]);
    }
}
for(const [i,item] of vectors.entries())record('constructor',i,()=>{
    if(item.failure){
        try{parse(item.input,item.base);}catch(e){return e instanceof TypeError?null:'wrong exception '+e;}
        return 'invalid URL accepted';
    }
    return compare(parse(item.input,item.base),item);
});
for(const [key,items] of Object.entries(setters))if(Array.isArray(items)){
    for(const [i,item] of items.entries())record('set '+key,i,()=>{
        const url=new URL(item.href);
        url[key]=item.new_value;
        return compare(url,item.expected);
    });
}
globalThis.__wptResults=results;
globalThis.__wptFinished=true;
if(typeof navigator==='object' && navigator.userAgent.startsWith('Aster'))console.log('ASTER-VECTORS '+JSON.stringify(results));
"""


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=['aster','blink','webkit'])
    p.add_argument('binary',type=Path)
    p.add_argument('cache',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('--domains',action='store_true',help='Run the independent WPT ToASCII data through the URL constructor.')
    p.add_argument('--compare-known-failures',type=Path,help='Require exactly the recorded failures on the pinned corpus.')
    args=p.parse_args()
    args.cache.mkdir(parents=True,exist_ok=True)
    if args.domains:
        vectors=[];setters={}
        for name in ('IdnaTestV2','IdnaTestV2-removed','toascii'):
            for row in data(name,args.cache):
                if not isinstance(row,dict) or (name=='IdnaTestV2' and not row['input']): continue
                v=dict(input='https://'+row['input']+'/x',base=None)
                if row['output'] is None: v['failure']=True
                else: v.update(host=row['output'],hostname=row['output'],pathname='/x',href='https://'+row['output']+'/x')
                vectors.append(v)
    else:
        vectors=[row for name in ('urltestdata','urltestdata-javascript-only')
                 for row in data(name,args.cache) if isinstance(row,dict)]
        setters={k:v for k,v in data('setters_tests',args.cache).items() if k!='comment'}
    total=len(vectors)+sum(len(v) for v in setters.values())
    with tempfile.TemporaryDirectory() as temp:
        app=Path(temp)
        (app/'index.html').write_text('<!doctype html><script src="suite.js"></script>')
        (app/'suite.js').write_text('const vectors='+json.dumps(vectors)+';const setters='+json.dumps(setters)+';'+SCRIPT)
        if args.engine=='aster':
            cmd=[args.binary,'--app',app,'--memory-limit','64M','--stack-limit','2097152','--execution-limit-ms','10000']
        elif args.engine=='blink':
            cmd=['node',ROOT/'tools/chromium_reference.mjs',args.binary,(app/'index.html').as_uri()]
        else:
            cmd=[args.binary,(app/'index.html').as_uri()]
        run=subprocess.run(cmd,capture_output=True,text=True,timeout=90)
        if run.returncode:raise RuntimeError(f'{args.engine}: {run.stderr[-1500:]} {run.stdout[-500:]}')
        if args.engine=='aster':
            rows=[json.loads(line) for line in run.stdout.split('\n') if line.strip()]
            messages=[row['message'] for row in rows if row.get('kind')=='console' and row['message'].startswith('ASTER-VECTORS ')]
            if len(messages)!=1: raise RuntimeError('Missing corpus results in Aster')
            observations=json.loads(messages[0][len('ASTER-VECTORS '):])
        else: observations=json.loads(run.stdout)['results']
    if total!=len(observations):raise RuntimeError('Missing URL observations')
    groups={}
    failures=[]
    for row in observations:
        group=groups.setdefault(row['kind'],dict(passed=0,total=0))
        group['total']+=1
        if row['mismatch'] is None:group['passed']+=1
        else:failures.append(row)
    passed=total-len(failures)
    args.output.write_text(json.dumps(dict(engine=args.engine,revision=REVISION,passed=passed,total=total,
                                      groups=groups,failures=failures),ensure_ascii=True,indent=2)+'\n')
    print(f'{args.engine}: {passed}/{total}',flush=True)
    if args.compare_known_failures:
        expected=json.loads(args.compare_known_failures.read_text())
        return expected['revision']!=REVISION or expected['total']!=total or expected['failures']!=failures
    return bool(failures)


if __name__=='__main__':sys.exit(main())
