/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native, helpers) => {
    'use strict';
    const N=helpers.network;
    const {Uint8,PromiseClass,byteString= N.string,extract,guardedHeaders,hstate,resolve,Headers,Blob}=N;
    const bodyAccess=[], internal={};
    let streamState,readerState,controllerState,writableState,writerState,wctrlState,transformState,tctrlState;
    let responseState,setResponse;
    const bodyAccessor=o=>{const a=bodyAccess.find(a=>a.has(o));if(!a)throw new TypeError('Illegal body receiver');return a;};
    const bodyState=o=>bodyAccessor(o).get(o);
    const rejected=e=>PromiseClass.reject(e);
    function available(s){if(s.used||s.locked)throw new TypeError('Body is already used or locked');}
    function check(s){if(s.failed)throw s.error;if(!s.delivered && s.signal?.aborted)throw s.signal.reason;}
    function validateHwm(v,fallback){
        if(v===undefined)return fallback;
        const n=Number(v);
        if(Number.isNaN(n)||n<0)throw new RangeError('Invalid highWaterMark');
        return n;
    }
    function validateSize(fn){
        if(fn===undefined)return ()=>1;
        if(typeof fn!=='function')throw new TypeError('size must be a function');
        return fn;
    }
    function drain(r){
        if(r.released)return;
        const s=r.s;
        if(s.kind==='user'){drainUser(s);return;}
        if(s.failed){r.reject(s.error);for(const job of r.jobs.splice(0))job.reject(s.error);return;}
        if(!s.ready)return;
        for(const job of r.jobs.splice(0)){
            if(!s.delivered && s.bytes.length){s.delivered=true;job.resolve({value:s.bytes.slice(),done:false});}
            else {s.delivered=true;job.resolve({value:undefined,done:true});}
        }
        if(s.delivered||!s.bytes.length)r.resolve();
    }
    function drainUser(s){
        const r=s.reader;
        if(!r||r.released)return;
        if(s.state==='errored'){
            r.reject(s.storedError);
            for(const job of r.jobs.splice(0))job.reject(s.storedError);
            return;
        }
        while(r.jobs.length && s.queue.length){
            const entry=s.queue.shift();
            s.queueSize=Math.max(0,s.queueSize-entry.size);
            r.jobs.shift().resolve({value:entry.value,done:false});
        }
        if(s.closeRequested && !s.queue.length && s.state==='readable')s.state='closed';
        if(s.state==='closed'){
            for(const job of r.jobs.splice(0))job.resolve({value:undefined,done:true});
            r.resolve();
            return;
        }
        maybePull(s);
    }
    function errorUser(s,e){
        if(s.state!=='readable')return;
        s.state='errored';s.storedError=e;s.queue.length=0;s.queueSize=0;
        drainUser(s);
    }
    function maybePull(s){
        if(s.kind!=='user'||!s.started||s.state!=='readable'||s.closeRequested)return;
        if(typeof s.source.pull!=='function')return;
        const want=(s.reader && !s.reader.released && s.reader.jobs.length>0) || (s.hwm-s.queueSize>0);
        if(!want)return;
        if(s.pulling){s.pullAgain=true;return;}
        s.pulling=true;
        PromiseClass.resolve().then(()=>s.source.pull(s.controller)).then(()=>{
            s.pulling=false;
            if(s.pullAgain){s.pullAgain=false;maybePull(s);}
        },e=>{s.pulling=false;errorUser(s,e);});
    }
    function cancelUser(s,reason){
        if(s.state==='closed')return PromiseClass.resolve();
        if(s.state==='errored')return rejected(s.storedError);
        s.state='closed';s.closeRequested=true;s.queue.length=0;s.queueSize=0;
        drainUser(s);
        if(typeof s.source.cancel==='function'){
            try{return PromiseClass.resolve(s.source.cancel(reason)).then(()=>{});}
            catch(e){return rejected(e);}
        }
        return PromiseClass.resolve();
    }
    function errorBody(s,error){if(s.failed||s.cancelled||s.delivered)return;s.failed=true;s.error=error;s.reject(error);if(s.reader)drain(s.reader);}
    function branch(o,group,signal){
        let resolveBody,rejectBody;
        const promise=group?new PromiseClass((a,b)=>{resolveBody=a;rejectBody=b;}):null;
        if(promise)promise.catch(()=>{});
        const s={group,promise,signal,used:false,locked:false,failed:false,error:undefined,stream:null,
            ready:!group,bytes:null,delivered:false,cancelled:false,reader:null,resolve:resolveBody,reject:rejectBody};
        bodyAccessor(o).set(o,s);
        if(group){
            group.branches.add(new WeakRef(s));
            group.promise.then(bytes=>{if(s.cancelled||s.failed)return;s.bytes=bytes;s.ready=true;resolveBody(bytes);if(s.reader)drain(s.reader);},error=>errorBody(s,error));
            if(signal){const ref=new WeakRef(s);const stop=helpers.abort.subscribe(signal,()=>{const live=ref.deref();if(live)errorBody(live,live.signal.reason);});
                // Subscription holds only a weak body reference; the finalizer removes it.
                bodyCleanup.register(s,stop,s);
            }
        }
        return s;
    }
    const bodyCleanup=new FinalizationRegistry(stop=>stop());
    function initBody(o,promise,signal=null,cancel=()=>{}){return branch(o,promise===null?null:{promise,cancel,branches:new Set()},signal);}
    function cancelBody(s){
        s.used=true;
        if(s.failed)return rejected(s.error);
        if(!s.cancelled){s.cancelled=true;s.ready=true;s.delivered=true;s.bytes=new Uint8(0);s.resolve?.(s.bytes);
            let active=false;for(const ref of s.group?.branches||[]){const b=ref.deref();if(b&&!b.cancelled)active=true;else s.group.branches.delete(ref);}
            if(!active)s.group?.cancel();if(s.reader)drain(s.reader);
        }
        return PromiseClass.resolve();
    }
    function consume(o,convert){
        try{const s=bodyState(o);available(s);check(s);if(s.promise===null)return PromiseClass.resolve(convert(new Uint8(0)));
            s.used=true;s.locked=true;return s.promise.then(bytes=>{check(s);s.delivered=true;return convert(bytes);});
        }catch(error){return rejected(error);}
    }
    class ReadableStreamDefaultController {
        #state;static {controllerState=o=>o.#state;}
        constructor(key,s){if(key!==internal)throw new TypeError('Illegal constructor');this.#state=s;}
        get desiredSize(){
            const s=controllerState(this);
            if(s.state==='errored')return null;
            if(s.state==='closed'||s.closeRequested)return 0;
            return s.hwm-s.queueSize;
        }
        enqueue(chunk){
            const s=controllerState(this);
            if(s.state!=='readable'||s.closeRequested)throw new TypeError('Cannot enqueue into a closed or errored stream');
            if(s.reader && !s.reader.released && s.reader.jobs.length){
                s.reader.jobs.shift().resolve({value:chunk,done:false});
            }else{
                let size=1;
                try{size=Number(s.sizeFn(chunk));if(Number.isNaN(size)||size<0||size===Infinity)throw new RangeError('Invalid chunk size');}
                catch(e){errorUser(s,e);throw e;}
                s.queue.push({value:chunk,size});
                s.queueSize+=size;
            }
            maybePull(s);
        }
        close(){
            const s=controllerState(this);
            if(s.state!=='readable'||s.closeRequested)throw new TypeError('Cannot close stream');
            s.closeRequested=true;
            if(!s.queue.length){s.state='closed';drainUser(s);}
        }
        error(e){errorUser(controllerState(this),e);}
    }
    class ReadableStream {
        #state;static {streamState=o=>o.#state;}
        constructor(source={},strategy={}){
            if(source===internal){this.#state=strategy;return;}
            if(source===null||source===undefined)source={};
            if(typeof source!=='object'&&typeof source!=='function')throw new TypeError('Underlying source must be an object');
            if(source.type!==undefined)throw new RangeError('Unsupported ReadableStream type');
            const hwm=validateHwm(strategy?.highWaterMark,1),sizeFn=validateSize(strategy?.size);
            const s={kind:'user',source,hwm,sizeFn,queue:[],queueSize:0,state:'readable',storedError:undefined,
                locked:false,reader:null,closeRequested:false,started:false,pulling:false,pullAgain:false,controller:null};
            s.controller=new ReadableStreamDefaultController(internal,s);
            this.#state=s;
            let startResult;
            if(typeof source.start==='function')startResult=source.start(s.controller);
            PromiseClass.resolve(startResult).then(()=>{s.started=true;maybePull(s);},e=>errorUser(s,e));
        }
        get locked(){return streamState(this).locked;}
        getReader(options={}){
            const s=streamState(this);
            if(s.locked)throw new TypeError('Stream locked');
            if(options?.mode!==undefined)throw new TypeError('BYOB is not supported');
            s.locked=true;
            return new ReadableStreamDefaultReader(internal,s);
        }
        cancel(reason=undefined){
            const s=streamState(this);
            if(s.locked)return rejected(new TypeError('Stream locked'));
            return s.kind==='user'?cancelUser(s,reason):cancelBody(s);
        }
        tee(){
            const reader=this.getReader();
            let reading=false,canceled1=false,canceled2=false,reason1,reason2,c1,c2;
            let resolveCancel,rejectCancel;
            const cancelPromise=new PromiseClass((a,b)=>{resolveCancel=a;rejectCancel=b;});
            cancelPromise.catch(()=>{});
            const pull=()=>{
                if(reading)return;
                reading=true;
                reader.read().then(r=>{
                    reading=false;
                    if(r.done){
                        if(!canceled1)try{c1.close();}catch{}
                        if(!canceled2)try{c2.close();}catch{}
                        return;
                    }
                    if(!canceled1)try{c1.enqueue(r.value);}catch{}
                    if(!canceled2)try{c2.enqueue(r.value);}catch{}
                },e=>{
                    reading=false;
                    if(!canceled1)c1.error(e);
                    if(!canceled2)c2.error(e);
                });
            };
            const b1=new ReadableStream({start(c){c1=c;},pull,cancel(r){
                canceled1=true;reason1=r;
                if(canceled2)reader.cancel([reason1,reason2]).then(resolveCancel,rejectCancel);
                return cancelPromise;
            }});
            const b2=new ReadableStream({start(c){c2=c;},pull,cancel(r){
                canceled2=true;reason2=r;
                if(canceled1)reader.cancel([reason1,reason2]).then(resolveCancel,rejectCancel);
                return cancelPromise;
            }});
            return [b1,b2];
        }
        pipeTo(destination,options={}){
            let reader,writer;
            try{
                if(!(destination instanceof WritableStream))throw new TypeError('Destination must be a WritableStream');
                if(streamState(this).locked)throw new TypeError('ReadableStream is locked');
                if(writableState(destination).locked)throw new TypeError('WritableStream is locked');
                reader=this.getReader();writer=destination.getWriter();
            }catch(e){return rejected(e);}
            const preventClose=!!options?.preventClose,preventAbort=!!options?.preventAbort,preventCancel=!!options?.preventCancel;
            const signal=options?.signal;
            return (async()=>{
                let err=null;
                try{
                    if(signal?.aborted)throw signal.reason;
                    while(true){
                        if(signal?.aborted)throw signal.reason;
                        const {value,done}=await reader.read();
                        if(done)break;
                        await writer.ready;
                        await writer.write(value);
                    }
                    if(!preventClose)await writer.close();
                }catch(e){
                    err=e;
                    if(!preventAbort)try{await writer.abort(e);}catch{}
                    if(!preventCancel)try{await reader.cancel(e);}catch{}
                }finally{
                    try{reader.releaseLock();}catch{}
                    try{writer.releaseLock();}catch{}
                }
                if(err!==null)throw err;
            })();
        }
        pipeThrough(transform,options={}){
            if(!transform||typeof transform!=='object')throw new TypeError('Transform must be an object');
            const {readable,writable}=transform;
            if(!(readable instanceof ReadableStream))throw new TypeError('Transform.readable must be a ReadableStream');
            if(!(writable instanceof WritableStream))throw new TypeError('Transform.writable must be a WritableStream');
            this.pipeTo(writable,options).catch(()=>{});
            return readable;
        }
        async *values(options={}){
            const reader=this.getReader();let done=false;
            const preventCancel=!!options?.preventCancel;
            try{while(true){const r=await reader.read();if(r.done){done=true;return;}yield r.value;}}
            finally{if(!done&&!preventCancel)await reader.cancel();reader.releaseLock();}
        }
        [Symbol.asyncIterator](options={}){return this.values(options);}
    }
    class ReadableStreamDefaultReader {
        #state;static {readerState=o=>o.#state;}
        constructor(key,s){
            if(key!==internal){
                if(!(key instanceof ReadableStream))throw new TypeError('ReadableStream required');
                s=streamState(key);
                if(s.locked)throw new TypeError('Stream locked');
                s.locked=true;
            }
            let resolve,reject;const closed=new PromiseClass((a,b)=>{resolve=a;reject=b;});closed.catch(()=>{});
            const r={s,jobs:[],released:false,closed,resolve,reject};this.#state=r;s.reader=r;drain(r);
        }
        get closed(){return readerState(this).closed;}
        read(){
            const r=readerState(this);if(r.released)return rejected(new TypeError('Reader released'));
            const s=r.s;
            if(s.kind==='user'){
                if(s.queue.length){
                    const entry=s.queue.shift();
                    s.queueSize=Math.max(0,s.queueSize-entry.size);
                    if(s.closeRequested && !s.queue.length && s.state==='readable'){s.state='closed';r.resolve();}
                    maybePull(s);
                    return PromiseClass.resolve({value:entry.value,done:false});
                }
                if(s.state==='closed')return PromiseClass.resolve({value:undefined,done:true});
                if(s.state==='errored')return rejected(s.storedError);
                const promise=new PromiseClass((resolve,reject)=>r.jobs.push({resolve,reject}));
                maybePull(s);
                return promise;
            }
            s.used=true;
            const promise=new PromiseClass((resolve,reject)=>r.jobs.push({resolve,reject}));
            try{check(s);}catch(e){errorBody(s,e);}drain(r);return promise;
        }
        cancel(reason=undefined){
            const r=readerState(this);if(r.released)return rejected(new TypeError('Reader released'));
            return r.s.kind==='user'?cancelUser(r.s,reason):cancelBody(r.s);
        }
        releaseLock(){
            const r=readerState(this);if(r.released)return;r.released=true;r.s.locked=false;r.s.reader=null;
            const e=new TypeError('Reader released');for(const job of r.jobs.splice(0))job.reject(e);r.reject(e);r.closed=rejected(e);r.closed.catch(()=>{});
        }
    }
    class WritableStreamDefaultController {
        #state;static {wctrlState=o=>o.#state;}
        constructor(key,s){if(key!==internal)throw new TypeError('Illegal constructor');this.#state=s;}
        get signal(){return wctrlState(this).abortController.signal;}
        error(e){errorWritable(wctrlState(this),e);}
    }
    function errorWritable(s,e){
        if(s.state==='errored'||s.state==='closed')return;
        s.state='errored';s.storedError=e;
        if(s.writer&&!s.writer.released){s.writer.rejectClosed(e);s.writer.rejectReady(e);}
    }
    class WritableStream {
        #state;static {writableState=o=>o.#state;}
        constructor(sink={},strategy={}){
            if(sink===null||sink===undefined)sink={};
            if(typeof sink!=='object'&&typeof sink!=='function')throw new TypeError('Underlying sink must be an object');
            const hwm=validateHwm(strategy?.highWaterMark,1),sizeFn=validateSize(strategy?.size);
            const abortController=typeof AbortController==='function'?new AbortController():{signal:undefined,abort(){}};
            const s={sink,hwm,sizeFn,state:'writable',storedError:undefined,locked:false,writer:null,
                chain:PromiseClass.resolve(),controller:null,abortController};
            s.controller=new WritableStreamDefaultController(internal,s);
            this.#state=s;
            if(typeof sink.start==='function'){
                s.chain=PromiseClass.resolve(sink.start(s.controller)).catch(e=>{errorWritable(s,e);throw e;});
                s.chain.catch(()=>{});
            }
        }
        get locked(){return writableState(this).locked;}
        abort(reason=undefined){
            const s=writableState(this);
            if(s.locked)return rejected(new TypeError('WritableStream is locked'));
            return abortWritable(s,reason);
        }
        close(){
            const s=writableState(this);
            if(s.locked)return rejected(new TypeError('WritableStream is locked'));
            return closeWritable(s);
        }
        getWriter(){
            const s=writableState(this);
            if(s.locked)throw new TypeError('WritableStream is locked');
            s.locked=true;
            return new WritableStreamDefaultWriter(internal,s);
        }
    }
    function abortWritable(s,reason){
        if(s.state==='closed'||s.state==='errored')return PromiseClass.resolve();
        s.state='errored';s.storedError=reason;
        try{s.abortController.abort(reason);}catch{}
        if(s.writer&&!s.writer.released){s.writer.rejectClosed(reason);s.writer.rejectReady(reason);}
        if(typeof s.sink.abort==='function'){
            try{return PromiseClass.resolve(s.sink.abort(reason)).then(()=>{});}
            catch(e){return rejected(e);}
        }
        return PromiseClass.resolve();
    }
    function closeWritable(s){
        if(s.state==='closed')return rejected(new TypeError('WritableStream already closed'));
        if(s.state==='errored')return rejected(s.storedError);
        s.state='closing';
        const p=s.chain.then(()=>typeof s.sink.close==='function'?s.sink.close():undefined).then(()=>{
            s.state='closed';
            if(s.writer&&!s.writer.released)s.writer.resolveClosed();
        },e=>{errorWritable(s,e);throw e;});
        s.chain=p.catch(()=>{});
        return p;
    }
    class WritableStreamDefaultWriter {
        #state;static {writerState=o=>o.#state;}
        constructor(key,s){
            if(key!==internal){
                if(!(key instanceof WritableStream))throw new TypeError('WritableStream required');
                s=writableState(key);
                if(s.locked)throw new TypeError('WritableStream is locked');
                s.locked=true;
            }
            let resolveClosed,rejectClosed,resolveReady,rejectReady;
            const closed=new PromiseClass((a,b)=>{resolveClosed=a;rejectClosed=b;});closed.catch(()=>{});
            const ready=new PromiseClass((a,b)=>{resolveReady=a;rejectReady=b;});ready.catch(()=>{});
            const w={s,released:false,closed,resolveClosed,rejectClosed,ready,resolveReady,rejectReady};
            this.#state=w;s.writer=w;
            if(s.state==='closed'){resolveClosed();rejectReady(new TypeError('WritableStream closed'));}
            else if(s.state==='errored'){rejectClosed(s.storedError);rejectReady(s.storedError);}
            else resolveReady();
        }
        get closed(){return writerState(this).closed;}
        get ready(){return writerState(this).ready;}
        get desiredSize(){
            const w=writerState(this);if(w.released)throw new TypeError('Writer released');
            if(w.s.state==='errored')return null;if(w.s.state==='closed')return 0;return w.s.hwm;
        }
        write(chunk){
            const w=writerState(this);if(w.released)return rejected(new TypeError('Writer released'));
            const s=w.s;
            if(s.state==='errored')return rejected(s.storedError);
            if(s.state!=='writable')return rejected(new TypeError('WritableStream is not writable'));
            const p=s.chain.then(()=>typeof s.sink.write==='function'?s.sink.write(chunk,s.controller):undefined)
                .catch(e=>{errorWritable(s,e);throw e;});
            s.chain=p.catch(()=>{});
            return p;
        }
        close(){const w=writerState(this);return w.released?rejected(new TypeError('Writer released')):closeWritable(w.s);}
        abort(reason=undefined){const w=writerState(this);return w.released?rejected(new TypeError('Writer released')):abortWritable(w.s,reason);}
        releaseLock(){
            const w=writerState(this);if(w.released)return;w.released=true;w.s.locked=false;w.s.writer=null;
            const e=new TypeError('Writer released');w.rejectClosed(e);w.rejectReady(e);
            w.closed=rejected(e);w.closed.catch(()=>{});w.ready=rejected(e);w.ready.catch(()=>{});
        }
    }
    class TransformStreamDefaultController {
        #state;static {tctrlState=o=>o.#state;}
        constructor(key,s){if(key!==internal)throw new TypeError('Illegal constructor');this.#state=s;}
        get desiredSize(){return tctrlState(this).rctrl.desiredSize;}
        enqueue(chunk){tctrlState(this).rctrl.enqueue(chunk);}
        error(reason){const s=tctrlState(this);s.rctrl.error(reason);errorWritable(writableState(s.writable),reason);}
        terminate(){const s=tctrlState(this);try{s.rctrl.close();}catch{}errorWritable(writableState(s.writable),new TypeError('TransformStream terminated'));}
    }
    class TransformStream {
        #state;static {transformState=o=>o.#state;}
        constructor(transformer={},writableStrategy={},readableStrategy={}){
            if(transformer===null||transformer===undefined)transformer={};
            if(typeof transformer!=='object'&&typeof transformer!=='function')throw new TypeError('Transformer must be an object');
            const st={rctrl:null,readable:null,writable:null,controller:null};
            const controller=new TransformStreamDefaultController(internal,st);
            st.controller=controller;
            st.readable=new ReadableStream({start(c){st.rctrl=c;}},readableStrategy);
            st.writable=new WritableStream({
                start(){if(typeof transformer.start==='function')return transformer.start(controller);},
                write(chunk){
                    if(typeof transformer.transform==='function')return transformer.transform(chunk,controller);
                    controller.enqueue(chunk);
                },
                close(){
                    const p=typeof transformer.flush==='function'?PromiseClass.resolve(transformer.flush(controller)):PromiseClass.resolve();
                    return p.then(()=>{try{st.rctrl.close();}catch{}});
                },
                abort(reason){st.rctrl.error(reason);}
            },writableStrategy);
            this.#state=st;
        }
        get readable(){return transformState(this).readable;}
        get writable(){return transformState(this).writable;}
    }
    class CountQueuingStrategy {
        #hwm;
        constructor(init){if(!init||typeof init!=='object')throw new TypeError('Strategy init required');this.#hwm=init.highWaterMark;}
        get highWaterMark(){return this.#hwm;}
        size(){return 1;}
    }
    class ByteLengthQueuingStrategy {
        #hwm;
        constructor(init){if(!init||typeof init!=='object')throw new TypeError('Strategy init required');this.#hwm=init.highWaterMark;}
        get highWaterMark(){return this.#hwm;}
        size(chunk){return chunk.byteLength;}
    }
    function drainStreamToBytes(stream){
        const reader=stream.getReader();
        return (async()=>{
            const chunks=[];let total=0;
            try{
                while(true){
                    const {value,done}=await reader.read();
                    if(done)break;
                    const bytes=N.copy(value)??N.encode(value);
                    chunks.push(bytes);total+=bytes.length;
                }
            }finally{try{reader.releaseLock();}catch{}}
            const out=new Uint8(total);let off=0;
            for(const c of chunks){out.set(c,off);off+=c.length;}
            return out;
        })();
    }
    const bodyMethods={
        get bodyUsed(){return bodyState(this).used;},
        get body(){const s=bodyState(this);if(s.promise===null)return null;return s.stream||(s.stream=new ReadableStream(internal,s));},
        arrayBuffer(){return consume(this,b=>b.slice().buffer);},bytes(){return consume(this,b=>b.slice());},
        text(){return consume(this,b=>native.decode(b.buffer));},json(){return consume(this,b=>JSON.parse(native.decode(b.buffer)));},
        blob(){return consume(this,b=>new Blob([b],{type:this.headers.get('content-type')||''}));}
    };
    function applyBody(proto){Object.defineProperties(proto,Object.getOwnPropertyDescriptors(bodyMethods));}
    function makeResponse(meta,promise,signal=null,cancel=()=>{}){const r=new Response(internal);setResponse(r,meta);initBody(r,promise,signal,cancel);return r;}
    class Response {
        #meta;#body;
        static {
            responseState=o=>o.#meta;setResponse=(o,s)=>{o.#meta=s;};
            bodyAccess.push({has:o=>Object(o)===o && #body in o,get:o=>o.#body,set:(o,s)=>{o.#body=s;}});
        }
        constructor(body=null,init={}){
            if(body===internal)return;
            init=init??{};const status=init.status===undefined?200:(Number(init.status)>>>0)&65535;
            if(status<200||status>599)throw new RangeError('Invalid response status');const statusText=byteString(init.statusText??'');
            if(/[^\t\x20-\xff]|\x7f/.test(statusText))throw new TypeError('Invalid status text');
            const headers=guardedHeaders(init.headers,'response');
            if(body instanceof ReadableStream){
                if([204,205,304].includes(status))throw new TypeError('Status cannot have a body');
                setResponse(this,{status,statusText,headers,url:'',redirected:false,type:'default'});
                initBody(this,drainStreamToBytes(body));
                return;
            }
            const e=extract(body);
            if(e.bytes!==null&&[204,205,304].includes(status))throw new TypeError('Status cannot have a body');
            if(e.type&&!headers.has('content-type'))headers.set('content-type',e.type);
            setResponse(this,{status,statusText,headers,url:'',redirected:false,type:'default'});initBody(this,e.bytes===null?null:PromiseClass.resolve(e.bytes));
        }
        get status(){return responseState(this).status;}get statusText(){return responseState(this).statusText;}
        get ok(){return this.status>=200&&this.status<=299;}get headers(){return responseState(this).headers;}
        get url(){return responseState(this).url;}get redirected(){return responseState(this).redirected;}get type(){return responseState(this).type;}
        clone(){const s=bodyState(this);available(s);const r=new Response(internal);
            setResponse(r,{...responseState(this),headers:guardedHeaders(this.headers,hstate(this.headers).guard)});branch(r,s.group,s.signal);return r;}
        static error(){return makeResponse({status:0,statusText:'',headers:guardedHeaders(undefined,'immutable'),url:'',redirected:false,type:'error'},null);}
        static redirect(url,status=302){status=(Number(status)>>>0)&65535;if(![301,302,303,307,308].includes(status))throw new RangeError('Invalid redirect status');
            const headers=new Headers({location:resolve(url)});hstate(headers).guard='immutable';return makeResponse({status,statusText:'',headers,url:'',redirected:false,type:'default'},null);}
        static json(data,init={}){const text=JSON.stringify(data);if(text===undefined)throw new TypeError('Value is not JSON serializable');const options={...init,headers:new Headers(init?.headers)};
            if(!options.headers.has('content-type'))options.headers.set('content-type','application/json');return new Response(text,options);}
    }
    applyBody(Response.prototype);
    const exposed=[Response,ReadableStream,ReadableStreamDefaultReader,ReadableStreamDefaultController,
        WritableStream,WritableStreamDefaultWriter,WritableStreamDefaultController,
        TransformStream,TransformStreamDefaultController,CountQueuingStrategy,ByteLengthQueuingStrategy];
    for(const value of exposed){
        for(const key of Object.getOwnPropertyNames(value.prototype))if(key!=='constructor')
            Object.defineProperty(value.prototype,key,{enumerable:true});
        Object.defineProperty(value.prototype,Symbol.toStringTag,{value:value.name,configurable:true});
        Object.defineProperty(globalThis,value.name,{value:value,writable:true,configurable:true});
    }
    Object.assign(N,{Response,ReadableStream,WritableStream,TransformStream,makeResponse,initBody,bodyState,applyBody,available,registerBody:a=>bodyAccess.push(a)});
})
