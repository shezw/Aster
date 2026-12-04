#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

binary=Path(sys.argv[1]).resolve();root=Path(__file__).resolve().parents[1]
server=subprocess.Popen([sys.executable,str(root/'tools/network_demo_server.py'),'--port','0'],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True)
try:
    endpoint=server.stdout.readline().strip();assert endpoint.startswith('http://127.0.0.1:'),endpoint
    with tempfile.TemporaryDirectory(prefix='aster-network-demo-') as temp:
        app=Path(temp)/'app';shutil.copytree(root/'examples/network-services',app)
        (app/'config.json').write_text(json.dumps({'endpoint':endpoint,'autoRun':True}))
        archive=Path(temp)/'app.astp'
        with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED) as z:
            for path in app.iterdir():z.write(path,path.name)
        for source in [app,archive]:
            result=subprocess.run([str(binary),'--app',str(source),'--run-ms','3000','--stack-limit','2097152'],capture_output=True,text=True,timeout=10)
            assert result.returncode==0 and 'NETWORK_DEMO_PASS' in result.stdout and 'Cancellation: aborted' in result.stdout,(result.stdout,result.stderr)
            if len(sys.argv)>2:assert 'GPIO: 1' in result.stdout,result.stdout
            rows=[json.loads(line) for line in result.stdout.splitlines()];summary=rows[-1];assert summary['closed_live']==summary['instance_live']
            print(json.dumps({'app':source.name,'result':summary}))
finally:
    server.terminate();server.wait(timeout=5)
print('PASS: shipped network demo directory/package'+(' with Device Access' if len(sys.argv)>2 else ''))
