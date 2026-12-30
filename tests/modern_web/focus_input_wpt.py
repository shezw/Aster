# Aster | Native input for a pinned focus-visible WPT subset | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
from concurrent.futures import ThreadPoolExecutor
from tempfile import TemporaryDirectory
from number_edit import Inputs, fixture

TESTS = Path(__file__).resolve().parents[1]
REPORTER = """
setup({output:false});
add_result_callback(t=>console.log('FOCUS_TEST '+JSON.stringify([t.name,t.status,t.message])));
add_completion_callback((tests,h)=>console.log('FOCUS_DONE '+h.status));
"""
# Only acknowledge a host-delivered event. Drivers run outside the page;
# the original testharness.js owns all assertions, queues and completion.
DRIVER = """
Object.assign(test_driver_internal,{
  in_automation:true,
  click(element){
    return new Promise(resolve=>element.addEventListener('click',function clicked(e){
      if(e.isTrusted){element.removeEventListener('click',clicked);resolve();}
    }));
  },
  send_keys(element,sequence){
    const keys={'\\ue004':'Tab','\\ue007':'Enter','\\ue014':'ArrowRight','\\ue009':'Control'};
    const expected=Array.from(sequence,c=>keys[c]||c);
    return new Promise((resolve,reject)=>{
      function key(e){
        if(!e.isTrusted)return;
        if(e.key!==expected.shift()){
          document.removeEventListener('keyup',key,true);reject(Error('Unexpected native key '+e.key));return;
        }
        if(!expected.length){document.removeEventListener('keyup',key,true);resolve();}
      }
      document.addEventListener('keyup',key,true);
    });
  }
});
"""

def actions(number, source):
    inputs=Inputs()
    inputs.time=240
    targets=[]
    def click(selector):
        targets.append(selector)
        inputs.click(10,10)
        inputs.time+=40
    def key(name):
        start=len(inputs.stream)
        inputs.key(name)
        if name=='Control':
            # Native keydown carries Ctrl, keyup releases it.
            struct.pack_into('<I',inputs.stream,start+12,2)
        inputs.time+=40
    if number in (2,3,4):
        targets_html=re.findall(r'<[^>]+class="check"[^>]*>',source)
        for tag in targets_html:
            click('#'+re.search(r'id="([^"]+)"',tag)[1])
    elif number==1:key('Tab')
    elif number==5:click('#button')
    elif number==6:click('#el')
    elif number==7:click('#one');key('Enter')
    elif number==11:click('#target');key('ArrowRight')
    elif number==12:click('#el');key('Control')
    elif number==13:key('Tab');click('#target')
    elif number in (15,16):click('#initial')
    elif number==21:key('Control')
    elif number!=14:raise ValueError(number)
    return inputs,targets


def verified(corpus,entry):
    data=(corpus/entry['path']).read_bytes()
    digest=hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()
    if digest!=entry['git_blob_sha']:
        raise ValueError(entry['path']+' differs from its pinned WPT blob')
    return data


def page(args,manifest,entry):
    name=Path(entry['path']).name
    source=verified(args.corpus,entry)
    inputs,targets=actions(int(name[-8:-5]),source.decode())
    with TemporaryDirectory() as temp:
        root=Path(temp)
        app=root/'app'
        fixture(app,args.fonts)
        for res in manifest['resources']:
            file=app/res['path']
            file.parent.mkdir(parents=True,exist_ok=True)
            file.write_bytes(verified(args.corpus,res))
        (app/'index.html').write_bytes(source)
        res=app/'resources'
        (res/'testharnessreport.js').write_text(REPORTER)
        (res/'testdriver-vendor.js').write_text(DRIVER)
        replay=root/'native.ain'
        replay.write_bytes(inputs.stream)
        cmd=[args.binary,'--meditation','--app',app,'--backend',args.backend,
             '--viewport','1024x1200','--budget-mib','unlimited','--run-ms',str(inputs.time+500)]
        if inputs.count:cmd+=['--timed-replay',replay]
        if targets:cmd+=['--replay-click-targets',*targets]
        result=subprocess.run(cmd,text=True,capture_output=True,timeout=22)
    log=result.stdout+'\n'+result.stderr
    (args.out/(name+'.log')).write_text(log)
    rows=[json.loads(line[11:]) for line in log.splitlines() if line.startswith('FOCUS_TEST ')]
    clean='video=meditation ' in log and 'exceptions=0 ' in log and result.returncode==0
    return name,{'expected':entry['expected_tests'],'tests':rows,'harness_done':'FOCUS_DONE 0' in log,
                 'host_ok':clean,'passed':bool(clean and 'FOCUS_DONE 0' in log and len(rows)==entry['expected_tests'] and all(t[1]==0 for t in rows))}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path)
    p.add_argument('fonts',type=Path)
    p.add_argument('backend',choices=['roman','cairo','thorvg'])
    p.add_argument('corpus',type=Path)
    p.add_argument('out',type=Path)
    args=p.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    manifest=json.loads((TESTS/'focus-visible-input-corpus.json').read_text())
    with ThreadPoolExecutor(max_workers=3) as pool:
        report=dict(pool.map(lambda entry:page(args,manifest,entry),manifest['files']))
    (args.out/'results.json').write_text(json.dumps(report,indent=2)+'\n')
    print('pages',sum(v['passed'] for v in report.values()),'/',len(report),
          'assertions',sum(t[1]==0 for v in report.values() for t in v['tests']),'/',sum(v['expected'] for v in report.values()))
    return int(not all(x['passed'] for x in report.values()))

if __name__=='__main__':
    raise SystemExit(main())
