/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native,helpers,nodeState,collectionRead)=>{
    'use strict';
    const str=v=>{if(typeof v==='symbol')throw new TypeError('DOMString required');return String(v);};
    const setNS=Element.prototype.setAttributeNS,getNS=Element.prototype.getAttributeNS,hasNS=Element.prototype.hasAttributeNS,removeNS=Element.prototype.removeAttributeNS;
    const set=(n,key,v)=>setNS.call(n,null,key,v),get=(n,key)=>getNS.call(n,null,key),has=(n,key)=>hasNS.call(n,null,key),remove=(n,key)=>removeNS.call(n,null,key);
    const prop=(p,key,get,set)=>Object.defineProperty(p,key,{get,set,configurable:true,enumerable:true});
    const method=(p,key,length,fn)=>{Object.defineProperty(fn,'name',{value:key,configurable:true});Object.defineProperty(fn,'length',{value:length,configurable:true});Object.defineProperty(p,key,{value:fn,configurable:true,writable:true,enumerable:true});};
    const check=(n,k)=>native(n,k,-1),sp=HTMLSelectElement.prototype,op=HTMLOptionElement.prototype;
    for(const [kind,ctor] of [[0,HTMLSelectElement],[1,HTMLOptionElement],[2,HTMLOptGroupElement]]){
        const p=ctor.prototype;Object.defineProperty(p,Symbol.toStringTag,{value:ctor.name,configurable:true});
        for(const name of (kind===0?['disabled','multiple','required']:kind===1?['disabled','defaultSelected']:['disabled'])){
            const key=name==='defaultSelected'?'selected':name;
            prop(p,name,function(){check(this,kind);return has(this,key);},function(v){check(this,kind);if(v)set(this,key,'');else remove(this,key);});
        }
        if(kind!==2)prop(p,'form',function(){return native(this,kind,11);});
    }
    for(const [kind,p,key] of [[0,sp,'name'],[2,HTMLOptGroupElement.prototype,'label']])prop(p,key,function(){check(this,kind);return get(this,key)||'';},function(v){check(this,kind);set(this,key,str(v));});
    prop(sp,'type',function(){check(this,0);return has(this,'multiple')?'select-multiple':'select-one';});
    prop(sp,'size',function(){return native(this,0,0);},function(v){check(this,0);v=(+v)>>>0;set(this,'size',String(v>2147483647?0:v));});
    prop(sp,'selectedIndex',function(){return native(this,0,1);},function(v){check(this,0);native(this,0,2,(+v)|0);});
    prop(sp,'value',function(){return native(this,0,3);},function(v){check(this,0);native(this,0,4,str(v));});
    prop(sp,'length',function(){return native(this,0,5);},function(v){check(this,0);native(this,0,6,(+v)>>>0);});
    class HTMLOptionsCollection extends HTMLCollection{
        constructor(){throw new TypeError('Illegal constructor');}
        get length(){return native(helpers.collectionRoot(this),0,5);}
        set length(v){const n=helpers.collectionRoot(this);native(n,0,6,(+v)>>>0);}
        get selectedIndex(){return native(helpers.collectionRoot(this),0,1);}
        set selectedIndex(v){const n=helpers.collectionRoot(this);native(n,0,2,(+v)|0);}
        add(element,before=null){add(helpers.collectionRoot(this),element,before,arguments.length);}
        remove(index){const n=helpers.collectionRoot(this);if(!arguments.length)throw new TypeError('Index required');native(n,0,10,(+index)|0);}
    }
    for(const name of ['length','selectedIndex','add','remove']){const d=Object.getOwnPropertyDescriptor(HTMLOptionsCollection.prototype,name);d.enumerable=true;Object.defineProperty(HTMLOptionsCollection.prototype,name,d);}
    Object.defineProperty(HTMLOptionsCollection.prototype,Symbol.toStringTag,{value:'HTMLOptionsCollection',configurable:true});
    Object.defineProperty(globalThis,'HTMLOptionsCollection',{value:HTMLOptionsCollection,writable:true,configurable:true});
    for(const [key,slot,kind] of [['options',5,3],['selectedOptions',6,4]])prop(sp,key,function(){
        check(this,0);const slots=nodeState(this);return slots[slot]||(slots[slot]=helpers.collection((i,name)=>collectionRead(this,kind,null,i,name),true,
            kind===3?{prototype:HTMLOptionsCollection.prototype,root:this,write:(i,value)=>native(this,0,8,i,value)}:undefined));
    });
    function add(n,element,before,count){
        check(n,0);if(!count)throw new TypeError('Element required');
        if(!(element instanceof HTMLOptionElement)&&!(element instanceof HTMLOptGroupElement))throw new TypeError('Expected option or optgroup');
        if(before!==null&&before!==undefined&&!(before instanceof HTMLElement))before=(+before)|0;
        native(n,0,9,element,before);
    }
    method(sp,'add',1,function(element,before=null){add(this,element,before,arguments.length);});
    const removeNode=Element.prototype.remove;
    method(sp,'remove',0,function(index){check(this,0);if(!arguments.length)return removeNode.call(this);native(this,0,10,(+index)|0);});
    method(sp,'item',1,function(index){check(this,0);if(!arguments.length)throw new TypeError('Index required');return collectionRead(this,3,null,(+index)>>>0);});
    method(sp,'namedItem',1,function(name){check(this,0);if(!arguments.length)throw new TypeError('Name required');name=str(name);return name?collectionRead(this,3,null,-2,name):null;});
    prop(op,'index',function(){return native(this,1,1);});
    prop(op,'selected',function(){return native(this,1,12);},function(v){check(this,1);native(this,1,13,!!v);});
    for(const [key,read] of [['value',3],['label',14]])prop(op,key,function(){return native(this,1,read);},function(v){check(this,1);set(this,key,str(v));});
    const textSetter=Object.getOwnPropertyDescriptor(Node.prototype,'textContent').set;
    prop(op,'text',function(){return native(this,1,15);},function(v){check(this,1);textSetter.call(this,str(v));});
    const document=globalThis.document,create=Document.prototype.createElementNS;
    function Option(text='',value,defaultSelected=false,selected=false){
        if(!new.target)throw new TypeError('Option requires new');text=str(text);if(value!==undefined)value=str(value);
        const n=create.call(document,'http://www.w3.org/1999/xhtml','option');
        if(text)textSetter.call(n,text);if(value!==undefined)set(n,'value',value);if(defaultSelected)set(n,'selected','');native(n,1,17,!!selected);return n;
    }
    Object.defineProperty(Option,'prototype',{value:op,writable:false});
    Object.defineProperty(globalThis,'Option',{value:Option,writable:true,configurable:true});
})
