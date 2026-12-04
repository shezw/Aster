/* Aster | FormData and File Web IDL entry points | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native,helpers)=>{
    'use strict';
    const N=helpers.network, {usv,blobs,Blob,Uint8}=N, files=new WeakMap(), busy=new WeakSet();
    const apply=Reflect.apply, dispatch=EventTarget.prototype.dispatchEvent;
    const now=Date.now, date=()=>now();
    class File extends Blob {
        constructor(parts,name,options={}){
            if(arguments.length<2)throw new TypeError('File requires parts and a filename');
            super(parts,options);
            const t=options?.lastModified;
            files.set(this,{name:usv(name),time:t===undefined?date():Math.trunc(+t)||0});
        }
        get name(){return fileInfo(this).name;}
        get lastModified(){return fileInfo(this).time;}
    }
    function fileInfo(value){
        const info=files.get(value);if(!info)throw new TypeError('File required');return info;
    }
    const emptyFile=()=>new File([],'',{type:'application/octet-stream'});
    function field(value,filename,supplied){
        const blob=blobs.get(value);
        if(!blob){if(supplied)throw new TypeError('Blob required with a filename');return usv(value);}
        const f=files.get(value);
        if(f && !supplied)return value;
        return new File([value],supplied?usv(filename):'blob',{type:blob.type,lastModified:f?f.time:date()});
    }
    class FormDataEvent extends Event {
        #form;
        constructor(type,init){
            if(!init || !native.formBrand(init.formData))throw new TypeError('FormDataEventInit required');
            super(type,init);this.#form=init.formData;
        }
        get formData(){return this.#form;}
    }
    function need(n,min){if(n<min)throw new TypeError('Missing FormData argument');}
    const iteratorPrototype=Object.getPrototypeOf(Object.getPrototypeOf([][Symbol.iterator]()));
    const iterators=new WeakMap(), iterator=Object.create(iteratorPrototype);
    Object.defineProperty(iterator,Symbol.toStringTag,{value:'FormData Iterator',configurable:true});
    Object.defineProperty(iterator,'next',{configurable:true,writable:true,value:function next(){
        const s=iterators.get(this);if(!s)throw new TypeError('FormData Iterator required');
        const p=s.data?native.formAt(s.data,s.i):null;
        if(!p){s.data=null;return {value:undefined,done:true};}
        ++s.i;return {value:s.kind===2?p:p[s.kind],done:false};
    }});
    function iterate(data,kind){
        native.formCheck(data);
        const value=Object.create(iterator);iterators.set(value,{data,kind,i:0});return value;
    }
    class FormData {
        constructor(form,submitter=null){
            const result=native.formCreate(new.target.prototype);
            if(form===undefined)return result;
            if(busy.has(form))throw new DOMException('Form is constructing its entry list','InvalidStateError');
            const builder=native.formCreate(FormData.prototype);
            native.formPopulate(builder,form,submitter,emptyFile);
            busy.add(form);
            try{dispatch.call(form,new FormDataEvent('formdata',{formData:builder,bubbles:true}));}
            finally{busy.delete(form);}
            native.formCopy(result,builder);return result;
        }
        append(name,value){native.formCheck(this);need(arguments.length,2);native.formAppend(this,usv(name),field(value,arguments[2],arguments.length>=3));}
        set(name,value){native.formCheck(this);need(arguments.length,2);native.formSet(this,usv(name),field(value,arguments[2],arguments.length>=3));}
        delete(name){native.formCheck(this);need(arguments.length,1);native.formDelete(this,usv(name));}
        get(name){native.formCheck(this);need(arguments.length,1);return native.formGet(this,usv(name));}
        getAll(name){native.formCheck(this);need(arguments.length,1);return native.formAll(this,usv(name));}
        has(name){native.formCheck(this);need(arguments.length,1);return native.formHas(this,usv(name));}
        entries(){return iterate(this,2);}
        keys(){return iterate(this,0);}
        values(){return iterate(this,1);}
        forEach(callback){
            native.formCheck(this);
            if(typeof callback!=='function')throw new TypeError('Callback required');
            for(let i=0,p;(p=native.formAt(this,i));++i)apply(callback,arguments[1],[p[1],p[0],this]);
        }
    }
    Object.defineProperty(FormData.prototype,Symbol.iterator,{value:FormData.prototype.entries,writable:true,configurable:true});
    for(const ctor of [File,FormData,FormDataEvent]){
        for(const k of Object.getOwnPropertyNames(ctor.prototype))if(k!=='constructor')Object.defineProperty(ctor.prototype,k,{enumerable:true});
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
        Object.defineProperty(globalThis,ctor.name,{value:ctor,writable:true,configurable:true});
    }
    const fileParts=value=>{
        const f=fileInfo(value),b=blobs.get(value);return [f.name,b.type,b.bytes.buffer];
    };
    N.formBody=body=>{
        if(!native.formBrand(body))return null;
        const [buffer,boundary]=native.formEncode(body,fileParts);
        return {bytes:new Uint8(buffer),type:'multipart/form-data; boundary='+boundary};
    };
})
