/* Aster | Document font loading interfaces | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native)=>{
    'use strict';
    const token={},sets=new WeakMap(),promises=new WeakMap(),PromiseConstructor=Promise;
    const names=['family',null,'weight','style','stretch','unicodeRange','display'];
    const method=(proto,key,value)=>Object.defineProperty(proto,key,{value,enumerable:true,configurable:true,writable:true});
    const expose=(name,ctor)=>Object.defineProperty(globalThis,name,{value:ctor,writable:true,configurable:true});
    const bufferSize=Object.getOwnPropertyDescriptor(ArrayBuffer.prototype,'byteLength').get;
    const view=ArrayBuffer.isView;
    function loaded(face){
        let promise=promises.get(face);
        if(!promise){
            native.get(face,7);
            promise=new PromiseConstructor((resolve,reject)=>native.watch(face,(ok,syntax)=>{
                if(ok)resolve(face);
                else reject(new DOMException('Font could not be loaded',syntax?'SyntaxError':'NetworkError'));
            }));
            promises.set(face,promise);
        }
        return promise;
    }
    class FontFace {
        constructor(family,source,descriptors={}){
            if(arguments.length<2)throw new TypeError('FontFace requires a family and a source');
            const values=[String(family)];
            let bytes=false,offset=0,length=0;
            if(view(source)){
                bytes=true;offset=source.byteOffset;length=source.byteLength;source=source.buffer;
            }else if(source!==null && typeof source==='object'){
                try{length=bufferSize.call(source);bytes=true;}catch{}
            }
            if(!bytes)source=String(source);
            if(descriptors!=null){
                for(const index of [6,4,3,5,2]){
                    const value=descriptors[names[index]];
                    if(value!==undefined)values[index]=String(value);
                }
            }
            const face=native.create(new.target.prototype,values,source,offset,length);
            if(bytes)native.request(face);
            return face;
        }
        get status(){return native.get(this,7);}
        get loaded(){return loaded(this);}
        load(){const promise=loaded(this);native.request(this);return promise;}
    }
    for(let i=0;i<names.length;i++)if(names[i])Object.defineProperty(FontFace.prototype,names[i],{
        enumerable:true,configurable:true,get(){return native.get(this,i);}
    });
    for(const k of ['status','loaded','load'])Object.defineProperty(FontFace.prototype,k,{enumerable:true});
    Object.defineProperty(FontFace.prototype,Symbol.toStringTag,{value:'FontFace',configurable:true});
    expose('FontFace',FontFace);
    class FontFaceSet extends EventTarget {
        #document;
        #active;
        #inertReady;
        #roots=new Set();
        constructor(...args){
            super();
            if(args[0]!==token)throw new TypeError('Illegal constructor');
            this.#document=args[1];this.#active=args[2];
        }
        get status(){return native.status(this.#document);}
        get ready(){
            if(this.#active)return native.ready(this.#document,this);
            return this.#inertReady??=new PromiseConstructor(()=>{});
        }
        get size(){return native.size(this.#document);}
        has(face){return native.has(this.#document,face);}
        add(face){if(native.add(this.#document,face))this.#roots.add(face);return this;}
        delete(face){const removed=native.remove(this.#document,face);if(removed)this.#roots.delete(face);return removed;}
        clear(){native.clear(this.#document);this.#roots.clear();}
        *#members(pairs){
            const visited=new Set();let members,i,version=-1;
            for(;;){
                const fresh=native.list(this.#document,version);
                if(fresh){members=fresh;version=fresh[0];i=1;}
                while(i<members.length && visited.has(members[i]))i+=2;
                if(i===members.length)return;
                visited.add(members[i]);
                const face=members[i+1];i+=2;yield pairs?[face,face]:face;
            }
        }
        values(){return this.#members(false);}
        entries(){return this.#members(true);}
        forEach(callback,thisArg){if(typeof callback!=='function')throw new TypeError('Callback required');
            for(const face of this.values())callback.call(thisArg,face,face,this);}
        check(font,text=' '){
            if(!arguments.length)throw new TypeError('Font shorthand required');
            return native.match(this.#document,String(font),String(text)).every(f=>native.get(f,7)==='loaded');
        }
        async load(font,text=' '){
            if(!arguments.length)throw new TypeError('Font shorthand required');
            const faces=native.match(this.#document,String(font),String(text));
            for(const face of faces)native.request(face);
            return PromiseConstructor.all(faces.map(loaded));
        }
    }
    for(const key of ['size','has','add','delete','clear','values','entries','forEach','check','load','ready','status'])
        Object.defineProperty(FontFaceSet.prototype,key,{enumerable:true});
    method(FontFaceSet.prototype,'keys',FontFaceSet.prototype.values);
    Object.defineProperty(FontFaceSet.prototype,Symbol.iterator,{value:FontFaceSet.prototype.values,configurable:true,writable:true});
    Object.defineProperty(FontFaceSet.prototype,Symbol.toStringTag,{value:'FontFaceSet',configurable:true});
    expose('FontFaceSet',FontFaceSet);
    Object.defineProperty(Document.prototype,'fonts',{enumerable:true,configurable:true,get(){
        let set=sets.get(this);
        if(!set){set=new FontFaceSet(token,this,native.document(this));sets.set(this,set);}
        return set;
    }});
    return FontFace.prototype;
})
