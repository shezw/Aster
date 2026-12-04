/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native,helpers,nodeState) => {
    'use strict';
    const setNS=Element.prototype.setAttributeNS,getNS=Element.prototype.getAttributeNS,hasNS=Element.prototype.hasAttributeNS,removeNS=Element.prototype.removeAttributeNS;
    const set=function(name,v){return setNS.call(this,null,name,v);},get=function(name){return getNS.call(this,null,name);},has=function(name){return hasNS.call(this,null,name);},remove=function(name){return removeNS.call(this,null,name);};
    const progress = HTMLProgressElement.prototype;
    const progressLabels = Symbol('progress labels');
    Object.defineProperty(progress, Symbol.toStringTag, {value:'HTMLProgressElement', configurable:true});
    for (const [index, name] of ['value', 'max', 'position'].entries()) {
        Object.defineProperty(progress, name, {
            enumerable:true, configurable:true,
            get() { return native(this, 6, index); },
            set: name === 'position' ? undefined : function(value) {
                native(this, 6, -1);
                const number = +value;
                if (!Number.isFinite(number)) throw new TypeError('Expected a finite number');
                if (name === 'value' || number > 0) set.call(this, name, number);
            }
        });
    }
    Object.defineProperty(progress, 'labels', {enumerable:true, configurable:true, get() {
        native(this, 6, -1);
        const slots = nodeState(this);
        return slots[progressLabels] || (slots[progressLabels] = helpers.collection(index => native(this, 6, 3, index), false));
    }});
    const validitySlot=Symbol('control validity'),validityToken={};
    class ValidityState {
        #element; #kind;
        constructor(token=undefined,element,kind){
            if(token!==validityToken)throw new TypeError('Illegal constructor');
            this.#element=element;this.#kind=kind;
        }
        get valueMissing(){return !!native(this.#element,this.#kind,31,1);}
        get customError(){return !!native(this.#element,this.#kind,31,2);}
        get typeMismatch(){return !!native(this.#element,this.#kind,31,4);}
        get rangeUnderflow(){return !!native(this.#element,this.#kind,31,8);}
        get rangeOverflow(){return !!native(this.#element,this.#kind,31,16);}
        get stepMismatch(){return !!native(this.#element,this.#kind,31,32);}
        get patternMismatch(){return !!native(this.#element,this.#kind,31,64);}
        get badInput(){return !!native(this.#element,this.#kind,31,128);}
        get valid(){return !native(this.#element,this.#kind,31,0xffffffff);}
    }
    for(const key of ['valueMissing','customError','typeMismatch','rangeUnderflow','rangeOverflow','stepMismatch','patternMismatch','badInput','valid'])
        Object.defineProperty(ValidityState.prototype,key,{enumerable:true});
    Object.defineProperty(ValidityState.prototype,Symbol.toStringTag,{value:'ValidityState',configurable:true});
    Object.defineProperty(globalThis,'ValidityState',{value:ValidityState,writable:true,configurable:true});
    for(const [kind,ctor] of [[0,HTMLInputElement],[1,HTMLTextAreaElement],[4,HTMLButtonElement],
                              [7,HTMLFieldSetElement],[8,HTMLSelectElement],[9,HTMLObjectElement],[10,HTMLOutputElement],[3,HTMLFormElement]]){
        const method={configurable:true,enumerable:true,writable:true};
        Object.defineProperty(ctor.prototype,'checkValidity',{...method,value:function checkValidity(){
            return native(this,kind,35,false);
        }});
        Object.defineProperty(ctor.prototype,'reportValidity',{...method,value:function reportValidity(){
            return native(this,kind,35,true);
        }});
        if(kind===3)continue;
        Object.defineProperty(ctor.prototype,'setCustomValidity',{...method,value:function setCustomValidity(error){
            native(this,kind,-1);
            if(!arguments.length)throw new TypeError('Missing error message');
            native(this,kind,34,str(error));
        }});
        Object.defineProperty(ctor.prototype,'validationMessage',{enumerable:true,configurable:true,
            get(){return native(this,kind,33);}});
        Object.defineProperty(ctor.prototype,'validity',{enumerable:true,configurable:true,get(){
            native(this,kind,-1);
            const slots=nodeState(this);
            return slots[validitySlot] || (slots[validitySlot]=new ValidityState(validityToken,this,kind));
        }});
        Object.defineProperty(ctor.prototype,'willValidate',{enumerable:true,configurable:true,
            get(){return native(this,kind,32);}});
    }
    for(const [kind,prototype] of [[0,HTMLInputElement.prototype],[8,HTMLSelectElement.prototype]]){
        Object.defineProperty(prototype,'showPicker',{enumerable:true,configurable:true,writable:true,
            value:function showPicker(){return native(this,kind,38);}});
    }
    const dateTimeValue=Date.prototype.getTime;
    const directions=['none','forward','backward'],Exception=DOMException;
    const str=v=>{if(typeof v==='symbol')throw new TypeError('DOMString required');return String(v);};
    const uint=v=>(+v)>>>0;
    for(const [kind,prototype] of [[0,HTMLInputElement.prototype],[1,HTMLTextAreaElement.prototype]]){
        const check=n=>native(n,kind,-1),read=n=>native(n,kind,5);
        function property(name,getter,setter){Object.defineProperty(prototype,name,{get:getter,set:setter,enumerable:true,configurable:true});}
        function method(name,length,fn){Object.defineProperty(fn,'name',{value:name,configurable:true});Object.defineProperty(fn,'length',{value:length,configurable:true});Object.defineProperty(prototype,name,{value:fn,writable:true,enumerable:true,configurable:true});}
        const range=(n,start,end,direction)=>{if(!read(n))throw new Exception('This control has no text selection API','InvalidStateError');native(n,kind,6,start,end,direction);};
        Object.defineProperty(prototype,Symbol.toStringTag,{value:kind?'HTMLTextAreaElement':'HTMLInputElement',configurable:true});
        property('type',function(){return native(this,kind,0);},kind?undefined:function(v){check(this);set.call(this,'type',str(v));});
        property('value',function(){return native(this,kind,1);},function(v){check(this);v=v===null?'':str(v);native(this,kind,2,v);});
        if(!kind){
            for(const name of ['min','max','step','pattern'])property(name,function(){check(this);return get.call(this,name)||'';},function(v){check(this);set.call(this,name,str(v));});
            property('valueAsDate',function(){return native(this,kind,36);},function(v){
                native(this,kind,37,v,dateTimeValue);
            });
            property('valueAsNumber',function(){return native(this,kind,25);},function(v){check(this);native(this,kind,26,+v);});
            for(const down of [false,true])method(down?'stepDown':'stepUp',0,function(n=1){check(this);native(this,kind,27,(+n)|0,down);});
            property('checked',function(){return native(this,kind,10);},function(v){check(this);native(this,kind,11,!!v);});
            property('indeterminate',function(){return native(this,kind,12);},function(v){check(this);native(this,kind,13,!!v);});
            property('defaultChecked',function(){check(this);return has.call(this,'checked');},function(v){check(this);if(v)set.call(this,'checked','');else remove.call(this,'checked');});
        }
        property('form',function(){return native(this,kind,14);});
        property('defaultValue',function(){return native(this,kind,3);},function(v){check(this);v=str(v);native(this,kind,4,v);});
        if(kind)property('textLength',function(){return native(this,kind,8);});
        for(const name of ['disabled','readOnly','required','multiple']){
            if(kind&&name==='multiple')continue;const attribute=name.toLowerCase();
            property(name,function(){check(this);return has.call(this,attribute);},function(v){check(this);if(v)set.call(this,attribute,'');else remove.call(this,attribute);});
        }
        for(const name of ['name','placeholder'])property(name,function(){check(this);return get.call(this,name)||'';},function(v){check(this);set.call(this,name,str(v));});
        property('selectionStart',function(){const r=read(this);return r?r[0]:null;},function(v){check(this);v=uint(v);const r=read(this);range(this,v,r?Math.max(v,r[1]):0,r?r[2]:0);});
        property('selectionEnd',function(){const r=read(this);return r?r[1]:null;},function(v){check(this);v=uint(v);const r=read(this);range(this,r?r[0]:0,v,r?r[2]:0);});
        property('selectionDirection',function(){const r=read(this);return r?directions[r[2]]:null;},function(v){check(this);v=str(v);const r=read(this);range(this,r?r[0]:0,r?r[1]:0,Math.max(0,directions.indexOf(v)));});
        method('setSelectionRange',2,function(start,end,direction){check(this);if(arguments.length<2)throw new TypeError('Two range arguments required');start=uint(start);end=uint(end);direction=direction===undefined?'none':str(direction);range(this,start,end,Math.max(0,directions.indexOf(direction)));});
        method('select',0,function(){native(this,kind,30);});
        method('setRangeText',1,function(replacement,start,end,mode){
            check(this);if(arguments.length===0||arguments.length===2)throw new TypeError('One or three arguments required');replacement=str(replacement);
            if(arguments.length===1){const r=read(this);start=r?r[0]:0;end=r?r[1]:0;}else {start=uint(start);end=uint(end);}
            mode=mode===undefined?'preserve':str(mode);const index=['select','start','end','preserve'].indexOf(mode);if(index<0)throw new TypeError('Invalid SelectionMode');
            if(!read(this))throw new Exception('This control has no text selection API','InvalidStateError');
            if(start>end){native(this,kind,9);throw new Exception('The start exceeds the end of the replacement range','IndexSizeError');}
            native(this,kind,7,replacement,start,end,index);
        });
    }

    const NativeHTML=HTMLElement,NativeMouse=MouseEvent,NativePointer=PointerEvent,NativeEvent=Event;
    const dispatch=EventTarget.prototype.dispatchEvent,clicking=new WeakSet(),resetting=new WeakSet();
    /* QuickJS materializes built-in methods lazily. Resolve cleanup before a
     * guard is entered: allocating WeakSet.prototype.delete in finally can
     * fail after a successful reset and leave the form permanently guarded. */
    const deleteGuard=Function.prototype.call.bind(WeakSet.prototype.delete);
    function click(n,trusted=false,checkpoints=false){
        native(n,2,20);if(native(n,2,19)||clicking.has(n))return;
        clicking.add(n);try{const event=new NativePointer('click',{bubbles:true,cancelable:true,composed:true});return trusted?helpers.dispatchActivation(n,event,checkpoints):dispatch.call(n,event);}finally{deleteGuard(clicking,n);}
    }
    Object.defineProperty(NativeHTML.prototype,'click',{configurable:true,enumerable:true,writable:true,value:function click(){clickElement(this);}});
    const clickElement=click;
    function reset(form,checkpoints=false){
        native(form,3,-1);if(resetting.has(form))return;
        resetting.add(form);try{if(helpers.dispatchActivation(form,new NativeEvent('reset',{bubbles:true,cancelable:true}),checkpoints))native(form,3,15);}finally{deleteGuard(resetting,form);}
    }
    Object.defineProperty(HTMLFormElement.prototype,'reset',{configurable:true,enumerable:true,writable:true,value:function reset(){resetForm(this);}});
    const resetForm=reset;
    Object.defineProperty(HTMLFormElement.prototype,'elements',{configurable:true,enumerable:true,get(){
        native(this,3,-1);return helpers.formElements(this);
    }});
    Object.defineProperty(HTMLFormElement.prototype,'length',{configurable:true,enumerable:true,get(){
        return helpers.formLength(this);
    }});
    Object.defineProperty(HTMLFormElement.prototype,'submit',{configurable:true,enumerable:true,writable:true,
        value:function submit(){native(this,3,28,null,true,false);}});
    Object.defineProperty(HTMLFormElement.prototype,'requestSubmit',{configurable:true,enumerable:true,writable:true,
        value:function requestSubmit(submitter=undefined){native(this,3,28,submitter,false,false);}});
    for(const [kind,ctor] of [[3,HTMLFormElement],[4,HTMLButtonElement],[5,HTMLLabelElement],[7,HTMLFieldSetElement]]){
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
        if(kind!==3)Object.defineProperty(ctor.prototype,'form',{configurable:true,enumerable:true,get(){return native(this,kind,14);}});
    }
    Object.defineProperty(HTMLLabelElement.prototype,'control',{configurable:true,enumerable:true,get(){return native(this,5,21);}});
    for(const [kind,proto,name,attribute,boolean] of [[5,HTMLLabelElement.prototype,'htmlFor','for',false],
        [7,HTMLFieldSetElement.prototype,'name','name',false],[7,HTMLFieldSetElement.prototype,'disabled','disabled',true],
        [4,HTMLButtonElement.prototype,'name','name',false],[4,HTMLButtonElement.prototype,'value','value',false],[4,HTMLButtonElement.prototype,'disabled','disabled',true]]){
        Object.defineProperty(proto,name,{configurable:true,enumerable:true,get(){native(this,kind,-1);return boolean?has.call(this,attribute):get.call(this,attribute)||'';},set(v){native(this,kind,-1);if(boolean){if(v)set.call(this,attribute,'');else remove.call(this,attribute);}else set.call(this,attribute,str(v));}});
    }
    Object.defineProperty(HTMLButtonElement.prototype,'type',{configurable:true,enumerable:true,get(){return native(this,4,23);},set(v){native(this,4,-1);set.call(this,'type',str(v));}});
    const popoverTargetRefs = new WeakMap();
    for (const [kind, proto] of [[4, HTMLButtonElement.prototype], [0, HTMLInputElement.prototype]]) {
        Object.defineProperty(proto, 'popoverTargetAction', {
            configurable: true, enumerable: true,
            get() {
                native(this, kind, -1);
                const raw = (get.call(this, 'popovertargetaction') || '').toLowerCase();
                return raw === 'show' || raw === 'hide' ? raw : 'toggle';
            },
            set(v) { native(this, kind, -1); set.call(this, 'popovertargetaction', str(v)); }
        });
        Object.defineProperty(proto, 'popoverTargetElement', {
            configurable: true, enumerable: true,
            get() {
                native(this, kind, -1);
                const explicit = popoverTargetRefs.get(this);
                if (explicit !== undefined) return explicit;
                const id = get.call(this, 'popovertarget');
                if (!id) return null;
                const root = this.getRootNode();
                return root && typeof root.getElementById === 'function' ? root.getElementById(id) : null;
            },
            set(v) {
                native(this, kind, -1);
                if (v === null) { popoverTargetRefs.delete(this); remove.call(this, 'popovertarget'); return; }
                if (!(v instanceof Element)) throw new TypeError('Expected an Element or null');
                popoverTargetRefs.set(this, v);
                if (v.id) set.call(this, 'popovertarget', v.id);
            }
        });
    }
    helpers.setActivationHooks({
        begin(path,event,bubbles,checkpoints){
            if(!(event instanceof NativeMouse))return;
            for(let i=0;i<(bubbles?path.length:1);i++){
                const n=path[i];if(!(n instanceof NativeHTML))continue;const kind=native(n,2,16);if(!kind)continue;
                const record={n,kind,checkpoints,trusted:event.isTrusted,checked:kind<3?native(n,0,10):false,indeterminate:kind<3?native(n,0,12):false,previous:kind===2?native(n,0,17):null};
                if(kind===6 && !clicking.has(n))record.pointEvent=event;
                if(kind===1){native(n,0,11,!record.checked);native(n,0,13,false);}
                else if(kind===2)native(n,0,11,true);
                return record;
            }
        },
        finish(record,cancelled){
            const {n,checked,indeterminate,previous}=record,kind=native(n,2,16);
            if(cancelled){
                if(kind===1){native(n,0,11,checked);native(n,0,13,indeterminate);}
                else if(kind===2){if(previous&&native(n,0,18,previous))native(previous,0,11,true);else native(n,0,11,false);}
                return;
            }
            if(kind===1||kind===2){
                if((kind===2&&checked)||!native(n,2,22))return;
                helpers.dispatchActivation(n,new NativeEvent('input',{bubbles:true,composed:true}),record.checkpoints);
                helpers.dispatchActivation(n,new NativeEvent('change',{bubbles:true}),record.checkpoints);
            }else if(kind===3&&!native(n,2,19)){const form=native(n,2,14);if(form)reset(form,record.checkpoints);}
            else if(kind===6&&!native(n,2,19)){const form=native(n,2,14);if(form)native(form,3,28,n,false,record.checkpoints,record.pointEvent);}
            else if(kind===8)native(n,2,30);
            else if(kind===9)native(n,0,39);
            else if(kind===7)native(n,2,29,record.checkpoints);
            else if(kind===4){const control=native(n,5,21);if(control){if(record.trusted)native(control,2,24);click(control,record.trusted,record.checkpoints);}}
        }
    });
})
