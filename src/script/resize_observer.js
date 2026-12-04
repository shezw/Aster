/* Aster | Resize observer Web IDL | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((api)=>{
    'use strict';
    const token={}, rect=DOMRectReadOnly, freeze=Object.freeze;
    class ResizeObserverSize {
        #inline; #block;
        constructor(...args){
            if(args[0]!==token)throw new TypeError('Illegal constructor');
            this.#inline=args[1];this.#block=args[2];
        }
        get inlineSize(){return this.#inline;}
        get blockSize(){return this.#block;}
    }
    const sizes=(w,h)=>freeze([new ResizeObserverSize(token,w,h)]);
    class ResizeObserverEntry {
        #target; #rect; #content; #border; #device;
        constructor(...args){
            if(args[0]!==token)throw new TypeError('Illegal constructor');
            const [,target,x,y,w,h,bw,bh,dw,dh]=args;
            this.#target=target;this.#rect=new rect(x,y,w,h);
            this.#content=sizes(w,h);this.#border=sizes(bw,bh);this.#device=sizes(dw,dh);
        }
        get target(){return this.#target;}
        get contentRect(){return this.#rect;}
        get contentBoxSize(){return this.#content;}
        get borderBoxSize(){return this.#border;}
        get devicePixelContentBoxSize(){return this.#device;}
    }
    class ResizeObserver {
        constructor(callback){return api.create(Object.getPrototypeOf(this),callback);}
        observe(target,options={}){
            api.check(this,target);
            if(options!=null && typeof options!=='object' && typeof options!=='function')throw new TypeError('Dictionary required');
            const value=options==null?undefined:options.box;
            const box=value===undefined?'content-box':`${value}`;
            const index=box==='content-box'?0:box==='border-box'?1:box==='device-pixel-content-box'?2:-1;
            if(index<0)throw new TypeError('Unknown observed box');
            api.observe(this,target,index);
        }
        unobserve(target){api.unobserve(this,target);}
        disconnect(){api.disconnect(this);}
    }
    for(const ctor of [ResizeObserver,ResizeObserverEntry,ResizeObserverSize]){
        for(const name of Object.getOwnPropertyNames(ctor.prototype))if(name!=='constructor')
            Object.defineProperty(ctor.prototype,name,{enumerable:true});
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
        Object.defineProperty(globalThis,ctor.name,{value:ctor,writable:true,configurable:true});
    }
    const ErrorConstructor=ErrorEvent;
    return [(...args)=>new ResizeObserverEntry(token,...args),
        ()=>new ErrorConstructor('error',{message:'ResizeObserver loop completed with undelivered notifications.',cancelable:true})];
})
