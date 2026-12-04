# Aster | Reading position on completed Wikipedia articles | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Use the Meditation console to change only content above the visible article."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import time

INSTALL = """globalThis.wikiReading=(()=>{
    const heading=document.getElementById('History'),article=document.getElementById('mw-content-text');
    function read(){const y=heading.getBoundingClientRect().top;return {y,doc:y+scrollY,scrollY,ready:document.readyState}}
    if(article.getBoundingClientRect().top+200>=0)throw Error('probe would enter viewport');
    return {read,grow(){
        const box=document.createElement('div');
        box.style.cssText='display:block;height:200px;margin:0;padding:0;border:0';
        article.insertBefore(box,article.firstChild);
        return read();
    }};
})()"""


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','app','ca','output'):
        parser.add_argument(name,type=Path)
    parser.add_argument('--entry',default='https://en.wikipedia.org/wiki/World_Wide_Web')
    args=parser.parse_args()
    output=args.output.resolve()
    output.mkdir(exist_ok=True,parents=True)
    path=output/'task.log'
    cmd=[args.binary,'--console','--backend','cairo','--budget-mib','unlimited','--meditation',
         '--viewport','1366x768','--app',args.app,'--ca',args.ca,'--entry',args.entry,
         '--cache-dir',output/'cache','--run-ms','115000']
    with path.open('w') as log:
        proc=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=log,stderr=subprocess.STDOUT,text=True)
        def send(line):
            proc.stdin.write(line+'\n')
            proc.stdin.flush()
        def wait_for(marker,seconds):
            deadline=time.monotonic()+seconds
            while proc.poll() is None and time.monotonic()<deadline:
                if marker in path.read_text(errors='replace'):return
                time.sleep(.1)
            raise RuntimeError(f'{marker} missing: {path}')
        try:
            deadline=time.monotonic()+85
            while proc.poll() is None and time.monotonic()<deadline:
                send('console.log("OBS_READY "+document.readyState)')
                time.sleep(1)
                if 'OBS_READY complete' in path.read_text(errors='replace'):break
            else: raise RuntimeError(f'Document did not finish loading: {path}')
            send('location.hash="History"')
            time.sleep(1.4)
            send(' '.join(INSTALL.splitlines()))
            send('console.log("READING_BEFORE "+JSON.stringify(wikiReading.read()))')
            for name in ('before','after'):
                if name=='after':
                    send('console.log("READING_INSERT "+JSON.stringify(wikiReading.grow()))')
                    time.sleep(.9)
                    send('console.log("READING_AFTER "+JSON.stringify(wikiReading.read()))')
                capture=output/(name+'.png')
                send('aster.capture({path:'+json.dumps(str(capture))+'})')
                wait_for('Captured 1366x768 PNG: '+str(capture),8)
            send('.exit')
            proc.wait(12)
        finally:
            if proc.poll() is None:
                proc.terminate()
                proc.wait(5)
            proc.stdin.close()
    return assess(output,proc.returncode)


def assess(output,host_exit):
    log=(output/'task.log').read_text(errors='replace')
    rows={k:json.loads(s) for k,s in re.findall(r'^READING_(BEFORE|INSERT|AFTER) (.+)$',log,re.M)}
    (output/'geometry.json').write_text(json.dumps(rows,indent=2)+'\n')
    geometry_ok=len(rows)==3 and all(row['ready']=='complete' for row in rows.values())
    if geometry_ok:
        first=rows['BEFORE']
        geometry_ok=all(abs(row['doc']-first['doc']-200)<=1 and abs(row['y']-first['y'])<=1
                        for row in (rows['INSERT'],rows['AFTER']))
    summary=re.search(r'^status=(\S+) exceptions=(\d+) ',log,re.M)
    exceptions=int(summary[2]) if summary else None
    strict_ok=geometry_ok and host_exit==0 and bool(summary) and summary[1]=='ok' and exceptions==0
    result={'geometry_pass':geometry_ok,'strict_page_pass':strict_ok,'host_exit':host_exit,'script_exceptions':exceptions}
    print(json.dumps(result))
    (output/'status.json').write_text(json.dumps(result,indent=2)+'\n')
    return 0 if strict_ok else 2 if geometry_ok else 1


if __name__=='__main__':
    raise SystemExit(main())
