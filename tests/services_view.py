#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Stage5 window gate: shipped GET/POST/WS app and Device, plain/TLS, both backends."""
import json
from host_memory import closed_memory_matches
from loopback_tls import certificate_pair
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

if sys.platform.startswith('linux'):
    os.environ.setdefault('SDL_FRAMEBUFFER_ACCELERATION', '0')
binary=Path(sys.argv[1]).resolve();fonts=Path(sys.argv[2]).resolve();root=Path(__file__).resolve().parents[1]

with tempfile.TemporaryDirectory(prefix='aster-services-view-') as temporary:
    folder=Path(temporary);app=folder/'app';shutil.copytree(root/'examples/network-services',app)
    for source in fonts.iterdir():
        if source.suffix in ('.ttf','.otf') or 'LICENSE' in source.name or 'OFL' in source.name:
            shutil.copy(source,app/source.name)
    certificate_pair(folder)
    for secure in (False,True):
        command=[sys.executable,str(root/'tools/network_demo_server.py'),'--port','0']
        if secure:command+=['--cert',str(folder/'server.pem'),'--key',str(folder/'server.key')]
        server=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
        try:
            endpoint=server.stdout.readline().strip()
            assert endpoint.startswith('https://' if secure else 'http://'),endpoint
            (app/'config.json').write_text(json.dumps({'endpoint':endpoint,'autoRun':True}))
            package=folder/('tls.astp' if secure else 'plain.astp')
            subprocess.run([sys.executable,str(root/'tools/pack.py'),str(app),str(package)],check=True,capture_output=True)
            for backend in ('roman','cairo','thorvg'):
                cases=[(app,True),(package,True)]+([(app,False)] if secure else [])
                for source,trusted in cases:
                    args=[str(binary),'--app',str(source),'--backend',backend,'--budget-mib','16',
                          '--frames','160','--mock-devices']
                    if secure and trusted:args+=['--ca',str(folder/'ca.pem')]
                    run=subprocess.run(args,capture_output=True,text=True,timeout=40)
                    assert run.returncode==0,(run.returncode,run.stdout,run.stderr)
                    assert 'video=dummy' not in run.stdout and 'video=headless' not in run.stdout,run.stdout
                    assert closed_memory_matches(run.stdout),run.stdout
                    if trusted:
                        for marker in ('GET:', 'POST:', 'WS: Aster WebSocket','GPIO: 1','Cancellation: aborted','NETWORK_DEMO_PASS'):
                            assert marker in run.stderr,(marker,run.stderr)
                    else:
                        assert 'Stopped:' in run.stderr and 'NETWORK_DEMO_PASS' not in run.stderr and 'GET:' not in run.stderr,run.stderr
                    print(json.dumps({'tls':secure,'trusted':trusted,'backend':backend,'source':source.name,
                                      'stdout':run.stdout,'events':run.stderr}),flush=True)
        finally:
            server.terminate();server.wait(timeout=5)
print('PASS:8 positive windows and2 untrusted TLS rejections; Cairo/ThorVG, directory/package, GET/POST/WS(S), GPIO and cancellation')
