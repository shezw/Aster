# Aster | Durable origin storage under independent desktop processes | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import concurrent.futures
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

BINARY = Path(sys.argv[1]).resolve()


def run(app, db, entry, script):
    (app/entry).write_text('<!doctype html><script>function check(v){if(!v)throw Error("storage assertion")}'
                           +script+';console.log("storage verified")</script>')
    result=subprocess.run([BINARY,'--app',app,'--entry',entry,'--storage-profile',db,'--run-ms','0',
                           '--memory-limit','64M','--stack-limit','2097152','--execution-limit-ms','10000'],
                          capture_output=True,text=True,timeout=20)
    rows=[json.loads(l) for l in result.stdout.split('\n') if l]
    if result.returncode or not any(r.get('message')=='storage verified' for r in rows):
        raise RuntimeError((entry,result.stdout,result.stderr))
    assert rows[-1]['closed_live']==rows[-1]['instance_live']


with TemporaryDirectory() as temp:
    root=Path(temp)
    app=root/'first'
    other=root/'second'
    for directory in (app,other):
        directory.mkdir()
        (directory/'index.html').write_text('<!doctype html>')
    profile=root/'profile.sqlite3'
    run(app,profile,'save.html',r"""
        localStorage.clear();localStorage.setItem('a\0','\uD800x😀');
        sessionStorage.setItem('s','only this context');localStorage.mode='composition'
    """)
    run(app,profile,'read.html',r"""
        check(sessionStorage.length===0 && localStorage.mode==='composition');
        check(localStorage.getItem('a\0')==='\uD800x😀');
        check(Object.keys(localStorage).length===localStorage.length);
        check(localStorage.key(200)===null && localStorage.key(0)!==null);
        localStorage.removeItem('a\0')
    """)
    run(other,profile,'read.html',"check(localStorage.length===0);localStorage.mode='isolated'")
    with concurrent.futures.ThreadPoolExecutor(2) as workers:
        jobs=[workers.submit(run,app,profile,name+'.html',
                             'for(let i=0;i<40;++i)localStorage["'+name+'"+i]=String(i)') for name in ['red','blue']]
        for job in jobs: job.result()
    run(app,profile,'check.html',"""
        check(localStorage.length===81 && localStorage.mode==='composition');
        check(localStorage.red39==='39' && localStorage.blue39==='39');
        localStorage.clear();localStorage.setItem('','');localStorage.setItem('x','');
        localStorage.removeItem('x');localStorage.setItem('','a'.repeat(5*1024*1024));
        try{localStorage.setItem('','b'.repeat(5*1024*1024+1));throw Error('over quota')}
        catch(e){check(e.name==='QuotaExceededError')}
        check(localStorage.getItem('').length===5242880 && localStorage.getItem('')[0]==='a');
        check(localStorage.length===1);localStorage.clear()
    """)
    run(other,profile,'check.html',"check(localStorage.mode==='isolated')")
    run(app,profile,'end.html',"check(localStorage.length===0)")
    with concurrent.futures.ThreadPoolExecutor(2) as workers:
        jobs=[workers.submit(run,app,profile,name+'.html',
                  'try{localStorage.setItem("'+name+'","x".repeat(3*1024*1024))}'
                  'catch(e){check(e.name==="QuotaExceededError")}') for name in ['large1','large2']]
        for job in jobs: job.result()
    run(app,profile,'quota.html',"check(localStorage.length===1 && localStorage.getItem(localStorage.key(0)).length===3145728)")
print('PASS durable restart, NUL/surrogate strings, mounted app isolation, concurrent writers, atomic quota failure')
