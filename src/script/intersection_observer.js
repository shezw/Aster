/* Aster | Intersection Observer Web IDL wrappers | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((api)=>{
    'use strict';
    const Rect=DOMRectReadOnly, token={}, entries=new WeakMap();
    function thresholds(value){
        if(value===undefined)return Object.freeze([0]);
        const convert=n=>{
            const x=+n;
            if(!Number.isFinite(x))throw new TypeError('Expected a finite threshold');
            if(x<0 || x>1)throw new RangeError('Threshold outside [0,1]');
            return x;
        };
        const sequence=value!==null && (typeof value==='object' || typeof value==='function') &&
                       value[Symbol.iterator]!=null;
        const values=sequence?Array.from(value,convert):[convert(value)];
        if(!values.length)values.push(0);
        return Object.freeze(values.sort((a,b)=>a-b));
    }
    class IntersectionObserver {
        constructor(callback,options={}){
            if(typeof callback!=='function')throw new TypeError('Intersection callback required');
            if(options===null)options={};
            if(typeof options!=='object' && typeof options!=='function')throw new TypeError('Options dictionary required');
            const root=options.root, margin=options.rootMargin, scroll=options.scrollMargin;
            return api.create(new.target.prototype,callback,root===undefined?null:root,
                margin===undefined?'0px':`${margin}`,scroll===undefined?'0px':`${scroll}`,thresholds(options.threshold));
        }
        get root(){return api.root(this);}
        get rootMargin(){return api.rootMargin(this);}
        get scrollMargin(){return api.scrollMargin(this);}
        get thresholds(){return api.thresholds(this);}
        observe(target){api.observe(this,target);}
        unobserve(target){api.unobserve(this,target);}
        disconnect(){api.disconnect(this);}
        takeRecords(){return api.takeRecords(this);}
    }
    class IntersectionObserverEntry {
        constructor(key,data){
            if(key!==token)throw new TypeError('Illegal constructor');
            entries.set(this,data);
        }
    }
    const names=['time','target','rootBounds','boundingClientRect','intersectionRect','isIntersecting','intersectionRatio'];
    for(const [i,key] of names.entries())Object.defineProperty(IntersectionObserverEntry.prototype,key,{
        configurable:true,enumerable:true,get(){const data=entries.get(this);if(!data)throw new TypeError('IntersectionObserverEntry required');return data[i];}
    });
    for(const ctor of [IntersectionObserver,IntersectionObserverEntry]){
        for(const key of Object.getOwnPropertyNames(ctor.prototype))if(key!=='constructor')
            Object.defineProperty(ctor.prototype,key,{enumerable:true});
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
        Object.defineProperty(globalThis,ctor.name,{value:ctor,configurable:true,writable:true});
    }
    return (time,target,hit,ratio,rx,ry,rw,rh,tx,ty,tw,th,ix,iy,iw,ih)=>
        new IntersectionObserverEntry(token,[time,target,new Rect(rx,ry,rw,rh),new Rect(tx,ty,tw,th),
                                             new Rect(ix,iy,iw,ih),hit,ratio]);
})
