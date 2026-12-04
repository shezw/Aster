/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const output=document.querySelector('#log'),endpoint=document.querySelector('#endpoint');
const log=text=>{output.textContent+=text+'\n';console.log(text);};
let active=null,socket=null;
function cancel(){active?.abort();socket?.close(1000,'cancel');socket=null;}
async function run(){
    cancel();const controller=new AbortController();active=controller;
    const base=endpoint.value.replace(/\/$/,''),signal=controller.signal;
    output.textContent='';
    try {
        const response=await fetch(base+'/status',{signal});
        if(!response.ok)throw new Error('HTTP '+response.status);
        log('GET: '+await response.text());
        const posted=await fetch(base+'/echo',{method:'POST',headers:{'content-type':'application/json'},body:JSON.stringify({source:'Aster',value:42}),signal});
        log('POST: '+await posted.text());
        await new Promise((resolve,reject)=>{
            const ws=new WebSocket(base.replace(/^http:/,'ws:').replace(/^https:/,'wss:')+'/echo','aster.echo');socket=ws;
            const abort=()=>{ws.close(1000,'cancel');reject(signal.reason);};signal.addEventListener('abort',abort,{once:true});
            ws.onopen=()=>ws.send('Aster WebSocket');
            ws.onmessage=event=>{log('WS: '+event.data);ws.close(1000,'done');};
            ws.onerror=()=>reject(new Error('WebSocket failed'));
            ws.onclose=event=>{signal.removeEventListener('abort',abort);socket=null;event.wasClean?resolve():reject(new Error('Unclean close '+event.code));};
        });
        const probe=new AbortController();
        const pending=fetch(base+'/slow',{signal:AbortSignal.any([signal,probe.signal])});
        probe.abort();
        try {await pending;throw new Error('Cancellation did not reject');}
        catch(error){if(error.name!=='AbortError')throw error;log('Cancellation: aborted');}
        if(globalThis.aster?.device){
            const available=aster.device.list().find(d=>d.kind==='gpio');
            if(available){const gpio=aster.device.open(available.name);try{await gpio.write(3,1);log('GPIO: '+(await gpio.read(3)));}finally{gpio.close();}}
        }
        log('NETWORK_DEMO_PASS');
    }catch(error){log('Stopped: '+error.name+' '+error.message);}
    finally{if(active===controller)active=null;}
}
document.querySelector('#run').addEventListener('click',run);
document.querySelector('#cancel').addEventListener('click',cancel);
const config=await (await fetch('config.json')).json();endpoint.value=config.endpoint;
log('Local config loaded');if(config.autoRun)await run();
