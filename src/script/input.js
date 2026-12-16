/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((focus,hit,capture,native) => {
    'use strict';
    const NativeEvent=Event,NativeElement=Element,NativeHTML=HTMLElement,NativeDocument=Document;
    function construct(ctor,kind,args) {
        if (!args.length) throw new TypeError('Event type required');
        return native.fromInit(ctor.prototype,kind,args[0],args[1]);
    }
    class UIEvent extends NativeEvent {
        constructor(type,options={}) { return construct(new.target,10,arguments); }
        initUIEvent(type,bubbles=false,cancelable=false,view=null,detail=0) {
            if (!arguments.length) throw new TypeError('UIEvent.initUIEvent requires a type');
            native.checkUI(this,10);
            if (this.eventPhase!==0) return;
            this.initEvent(type,bubbles,cancelable);
        }
    }
    class MouseEvent extends UIEvent {
        constructor(type,options={}) { return construct(new.target,0,arguments); }
        getModifierState(key) { return native.modifier(this,0,key); }
        initMouseEvent(type,bubbles=false,cancelable=false) {
            if (!arguments.length) throw new TypeError('MouseEvent.initMouseEvent requires a type');
            native.checkUI(this,0);
            if (this.eventPhase!==0) return;
            this.initEvent(type,bubbles,cancelable);
        }
    }
    class PointerEvent extends MouseEvent {
        constructor(type,options={}) { return construct(new.target,1,arguments); }
        getCoalescedEvents() { native.checkUI(this,1); return []; }
        getPredictedEvents() { native.checkUI(this,1); return []; }
    }
    class KeyboardEvent extends UIEvent {
        constructor(type,options={}) { return construct(new.target,2,arguments); }
        getModifierState(key) { return native.modifier(this,2,key); }
        initKeyboardEvent(type,bubbles=false,cancelable=false) {
            if (!arguments.length) throw new TypeError('KeyboardEvent.initKeyboardEvent requires a type');
            native.checkUI(this,2);
            if (this.eventPhase!==0) return;
            this.initEvent(type,bubbles,cancelable);
        }
    }
    class FocusEvent extends UIEvent {
        constructor(type,options={}) { return construct(new.target,3,arguments); }
    }
    class WheelEvent extends MouseEvent {
        constructor(type,options={}) { return construct(new.target,4,arguments); }
    }
    class CompositionEvent extends UIEvent {
        constructor(type,options={}) { return construct(new.target,5,arguments); }
    }
    class InputEvent extends UIEvent {
        constructor(type,options={}) { return construct(new.target,6,arguments); }
        getTargetRanges() { native.checkUI(this,6); return []; }
    }
    class TransitionEvent extends NativeEvent {
        constructor(type,options={}) { return construct(new.target,8,arguments); }
    }
    class AnimationEvent extends NativeEvent {
        constructor(type,options={}) { return construct(new.target,9,arguments); }
    }
    class SubmitEvent extends NativeEvent {
        constructor(type,options={}) { return construct(new.target,11,arguments); }
    }
    class HashChangeEvent extends NativeEvent {
        constructor(type,options={}) { return construct(new.target,12,arguments); }
    }
    class PopStateEvent extends NativeEvent {
        constructor(type,options={}) { return construct(new.target,13,arguments); }
    }
    class ToggleEvent extends NativeEvent {
        constructor(type,options={}) { return construct(new.target,14,arguments); }
    }
    class ClipboardEvent extends NativeEvent {
        constructor(type,options={}) { return construct(new.target,15,arguments); }
    }
    class PromiseRejectionEvent extends NativeEvent {
        constructor(type,init) {
            if (arguments.length<2) throw new TypeError('PromiseRejectionEvent requires type and init');
            return construct(new.target,16,arguments);
        }
    }
    class ErrorEvent extends NativeEvent {
        constructor(type,options={}) { return construct(new.target,17,arguments); }
    }
    const classes=[MouseEvent,PointerEvent,KeyboardEvent,FocusEvent,WheelEvent,CompositionEvent,InputEvent,NativeEvent,TransitionEvent,AnimationEvent,UIEvent,SubmitEvent,HashChangeEvent,PopStateEvent,ToggleEvent,ClipboardEvent,PromiseRejectionEvent,ErrorEvent];
    for(const [kind,ctor] of classes.entries()) {
        if (ctor===NativeEvent) continue;
        native.installUI(ctor.prototype,kind);
        for(const key of Object.getOwnPropertyNames(ctor.prototype))if(key!=='constructor')Object.defineProperty(ctor.prototype,key,{enumerable:true});
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
        Object.defineProperty(globalThis,ctor.name,{value:ctor,writable:true,configurable:true});
    }
    const number=v=>{const n=+v;if(!Number.isFinite(n))throw new TypeError('Finite number required');return n;};
    const long=v=>(+v)|0;
    for(const [ctor,constants] of [[KeyboardEvent,{DOM_KEY_LOCATION_STANDARD:0,DOM_KEY_LOCATION_LEFT:1,DOM_KEY_LOCATION_RIGHT:2,DOM_KEY_LOCATION_NUMPAD:3}],
        [WheelEvent,{DOM_DELTA_PIXEL:0,DOM_DELTA_LINE:1,DOM_DELTA_PAGE:2}]])for(const [key,value] of Object.entries(constants))
        for(const object of [ctor,ctor.prototype])Object.defineProperty(object,key,{value,enumerable:true});
    const focusFn=({focus(options={}){
        focus(this,-1);if(options!=null&&typeof options!=='object'&&typeof options!=='function')throw new TypeError('FocusOptions required');
        const visible=options==null?undefined:options.focusVisible,prevent=options==null?false:options.preventScroll;
        focus(this,0,!!prevent,visible===undefined?-1:!!visible?1:0);
    }}).focus;
    const blurFn=({blur(){focus(this,1);}}).blur;
    for(const proto of [NativeHTML.prototype,SVGElement.prototype]){
        Object.defineProperty(proto,'focus',{configurable:true,writable:true,enumerable:true,value:focusFn});
        Object.defineProperty(proto,'blur',{configurable:true,writable:true,enumerable:true,value:blurFn});
        Object.defineProperty(proto,'tabIndex',{configurable:true,enumerable:true,get(){return focus(this,4);},set(value){focus(this,5,long(value));}});
    }
    for(const prototype of [NativeDocument.prototype,ShadowRoot.prototype]) Object.defineProperty(prototype,'activeElement',{configurable:true,enumerable:true,get(){return focus(this,2);}});
    Object.defineProperty(NativeDocument.prototype,'hasFocus',{configurable:true,writable:true,enumerable:true,value:({hasFocus(){return focus(this,3);}}).hasFocus});
    Object.defineProperty(NativeDocument.prototype,'createEvent',{configurable:true,writable:true,enumerable:true,value:({createEvent(interfaceName){
        focus(this,-2);
        if(!arguments.length)throw new TypeError('Document.createEvent requires an event interface');
        if(typeof interfaceName==='symbol')throw new TypeError('Expected a DOMString');
        const raw=String(interfaceName),key=raw.toLowerCase();
        switch(key){
            case 'event':case 'events':case 'htmlevents':case 'svgevents':case 'beforeunloadevent':return new NativeEvent('');
            case 'customevent':return new CustomEvent('');
            case 'uievent':case 'uievents':return new UIEvent('');
            case 'mouseevent':case 'mouseevents':return new MouseEvent('');
            case 'keyboardevent':return new KeyboardEvent('');
            case 'compositionevent':case 'textevent':return new CompositionEvent('');
            case 'focusevent':return new FocusEvent('');
            case 'hashchangeevent':return new HashChangeEvent('');
            case 'inputevent':return new InputEvent('');
            case 'popstateevent':return new PopStateEvent('');
            case 'messageevent':return typeof globalThis.MessageEvent==='function'?new globalThis.MessageEvent(''):new NativeEvent('');
            case 'progressevent':return typeof globalThis.ProgressEvent==='function'?new globalThis.ProgressEvent(''):new NativeEvent('');
            default:throw new DOMException("The provided event type ('"+raw+"') is invalid.",'NotSupportedError');
        }
    }}).createEvent});
    for(const all of [false,true]){const name=all?'elementsFromPoint':'elementFromPoint';const method=({[name](x,y){
        focus(this,-2);if(arguments.length<2)throw new TypeError('Two coordinates required');return hit(this,number(x),number(y),all);
    }})[name];for(const proto of [NativeDocument.prototype,ShadowRoot.prototype])Object.defineProperty(proto,name,{value:method,writable:true,configurable:true,enumerable:true});}
    for(const [name,mode] of [['hasPointerCapture',0],['setPointerCapture',1],['releasePointerCapture',2]]){
        const method=({[name](id){capture(this,0,3);if(!arguments.length)throw new TypeError('Pointer id required');return capture(this,long(id),mode);}})[name];
        Object.defineProperty(NativeElement.prototype,name,{value:method,writable:true,configurable:true,enumerable:true});
    }
    return classes.map(c=>c.prototype);
})
