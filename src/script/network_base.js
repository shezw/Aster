/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native, helpers) => {
    'use strict';
    const Uint8 = Uint8Array, Buffer = ArrayBuffer, PromiseClass = Promise;
    const isView = Buffer.isView, wellFormed = String.prototype.toWellFormed;
    const string = v => { if (typeof v === 'symbol') throw new TypeError('Symbol is not a string'); return String(v); };
    const usv = v => wellFormed.call(string(v));
    const byteString = v => { const s = string(v); for (let i=0;i<s.length;i++) if(s.charCodeAt(i)>255) throw new TypeError('Invalid byte string'); return s; };
    const token = /^[!#$%&'*+.^_`|~0-9A-Za-z-]+$/;
    const name = v => { const n = byteString(v).toLowerCase(); if (!token.test(n)) throw new TypeError('Invalid header name'); return n; };
    const value = v => { const s = byteString(v).replace(/^[\t\n\r ]+|[\t\n\r ]+$/g,''); if(/[\0\r\n]/.test(s)) throw new TypeError('Invalid header value'); return s; };
    const headState = new WeakMap();
    const hstate = h => { const s=headState.get(h); if(!s)throw new TypeError('Illegal Headers receiver');return s; };
    const forbiddenResponse = n => n==='set-cookie'||n==='set-cookie2';
    const forbiddenRequest = n => /^(?:accept-charset|accept-encoding|access-control-request-headers|access-control-request-method|connection|content-length|cookie|cookie2|date|dnt|expect|host|keep-alive|origin|referer|te|trailer|transfer-encoding|upgrade|via)$/.test(n)||n.startsWith('proxy-')||n.startsWith('sec-');
    function writable(h,n) {
        const s=hstate(h);if(s.guard==='immutable')throw new TypeError('Headers are immutable');
        return !(s.guard==='response'&&forbiddenResponse(n) || s.guard==='request'&&forbiddenRequest(n));
    }
    function entries(h) {
        const list=hstate(h).list, names=[...new Set(list.map(p=>p[0]))].sort(), result=[];
        for(const n of names){const values=list.filter(p=>p[0]===n).map(p=>p[1]);
            if(n==='set-cookie')for(const v of values)result.push([n,v]);else result.push([n,values.join(', ')]);}
        return result;
    }
    class Headers {
        constructor(init=undefined) {
            headState.set(this,{list:[],guard:'none'});
            if(init===undefined)return;
            if(init===null)throw new TypeError('HeadersInit is not an object');
            if(typeof init[Symbol.iterator]==='function') {
                for(const item of init){if(item==null || typeof item[Symbol.iterator]!=='function')throw new TypeError('Header pair required');const pair=[...item];if(pair.length!==2)throw new TypeError('Header pair must have two items');this.append(pair[0],pair[1]);}
            }else {if(typeof init!=='object'&&typeof init!=='function')throw new TypeError('HeadersInit is not an object');for(const key of Object.keys(init))this.append(key,init[key]);}
        }
        append(key,val){if(arguments.length<2)throw new TypeError('Name and value required');const n=name(key),v=value(val);
            if(!writable(this,n))return;
            const s=hstate(this);
            if(s.guard==='request-no-cors'){
                const old=s.list.filter(p=>p[0]===n).map(p=>p[1]);
                if(!native.fetch(4,n,old.length?old.join(', ')+', '+v:v))return;
            }
            s.list.push([n,v]);}
        set(key,val){if(arguments.length<2)throw new TypeError('Name and value required');const n=name(key),v=value(val);if(!writable(this,n))return;
            const s=hstate(this);if(s.guard==='request-no-cors'&&!native.fetch(4,n,v))return;
            const i=s.list.findIndex(p=>p[0]===n);if(i<0)s.list.push([n,v]);else{s.list[i][1]=v;s.list=s.list.filter((p,j)=>p[0]!==n||j===i);}}
        delete(key){if(!arguments.length)throw new TypeError('Name required');const n=name(key);if(writable(this,n))hstate(this).list=hstate(this).list.filter(p=>p[0]!==n);}
        get(key){if(!arguments.length)throw new TypeError('Name required');const n=name(key),v=hstate(this).list.filter(p=>p[0]===n).map(p=>p[1]);return v.length?v.join(', '):null;}
        has(key){if(!arguments.length)throw new TypeError('Name required');const n=name(key);return hstate(this).list.some(p=>p[0]===n);}
        getSetCookie(){return hstate(this).list.filter(p=>p[0]==='set-cookie').map(p=>p[1]);}
        *entries(){hstate(this);for(let i=0;;i++){const e=entries(this);if(i>=e.length)return;yield e[i];}}
        *keys(){for(const pair of this.entries())yield pair[0];}
        *values(){for(const pair of this.entries())yield pair[1];}
        forEach(callback,thisArg){if(typeof callback!=='function')throw new TypeError('Callback required');for(const pair of this.entries())callback.call(thisArg,pair[1],pair[0],this);}
        [Symbol.iterator](){return this.entries();}
    }
    function guardedHeaders(init,guard){const h=new Headers(init),s=hstate(h);s.guard=guard;
        if(guard==='request-no-cors'){const fields=s.list;s.list=[];for(const [n,v] of fields)h.append(n,v);return h;}
        if(guard==='response'||guard==='request')s.list=s.list.filter(p=>!(guard==='response'?forbiddenResponse(p[0]):forbiddenRequest(p[0])));return h;}
    const encode = text => new Uint8(native.encode(usv(text)));
    const copy = v => {
        if(isView(v))return new Uint8(new Uint8(v.buffer,v.byteOffset,v.byteLength));
        if(v instanceof Buffer)return new Uint8(new Uint8(v));
        return null;
    };
    const blobs = new WeakMap();
    class Blob {
        constructor(parts=[],options={}) {
            const chunks=[];let length=0;
            for(const part of parts){const bytes=blobs.get(part)?.bytes||copy(part)||encode(part);chunks.push(bytes);length+=bytes.length;}
            const bytes=new Uint8(length);let offset=0;for(const part of chunks){bytes.set(part,offset);offset+=part.length;}
            const supplied=string(options?.type??'');const type=/[^\x20-\x7e]/.test(supplied)?'':supplied.toLowerCase();blobs.set(this,{bytes,type});
        }
        get size(){return blobs.get(this).bytes.length;}
        get type(){return blobs.get(this).type;}
        slice(start=0,end=this.size,type='') {const n=this.size;const index=v=>{v=Number(v);v=Number.isNaN(v)?0:Math.trunc(v);return v<0?Math.max(n+v,0):Math.min(v,n);};return new Blob([blobs.get(this).bytes.subarray(index(start),Math.max(index(start),index(end)))],{type});}
        arrayBuffer(){return PromiseClass.resolve(blobs.get(this).bytes.slice().buffer);}
        bytes(){return PromiseClass.resolve(blobs.get(this).bytes.slice());}
        text(){return PromiseClass.resolve(native.decode(blobs.get(this).bytes.buffer));}
    }
    function extract(body) {
        if(body===undefined||body===null)return {bytes:null,type:null};
        const blob=blobs.get(body);if(blob)return {bytes:blob.bytes.slice(),type:blob.type||null};
        const form=helpers.network?.formBody?.(body);if(form)return form;
        const bytes=copy(body);if(bytes)return {bytes,type:null};
        return {bytes:encode(body),type:'text/plain;charset=UTF-8'};
    }
    const percent = s => encodeURI(s).replace(/%25([0-9a-f]{2})/ig,'%$1').replace(/[\[\]]/g,c=>encodeURIComponent(c));
    function resolve(input,base=native.base()) {
        let text=usv(input).replace(/^[\x00-\x20]+|[\x00-\x20]+$/g,'').replace(/[\t\r\n]/g,'');
        base=usv(base);if(!/^[a-z][\w+.-]*:/i.test(base))base='file:///'+base.replace(/^\//,'');
        if(text.startsWith('//'))text=base.split(':')[0]+':'+text;
        if(/^blob:/i.test(text))return 'blob:'+text.slice(5);
        if(!/^[a-z][\w+.-]*:/i.test(text)){
            const match=/^([^:]+:\/\/[^/]*)(\/[^?#]*)?(\?[^#]*)?/.exec(base);if(!match)throw new TypeError('Invalid base URL');
            const path=match[2]||'/';text=match[1]+(text===''?path+(match[3]||''):text.startsWith('/')?text:text.startsWith('?')?path+text:text.startsWith('#')?path+(match[3]||'')+text:path.slice(0,path.lastIndexOf('/')+1)+text);
        }
        const match=/^(https?|wss?|file):\/\/([^/?#]*)([^#]*)(?:#(.*))?$/i.exec(text);if(!match)throw new TypeError('Unsupported URL');
        let scheme=match[1].toLowerCase(),authority=match[2].toLowerCase(),target=match[3]||'/';
        if(authority.includes('@')||/[^\x21-\x7e]/.test(authority)||authority.includes('\\'))throw new TypeError('Invalid URL authority');
        if(scheme==='file'){if(authority&&authority!=='localhost')throw new TypeError('Only local file URLs are supported');authority='';}
        else {
            if(!authority)throw new TypeError('Missing host');const host=/^(\[[0-9a-f:.]+\]|[a-z0-9.-]+)(?::([0-9]+))?$/.exec(authority);if(!host)throw new TypeError('Invalid host or port');
            if(host[2]!==undefined){const port=Number(host[2]);if(!port||port>65535)throw new TypeError('Invalid port');authority=host[1]+(((scheme==='http'||scheme==='ws')&&port===80||(scheme==='https'||scheme==='wss')&&port===443)?'':':'+port);}
        }
        if(target[0]==='?')target='/'+target;const q=target.indexOf('?');const path=q<0?target:target.slice(0,q),query=q<0?'':target.slice(q);
        const segments=[];for(const item of path.replace(/\\/g,'/').split('/').slice(1)){
            const dot=item.replace(/%2e/ig,'.');if(dot==='..'){if(!segments.length&&scheme==='file')throw new TypeError('Path escapes application');segments.pop();}
            else if(dot!=='.')segments.push(item);
        }
        if(/(?:\/|\/\.|\/\.\.)$/.test(path)&&segments.at(-1)!=='')segments.push('');
        return scheme+'://'+authority+'/'+percent(segments.join('/')+query);
    }
    class ProgressEvent extends Event {
        #length;#loaded;#total;
        constructor(type,init={}){
            if(!arguments.length)throw new TypeError('Event type required');
            super(type,init);
            this.#length=!!init?.lengthComputable;
            this.#loaded=Number(init?.loaded??0);
            this.#total=Number(init?.total??0);
            if(!Number.isFinite(this.#loaded)||!Number.isFinite(this.#total))throw new TypeError('Invalid progress');
        }
        get lengthComputable(){return this.#length;}
        get loaded(){return this.#loaded;}
        get total(){return this.#total;}
    }
    const b64Alphabet='ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
    function bytesToBase64(bytes){
        let out='';
        for(let i=0;i<bytes.length;i+=3){
            const b0=bytes[i],b1=i+1<bytes.length?bytes[i+1]:0,b2=i+2<bytes.length?bytes[i+2]:0;
            const n=(b0<<16)|(b1<<8)|b2;
            out+=b64Alphabet[(n>>18)&63]+b64Alphabet[(n>>12)&63]+
                (i+1<bytes.length?b64Alphabet[(n>>6)&63]:'=')+
                (i+2<bytes.length?b64Alphabet[n&63]:'=');
        }
        return out;
    }
    function decodeBytes(bytes,encoding){
        const label=encoding===undefined?'utf-8':string(encoding).trim();
        if(!label || /^utf-?8$/i.test(label))return native.decode(bytes.buffer.slice(bytes.byteOffset,bytes.byteOffset+bytes.byteLength));
        if(typeof TextDecoder==='function'){
            try{return new TextDecoder(label).decode(bytes);}catch{}
        }
        return native.decode(bytes.buffer.slice(bytes.byteOffset,bytes.byteOffset+bytes.byteLength));
    }
    const readerStates=new WeakMap();
    const readerState=o=>{const s=readerStates.get(o);if(!s)throw new TypeError('Illegal FileReader receiver');return s;};
    function startRead(reader,blob,mode,encoding){
        const s=readerState(reader);
        const info=blobs.get(blob);
        if(!info)throw new TypeError('Blob required');
        if(s.readyState===1)throw new DOMException('FileReader is already reading','InvalidStateError');
        const bytes=info.bytes.slice(),mime=info.type||'application/octet-stream';
        const op=++s.op;
        s.readyState=1;s.result=null;s.error=null;
        const dispatch=type=>helpers.native.dispatch(reader,new ProgressEvent(type,{lengthComputable:true,loaded:type==='loadstart'?0:bytes.length,total:bytes.length}),true,true);
        s.timer=setTimeout(()=>{
            if(s.op!==op || s.readyState!==1)return;
            s.timer=0;
            dispatch('loadstart');
            if(s.op!==op || s.readyState!==1)return;
            if(bytes.length)dispatch('progress');
            if(s.op!==op || s.readyState!==1)return;
            if(mode==='arraybuffer')s.result=bytes.buffer;
            else if(mode==='text')s.result=decodeBytes(bytes,encoding);
            else if(mode==='dataurl')s.result='data:'+mime+';base64,'+bytesToBase64(bytes);
            else{
                let bin='';
                for(let i=0;i<bytes.length;++i)bin+=String.fromCharCode(bytes[i]);
                s.result=bin;
            }
            s.readyState=2;
            dispatch('load');
            if(s.op===op)dispatch('loadend');
        },0);
    }
    class FileReader extends EventTarget {
        constructor(){super();readerStates.set(this,{readyState:0,result:null,error:null,op:0,timer:0});}
        get readyState(){return readerState(this).readyState;}
        get result(){return readerState(this).result;}
        get error(){return readerState(this).error;}
        readAsArrayBuffer(blob){if(!arguments.length)throw new TypeError('Blob required');startRead(this,blob,'arraybuffer');}
        readAsText(blob,encoding=undefined){if(!arguments.length)throw new TypeError('Blob required');startRead(this,blob,'text',encoding);}
        readAsDataURL(blob){if(!arguments.length)throw new TypeError('Blob required');startRead(this,blob,'dataurl');}
        readAsBinaryString(blob){if(!arguments.length)throw new TypeError('Blob required');startRead(this,blob,'binary');}
        abort(){
            const s=readerState(this);
            if(s.readyState===0 || s.readyState===2){s.result=null;return;}
            ++s.op;
            if(s.timer){clearTimeout(s.timer);s.timer=0;}
            s.readyState=2;s.result=null;
            helpers.native.dispatch(this,new ProgressEvent('abort'),true,true);
            helpers.native.dispatch(this,new ProgressEvent('loadend'),true,true);
        }
    }
    for(const [k,v] of Object.entries({EMPTY:0,LOADING:1,DONE:2}))
        for(const t of [FileReader,FileReader.prototype])Object.defineProperty(t,k,{value:v,enumerable:true});
    for(const type of ['loadstart','progress','load','abort','error','loadend'])helpers.installHandler(FileReader.prototype,type);
    for(const value of [Headers,Blob,ProgressEvent,FileReader]) {
        for(const key of Object.getOwnPropertyNames(value.prototype))if(key!=='constructor')
            Object.defineProperty(value.prototype,key,{enumerable:true});
        Object.defineProperty(value.prototype,Symbol.toStringTag,{value:value.name,configurable:true});
        Object.defineProperty(globalThis,value.name,{value:value,writable:true,configurable:true});
    }
    if(typeof globalThis.URL==='function'){
        Object.defineProperty(globalThis.URL,'createObjectURL',{
            value:function createObjectURL(obj){
                if(!arguments.length)throw new TypeError('Blob required');
                const info=blobs.get(obj);
                if(!info)throw new TypeError('Failed to execute createObjectURL: parameter 1 is not of type Blob');
                return native.blobCreate(info.bytes.buffer,info.bytes.byteOffset,info.bytes.byteLength,info.type);
            },
            writable:true,enumerable:true,configurable:true
        });
        Object.defineProperty(globalThis.URL,'revokeObjectURL',{
            value:function revokeObjectURL(url){
                if(!arguments.length)throw new TypeError('URL required');
                native.blobRevoke(usv(url));
            },
            writable:true,enumerable:true,configurable:true
        });
    }
    helpers.network={Headers,Blob,Uint8,Buffer,PromiseClass,string,usv,byteString,token,encode,copy,extract,resolve,guardedHeaders,hstate,blobs};
})
