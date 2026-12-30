# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the full application in a real host window with portable standard input."""
from pathlib import Path
from contextlib import ExitStack
from host_memory import closed_memory_matches
from loopback_tls import certificate_pair
import argparse,json,os,resource,shutil,struct,subprocess,sys,tempfile
p=argparse.ArgumentParser();p.add_argument('host',type=Path);p.add_argument('app',type=Path);p.add_argument('output',type=Path)
p.add_argument('--backend',choices=['roman','cairo','thorvg'],required=True);p.add_argument('--package',action='store_true')
p.add_argument('--budget-mib',choices=['8','16'],default='16')
p.add_argument('--network',action='store_true',help='Keep a WSS connection open during live GET, POST and rendering')
p.add_argument('--with-ui',action='store_true',help='Display a built-in progress bar while the complete dashboard remains live')
p.add_argument('--reserved',type=int,default=0,help='Bytes deducted from the heap budget for static data and stack')
p.add_argument('--stack-bytes',type=int,help='Launch the POSIX host with this main-thread stack soft limit')
args=p.parse_args()
if args.stack_bytes is not None and not 0<args.stack_bytes<=args.reserved:
    p.error('the explicit stack limit must fit the reserved RAM')
args.host=args.host.resolve();args.app=args.app.resolve();args.output=args.output.resolve();args.output.mkdir(parents=True,exist_ok=True)
records=[]
def event(kind,*,x=0,y=0,buttons=0,pointer=1,touch=False,key='',code='',modifiers=0,text='',dy=0):
    data=text.encode();b=bytearray(156+len(data));b[:4]=b'AIN1';struct.pack_into('<III',b,4,len(b),kind,modifiers)
    struct.pack_into('<Q',b,24,pointer);struct.pack_into('<IIi',b,32,int(touch),buttons,0)
    struct.pack_into('<fffff',b,44,x,y,0,dy,.5 if buttons else 0);struct.pack_into('<I',b,88,len(data))
    b[92:92+len(key.encode())]=key.encode();b[124:124+len(code.encode())]=code.encode();b[156:]=data;records.append(b)
def click(x,y):
    event(0,x=x,y=y,buttons=1);event(2,x=x,y=y)
def key(name,code='',modifiers=0):
    event(5,key=name,code=code,modifiers=modifiers);event(6,key=name,code=code,modifiers=modifiers)
event(11);event(1,x=0,y=0)  # Pump load tasks before the first interaction.
click(660,40);click(740,40)
click(660,150);key('a','KeyA',2);event(7,text='GUI 北区');event(8);event(9,text='ni');event(10,text='你好')
click(660,340);key('a','KeyA',2);event(7,text='GUI notes\n第二行')
click(670,252);key('End','End')
click(700,283);key('End','End');key('Enter','Enter')
for kind in (0,2):
    event(kind,x=556,y=181,buttons=1 if kind==0 else 0,pointer=31,touch=True)
    event(kind,x=621,y=181,buttons=1 if kind==0 else 0,pointer=32,touch=True)
event(4,x=250,y=300,dy=600);click(620,386);key('F12','F12')
input_path=args.output/'input.ainp';input_path.write_bytes(b''.join(records))
probe="""
;(() => {
 const events=[];
 for(const type of ['pointerdown','compositionstart','compositionupdate','compositionend','input','change'])
   document.addEventListener(type,e=>events.push({type:e.type,trusted:e.isTrusted,id:e.target.id,pt:e.pointerType,primary:e.isPrimary,pointerId:e.pointerId}));
 document.addEventListener('keydown',e=>{if(e.key==='F12')console.log('ASTER_WINDOW_RESULT='+JSON.stringify({state:AsterDemo.snapshot(),scroll:document.getElementById('sample-list').scrollTop,events}));});
})();
"""
if args.with_ui:
    probe+="""
    document.addEventListener('keydown', e=>{
      if(e.key==='F12') {
        const job=aster.ui.progress({message:'Sample transfer',value:1,max:4,cancellable:true});
        requestAnimationFrame(()=>job.update({value:2,message:'Samples received'}));
      }
    });
    """
