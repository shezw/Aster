/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native,helpers)=>{
    'use strict';
    const N=helpers.network, {Headers,Response,Uint8,PromiseClass,resolve,extract,guardedHeaders,hstate,makeResponse}=N;
    const abort=helpers.abort, Signal=AbortSignal;
    let state,maybe;
    const origin=url=>url.startsWith('file:')?'null':/^[^:]+:\/\/[^/]+/.exec(url)?.[0]||'null';
    function method(value){const m=N.string(value);if(!N.token.test(m)||/^(CONNECT|TRACE|TRACK)$/i.test(m))throw new TypeError('Invalid request method');return /^(DELETE|GET|HEAD|OPTIONS|POST|PUT)$/i.test(m)?m.toUpperCase():m;}
    function mode(value,allowed,label){value=N.string(value);if(!allowed.includes(value))throw new TypeError('Invalid '+label);return value;}
    class Request {
        #state;#body;
        static {
            state=o=>o.#state;maybe=o=>Object(o)===o && #state in o?o.#state:null;
            N.registerBody({has:o=>Object(o)===o && #body in o,get:o=>o.#body,set:(o,s)=>{o.#body=s;}});
        }
        constructor(input,init={}){
            if(!arguments.length)throw new TypeError('Request input required');init=init??{};
            const source=maybe(input), url=source?source.url:resolve(input);
            const m=method(init.method??source?.method??'GET');
            const redirect=mode(init.redirect??source?.redirect??'follow',['follow','error','manual'],'redirect mode');
            const credentials=mode(init.credentials??source?.credentials??'same-origin',['omit','same-origin','include'],'credentials mode');
            const requestMode=mode(init.mode??source?.mode??'cors',['cors','same-origin','no-cors'],'request mode');
            const cache=mode(init.cache??source?.cache??'default',['default','no-store','reload','no-cache','force-cache','only-if-cached'],'cache mode');
            if(requestMode==='no-cors'&&!['GET','HEAD','POST'].includes(m))throw new TypeError('Invalid no-cors request method');
            const headers=guardedHeaders(init.headers??(source?hstate(source.headers).list:undefined),requestMode==='no-cors'?'request-no-cors':'request');
            if(cache==='only-if-cached'||init.integrity)throw new TypeError('Requested fetch mode is not implemented');
            const parent=init.signal===undefined?source?.signal:init.signal;
            if(parent!==undefined&&parent!==null)abort.state(parent);
            const signal=Signal.any(parent==null?[]:[parent]);
            let body=null,type=null;
            if(init.body!==undefined&&init.body!==null){const e=extract(init.body);body=e.bytes;type=e.type;}
            else if(source){const previous=N.bodyState(input);N.available(previous);body=source.bytes===null?null:source.bytes.slice();}
            if(body!==null&&(m==='GET'||m==='HEAD'))throw new TypeError('GET/HEAD cannot have a body');
            if(type&&!headers.has('content-type'))headers.set('content-type',type);
            this.#state={url,method:m,headers,redirect,credentials,mode:requestMode,cache,signal,bytes:body};
            N.initBody(this,body===null?null:PromiseClass.resolve(body),signal);
            if(source&&body!==null&&(init.body===undefined||init.body===null)){const previous=N.bodyState(input);previous.used=true;previous.locked=true;}
        }
        get url(){return state(this).url;}get method(){return state(this).method;}get headers(){return state(this).headers;}
        get signal(){return state(this).signal;}get redirect(){return state(this).redirect;}get credentials(){return state(this).credentials;}
        get mode(){return state(this).mode;}get cache(){return state(this).cache;}
        clone(){N.available(N.bodyState(this));const s=state(this);return new Request(s.url,{...s,headers:hstate(s.headers).list,body:s.bytes===null?null:s.bytes});}
    }
    N.applyBody(Request.prototype);
    Object.defineProperty(Request.prototype,Symbol.toStringTag,{value:'Request',configurable:true});
    Object.defineProperty(globalThis,'Request',{value:Request,writable:true,configurable:true});
    function transfer(input,init,observer){
        const rejected=error=>{if(observer){observer.error(error);return;}return PromiseClass.reject(error);};
        let request,original;
        try{
            original=maybe(input)&&!(init?.body!==undefined&&init?.body!==null)?N.bodyState(input):null;
            request=new Request(input,init);if(original&&original.promise!==null)original.used=true;
        }catch(error){return rejected(error);}
        const config=state(request),signal=config.signal;
        if(abort.state(signal).aborted)return rejected(abort.state(signal).reason);
        if(config.url.startsWith('blob:')){
            if(config.method!=='GET'&&config.method!=='HEAD')return rejected(new TypeError('Failed to fetch blob URL'));
            const entry=native.blobRead(config.url);
            if(!entry)return rejected(new TypeError('Failed to fetch blob URL'));
            const bytes=new Uint8(entry[0]);
            const list=[['content-length',String(bytes.length)]];
            if(entry[1])list.push(['content-type',entry[1]]);
            const headers=guardedHeaders(list,'immutable');
            const noBody=config.method==='HEAD';
            if(observer){
                setTimeout(()=>{
                    if(abort.state(signal).aborted){observer.error(abort.state(signal).reason);return;}
                    observer.headers(200,'OK',config.url,headers);
                    observer.done(noBody?new Uint8(0).buffer:bytes.buffer);
                },0);
                return;
            }
            const bodyPromise=noBody?null:PromiseClass.resolve(bytes);
            const response=makeResponse({status:200,statusText:'OK',headers,url:config.url,redirected:false,type:'basic'},bodyPromise,signal);
            return PromiseClass.resolve().then(()=>{
                if(abort.state(signal).aborted)throw abort.state(signal).reason;
                return response;
            });
        }
        if(config.mode==='same-origin'&&origin(config.url)!==origin(resolve(native.base())))return rejected(new TypeError('Cross-origin request blocked'));
        function start(resolveFetch,rejectFetch){
            let id=null,finished=false,headersDone=false,redirects=0,url=config.url,body=config.bytes;
            const trace=/^https?:/i.test(url)?native.fetch(6,url):null;
            const documentOrigin=origin(resolve(native.base()));
            let cookieFlags=(config.credentials==='include'?2:config.credentials==='omit'?0:1)|
                (config.mode==='no-cors'?4:0)|(config.redirect!=='follow'?64:0)|
                (config.cache==='reload'||config.cache==='no-store'?128:0)|(config.cache==='no-store'?256:0)|(config.cache==='no-cache'?512:0);
            let httpMethod=config.method,headers=config.headers,resolveBody,rejectBody,bodyPromise;
            const stop=abort.subscribe(signal,()=>{
                const reason=abort.state(signal).reason;rejectFetch(reason);if(rejectBody)rejectBody(reason);
                if(id!==null)native.fetch(2,id);
            });
            function fail(error){if(finished)return;finished=true;stop();rejectFetch(error);if(rejectBody)rejectBody(error);}
            function issue(){
                if(abort.state(signal).aborted){fail(abort.state(signal).reason);return;}
                let obsolete=false;
                try{
                    id=native.fetch(1,url,httpMethod,hstate(headers).list,(body||new Uint8(0)).buffer,(type,value)=>{
                        if(obsolete||finished)return;
                        try {
                        if(type===2){fail(abort.state(signal).aborted?abort.state(signal).reason:value);return;}
                        if(type===0){
                            const received=new Headers(value.headers);
                            if(Object.hasOwn(value,'redirectTarget')){
                                if(config.redirect==='error'){obsolete=true;native.fetch(2,id);fail(new TypeError('Redirect rejected'));return;}
                                if(config.redirect==='manual'){
                                    obsolete=true;native.fetch(2,id);finished=true;stop();
                                    resolveFetch(makeResponse({status:0,statusText:'',headers:guardedHeaders(undefined,'immutable'),url:'',redirected:false,type:'opaqueredirect'},null));return;
                                }
                                if(++redirects>20){obsolete=true;native.fetch(2,id);fail(new TypeError('Too many redirects'));return;}
                                let next;try{next=resolve(value.redirectTarget,url);}catch(error){obsolete=true;native.fetch(2,id);fail(error);return;}
                                if(!/^https?:/.test(next)){obsolete=true;native.fetch(2,id);fail(new TypeError('Network redirect to local resources is not allowed'));return;}
                                if(origin(url)!==origin(next)){
                                    headers.delete('authorization');cookieFlags|=8;
                                    if(origin(url)!==documentOrigin)cookieFlags|=32;
                                    if(!native.fetch(3,url,next))cookieFlags|=16;
                                    if(config.mode==='same-origin'){obsolete=true;native.fetch(2,id);fail(new TypeError('Cross-origin redirect'));return;}
                                }
                                if(value.redirectStatus===303&&httpMethod!=='HEAD'||[301,302].includes(value.redirectStatus)&&httpMethod==='POST'){
                                    httpMethod='GET';body=null;for(const name of ['content-type','content-encoding','content-language','content-location'])headers.delete(name);
                                }
                                obsolete=true;native.fetch(2,id,true);url=next;
                                // Cancellation completion frees the old native request before the next task.
                                setTimeout(issue,0);return;
                            }
                            received.delete('set-cookie');received.delete('set-cookie2');hstate(received).guard='immutable';
                            const noBody=value.type==='opaque'||httpMethod==='HEAD'||[204,205,304].includes(value.status);
                            if(observer){
                                headersDone=true;
                                observer.headers(value.status,value.statusText,url,received);
                                return;
                            }
                            if(!noBody){bodyPromise=new PromiseClass((a,b)=>{resolveBody=a;rejectBody=b;});bodyPromise.catch(()=>{});}
                            headersDone=true;
                            const response=makeResponse({status:value.status,statusText:value.statusText,headers:received,url:value.type==='opaque'?'':url,redirected:value.type!=='opaque'&&redirects>0,type:value.type||'basic'},noBody?null:bodyPromise,signal,()=>{if(id!==null)native.fetch(2,id);});
                            resolveFetch(response);
                        }else if(type===4){
                            if(observer)observer.upload(value);
                        }else if(type===3){
                            if(observer && headersDone)observer.progress(value,()=>native.fetch(5,id));
                        }else if(type===1){
                            finished=true;stop();if(!headersDone){rejectFetch(new TypeError('Missing response headers'));return;}
                            if(observer)observer.done(value);
                            else if(resolveBody)resolveBody(new Uint8(value));
                        }
                        } catch(error) { if(id!==null)native.fetch(2,id);fail(error); }
                    },cookieFlags,!!observer,!!observer?.watchUpload,trace);
                }catch(error){fail(error);}
            }
            issue();
        }
        if(observer){start(undefined,rejected);return;}
        return new PromiseClass(start);
    }
    N.transfer=transfer;
    function fetch(input,init){
        if(!arguments.length)return PromiseClass.reject(new TypeError('Fetch input required'));
        return transfer(input,init,null);
    }
    Object.defineProperty(globalThis,'fetch',{value:fetch,writable:true,configurable:true});
})
