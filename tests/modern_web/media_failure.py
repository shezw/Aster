# Aster | Unsupported media events, promises and window load | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import subprocess
import sys
import threading
from tempfile import TemporaryDirectory

PAGE = """<!doctype html><title>Media fallback</title><body>
<video id="initial" muted src="data:application/x-unsupported,initial"></video>
<script>
const check=(value,description)=>{if(!value)throw Error(description)};
const settle=(target,type)=>new Promise(resolve=>target.addEventListener(type,resolve,{once:true}));
const turns=()=>new Promise(resolve=>setTimeout(resolve,10));
async function exercise(){
    const initial=document.getElementById('initial');
    check(initial.error instanceof MediaError && initial.error.code===4,'failure before window load');
    check(initial.muted && initial.defaultMuted,'initial mute');
    initial.muted=false;initial.defaultMuted=true;check(!initial.muted,'explicit mute state');
    const a=new Audio();check(a instanceof HTMLAudioElement && a instanceof HTMLMediaElement,'Audio constructor');
    check(a.preload==='auto' && a.canPlayType('video/mp4')==='' && a.networkState===a.NETWORK_EMPTY,'capabilities');
    for(const r of [a.buffered,a.played,a.seekable]){
        check(r instanceof TimeRanges && r.length===0,'empty time ranges');
        try{r.start(0);throw Error('accepted index')}catch(e){check(e.name==='IndexSizeError','range index')}
    }
    check(a.crossOrigin===null,'initial CORS mode');
    a.crossOrigin='USE-CREDENTIALS';check(a.crossOrigin==='use-credentials','credentialed mode');
    a.crossOrigin='';check(a.crossOrigin==='anonymous','anonymous mode');a.crossOrigin=null;
    check(!a.hasAttribute('crossorigin'),'removed CORS mode');
    const order=[];a.onvolumechange=()=>order.push('volumechange');a.volume=.5;a.volume=.5;await turns();
    let errors=0;
    a.onerror=e=>{check(e.target===a && !e.bubbles && e.isTrusted,'trusted direct error');order.push('error');++errors};
    a.src='data:application/x-unsupported,one';a.onloadstart=()=>order.push('loadstart');
    const promises=[a.play(),a.play()].map(p=>p.then(()=>{throw Error('spurious playback')},e=>{order.push(e.name)}));
    await Promise.all(promises);
    check(errors===1 && order.join()==='volumechange,loadstart,error,NotSupportedError,NotSupportedError','direct event order '+order);
    check(a.currentSrc===a.src && a.readyState===0 && a.error.code===MediaError.MEDIA_ERR_SRC_NOT_SUPPORTED,'failed state');
    const v=document.createElement('video');
    const first=v.play().catch(e=>e.name);v.pause();check(await first==='AbortError','pause rejects empty play');
    await turns();check(v.error===null && v.networkState===0 && v.paused,'no-source idle');
    const s=document.createElement('source');s.media='not all';s.src='data:,skip';let parentErrors=0;v.onerror=()=>++parentErrors;
    const skipped=settle(s,'error');v.appendChild(s);await skipped;
    check(v.currentSrc==='' && !parentErrors && v.error===null,'inapplicable source');
    const retry=document.createElement('source');retry.src='data:,candidate';
    const retried=settle(retry,'error');v.appendChild(retry);await retried;await turns();
    check(v.currentSrc===retry.src && v.networkState===3 && !parentErrors,'candidate list resumed');
    const reset=document.createElement('video');let resets=0;
    reset.onerror=()=>{if(++resets===1){reset.src='data:,two';reset.play().catch(e=>order.push('second-'+e.name))}};
    reset.src='data:,one';await reset.play().catch(e=>check(e.name==='NotSupportedError','first reentrant rejection'));
    await turns();
    check(resets===2 && reset.currentSrc==='data:,two' && order.includes('second-NotSupportedError'),'reentrant load');
    console.log('MEDIA_FALLBACK_OK');
}
window.addEventListener('load',()=>exercise().catch(e=>console.log('MEDIA_FALLBACK_FAIL '+e)));
</script>"""