with ExitStack() as resources:
    tmp=resources.enter_context(tempfile.TemporaryDirectory(prefix='aster-window-',dir=args.output))
    ca_args=[]
    if args.network:
        folder=Path(tmp)
        certificate_pair(folder)
        server_script=Path(__file__).resolve().parents[1]/'tools/network_demo_server.py'
        server=resources.enter_context(subprocess.Popen([sys.executable,str(server_script),'--port','0',
            '--cert',str(folder/'server.pem'),'--key',str(folder/'server.key')],stdout=subprocess.PIPE,text=True))
        resources.callback(server.terminate)
        endpoint=server.stdout.readline().strip()
        assert endpoint.startswith('https://127.0.0.1:'),endpoint
        ca_args=['--ca',str(folder/'ca.pem')]
        network_probe=Path(__file__).with_name('alpha_window_network.js').read_text()
        probe+='\n;('+network_probe.strip()+')('+json.dumps(endpoint)+');\n'
    app=Path(tmp)/'app';shutil.copytree(args.app,app);js=app/'app.js';js.write_text(js.read_text()+probe)
    source=app
    if args.package:
        source=Path(tmp)/'app.astp';subprocess.run([sys.executable,str(Path(__file__).resolve().parents[1]/'tools/pack.py'),str(app),str(source)],check=True)
    env={**os.environ,'ASAN_OPTIONS':'symbolize=0','UBSAN_OPTIONS':'halt_on_error=1:print_stacktrace=0'}
    if sys.platform=='darwin':env.pop('SDL_FRAMEBUFFER_ACCELERATION',None)
    else:env['SDL_FRAMEBUFFER_ACCELERATION']='0'
    command=[str(args.host),'--app',str(source),'--backend',args.backend,'--budget-mib',args.budget_mib,'--frames','160' if args.network else '80','--replay',str(input_path),'--dump',str(args.output/'output.argb')]+ca_args
    if args.reserved:command+=['--reserved',str(args.reserved)]
    def limit_stack():
        _,hard=resource.getrlimit(resource.RLIMIT_STACK)
        resource.setrlimit(resource.RLIMIT_STACK,(args.stack_bytes,hard))
    result=subprocess.run(command,capture_output=True,text=True,timeout=150,env=env,
                          preexec_fn=limit_stack if args.stack_bytes is not None else None)
    log=result.stdout+result.stderr;(args.output/'host.log').write_text(log)
    payloads=[json.loads(line.split('=',1)[1]) for line in log.splitlines() if line.startswith('ASTER_WINDOW_RESULT=')]
    summary=dict(returncode=result.returncode,backend=args.backend,package=args.package,stack_limit=args.stack_bytes,budget_mib=int(args.budget_mib),network=args.network,records=len(records),results=payloads,failures=[])
    if result.returncode or len(payloads)!=1 or 'status=ok exceptions=0' not in log:summary['failures'].append('host completion / single final observation')
    for line in result.stdout.splitlines():
        if line.startswith('status='):
            fields=dict(token.split('=',1) for token in line.split())
            summary['memory']={k:int(fields[k]) for k in ('heap_peak','heap_live','reserved','rss_peak','external_target')}
            if summary['memory']['reserved']!=args.reserved or int(fields['heap_peak'])+args.reserved>int(args.budget_mib)*1024*1024:
                summary['failures'].append('memory budget')
    if not closed_memory_matches(result.stdout):summary['failures'].append('runtime cleanup')
    if any('video='+driver in result.stdout for driver in ['unavailable','headless','dummy']) or 'video=' not in result.stdout:
        summary['failures'].append('display driver')
    if args.network and 'ASTER_NETWORK_FRAME=2' not in result.stderr.splitlines():
        summary['failures'].append('WSS echo after GET, POST and dashboard repaint')
    if args.with_ui:
        output=args.output/'output.argb'
        if not output.exists():summary['failures'].append('missing overlay raster')
        else:
            pixels=output.read_bytes()
            colors=[struct.unpack_from('=I',pixels,(800*77+x)*4)[0]&0xffffff for x in (350,540)]
            if colors!=[0x1469df,0xe6e6e6]:summary['failures'].append('progress overlay fill and track')
    if payloads:
        observed=payloads[-1];state=observed['state'];expected=dict(revision=1,saves=1,rows=50,nodes=888,theme='dark',name='GUI 北区你好',notes='GUI notes\n第二行',alerts=False,quiet=True,mode='eco',level='100',locale='ar')
        for k,v in expected.items():
            if state.get(k)!=v:summary['failures'].append(f'{k}: expected {v!r}, observed {state.get(k)!r}')
        if observed['scroll']<500:summary['failures'].append('wheel scroll')
        if any(not e['trusted'] for e in observed['events']):summary['failures'].append('untrusted input')
        downs=[e for e in observed['events'] if e['type']=='pointerdown' and e.get('pt')=='touch']
        if len(downs)!=2 or not downs[0].get('primary') or downs[1].get('primary') or downs[0].get('pointerId')==downs[1].get('pointerId'):summary['failures'].append('simultaneous pointer identity')
        for kind in ['compositionstart','compositionupdate','compositionend']:
            if not any(e['type']==kind for e in observed['events']):summary['failures'].append(kind)
    (args.output/'result.json').write_text(json.dumps(summary,ensure_ascii=False,indent=2)+'\n');print(json.dumps({k:v for k,v in summary.items() if k!='results'},ensure_ascii=False))
    raise SystemExit(bool(summary['failures']))
