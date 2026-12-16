/* Aster | Web Animations wrappers for native style playback | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((collect, control, compile, operate) => {
    'use strict';
    const secret = {}, wrappers = new WeakMap(), slots = new WeakMap();
    const pseudos = ['', '::before', '::after', '::placeholder', '::-webkit-inner-spin-button',
        '::file-selector-button', '::backdrop', '::selection','::marker','::first-line','::first-letter','::target-text'];
    const pseudoId=value=>value==null?0:pseudos.indexOf(value);
    const easingText=value=>operate(null,11,null,String(value));
    function pseudoName(value){
        if(value==null)return null;
        const name=`${value}`.toLowerCase().replace(/^:(before|after|first-line|first-letter)$/,'::$1');
        if(!pseudos.includes(name) && !/^::(part|highlight|slotted)\([^)]+\)$/.test(name) || !name)
            throw new DOMException('Invalid pseudo-element','SyntaxError');
        return name;
    }
    function unsupportedCSS(){throw new DOMException('This operation is unavailable on CSS-generated effects','NotSupportedError');}
    function data(self) {
        const slot = slots.get(self);
        if (!slot) throw new TypeError('Illegal Animation receiver');
        return slot;
    }
    const effectSlots=new WeakMap(), handlers=new WeakMap();
    const fills=['none','forwards','backwards','both'];
    const directions=['normal','reverse','alternate','alternate-reverse'];
    const finite=(v,name)=>{const n=+v;if(!Number.isFinite(n))throw new TypeError('Invalid '+name);return n;};
    const listOf=v=>Array.isArray(v)?v:[v];
    function timing(options){
        if(options!=null && typeof options!=='object' && typeof options!=='function')options={duration:finite(options,'duration')};
        options=options??{};
        const delay=finite(options.delay??0,'delay'),direction=String(options.direction??'normal');
        let duration=options.duration;
        duration=duration===undefined || duration==='auto'?'auto':typeof duration==='string'?NaN:+duration;
        const easing=easingText(options.easing??'linear'),endDelay=finite(options.endDelay??0,'endDelay');
        const fill=String(options.fill??'auto'),iterationStart=finite(options.iterationStart??0,'iterationStart');
        const iterations=options.iterations===undefined?1:+options.iterations;
        if((duration!=='auto' && !(duration>=0)) || iterationStart<0 || !(iterations>=0) || (!fills.includes(fill) && fill!=='auto') ||
           !directions.includes(direction))throw new TypeError('Invalid effect timing');
        return {delay,direction,duration,easing,endDelay,fill,iterationStart,iterations};
    }
    const cssName=k=>k==='cssFloat'?'float':k==='cssOffset'?'offset':k.startsWith('--')?k:k.replace(/[A-Z]/g,c=>'-'+c.toLowerCase());
    const reserved=new Set(['offset','easing','composite']);
    function frameOffset(value){
        if(value==null)return null;
        let n=+value;
        if(Number.isNaN(n) && typeof value==='string'){
            const parsed=operate(null,14,null,value);
            if(typeof parsed==='number')n=parsed;
        }
        if(!(n>=0 && n<=1))throw new TypeError('Invalid keyframe offset');
        return n;
    }
    function serializeProp(name,value){
        return operate(null,15,name,value);
    }
    function frameValues(values){
        const out=Object.create(null);
        for(const key of Object.keys(values).sort()){
            if(reserved.has(key))continue;
            const name=cssName(key),value=`${values[key]}`;
            const serialized=serializeProp(name,value);
            if(serialized!==null)out[key]=serialized;
        }
        return out;
    }
    function normalize(input){
        if(input==null)return [];
        if(typeof input!=='object' && typeof input!=='function')throw new TypeError('Expected keyframe input');
        let frames=[];
        if(input[Symbol.iterator]!=null){
            for(const f of input){
                if(f!=null && typeof f!=='object' && typeof f!=='function')throw new TypeError('Expected a keyframe');
                const src=f??{};
                const composite=String(src.composite??'auto'),ease=easingText(src.easing??'linear'),offset=frameOffset(src.offset);
                frames.push({...frameValues(src),offset,easing:ease,composite});
            }
        }else{
            const composite=listOf(input.composite??'auto'),ease=listOf(input.easing??'linear').map(easingText),offset=listOf(input.offset??null).map(frameOffset);
            const stops=new Map();
            for(const key of Object.keys(input).sort()){
                if(reserved.has(key))continue;
                const name=cssName(key),values=listOf(input[key]);
                for(let i=0;i<values.length;++i){
                    const value=`${values[i]}`;
                    const at=values.length===1?1:i/(values.length-1);
                    if(!stops.has(at))stops.set(at,Object.create(null));
                    const serialized=serializeProp(name,value);
                    if(serialized!==null)stops.get(at)[key]=serialized;
                }
            }
            frames=Array.from(stops.entries()).sort((a,b)=>a[0]-b[0]).map(([at,props],i)=>({
                ...props,computedOffset:at,offset:frameOffset(offset[i]),easing:String(ease.length?ease[i%ease.length]:'linear'),
                composite:String(composite.length?composite[i%composite.length]:'auto')
            }));
            for(let i=1;i<Math.min(offset.length,frames.length);++i)if(offset[i]!=null && offset[i-1]!=null && offset[i]<offset[i-1])throw new TypeError('Unsorted keyframe offsets');
        }
        let previous=0;
        for(const f of frames){
            if(!['auto','replace','add','accumulate'].includes(f.composite))throw new TypeError('Invalid composite');
            if(f.offset!==null){if(f.offset<previous)throw new TypeError('Unsorted keyframe offsets');previous=f.offset;}
        }
        if(!frames.length)return frames;
        if(frames.some(f=>f.offset!==null) || frames[0].computedOffset===undefined){
            for(const f of frames)f.computedOffset=f.offset;
            const last=frames.length-1;
            if(frames[last].computedOffset===null)frames[last].computedOffset=1;
            if(frames[0].computedOffset===null)frames[0].computedOffset=0;
            for(let i=0;i<last;){
                let j=i+1;while(frames[j].computedOffset===null)++j;
                const low=frames[i].computedOffset,span=frames[j].computedOffset-low;
                for(let k=i+1;k<j;++k)frames[k].computedOffset=low+span*(k-i)/(j-i);
                i=j;
            }
        }
        return frames;
    }
    function compileFor(e,timeline){
        const t=e.timing,rows=e.frames.map(f=>{
            const row=[f.computedOffset,f.easing];
            for(const k of Object.keys(f))if(k!=='computedOffset' && !reserved.has(k))row.push(cssName(k),f[k]);
            return row;
        });
        return compile(e.target,rows,packTiming(t,e.pseudo),timeline===null || (timeline && timeline.currentTime===null));
    }
    function packTiming(t,pseudo){
        return [t.duration==='auto'?0:t.duration,t.delay,t.iterations,t.endDelay,t.iterationStart,
            Math.max(0,fills.indexOf(t.fill)),directions.indexOf(t.direction),t.easing,pseudoId(pseudo)];
    }
    class KeyframeEffect {
        constructor(target,keyframes,options){
            if(target===secret){effectSlots.set(this,{target:keyframes,pseudo:options});return;}
            if(arguments.length<2)throw new TypeError('Expected target and keyframes');
            if(target!==null && !(target instanceof Element))throw new TypeError('Expected an Element');
            const t=timing(options),frames=normalize(keyframes);
            effectSlots.set(this,{target,pseudo:pseudoName(options?.pseudoElement),timing:t,frames});
        }
        get target(){return effectSlots.get(this).target;}
        get pseudoElement(){return effectSlots.get(this).pseudo || null;}
        getTiming(){const e=effectSlots.get(this);if(!e.timing)unsupportedCSS();return {...e.timing};}
        getComputedTiming(){
            const e=effectSlots.get(this),t=this.getTiming(),animation=e.animation?.deref();
            const duration=t.duration==='auto'?0:t.duration;
            const activeDuration=duration && t.iterations?duration*t.iterations:0;
            const a=animation && data(animation);
            const sample=a?.script?operate(a.handle,12,animation):
                [Math.max(0,t.delay+activeDuration+t.endDelay),activeDuration,null,null,null];
            return {...t,duration,fill:t.fill==='auto'?'none':t.fill,endTime:sample[0],activeDuration:sample[1],
                localTime:sample[2],progress:sample[3],currentIteration:sample[4]};
        }
        updateTiming(options={}){
            const e=effectSlots.get(this);
            if(!e.timing)unsupportedCSS();
            const values=this.getTiming();
            for(const key of Object.keys(values)){const next=options?.[key];if(next!==undefined)values[key]=next;}
            const t=timing(values),a=e.animation?.deref();
            if(a){const slot=data(a);if(slot.script)operate(slot.handle,13,a,packTiming(t,e.pseudo));}
            e.timing=t;
        }
        getKeyframes(){const e=effectSlots.get(this);if(!e.frames)unsupportedCSS();return e.frames.map(frame=>({...frame}));}
    }
    const timelineOrigins=new WeakMap();
    class AnimationTimeline {
        constructor(key){if(key!==secret)throw new TypeError('Illegal constructor');}
        get currentTime(){const t=timelineOrigins.get(this);return t===null?null:operate(null,10)-t;}
    }
    class DocumentTimeline extends AnimationTimeline {
        constructor(options={}){super(secret);timelineOrigins.set(this,finite(options.originTime??0,'originTime'));}
    }
    const timelines=new WeakMap();
    Object.defineProperty(Document.prototype,'timeline',{configurable:true,enumerable:true,get(){
        if(!(this instanceof Document))throw new TypeError('Expected Document');
        let t=timelines.get(this);
        if(!t){t=new DocumentTimeline();if(this!==document)timelineOrigins.set(t,null);timelines.set(this,t);}
        return t;
    }});
    class Animation extends EventTarget {
        constructor(effect=null,timeline) {
            super();
            const built=effect!==secret && effect!==null;
            if(built && !effectSlots.has(effect))throw new TypeError('Expected an animation effect');
            const handle=built && effect.target?compileFor(effectSlots.get(effect),timeline):null;
            if(built)effectSlots.get(effect).animation=new WeakRef(this);
            slots.set(this,{timeline:timeline===undefined?document.timeline:timeline,id:'',script:!!handle,handle,name:'',effect:built?effect:null,promise:null,settled:false});
        }
        get timeline(){return data(this).timeline;}
        set timeline(value){
            const a=data(this);
            if(value!==null && !(value instanceof AnimationTimeline))throw new TypeError('Expected AnimationTimeline or null');
            a.timeline=value;
        }
        get id() { return data(this).id; }
        set id(value) { data(this).id = `${value}`; }
        get playState() { const a=data(this);return a.script?operate(a.handle,6,this):a.handle?control(a.handle,0):'idle'; }
        get replaceState() { const a=data(this);return a.script?operate(a.handle,16,this):(a.replaceState??'active'); }
        get currentTime() { const a=data(this);return a.script?operate(a.handle,5,this):a.handle?control(a.handle,1):null; }
        set currentTime(value) {
            const a=data(this);
            if(value===null){if(this.currentTime!==null)throw new TypeError('Cannot clear a resolved time');return;}
            if(a.script)operate(a.handle,4,this,+value);else if(a.handle)unsupportedCSS();
        }
        get startTime(){const a=data(this);return a.script?operate(a.handle,9,this):null;}
        set startTime(value){
            const a=data(this);
            if(value===null){
                if(a.script)operate(a.handle,18,this,null);else if(a.handle)unsupportedCSS();
                return;
            }
            const n=finite(value,'startTime');
            if(a.script)operate(a.handle,18,this,n);else if(a.handle)unsupportedCSS();
        }
        get playbackRate(){const a=data(this);return a.script?operate(a.handle,8,this):1;}
        set playbackRate(value){const a=data(this);if(a.script)operate(a.handle,7,this,+value);else if(a.handle)unsupportedCSS();}
        updatePlaybackRate(value){this.playbackRate=finite(value,'playbackRate');}
        get effect() { return data(this).effect; }
        set effect(value) {
            const a=data(this);
            if(value!==null && !effectSlots.has(value))throw new TypeError('Expected an animation effect or null');
            if(a.effect===value)return;
            if(a.script)operate(a.handle,2,this);
            a.effect=value;
            if(value){
                const slot=effectSlots.get(value);
                slot.animation=new WeakRef(this);
                a.handle=slot.target?compileFor(slot,a.timeline):null;
                a.script=!!a.handle;
            }else{a.handle=null;a.script=false;}
        }
        commitStyles() {
            const a=data(this), eff=a.effect;
            const slot=eff && effectSlots.get(eff);
            if(!slot || !slot.target)throw new DOMException('Target element is not rendered','InvalidStateError');
            const target=slot.target, cs=typeof getComputedStyle==='function'?getComputedStyle(target):null;
            if(!cs || !target.style)return;
            const props=new Set();
            if(slot.frames)for(const f of slot.frames)for(const k of Object.keys(f))if(k!=='computedOffset'&&!reserved.has(k))props.add(cssName(k));
            for(const p of props){const v=cs.getPropertyValue(p);if(v)target.style.setProperty(p,v);}
        }
        get ready(){const a=data(this);return a.ready??=Promise.resolve(this);}
        get finished(){
            const a=data(this);
            if(!a.promise){
                a.promise=new Promise((resolve,reject)=>{a.resolve=resolve;a.reject=reject;});
                if(this.playState==='finished'){a.resolve(this);a.settled=true;}
            }
            return a.promise;
        }
        play(){const a=data(this);if(a.script){const state=this.playState;operate(a.handle,0,this);if(state!=='running')a.ready=null;if(a.settled){a.promise=null;a.settled=false;}}else if(a.handle)unsupportedCSS();}
        pause(){const a=data(this);if(a.script)operate(a.handle,1,this);else if(a.handle)unsupportedCSS();}
        finish(){const a=data(this);if(a.script)operate(a.handle,3,this);else if(a.handle)unsupportedCSS();}
        reverse(){const rate=this.playbackRate;if(!rate)throw new DOMException('Zero playback rate','InvalidStateError');this.playbackRate=-rate;this.play();}
        persist() { const a=data(this);if(a.script)operate(a.handle,17,this);else a.replaceState='persisted'; }
        cancel() {
            const a=data(this),wasActive=this.playState!=='idle';
            if(a.script)operate(a.handle,2,this);else if(a.handle)control(a.handle,2);
            if(wasActive && a.promise){if(!a.settled){a.promise.catch(()=>{});a.reject(new DOMException('Animation cancelled','AbortError'));}a.promise=null;a.settled=false;}
        }
    }
    class AnimationPlaybackEvent extends Event {
        #current;#timeline;
        constructor(type,init={}){super(type,init);this.#current=init.currentTime??null;this.#timeline=init.timelineTime??null;}
        get currentTime(){return this.#current;}
        get timelineTime(){return this.#timeline;}
    }
    for(const name of ['finish','cancel','remove']){
        Object.defineProperty(Animation.prototype,'on'+name,{enumerable:true,configurable:true,
            get(){return handlers.get(this)?.[name]??null;},
            set(fn){data(this);let record=handlers.get(this);if(!record)handlers.set(this,record={});
                if(record[name])this.removeEventListener(name,record[name]);
                record[name]=typeof fn==='function'?fn:null;if(record[name])this.addEventListener(name,record[name]);}});
    }
    class CSSAnimation extends Animation {
        constructor(key) {if(key!==secret)throw new TypeError('Illegal constructor');super(secret);}
        get animationName() {if(!(this instanceof CSSAnimation))throw new TypeError('Illegal receiver');return data(this).name;}
    }
    class CSSTransition extends Animation {
        constructor(key) {if(key!==secret)throw new TypeError('Illegal constructor');super(secret);}
        get transitionProperty() {if(!(this instanceof CSSTransition))throw new TypeError('Illegal receiver');return data(this).name;}
    }
    function wrap(row) {
        if(!Array.isArray(row))return row;
        const [handle, generation, property, pseudo, name, target, keyframes] = row;
        let cache=wrappers.get(target);
        if(!cache)wrappers.set(target,cache=new Map());
        const key=generation+'/'+property+'/'+pseudo;
        const existing=cache.get(key)?.deref();
        if(existing)return existing;
        for(const [id,ref] of cache)if(!ref.deref())cache.delete(id);
        const value=keyframes ? new CSSAnimation(secret) : new CSSTransition(secret);
        Object.assign(data(value),{handle,name,effect:new KeyframeEffect(secret,target,pseudos[pseudo])});
        cache.set(key,new WeakRef(value));
        return value;
    }
    function list(target,type,options) {
        if(options!=null && (typeof options!=='object' && typeof options!=='function'))
            throw new TypeError('Expected GetAnimationsOptions');
        let pseudo=0,subtree=type!==0;
        if(type===0 && options!=null){
            const requested=options.pseudoElement;
            if(requested!=null){
                pseudo=pseudoId(pseudoName(requested));
            }
            subtree=!!options.subtree;
        }
        return collect(target,type,subtree,pseudo).map(wrap);
    }
    for(const [type,ctor] of [Element,Document,ShadowRoot].entries()){
        const method=type===0?{getAnimations(options={}){return list(this,type,options);}}.getAnimations:
            {getAnimations(){return list(this,type);}}.getAnimations;
        Object.defineProperty(ctor.prototype,'getAnimations',{value:method,enumerable:true,writable:true,configurable:true});
    }
    Object.defineProperty(Element.prototype,'animate',{enumerable:true,configurable:true,writable:true,
        value:{animate(keyframes,options={}){
            if(!(this instanceof Element) || arguments.length<1)throw new TypeError('Expected Element and keyframes');
            const effect=new KeyframeEffect(this,keyframes,options),animation=new Animation(effect,options?.timeline);
            if(options!=null && typeof options==='object' && options.id!==undefined)animation.id=options.id;
            animation.play();return animation;
        }}.animate});
    for(const ctor of [Animation,CSSAnimation,CSSTransition,KeyframeEffect,AnimationPlaybackEvent,AnimationTimeline,DocumentTimeline]){
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
        Object.defineProperty(globalThis,ctor.name,{value:ctor,writable:true,configurable:true});
    }
    /* View Transitions API (shared-element Hero FLIP powered by native compositor spring animations). */
    class ViewTransition {
        constructor(s) {
            if (s !== secret) throw new TypeError('Illegal constructor');
            this._anims = [];
            this._skipped = false;
            this.updateCallbackDone = new Promise((res, rej) => { this._resUpdate = res; this._rejUpdate = rej; });
            this.ready = new Promise((res, rej) => { this._resReady = res; this._rejReady = rej; });
            this.finished = new Promise((res, rej) => { this._resFinished = res; this._rejFinished = rej; });
        }
        skipTransition() {
            if (this._skipped) return;
            this._skipped = true;
            for (const a of this._anims) { try { a.cancel(); } catch (_) {} }
            this._anims.length = 0;
            this._resFinished();
        }
    }
    Object.defineProperty(ViewTransition.prototype, Symbol.toStringTag, { value: 'ViewTransition', configurable: true });
    Object.defineProperty(globalThis, 'ViewTransition', { value: ViewTransition, writable: true, configurable: true });
    function collectNamed(doc) {
        const map = new Map();
        const root = doc.documentElement;
        if (!root) return map;
        const stack = [root];
        while (stack.length) {
            const el = stack.pop();
            if (el.nodeType === 1) {
                const cs = globalThis.getComputedStyle ? globalThis.getComputedStyle(el) : null;
                const name = cs ? cs.getPropertyValue('view-transition-name') : '';
                if (name && name !== 'none') {
                    const r = el.getBoundingClientRect();
                    if (r.width > 0 && r.height > 0) map.set(name, { el, rect: r });
                }
                for (let c = el.lastElementChild; c; c = c.previousElementSibling) stack.push(c);
            }
        }
        return map;
    }
    Object.defineProperty(Document.prototype, 'startViewTransition', {
        enumerable: true, configurable: true, writable: true,
        value: function startViewTransition(callbackOrOptions) {
            const cb = typeof callbackOrOptions === 'function'
                ? callbackOrOptions
                : (callbackOrOptions && typeof callbackOrOptions.update === 'function' ? callbackOrOptions.update : null);
            const opts = (callbackOrOptions && typeof callbackOrOptions === 'object') ? callbackOrOptions : {};
            const duration = typeof opts.duration === 'number' && opts.duration > 0 ? opts.duration : 420;
            const easing = typeof opts.easing === 'string' && opts.easing ? opts.easing : 'spring(240, 26, 1, 0)';
            const vt = new ViewTransition(secret);
            const before = collectNamed(this);
            Promise.resolve().then(() => cb ? cb() : undefined).then(() => {
                vt._resUpdate();
                if (vt._skipped) { vt._resReady(); vt._resFinished(); return; }
                const after = collectNamed(this);
                const waits = [];
                for (const [name, entry] of after) {
                    const el = entry.el;
                    const prev = before.get(name);
                    if (prev) {
                        const nr = entry.rect, pr = prev.rect;
                        const dx = pr.left - nr.left;
                        const dy = pr.top - nr.top;
                        const sx = nr.width > 0 ? pr.width / nr.width : 1;
                        const sy = nr.height > 0 ? pr.height / nr.height : 1;
                        if (Math.abs(dx) > 0.5 || Math.abs(dy) > 0.5 || Math.abs(sx - 1) > 0.01 || Math.abs(sy - 1) > 0.01) {
                            const prevOrigin = el.style.transformOrigin;
                            el.style.transformOrigin = '0px 0px';
                            const anim = el.animate([
                                { transform: `translate(${dx}px, ${dy}px) scale(${sx}, ${sy})` },
                                { transform: 'translate(0px, 0px) scale(1, 1)' }
                            ], { duration, easing, fill: 'none' });
                            vt._anims.push(anim);
                            waits.push(anim.finished.catch(() => {}).then(() => { el.style.transformOrigin = prevOrigin; }));
                        }
                    } else {
                        const anim = el.animate([
                            { opacity: 0, transform: 'scale(0.94)' },
                            { opacity: 1, transform: 'scale(1)' }
                        ], { duration: Math.min(duration, 300), easing: 'ease-out', fill: 'none' });
                        vt._anims.push(anim);
                        waits.push(anim.finished.catch(() => {}));
                    }
                }
                vt._resReady();
                Promise.all(waits).then(() => vt._resFinished());
            }, (err) => {
                vt._rejUpdate(err);
                vt._rejReady(err);
                vt._rejFinished(err);
            });
            return vt;
        }
    });
    return (animation,kind,currentTime,timelineTime)=>{
        const a=data(animation);
        if(kind===0 && a.promise && !a.settled){a.resolve(animation);a.settled=true;}
        return new AnimationPlaybackEvent(kind===1?'cancel':kind===2?'remove':'finish',{currentTime,timelineTime});
    };
})
