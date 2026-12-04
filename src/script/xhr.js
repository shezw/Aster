/* Aster | XMLHttpRequest Web IDL and network-task bindings | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native,helpers)=>{
    'use strict';
    const N=helpers.network, Exception=DOMException, BaseEvent=Event, ProgressEvent=globalThis.ProgressEvent, Controller=AbortController;
    const timer=setTimeout,cancel=clearTimeout,now=performance.now.bind(performance);
    const types=['loadstart','progress','abort','error','load','timeout','loadend'];
    const empty=()=>({url:'',status:0,statusText:'',headers:null,bytes:null,partial:null,result:undefined});
    const invalid=()=>{throw new Exception('Operation is invalid in the current request state','InvalidStateError');};
    const token={};
    class XMLHttpRequestEventTarget extends EventTarget {
        constructor(key){if(key!==token)throw new TypeError('Illegal constructor');super();}
    }
    for(const name of types)helpers.installHandler(XMLHttpRequestEventTarget.prototype,name);

    class XMLHttpRequestUpload extends XMLHttpRequestEventTarget {}
    class XMLHttpRequest extends XMLHttpRequestEventTarget {
        #life;#url;#method;#headers;#transfer=null;#response=empty();
        #upload=new XMLHttpRequestUpload(token);
        #timeout=0;#credentials=false;#type='';#mime='';
        constructor(){
            super(token);
            this.#life=native.newXHR((name,loaded,total,upload)=>{
                const event=name==='readystatechange'?new BaseEvent(name):
                    new ProgressEvent(name,{lengthComputable:total>0,loaded,total});
                helpers.dispatchActivation(upload?this.#upload:this,event);
            });
        }
        get upload(){return this.#upload;}
        get readyState(){return this.#life.ready;}
        open(method,url,async=true,username=null,password=null){
            if(arguments.length<2)throw new TypeError('Method and URL required');
            method=N.byteString(method);url=N.usv(url);
            // Web IDL conversions can invoke application code even when the server
            // does not challenge the request for HTTP authentication.
            if(username!==null)N.usv(username);
            if(password!==null)N.usv(password);
            if(!N.token.test(method))throw new Exception('Invalid method','SyntaxError');
            if(/^(CONNECT|TRACE|TRACK)$/i.test(method))throw new Exception('Forbidden method','SecurityError');
            if(/^(DELETE|GET|HEAD|OPTIONS|POST|PUT)$/i.test(method))method=method.toUpperCase();
            try{url=N.resolve(url,document.baseURI||native.base());}catch{throw new Exception('Invalid URL','SyntaxError');}
            if(!async)throw new Exception('Synchronous XMLHttpRequest is unavailable','NotSupportedError');
            this.#stop();this.#response=empty();
            this.#method=method;this.#url=url;this.#headers=N.guardedHeaders(undefined,'request');
            this.#life.open();
        }
        setRequestHeader(name,value){
            if(arguments.length<2)throw new TypeError('Header name and value required');
            name=N.byteString(name);value=N.byteString(value);
            if(this.#life.ready!==1 || this.#life.sending)invalid();
            try{this.#headers.append(name,value);}catch{throw new Exception('Invalid header','SyntaxError');}
        }
        getResponseHeader(name){
            if(!arguments.length)throw new TypeError('Header name required');
            name=N.byteString(name);
            return N.token.test(name)&&this.#response.headers?this.#response.headers.get(name):null;
        }
        getAllResponseHeaders(){
            const headers=this.#response.headers;
            if(!headers)return '';
            return Array.from(headers,([key,value])=>key+': '+value+'\r\n').join('');
        }
        #stop(){
            const t=this.#transfer;
            if(!t)return;
            this.#transfer=null;cancel(t.timer);t.controller.abort();
        }
        abort(){
            this.#stop();
            if(this.#life.sending || this.#life.ready===4)this.#response=empty();
            this.#life.abort();
        }
        #arm(t){
            cancel(t.timer);
            if(!this.#timeout)return;
            const left=t.start+this.#timeout-now();
            t.timer=timer(()=>{
                if(this.#transfer!==t)return;
                if(now()<t.start+this.#timeout){this.#arm(t);return;}
                this.#stop();this.#response=empty();this.#life.timeout();
            },Math.min(2147483647,Math.max(0,Math.ceil(left))));
        }
        send(body=null){
            if(this.#life.ready!==1 || this.#life.sending)invalid();
            if(this.#method==='GET'||this.#method==='HEAD')body=null;
            else if(body!==null){
                const b=N.extract(body);
                body=b.bytes;
                if(b.type&&!this.#headers.has('content-type'))this.#headers.set('content-type',b.type);
            }
            const t={controller:new Controller(),start:now(),timer:undefined,total:0};
            const watchUpload=helpers.listenerCount(this.#upload,types)>0;
            const size=body?.byteLength??0;
            this.#transfer=t;this.#life.send(0,size,watchUpload && body!==null);
            if(this.#transfer!==t)return;
            this.#arm(t);
            let starting=true;
            const error=()=>{
                if(this.#transfer!==t)return;
                this.#transfer=null;cancel(t.timer);this.#response=empty();this.#life.error();
            };
            N.transfer(this.#url,{method:this.#method,headers:this.#headers,body,signal:t.controller.signal,
                credentials:this.#credentials?'include':'same-origin'},{
                watchUpload,
                upload:length=>{
                    if(this.#transfer!==t)return;
                    if(length===size)this.#life.uploaded(length,size);
                    else this.#life.upload(length,size);
                },
                headers:(status,statusText,url,headers)=>{
                    if(this.#transfer!==t)return;
                    if(watchUpload && body!==null && !size)this.#life.uploaded(0,0);
                    if(this.#transfer!==t)return;
                    Object.assign(this.#response,{status,statusText,url,headers});
                    const length=headers.get('content-length');
                    t.total=length!==null&&/^\d+$/.test(length)?Number(length):0;
                    this.#life.headers();
                },
                progress:(length,read)=>{
                    if(this.#transfer!==t)return;
                    this.#response.partial=read;
                    this.#life.chunk(length,t.total);
                },
                done:bytes=>{
                    if(this.#transfer!==t)return;
                    this.#response.bytes=bytes;this.#response.partial=null;
                    if(bytes.byteLength && this.#life.ready===2)this.#life.chunk(bytes.byteLength,t.total);
                    if(this.#transfer!==t)return;
                    cancel(t.timer);
                    // Progress and DONE handlers can reopen or cancel this object.
                    this.#life.end(bytes.byteLength,t.total);
                    if(this.#transfer===t)this.#transfer=null;
                },
                error:()=>{if(starting)timer(error,0);else error();}
            });
            starting=false;
        }
        get timeout(){return this.#timeout;}
        set timeout(value){this.#timeout=Number(value)>>>0;if(this.#transfer)this.#arm(this.#transfer);}
        get withCredentials(){return this.#credentials;}
        set withCredentials(value){
            if(this.#life.ready>1||this.#life.sending)invalid();
            this.#credentials=!!value;
        }
        get responseType(){return this.#type;}
        set responseType(value){
            value=N.string(value);
            if(!['','text','json','arraybuffer','blob','document'].includes(value))return;
            if(this.#life.ready>=3)invalid();
            this.#type=value;
        }
        overrideMimeType(value){
            if(!arguments.length)throw new TypeError('MIME type required');
            value=N.string(value);
            if(this.#life.ready>=3)invalid();
            this.#mime=value;
        }
        get responseURL(){return this.#response.url;}
        get status(){return this.#response.status;}
        get statusText(){return this.#response.statusText;}
        #text(){
            const r=this.#response;
            const data=r.bytes??r.partial?.();
            return data?native.decode(data):'';
        }
        get responseText(){
            if(this.#type && this.#type!=='text')invalid();
            return this.#life.ready>=3?this.#text():'';
        }
        get responseXML(){
            if(this.#type && this.#type!=='document')invalid();
            if(this.#life.ready!==4 || !this.#response.bytes)return null;
            return this.#document();
        }
        #document(){
            const r=this.#response;
            if(r.result!==undefined)return r.result;
            const mime=(this.#mime||this.getResponseHeader('content-type')||'text/xml').split(';')[0].trim().toLowerCase();
            const html=mime==='text/html' && this.#type==='document';
            if(typeof DOMParser!=='function')return null;
            if(!html && mime!=='text/xml' && mime!=='application/xml' && !mime.endsWith('+xml'))return null;
            const d=new DOMParser().parseFromString(this.#text(),html?'text/html':mime==='image/svg+xml'?mime:'application/xml');
            return r.result=d.documentElement?.localName==='parsererror'?null:d;
        }
        get response(){
            if(!this.#type||this.#type==='text')return this.responseText;
            const r=this.#response;
            if(this.#life.ready!==4 || !r.bytes)return null;
            if(r.result!==undefined)return r.result;
            if(this.#type==='document')return this.#document();
            if(this.#type==='arraybuffer')return r.result=r.bytes;
            if(this.#type==='blob')return r.result=new N.Blob([r.bytes],{type:this.#mime||this.getResponseHeader('content-type')||'text/xml'});
            try{return r.result=JSON.parse(native.decode(r.bytes));}catch{return null;}
        }
    }
    helpers.installHandler(XMLHttpRequest.prototype,'readystatechange');
    for(const [key,value] of Object.entries({UNSENT:0,OPENED:1,HEADERS_RECEIVED:2,LOADING:3,DONE:4}))
        for(const target of [XMLHttpRequest,XMLHttpRequest.prototype])Object.defineProperty(target,key,{value,enumerable:true});
    for(const cls of [XMLHttpRequest,XMLHttpRequestEventTarget,XMLHttpRequestUpload]){
        for(const key of Object.getOwnPropertyNames(cls.prototype))
            if(key!=='constructor')Object.defineProperty(cls.prototype,key,{enumerable:true});
        Object.defineProperty(cls.prototype,Symbol.toStringTag,{value:cls.name,configurable:true});
        Object.defineProperty(globalThis,cls.name,{value:cls,writable:true,configurable:true});
    }
})