NETWORK_PAGE = """<!doctype html><body><script>
const video=document.createElement('video');
const skip=document.createElement('source');skip.type='video/mp4';skip.src='/known';
const probe=document.createElement('source');probe.src='/unknown';
const events=[];skip.onerror=()=>events.push('skip');
probe.onerror=()=>{events.push('probe');console.log('PROBED '+events.join(','))};
video.append(skip,probe);document.body.append(video);
</script>"""


def network_probe(binary,app):
    requests=Counter()
    release=threading.Event()

    class Site(BaseHTTPRequestHandler):
        def do_GET(self):
            requests[self.path]+=1
            if self.path=='/inflight':
                release.wait(10)
                return
            is_page=self.path in ('/page','/close')
            if is_page:
                body=(NETWORK_PAGE if self.path=='/page' else
                      '<video src="/inflight"></video>').encode()
            else:
                body=b'x'*2048
            self.send_response(200)
            self.send_header('Content-Length',str(len(body) if is_page else 12*1024*1024))
            self.send_header('Content-Type','text/html' if is_page else 'application/octet-stream')
            self.send_header('Cache-Control','no-store')
            self.end_headers()
            self.wfile.write(body)
            if not is_page:
                release.wait(10)

        def log_message(self,*_):
            pass

    with ThreadingHTTPServer(('127.0.0.1',0),Site) as server:
        worker=threading.Thread(target=server.serve_forever);worker.start()
        try:
            for entry in ('page','close'):
                url=f'http://127.0.0.1:{server.server_port}/{entry}'
                cmd=[binary,'--app',app,'--entry',url,'--run-ms','800','--stack-limit','4194304',
                     '--cache-dir','']
                run=subprocess.run(cmd,capture_output=True,text=True,timeout=6)
                records=[json.loads(line) for line in run.stdout.splitlines()]
                result=next(r for r in records if r['kind']=='result')
                assert run.returncode==0 and result['closed_live']==result['instance_live'],result
                if entry=='page':
                    assert [r['message'] for r in records if r['kind']=='console']==['PROBED skip,probe'],records[-2:]
        finally:
            release.set();server.shutdown();worker.join()
    assert requests=={'/page':1,'/unknown':1,'/close':1,'/inflight':1},requests
    print('PASS no GET for unsupported MIME, bounded unknown response and teardown during transfer')


def main():
    binary, fonts = (Path(p).resolve() for p in sys.argv[1:3])
    with TemporaryDirectory() as name:
        app=Path(name)
        shutil.copyfile(fonts/'NotoSans-Regular.ttf',app/'NotoSans-Regular.ttf')
        tracks=sys.argv[3:]==['--tracks']
        page=Path(__file__).with_name('text_tracks.html').read_text() if tracks else PAGE
        (app/'index.html').write_text(page)
        if sys.argv[3:]==['--network']:
            network_probe(binary,app)
            return
        proc=subprocess.run([binary,'--app',app,'--run-ms','1000','--stack-limit','4194304'],capture_output=True,text=True,timeout=20)
        records=[json.loads(line) for line in proc.stdout.splitlines()]
        messages=[r['message'] for r in records if r['kind']=='console']
        assert messages==['TEXT_TRACKS_OK' if tracks else 'MEDIA_FALLBACK_OK'],(messages,[r for r in records if r['kind']=='exception'],records[-1:],proc.stderr)
        result=next(r for r in records if r['kind']=='result')
        assert proc.returncode==0 and result['exceptions']==0 and result['status']=='ok',result
        assert result['closed_live']==result['instance_live'],result
        print('PASS live track lists, events, nested dispatch and teardown' if tracks else
              'PASS media event ordering, promise ownership, source mutations, range and load state')


if __name__=='__main__':
    main()
