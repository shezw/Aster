/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native,helpers)=>{
    'use strict';
    const N=helpers.network,Target=EventTarget,EventClass=Event,Exception=DOMException,MessageEvent=globalThis.MessageEvent;
    let state;
    const flags=s=>s.handle?native.socket(3,s.handle):[s.ready,0];
    function retain(socket){const s=state(socket);if(!s.handle)return;const [ready,buffered]=flags(s);
        const types=ready===0?['open','message','error','close']:ready===1?['message','error','close']:ready===2?['error','close']:[];
        native.socket(4,s.handle,helpers.listenerCount(socket,types)>0);}
    class CloseEvent extends EventClass{
        #wasClean;#code;#reason;
        constructor(type,init={}){if(!arguments.length)throw new TypeError("Event type required");super(type,init);init=init??{};this.#wasClean=!!init.wasClean;this.#code=(Number(init.code??0)>>>0)&65535;this.#reason=N.usv(init.reason??'');}
        get wasClean(){return this.#wasClean;}get code(){return this.#code;}get reason(){return this.#reason;}
    }
    function receive(socket,event){const s=state(socket);
        if(event.type===0){s.ready=1;s.protocol=event.protocol;helpers.dispatchActivation(socket,new EventClass('open'),true);}
        else if(event.type===1){const data=event.binary?(s.binaryType==='arraybuffer'?event.data:new N.Blob([event.data])):event.data;
            helpers.dispatchActivation(socket,new MessageEvent('message',{data,origin:s.origin}),true);}
        else if(event.type===2){s.ready=3;helpers.dispatchActivation(socket,new EventClass('error'),true);}
        else{s.ready=3;helpers.dispatchActivation(socket,new CloseEvent('close',{wasClean:event.clean,code:event.code,reason:event.data}),true);}
        retain(socket);
    }
    class WebSocket extends Target{
        #state;
        static {state=o=>o.#state;}
        constructor(url,protocols=[]){
            if(!arguments.length)throw new TypeError('URL required');super();let text=N.usv(url);
            if(text.includes('#'))throw new Exception('WebSocket URL cannot contain a fragment','SyntaxError');
            try{text=N.resolve(text).replace(/^http:/,'ws:').replace(/^https:/,'wss:');if(!/^wss?:/.test(text))throw new Error();}
            catch{throw new Exception('Invalid WebSocket URL','SyntaxError');}
            let headers=[];
            if(protocols!==null&&typeof protocols==='object'&&typeof protocols[Symbol.iterator]!=='function'&&'headers' in protocols){
                if(protocols.headers&&typeof protocols.headers==='object'){
                    for(const [k,v] of Object.entries(protocols.headers))headers.push([N.string(k),N.string(v)]);
                }
                protocols=protocols.protocols!==undefined?protocols.protocols:[];
            }
            protocols=protocols!==null&&(typeof protocols==='object'||typeof protocols==='function')?[...protocols].map(N.string):[N.string(protocols)];
            if(protocols.some(p=>!N.token.test(p))||new Set(protocols).size!==protocols.length)throw new Exception('Invalid WebSocket protocols','SyntaxError');
            const s={url:text,origin:/^[^:]+:\/\/[^/]+/.exec(text)[0],protocol:'',binaryType:'blob',handle:null,ready:0,discarded:0};this.#state=s;
            helpers.observeListeners(this,retain);
            try{s.handle=native.socket(0,text,protocols,event=>receive(this,event),headers);}
            catch(error){if(error.asterStatus===8)throw new Exception('Network access denied','SecurityError');
                if(error.asterStatus===3)throw error;
                setTimeout(()=>{s.ready=3;receive(this,{type:2});receive(this,{type:3,clean:false,code:1006,data:''});},0);}
        }
        get url(){return state(this).url;}get readyState(){const s=state(this);return s.handle?flags(s)[0]:s.ready;}
        get bufferedAmount(){const s=state(this);return flags(s)[1]+s.discarded;}get extensions(){state(this);return '';}
        get protocol(){return state(this).protocol;}get binaryType(){return state(this).binaryType;}
        set binaryType(value){value=N.string(value);if(value==='blob'||value==='arraybuffer')state(this).binaryType=value;}
        send(data){if(!arguments.length)throw new TypeError('Data required');const s=state(this);const blob=N.blobs.get(data),bytes=blob?blob.bytes:N.copy(data);const binary=!!bytes,payload=bytes||N.encode(data);
            const ready=this.readyState;if(ready===0)throw new Exception('WebSocket is connecting','InvalidStateError');
            if(ready!==1){s.discarded+=payload.length;return;}
            try{native.socket(1,s.handle,binary,payload.buffer);}
            catch(error){s.discarded+=payload.length;native.socket(5,s.handle);if(error.asterStatus!==11)throw error;}
            retain(this);
        }
        close(code=undefined,reason=''){const s=state(this),supplied=code!==undefined;code=supplied?(Number(code)>>>0)&65535:0;reason=N.usv(reason);
            if(supplied&&code!==1000&&(code<3000||code>4999))throw new Exception('Invalid close code','InvalidAccessError');
            if(N.encode(reason).length>123)throw new Exception('Close reason is too long','SyntaxError');
            if(!code&&reason)code=1000;if(s.handle)native.socket(2,s.handle,code,reason);else s.ready=3;retain(this);
        }
    }
    for(const [key,value] of Object.entries({CONNECTING:0,OPEN:1,CLOSING:2,CLOSED:3})){
        Object.defineProperty(WebSocket,key,{value,enumerable:true});Object.defineProperty(WebSocket.prototype,key,{value,enumerable:true});}
    for(const type of ['open','message','error','close'])helpers.installHandler(WebSocket.prototype,type);
    for(const value of [WebSocket,CloseEvent]){
        Object.defineProperty(value.prototype,Symbol.toStringTag,{value:value.name,configurable:true});
        Object.defineProperty(globalThis,value.name,{value,writable:true,configurable:true});}
})
