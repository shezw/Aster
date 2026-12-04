/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(function(access,nodeState,dataset){
    'use strict';
    const string=v=>{if(typeof v==='symbol')throw new TypeError('Symbol is not a DOMString');return String(v);};
    const required=(args,n)=>{if(args.length<n)throw new TypeError('Not enough arguments');};
    const index=k=>typeof k==='string'&&/^(0|[1-9][0-9]*)$/.test(k)&&Number(k)<4294967295?Number(k):-1;
    // The owner points back to its cached map. Store the brand on the proxy,
    // as CSSOM does, so this cycle needs no WeakMap ephemeron support.
    class MapState extends class {constructor(object){return object;}} {
        #owner;
        constructor(object,owner){super(object);this.#owner=owner;}
        static get(object){return object.#owner;}
    }
    const root=MapState.get;
    function get(n,name,ns=false,uri=null){return access(n,2,ns,string(name),uri==null?null:string(uri));}
    function remove(map,name,ns=false,uri=null){const n=root(map),attr=get(n,name,ns,uri);if(!attr)throw new DOMException('Attribute not found','NotFoundError');return access(n,4,attr);}
    class NamedNodeMap {
        constructor(){throw new TypeError('Illegal constructor');}
        get length(){return access(root(this),0);}
        item(i){required(arguments,1);return access(root(this),1,(+i)>>>0);}
        getNamedItem(name){required(arguments,1);return get(root(this),name);}
        getNamedItemNS(uri,name){required(arguments,2);return get(root(this),name,true,uri);}
        setNamedItem(attr){required(arguments,1);return access(root(this),3,attr);}
        setNamedItemNS(attr){required(arguments,1);return access(root(this),3,attr);}
        removeNamedItem(name){required(arguments,1);return remove(this,name);}
        removeNamedItemNS(uri,name){required(arguments,2);return remove(this,name,true,uri);}
        [Symbol.iterator](){const n=root(this);let i=0;return {next(){const value=access(n,1,i++);return value?{value,done:false}:{value:undefined,done:true};},[Symbol.iterator](){return this;}};}
    }
    Object.defineProperty(NamedNodeMap.prototype,Symbol.toStringTag,{value:'NamedNodeMap',configurable:true});
    for(const name of Object.getOwnPropertyNames(NamedNodeMap.prototype))if(name!=='constructor')Object.defineProperty(NamedNodeMap.prototype,name,{enumerable:true});
    function map(n){
        const target=Object.create(NamedNodeMap.prototype);
        const names=()=>access(n,9).filter(k=>!access(n,8)||!/[A-Z]/.test(k));
        const named=k=>typeof k==='string'&&!(k in target)&&names().includes(k)?get(n,k):null;
        const value=k=>index(k)>=0?access(n,1,index(k)):named(k);
        const result=new Proxy(target,{
            get(t,k,receiver){const i=index(k);return i>=0?access(n,1,i)||undefined:Reflect.has(t,k)?Reflect.get(t,k,receiver):named(k)||undefined;},
            has(t,k){return !!value(k)||Reflect.has(t,k);},
            ownKeys(t){const keys=Array.from({length:access(n,0)},(_,i)=>String(i));for(const k of names())if(!(k in t)&&!keys.includes(k))keys.push(k);return keys.concat(Reflect.ownKeys(t));},
            getOwnPropertyDescriptor(t,k){const v=value(k);return v?{value:v,writable:false,enumerable:index(k)>=0,configurable:true}:Reflect.getOwnPropertyDescriptor(t,k);},
            set(t,k,v,r){if(index(k)>=0||named(k))return false;return Reflect.set(t,k,v,r);},
            defineProperty(t,k,d){if(index(k)>=0||named(k))return false;return Reflect.defineProperty(t,k,d);},
            deleteProperty(t,k){return value(k)?false:Reflect.deleteProperty(t,k);},
            preventExtensions(){return false;}
        });new MapState(result,n);return result;
    }
    const descriptors={};
    for(const [i,key] of ['name','localName','namespaceURI','prefix','value','ownerElement','specified'].entries())descriptors[key]={get(){return access(this,5,i);},...(key==='value'?{set(v){access(this,6,string(v));}}:{}),enumerable:true,configurable:true};
    Object.defineProperties(Attr.prototype,descriptors);
    Object.defineProperty(Attr.prototype,Symbol.toStringTag,{value:'Attr',configurable:true});
    Object.defineProperty(Element.prototype,'attributes',{get(){access(this,0);const slots=nodeState(this);return slots[7]||(slots[7]=map(this));},enumerable:true,configurable:true});
    const methods={
        getAttributeNode(name){required(arguments,1);return get(this,name);},
        getAttributeNodeNS(uri,name){required(arguments,2);return get(this,name,true,uri);},
        setAttributeNode(attr){required(arguments,1);return access(this,3,attr);},
        setAttributeNodeNS(attr){required(arguments,1);return access(this,3,attr);},
        removeAttributeNode(attr){required(arguments,1);return access(this,4,attr);},
        getAttributeNames(){return access(this,9);},
        hasAttributes(){return access(this,0)!==0;},
        toggleAttribute(name,force){required(arguments,1);return access(this,10,string(name),arguments.length>1,!!force);}
    };
    for(const [key,value] of Object.entries(methods))Object.defineProperty(Element.prototype,key,{value,enumerable:true,writable:true,configurable:true});
    Object.defineProperty(Document.prototype,'createAttribute',{value:function createAttribute(name){required(arguments,1);return access(this,7,string(name));},enumerable:true,writable:true,configurable:true});
    Object.defineProperty(globalThis,'NamedNodeMap',{value:NamedNodeMap,writable:true,configurable:true});

    class DOMStringMap {
        constructor(){throw new TypeError('Illegal constructor');}
    }
    const datasetSlot=Symbol('dataset');
    Object.defineProperty(DOMStringMap.prototype,Symbol.toStringTag,{value:'DOMStringMap',configurable:true});
    Object.defineProperty(globalThis,'DOMStringMap',{value:DOMStringMap,writable:true,configurable:true});
    function stringMap(owner){
        const target=Object.create(DOMStringMap.prototype);
        const get=key=>typeof key==='string'?dataset.get(owner,key):undefined;
        const result=new Proxy(target,{
            get(t,key,receiver){return get(key)??Reflect.get(t,key,receiver);},
            has(t,key){return get(key)!==undefined || Reflect.has(t,key);},
            ownKeys(t){return [...new Set(dataset.keys(owner)),...Reflect.ownKeys(t)];},
            getOwnPropertyDescriptor(t,key){
                const value=get(key);
                return value===undefined?Reflect.getOwnPropertyDescriptor(t,key):{value,enumerable:true,writable:true,configurable:true};
            },
            set(t,key,value,receiver){
                if(typeof key==='string' && receiver===result)return dataset.set(owner,key,string(value));
                if(get(key)===undefined)return Reflect.set(t,key,value,receiver);
                if((typeof receiver!=='object' && typeof receiver!=='function') || receiver===null)return false;
                const existing=Reflect.getOwnPropertyDescriptor(receiver,key);
                if(existing && !existing.writable)return false;
                return Reflect.defineProperty(receiver,key,existing?{value}:{value,writable:true,enumerable:true,configurable:true});
            },
            deleteProperty(t,key){
                if(typeof key==='symbol')return Reflect.deleteProperty(t,key);
                dataset.remove(owner,key);return true;
            },
            defineProperty(t,key,descriptor){
                if(typeof key==='symbol')return Reflect.defineProperty(t,key,descriptor);
                if('get' in descriptor || 'set' in descriptor || descriptor.configurable===false)return false;
                return dataset.set(owner,key,string(descriptor.value));
            },
            preventExtensions(){return false;}
        });
        return result;
    }
    for(const proto of [HTMLElement.prototype,SVGElement.prototype,MathMLElement.prototype])
        Object.defineProperty(proto,'dataset',{enumerable:true,configurable:true,get(){
            dataset.receiver(this);
            const slots=nodeState(this);
            return slots[datasetSlot]??=stringMap(this);
        }});
})
