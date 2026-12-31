/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* JS owns constructor glue, listener registration, AbortSignal subscriptions and handler attributes. */
((nodeListeners, nodeState, collectionRead, native, observation, custom, trackRecords, collection, snapshotList, collectionRoot) => {
    'use strict';
    const readAttribute=Element.prototype.getAttribute;
    const writeAttribute=Element.prototype.setAttribute;
    for(const [prototype,key] of [[Element.prototype,'slot'],[HTMLSlotElement.prototype,'name']]){
        Object.defineProperty(prototype,key,{enumerable:true,configurable:true,
            get(){return readAttribute.call(this,key) || '';},
            set(value){writeAttribute.call(this,key,value);}
        });
    }
    let ownRecords;
    let abortHooks;
    const listenerObservers = new WeakMap();
    let hasListenerObservers = false;
    const listenerCleanup = new FinalizationRegistry(stop => stop());
    // Shared with ListenerFlags in event_dispatch.c. The record survives removal
    // while an earlier phase still holds its listener bucket.
    const CAPTURE=1, ONCE=2, PASSIVE=4, HANDLER=8, REMOVED=16, WINDOW_ERROR=32;
    const nativeUIObserved = Object.create(null);
    function changed(target) {
        if (!hasListenerObservers) return;
        const observer = listenerObservers.get(target);
        if (observer) observer(target);
    }
    function added(target, registry, entry) {
        const list = registry[entry.type];
        if (list) list.push(entry);
        else registry[entry.type] = [entry];
        if (nativeUIObserved[entry.type] === false) nativeUIObserved[entry.type] = true;
        changed(target);
    }
    function removeRecord(target, registry, record) {
        const list = registry[record.type], index = list && list.indexOf(record);
        if (!list || index < 0) return;
        // A running phase owns its original bucket and observes this removal.
        if (list.length === 1) delete registry[record.type];
        else registry[record.type] = list.filter(r => r !== record);
        record.flags |= REMOVED;
        if (record.abortStop) { record.abortStop(); listenerCleanup.unregister(record); record.abortStop = null; }
        changed(target);
    }
    const contentHandlers=Object.create(null), emptyScope=Object.create(null);
    const bodyContentHandlers=Object.create(contentHandlers);
    const activeDocument=document, DynamicFunction=native.contentFunction, applyFunction=Reflect.apply;
    const ignoredHandler=function(){};
    function resolveHandler(record) {
        const pending=record.pending;
        if (!pending) return record.callback===ignoredHandler ? null : record.callback;
        let callback;
        try {
            if(pending.element===null){
                callback=(record.flags & WINDOW_ERROR)
                    ? DynamicFunction('event','source','lineno','colno','error',pending.source)
                    : DynamicFunction('event',pending.source);
            }else{
                const form=native.handlerForm(pending.element);
                if(form===undefined)return null;
                // Parse the element handler body before enclosing it in HTML scopes.
                DynamicFunction('event',pending.source);
                const factory=DynamicFunction('with(this[0]) with(this[1]) with(this[2]) return function(event){\n'+pending.source+'\n};');
                callback=applyFunction(factory,[activeDocument,form || emptyScope,pending.element],[]);
            }
            Object.defineProperty(callback,'name',{value:'on'+record.type,configurable:true});
        } catch(error) {
            record.pending=null;
            record.callback=ignoredHandler;
            native.reportHandlerError(error);
            return null;
        }
        record.pending=null;
        record.callback=callback;
        return callback===ignoredHandler ? null : callback;
    }
    function handlerFlags(target,type) {
        return target===globalThis && type==='error' ? HANDLER|WINDOW_ERROR : HANDLER;
    }
    function setContentHandler(target,source,type) {
        const registry=records(target);
        let record=registry[type]?.find(r=>r.flags & HANDLER);
        if(source===null){
            if(record)removeRecord(target,registry,record);
            return;
        }
        if(!record){
            record={type,flags:handlerFlags(target,type)};
            added(target,registry,record);
        }
        record.pending={element:target===globalThis?null:target,source};
        record.callback=function(){
            const callback=resolveHandler(record);
            if(callback)return applyFunction(callback,this,arguments);
        };
    }
    function installHandler(proto, type) {
        Object.defineProperty(proto, 'on' + type, {
            configurable: true, enumerable: true,
            get() { const r = records(this)[type]?.find(r => r.flags & HANDLER); return r ? resolveHandler(r) : null; },
            set(value) {
                const registry = records(this), existing = registry[type]?.find(r => r.flags & HANDLER);
                if (value===null || (typeof value!=='object' && typeof value!=='function')) { if (existing) removeRecord(this, registry, existing); }
                else if (existing) { existing.pending = null; existing.callback = value; changed(this); }
                else added(this, registry, { type, callback: value, flags: handlerFlags(this,type) });
            }
        });
    }
    const windowRecords = Object.create(null);
    const domString = value => { if (typeof value === 'symbol') throw new TypeError('Symbol is not a DOMString'); return String(value); };
    class DOMException extends Error {
        constructor(message = '', name = 'Error') {
            super(domString(message));
            Object.defineProperty(this, 'name', { value: domString(name), configurable: true });
        }
        get code() {
            return { __proto__: null, IndexSizeError: 1, HierarchyRequestError: 3, WrongDocumentError: 4,
                InvalidCharacterError: 5, NoModificationAllowedError: 7, NotFoundError: 8, NotSupportedError: 9,
                InvalidStateError: 11, SyntaxError: 12, InvalidModificationError: 13, InvalidAccessError: 15, TypeMismatchError: 17, SecurityError: 18, NetworkError: 19, AbortError: 20,
                QuotaExceededError: 22, TimeoutError: 23, DataCloneError: 25 }[this.name] || 0;
        }
    }
    class QuotaExceededError extends DOMException {
        #quota;
        #requested;
        constructor(message = '', options = {}) {
            super(message, 'QuotaExceededError');
            if (options != null && typeof options !== 'object' && typeof options !== 'function')
                throw new TypeError('Expected a dictionary');
            const number = value => {
                if (value === undefined) return null;
                const result = +value;
                if (!Number.isFinite(result)) throw new TypeError('Expected a finite double');
                return result;
            };
            this.#quota = number(options?.quota);
            this.#requested = number(options?.requested);
            if (this.#quota < 0 || this.#requested < 0 ||
                (this.#requested !== null && this.#quota !== null && this.#requested < this.#quota))
                throw new RangeError('Invalid quota or requested size');
        }
        get quota() { return this.#quota; }
        get requested() { return this.#requested; }
    }
    Object.defineProperties(QuotaExceededError.prototype, {
        quota: { enumerable: true }, requested: { enumerable: true },
        [Symbol.toStringTag]: { value: 'QuotaExceededError', configurable: true }
    });
    for(const [index,name] of ('INDEX_SIZE_ERR DOMSTRING_SIZE_ERR HIERARCHY_REQUEST_ERR WRONG_DOCUMENT_ERR INVALID_CHARACTER_ERR NO_DATA_ALLOWED_ERR NO_MODIFICATION_ALLOWED_ERR NOT_FOUND_ERR NOT_SUPPORTED_ERR INUSE_ATTRIBUTE_ERR INVALID_STATE_ERR SYNTAX_ERR INVALID_MODIFICATION_ERR NAMESPACE_ERR INVALID_ACCESS_ERR VALIDATION_ERR TYPE_MISMATCH_ERR SECURITY_ERR NETWORK_ERR ABORT_ERR URL_MISMATCH_ERR QUOTA_EXCEEDED_ERR TIMEOUT_ERR INVALID_NODE_TYPE_ERR DATA_CLONE_ERR').split(' ').entries()){
        Object.defineProperty(DOMException,name,{value:index+1,enumerable:true});
        Object.defineProperty(DOMException.prototype,name,{value:index+1,enumerable:true});
    }
    // IDL sequence conversion and author property access. Native code guards
    // this snapshot against reentrant define() and owns the resulting definition.
    function stringSequence(value) {
        if (value === undefined) return [];
        if (value === null || (typeof value !== 'object' && typeof value !== 'function'))
            throw new TypeError('Expected a sequence');
        const result = [];
        for (const item of value) result.push(domString(item));
        return result;
    }
    function definitionData(ctor) {
        const proto = ctor.prototype;
        if (proto === null || (typeof proto !== 'object' && typeof proto !== 'function'))
            throw new TypeError('Expected a constructor prototype');
        const read = name => {
            const fn = proto[name];
            if (fn !== undefined && typeof fn !== 'function') throw new TypeError(name);
            return fn;
        };
        const callbacks = ['connectedCallback','disconnectedCallback','connectedMoveCallback',
            'adoptedCallback','attributeChangedCallback'].map(read);
        const observed = callbacks[4] === undefined ? [] : stringSequence(ctor.observedAttributes);
        const disabled = stringSequence(ctor.disabledFeatures);
        const disableShadow = disabled.includes("shadow");
        const disableInternals = disabled.includes("internals");
        const formAssociated = Boolean(ctor.formAssociated);
        if (formAssociated) ['formAssociatedCallback','formResetCallback','formDisabledCallback',
            'formStateRestoreCallback'].forEach(read);
        return [callbacks, observed, disableShadow, disableInternals, formAssociated];
    }
    function registryArguments(receiver, count, minimum) {
        if (receiver !== registry || count < minimum) throw new TypeError('Invalid custom element registry invocation');
    }
    class CustomElementRegistry {
        constructor() { throw new TypeError('Illegal constructor'); }
        define(name, ctor, options = {}) {
            registryArguments(this, arguments.length, 2);
            name = domString(name);
            if (typeof ctor !== 'function') throw new TypeError('Constructor required');
            if (options != null && typeof options !== 'object' && typeof options !== 'function')
                throw new TypeError('Expected a dictionary');
            const base = options?.extends;
            return custom(0, name, ctor, base === undefined ? undefined : domString(base), definitionData);
        }
        get(name) { registryArguments(this, arguments.length, 1); return custom(1,domString(name)); }
        getName(ctor) { registryArguments(this, arguments.length, 1); return custom(2,ctor); }
        whenDefined(name) {
            try { registryArguments(this, arguments.length, 1); return custom(3,domString(name)); }
            catch (e) { return Promise.reject(e); }
        }
        upgrade(root) { registryArguments(this, arguments.length, 1); return custom(4,root); }
    }
    const registry = Object.create(CustomElementRegistry.prototype);
    for (const key of ['define','get','getName','whenDefined','upgrade'])
        Object.defineProperty(CustomElementRegistry.prototype,key,{enumerable:true});
    Object.defineProperty(CustomElementRegistry.prototype,Symbol.toStringTag,{value:'CustomElementRegistry',configurable:true});
    Object.defineProperties(globalThis,{
        CustomElementRegistry:{value:CustomElementRegistry,writable:true,configurable:true},
        customElements:{get:()=>registry,enumerable:true,configurable:true}
    });
    const stateSetData = new WeakMap(), internalsData = new WeakMap();
    const internalSecret = {};
    class CustomStateSet {
        constructor(secret, element) {
            if (secret !== internalSecret) throw new TypeError('Illegal constructor');
            stateSetData.set(this, { element, set: new Set() });
        }
        get size() { const d = stateSetData.get(this); if (!d) throw new TypeError('Illegal CustomStateSet receiver'); return d.set.size; }
        has(value) { const d = stateSetData.get(this); if (!d) throw new TypeError('Illegal CustomStateSet receiver'); return d.set.has(domString(value)); }
        add(value) {
            const d = stateSetData.get(this); if (!d) throw new TypeError('Illegal CustomStateSet receiver');
            const name = domString(value);
            if (!name) throw new DOMException('Custom state must not be empty', 'SyntaxError');
            if (!d.set.has(name)) { custom(7, d.element, name); d.set.add(name); }
            return this;
        }
        delete(value) {
            const d = stateSetData.get(this); if (!d) throw new TypeError('Illegal CustomStateSet receiver');
            const name = domString(value);
            if (!d.set.delete(name)) return false;
            custom(8, d.element, name);
            return true;
        }
        clear() {
            const d = stateSetData.get(this); if (!d) throw new TypeError('Illegal CustomStateSet receiver');
            d.set.clear(); custom(9, d.element);
        }
        keys() { const d = stateSetData.get(this); if (!d) throw new TypeError('Illegal CustomStateSet receiver'); return d.set.keys(); }
        values() { const d = stateSetData.get(this); if (!d) throw new TypeError('Illegal CustomStateSet receiver'); return d.set.values(); }
        entries() { const d = stateSetData.get(this); if (!d) throw new TypeError('Illegal CustomStateSet receiver'); return d.set.entries(); }
        forEach(cb, thisArg) { const d = stateSetData.get(this); if (!d) throw new TypeError('Illegal CustomStateSet receiver'); d.set.forEach((v, k) => cb.call(thisArg, v, k, this)); }
        [Symbol.iterator]() { return this.values(); }
    }
    const validityFlagNames = ['valueMissing','typeMismatch','patternMismatch','tooLong','tooShort','rangeUnderflow','rangeOverflow','stepMismatch','badInput','customError'];
    function internalsRecord(self, requireForm) {
        const rec = internalsData.get(self);
        if (!rec) throw new TypeError('Illegal ElementInternals receiver');
        if (requireForm && !rec.formAssociated)
            throw new DOMException('The target element is not a form-associated custom element', 'NotSupportedError');
        return rec;
    }
    class ElementInternals {
        constructor(secret, element, formAssociated) {
            if (secret !== internalSecret) throw new TypeError('Illegal constructor');
            const flags = Object.create(null);
            for (const f of validityFlagNames) flags[f] = false;
            const validity = {};
            for (const f of validityFlagNames)
                Object.defineProperty(validity, f, { enumerable: true, get: () => flags[f] });
            Object.defineProperty(validity, 'valid', { enumerable: true, get: () => !validityFlagNames.some(f => flags[f]) });
            Object.defineProperty(validity, Symbol.toStringTag, { value: 'ValidityState', configurable: true });
            internalsData.set(this, {
                element, formAssociated: !!formAssociated,
                states: new CustomStateSet(internalSecret, element),
                formValue: null, formState: null, flags, validity, validationMessage: '', anchor: null,
                aria: Object.create(null)
            });
        }
        get shadowRoot() { return custom(6, internalsRecord(this, false).element); }
        get states() { return internalsRecord(this, false).states; }
        get form() { return custom(10, internalsRecord(this, true).element); }
        get willValidate() { const r = internalsRecord(this, true); return !r.element.hasAttribute('disabled') && !r.element.hasAttribute('readonly'); }
        get validity() { return internalsRecord(this, true).validity; }
        get validationMessage() { return internalsRecord(this, true).validationMessage; }
        get labels() { internalsRecord(this, true); return []; }
        setFormValue(value, state) {
            const r = internalsRecord(this, true);
            r.formValue = value === undefined ? null : value;
            r.formState = arguments.length > 1 ? state : r.formValue;
        }
        setValidity(flags = {}, message, anchor) {
            const r = internalsRecord(this, true);
            const next = Object.create(null);
            let invalid = false;
            for (const f of validityFlagNames) { next[f] = Boolean(flags && flags[f]); if (next[f]) invalid = true; }
            const text = message === undefined ? '' : domString(message);
            if (invalid && !text) throw new TypeError('Validation message is required when invalid');
            if (anchor !== undefined && anchor !== null && !(anchor instanceof HTMLElement))
                throw new TypeError('Anchor must be an HTMLElement');
            for (const f of validityFlagNames) r.flags[f] = next[f];
            r.validationMessage = invalid ? text : '';
            r.anchor = anchor ?? null;
        }
        checkValidity() {
            const r = internalsRecord(this, true);
            if (!this.willValidate || r.validity.valid) return true;
            r.element.dispatchEvent(new Event('invalid', { cancelable: true }));
            return false;
        }
        reportValidity() { return this.checkValidity(); }
    }
    for (const ariaProp of ['role','ariaAtomic','ariaAutoComplete','ariaBusy','ariaChecked','ariaColCount','ariaColIndex',
        'ariaColSpan','ariaCurrent','ariaDescription','ariaDisabled','ariaExpanded','ariaHasPopup','ariaHidden','ariaInvalid',
        'ariaKeyShortcuts','ariaLabel','ariaLevel','ariaLive','ariaModal','ariaMultiLine','ariaMultiSelectable','ariaOrientation',
        'ariaPlaceholder','ariaPosInSet','ariaPressed','ariaReadOnly','ariaRelevant','ariaRequired','ariaRoleDescription',
        'ariaRowCount','ariaRowIndex','ariaRowSpan','ariaSelected','ariaSetSize','ariaSort','ariaValueMax','ariaValueMin',
        'ariaValueNow','ariaValueText']) {
        Object.defineProperty(ElementInternals.prototype, ariaProp, {
            enumerable: true, configurable: true,
            get() { const r = internalsRecord(this, false); return ariaProp in r.aria ? r.aria[ariaProp] : null; },
            set(v) { const r = internalsRecord(this, false); r.aria[ariaProp] = v === null || v === undefined ? null : domString(v); }
        });
    }
    Object.defineProperty(CustomStateSet.prototype, Symbol.toStringTag, { value: 'CustomStateSet', configurable: true });
    Object.defineProperty(ElementInternals.prototype, Symbol.toStringTag, { value: 'ElementInternals', configurable: true });
    Object.defineProperty(HTMLElement.prototype, 'attachInternals', {
        enumerable: true, writable: true, configurable: true,
        value: function attachInternals() {
            if (!(this instanceof HTMLElement)) throw new TypeError('Illegal HTMLElement receiver');
            const formAssociated = custom(5, this);
            return new ElementInternals(internalSecret, this, formAssociated);
        }
    });
    Object.defineProperties(globalThis, {
        CustomStateSet: { value: CustomStateSet, writable: true, configurable: true },
        ElementInternals: { value: ElementInternals, writable: true, configurable: true }
    });
    class Event {
        constructor(type, options = undefined) {
            if (!arguments.length) throw new TypeError('Event requires a type');
            return native.fromInit(Object.getPrototypeOf(this), 7, type, options);
        }
    }
    native.install(Event.prototype);
    Object.defineProperty(globalThis,'event',{enumerable:true,configurable:true,get:native.currentEvent,
        set(value){Object.defineProperty(this,'event',{value,writable:true,enumerable:true,configurable:true});}});
    for (const [name, value] of Object.entries({ NONE: 0, CAPTURING_PHASE: 1, AT_TARGET: 2, BUBBLING_PHASE: 3 })) {
        Object.defineProperty(Event, name, { value, enumerable: true });
        Object.defineProperty(Event.prototype, name, { value, enumerable: true });
    }
    class CustomEvent extends Event {
        #detail;
        constructor(type, options = {}) {
            if (!arguments.length) throw new TypeError('CustomEvent requires a type');
            super(type, options);
            const detail = options == null ? undefined : options.detail;
            this.#detail = detail === undefined ? null : detail;
        }
        get detail() { return this.#detail; }
        initCustomEvent(type, bubbles = false, cancelable = false, detail = null) {
            if (!arguments.length) throw new TypeError('CustomEvent.initCustomEvent requires a type');
            if (this.eventPhase !== 0) return;
            this.initEvent(type, bubbles, cancelable);
            this.#detail = detail;
        }
    }
    function records(target) {
        if (target === globalThis) return windowRecords;
        const node = nodeListeners(target, true);
        if (node !== undefined) return node;
        return ownRecords(target);
    }
    let eventParents;
    function targetDispatch(target,event,trusted,report){
        const parent=eventParents?.get(target);
        return native.dispatch(target,event,trusted,trusted,parent,parent && eventParents.get(parent),report);
    }
    class EventTarget {
        #records = Object.create(null);
        static { ownRecords = target => #records in target ? target.#records : trackRecords(target); }
        addEventListener(type, callback, options) {
            if (arguments.length < 2) throw new TypeError('Two arguments required');
            type = typeof type === 'string' ? type : domString(type);
            let capture = false, once = false, passive = false, signal = null;
            if (typeof options === 'boolean') {
                capture = options;
            } else if (options != null) {
                capture = !!options.capture;
                once = !!options.once;
                passive = !!options.passive;
                signal = options.signal;
            }
            const hooks = signal != null ? (abortHooks || (helpersObj.ensureAbort(), abortHooks)) : null;
            if (hooks && hooks.state(signal).aborted) return;
            const registry = records(this);
            if (callback == null) return;
            if (typeof callback !== 'function' && typeof callback !== 'object') throw new TypeError('Invalid event listener');
            const list = registry[type];
            if (list) {
                for (let i = 0; i < list.length; ++i) {
                    const r = list[i];
                    if (r.callback === callback && !!(r.flags & CAPTURE) === capture) return;
                }
            }
            const record = { type, callback, flags: (capture?CAPTURE:0)|(once?ONCE:0)|(passive?PASSIVE:0) };
            if (hooks) {
                const targetRef = new WeakRef(this), recordRef = new WeakRef(record);
                record.abortStop = hooks.subscribe(signal, () => {
                    const target = targetRef.deref(), entry = recordRef.deref();
                    if (target && entry) removeRecord(target, records(target), entry);
                });
                listenerCleanup.register(record, record.abortStop, record);
            }
            added(this, registry, record);
        }
        removeEventListener(type, callback, options) {
            if (arguments.length < 2) throw new TypeError('Two arguments required');
            type = typeof type === 'string' ? type : domString(type);
            const capture = typeof options === 'boolean' ? options : !!(options != null && options.capture);
            const registry = records(this);
            const list = registry[type];
            if (!list) return;
            for (let i = 0; i < list.length; ++i) {
                const r = list[i];
                if (r.callback === callback && !!(r.flags & CAPTURE) === capture) {
                    removeRecord(this, registry, r);
                    return;
                }
            }
        }
        dispatchEvent(event) { return eventParents?targetDispatch(this,event,false,false):native.dispatch(this,event,false,false); }
    }
    class TextTrack extends EventTarget { constructor(){throw new TypeError('Illegal constructor');} }
    class TextTrackList extends EventTarget { constructor(){throw new TypeError('Illegal constructor');} }
    class TrackEvent extends Event {
        #track;
        constructor(type, init = {}) {
            if (!arguments.length) throw new TypeError('Event type required');
            super(type, init);
            const track = init?.track ?? null;
            if (track !== null && !trackRecords(track, true)) throw new TypeError('Invalid track');
            this.#track = track;
        }
        get track(){return this.#track;}
    }
    Object.defineProperty(TrackEvent.prototype,'track',{enumerable:true});
    for(const type of ['addtrack','removetrack','change'])installHandler(TextTrackList.prototype,type);
    installHandler(TextTrack.prototype,'cuechange');
    Object.defineProperty(TextTrackList.prototype,Symbol.iterator,{value:Array.prototype.values,writable:true,configurable:true});
    Object.setPrototypeOf(Node.prototype, EventTarget.prototype);
    for (const name of ['addEventListener', 'removeEventListener', 'dispatchEvent']) {
        const method = EventTarget.prototype[name];
        const wrapper = { [name](...args) { return Reflect.apply(method, this == null ? globalThis : this, args); } }[name];
        Object.defineProperty(wrapper, 'length', { value: method.length, configurable: true });
        Object.defineProperty(globalThis, name, { value: wrapper, configurable: true, writable: true });
    }
    const handlerTypes = ['abort','volumechange','emptied','loadstart','play','pause','waiting','timeupdate','animationstart','animationiteration','animationend','animationcancel','transitionrun','transitionstart','transitionend','transitioncancel','load', 'error', 'click', 'dblclick', 'input', 'change', 'keydown', 'keyup',
        'cancel', 'close', 'beforetoggle', 'toggle', 'reset', 'submit', 'invalid', 'select', 'selectionchange', 'beforeinput', 'copy', 'cut', 'paste', 'pointerdown', 'pointerup', 'pointermove', 'pointercancel', 'pointerover', 'pointerout', 'pointerenter', 'pointerleave', 'gotpointercapture', 'lostpointercapture',
        'mousedown', 'mouseup', 'mousemove', 'mouseover', 'mouseout', 'mouseenter', 'mouseleave', 'auxclick', 'contextmenu', 'focus', 'blur', 'focusin', 'focusout',
        'compositionstart', 'compositionupdate', 'compositionend', 'wheel', 'scroll', 'scrollend', 'resize'];
    // Once observed, stay conservative through removals, nested dispatch and GC.
    for (const type of handlerTypes) nativeUIObserved[type] = false;
    for(const type of handlerTypes)contentHandlers[type]=setContentHandler;
    for (const type of handlerTypes) for (const proto of [Node.prototype, globalThis]) installHandler(proto, type);
    installHandler(Document.prototype, 'visibilitychange');
    for (const type of ['hashchange','popstate','unhandledrejection','rejectionhandled']) {
        nativeUIObserved[type]=false;
        installHandler(globalThis,type);
    }
    for (const [name, value] of Object.entries({ Event, CustomEvent, EventTarget, TextTrack, TextTrackList, TrackEvent, DOMException, QuotaExceededError }))
        Object.defineProperty(globalThis, name, { value, writable: true, configurable: true });
    // Only live collection wrapper identity is VM state. Membership and order
    // come from the native document/form index on every read.
    const namedGroups=Symbol('named groups');
    function namedGroup(root,name,kind){
        const state=nodeState(root), groups=state[namedGroups] || (state[namedGroups]=[]);
        for(let i=groups.length-1;i>=0;--i){
            const entry=groups[i], live=entry.ref.deref();
            if(!live)groups.splice(i,1);
            else if(entry.name===name && entry.kind===kind)return live;
        }
        const result=collection((index,v)=>collectionRead(root,kind,name,index,v),kind===10,null,
            kind===10?HTMLCollection.prototype:RadioNodeList.prototype);
        groups.push({name,kind,ref:new WeakRef(result)});
        return result;
    }
    const listedControls=Symbol('listed form controls');
    function formElements(form){
        const state=nodeState(form);
        if(state[listedControls])return state[listedControls];
        const read=(i,name)=>{
            const value=collectionRead(form,7,null,i,name);
            if(value!==true)return value;
            return collection((index,v)=>collectionRead(form,8,name,index,v),false,null,RadioNodeList.prototype);
        };
        return state[listedControls]=collection(read,true,null,HTMLFormControlsCollection.prototype);
    }
    const recordKey = {};
    class MutationRecord {
        #fields;
        #added;
        #removed;
        constructor(...args) {
            if (args[0] !== recordKey) throw new TypeError('Illegal constructor');
            this.#fields = args[1];
        }
        get type() { return this.#fields[0]; }
        get target() { return this.#fields[1]; }
        get addedNodes() { return this.#added ??= snapshotList(this.#fields[2]); }
        get removedNodes() { return this.#removed ??= snapshotList(this.#fields[3]); }
        get previousSibling() { return this.#fields[4]; }
        get nextSibling() { return this.#fields[5]; }
        get attributeName() { return this.#fields[6]; }
        get attributeNamespace() { return this.#fields[7]; }
        get oldValue() { return this.#fields[8]; }
    }
    class MutationObserver {
        constructor(callback) { return observation.create(Object.getPrototypeOf(this), callback); }
        observe(target, options = {}) {
            observation.check(this, target);
            if (options === null) options = {};
            if (typeof options !== 'object' && typeof options !== 'function') throw new TypeError('Options dictionary required');
            // Convert Web IDL dictionary members in lexical order, including
            // each sequence element before reading the next dictionary member.
            let filter = options.attributeFilter;
            const names = [];
            if (filter !== undefined) {
                if (filter === null || (typeof filter !== 'object' && typeof filter !== 'function'))
                    throw new TypeError('attributeFilter requires a sequence');
                for (const name of filter) names.push(domString(name));
            }
            const attrOld = options.attributeOldValue;
            const attrs = options.attributes;
            const chars = options.characterData;
            const charOld = options.characterDataOldValue;
            const children = !!options.childList;
            const subtree = !!options.subtree;
            const attributes = attrs === undefined ? filter !== undefined || attrOld !== undefined : !!attrs;
            const characterData = chars === undefined ? charOld !== undefined : !!chars;
            if ((!children && !attributes && !characterData) || (!attributes && (attrOld || filter !== undefined)) ||
                (!characterData && charOld)) throw new TypeError('Invalid observation options');
            const flags = +children | (+attributes << 1) | (+characterData << 2) | (+subtree << 3) |
                (+!!attrOld << 4) | (+!!charOld << 5) | (+(filter !== undefined) << 6);
            observation.observe(this, target, flags, names, names.length);
        }
        disconnect() { observation.disconnect(this); }
        takeRecords() { return observation.take(this); }
    }
    for (const ctor of [MutationObserver, MutationRecord]) {
        for (const name of Object.getOwnPropertyNames(ctor.prototype))
            if (name !== 'constructor') Object.defineProperty(ctor.prototype, name, { enumerable: true });
        Object.defineProperty(ctor.prototype, Symbol.toStringTag, { value: ctor.name, configurable: true });
        Object.defineProperty(globalThis, ctor.name, { value: ctor, writable: true, configurable: true });
    }
    const anchorRel=Object.getOwnPropertyDescriptor(HTMLAnchorElement.prototype,'rel').get;
    const content=Object.getOwnPropertyDescriptor(Node.prototype,'textContent');
    Object.defineProperty(HTMLAnchorElement.prototype,'text',{enumerable:true,configurable:true,
        get(){anchorRel.call(this);return content.get.call(this);},
        set(value){anchorRel.call(this);content.set.call(this,domString(value));}
    });
    for (const [name, type] of Object.entries({ ELEMENT_NODE: 1, ATTRIBUTE_NODE: 2, TEXT_NODE: 3,
        CDATA_SECTION_NODE: 4, ENTITY_REFERENCE_NODE: 5, ENTITY_NODE: 6, PROCESSING_INSTRUCTION_NODE: 7,
        COMMENT_NODE: 8, DOCUMENT_NODE: 9, DOCUMENT_TYPE_NODE: 10, DOCUMENT_FRAGMENT_NODE: 11, NOTATION_NODE: 12,
        DOCUMENT_POSITION_DISCONNECTED: 1, DOCUMENT_POSITION_PRECEDING: 2, DOCUMENT_POSITION_FOLLOWING: 4,
        DOCUMENT_POSITION_CONTAINS: 8, DOCUMENT_POSITION_CONTAINED_BY: 16, DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC: 32 }))
        for (const target of [Node, Node.prototype]) Object.defineProperty(target, name, { value: type, enumerable: true });
    for(const proto of [Document.prototype,DocumentFragment.prototype,Element.prototype,CharacterData.prototype,DocumentType.prototype]){
        const names=Object.create(null);
        for(const name of ['append','prepend','replaceChildren','before','after','replaceWith','remove'])
            if(Object.hasOwn(proto,name))names[name]=true;
        Object.defineProperty(proto,Symbol.unscopables,{value:names,configurable:true});
    }
    (function installHtmlElementInterfaces() {
    const reflectStr = (proto, prop, attr = prop.toLowerCase()) => Object.defineProperty(proto, prop, {
        enumerable: true, configurable: true,
        get() { if (!(this instanceof proto.constructor)) throw new TypeError('Illegal invocation'); return this.getAttribute(attr) ?? ''; },
        set(v) { if (!(this instanceof proto.constructor)) throw new TypeError('Illegal invocation'); this.setAttribute(attr, String(v)); }
    });
    const reflectBool = (proto, prop, attr = prop.toLowerCase()) => Object.defineProperty(proto, prop, {
        enumerable: true, configurable: true,
        get() { if (!(this instanceof proto.constructor)) throw new TypeError('Illegal invocation'); return this.hasAttribute(attr); },
        set(v) { if (!(this instanceof proto.constructor)) throw new TypeError('Illegal invocation'); if (v) this.setAttribute(attr, ''); else this.removeAttribute(attr); }
    });
    const reflectInt = (proto, prop, attr, def, min, max) => Object.defineProperty(proto, prop, {
        enumerable: true, configurable: true,
        get() {
            if (!(this instanceof proto.constructor)) throw new TypeError('Illegal invocation');
            const raw = this.getAttribute(attr);
            if (raw === null) return def;
            const n = parseInt(raw, 10);
            if (!Number.isFinite(n) || (min !== null && n < min)) return def;
            return max !== null && n > max ? max : n;
        },
        set(v) {
            if (!(this instanceof proto.constructor)) throw new TypeError('Illegal invocation');
            let n = Number(v); n = Number.isFinite(n) ? Math.trunc(n) : 0;
            if (min !== null && n < min) n = def;
            this.setAttribute(attr, String(n));
        }
    });
    const reflectFloat = (proto, prop, attr, def) => Object.defineProperty(proto, prop, {
        enumerable: true, configurable: true,
        get() {
            if (!(this instanceof proto.constructor)) throw new TypeError('Illegal invocation');
            const raw = this.getAttribute(attr);
            if (raw === null) return def;
            const n = Number(raw);
            return Number.isFinite(n) ? n : def;
        },
        set(v) {
            if (!(this instanceof proto.constructor)) throw new TypeError('Illegal invocation');
            const n = Number(v);
            if (!Number.isFinite(n)) throw new TypeError('The provided double value is non-finite.');
            this.setAttribute(attr, String(n));
        }
    });
    Object.defineProperty(HTMLTitleElement.prototype, 'text', {
        enumerable: true, configurable: true,
        get() { if (!(this instanceof HTMLTitleElement)) throw new TypeError('Illegal invocation'); return this.textContent ?? ''; },
        set(v) { if (!(this instanceof HTMLTitleElement)) throw new TypeError('Illegal invocation'); this.textContent = String(v); }
    });
    reflectBool(HTMLOListElement.prototype, 'reversed');
    reflectInt(HTMLOListElement.prototype, 'start', 'start', 1, null, null);
    reflectStr(HTMLOListElement.prototype, 'type');
    reflectStr(HTMLQuoteElement.prototype, 'cite');
    reflectStr(HTMLTimeElement.prototype, 'dateTime', 'datetime');
    reflectStr(HTMLDataElement.prototype, 'value');
    reflectStr(HTMLModElement.prototype, 'cite');
    reflectStr(HTMLModElement.prototype, 'dateTime', 'datetime');
    reflectFloat(HTMLMeterElement.prototype, 'value', 'value', 0);
    reflectFloat(HTMLMeterElement.prototype, 'min', 'min', 0);
    reflectFloat(HTMLMeterElement.prototype, 'max', 'max', 1);
    reflectFloat(HTMLMeterElement.prototype, 'low', 'low', 0);
    reflectFloat(HTMLMeterElement.prototype, 'high', 'high', 1);
    reflectFloat(HTMLMeterElement.prototype, 'optimum', 'optimum', 0.5);
    reflectStr(HTMLMapElement.prototype, 'name');
    Object.defineProperty(HTMLMapElement.prototype, 'areas', {
        enumerable: true, configurable: true,
        get() { if (!(this instanceof HTMLMapElement)) throw new TypeError('Illegal invocation'); return this.getElementsByTagName('area'); }
    });
    Object.defineProperty(HTMLDataListElement.prototype, 'options', {
        enumerable: true, configurable: true,
        get() { if (!(this instanceof HTMLDataListElement)) throw new TypeError('Illegal invocation'); return this.getElementsByTagName('option'); }
    });
    Object.defineProperty(HTMLLegendElement.prototype, 'form', {
        enumerable: true, configurable: true,
        get() {
            if (!(this instanceof HTMLLegendElement)) throw new TypeError('Illegal invocation');
            const p = this.parentNode;
            return p instanceof HTMLFieldSetElement ? p.form : null;
        }
    });
    reflectInt(HTMLTableColElement.prototype, 'span', 'span', 1, 1, 1000);
    reflectInt(HTMLTableCellElement.prototype, 'colSpan', 'colspan', 1, 1, 1000);
    reflectInt(HTMLTableCellElement.prototype, 'rowSpan', 'rowspan', 1, 0, 65534);
    reflectStr(HTMLTableCellElement.prototype, 'scope');
    reflectStr(HTMLTableCellElement.prototype, 'abbr');
    reflectStr(HTMLTableCellElement.prototype, 'headers');
    const htmlChildTag = (el, tag) => {
        for (let c = el.firstElementChild; c; c = c.nextElementSibling)
            if (c.namespaceURI === 'http://www.w3.org/1999/xhtml' && c.localName === tag) return c;
        return null;
    };
    const htmlChildrenMatching = (el, pred) => {
        const out = [];
        for (let c = el.firstElementChild; c; c = c.nextElementSibling)
            if (c.namespaceURI === 'http://www.w3.org/1999/xhtml' && pred(c.localName)) out.push(c);
        return out;
    };
    const tableRowsList = table => {
        const heads = [], bodies = [], foots = [];
        for (let c = table.firstElementChild; c; c = c.nextElementSibling) {
            if (c.namespaceURI !== 'http://www.w3.org/1999/xhtml') continue;
            if (c.localName === 'thead') for (const r of htmlChildrenMatching(c, t => t === 'tr')) heads.push(r);
            else if (c.localName === 'tbody') for (const r of htmlChildrenMatching(c, t => t === 'tr')) bodies.push(r);
            else if (c.localName === 'tfoot') for (const r of htmlChildrenMatching(c, t => t === 'tr')) foots.push(r);
            else if (c.localName === 'tr') bodies.push(c);
        }
        return heads.concat(bodies, foots);
    };
    const makeStaticCollection = items => {
        const list = Object.create(HTMLCollection.prototype);
        for (let i = 0; i < items.length; ++i) list[i] = items[i];
        Object.defineProperty(list, 'length', { value: items.length, configurable: true });
        list.item = i => { const idx = Number(i) >>> 0; return idx < items.length ? items[idx] : null; };
        list.namedItem = name => {
            const key = String(name);
            if (!key) return null;
            for (const el of items) if (el.getAttribute('id') === key || el.getAttribute('name') === key) return el;
            return null;
        };
        list[Symbol.iterator] = function* () { for (const el of items) yield el; };
        return list;
    };
    Object.defineProperties(HTMLTableElement.prototype, {
        caption: {
            enumerable: true, configurable: true,
            get() { if (!(this instanceof HTMLTableElement)) throw new TypeError('Illegal invocation'); return htmlChildTag(this, 'caption'); },
            set(v) {
                if (!(this instanceof HTMLTableElement)) throw new TypeError('Illegal invocation');
                if (v !== null && !(v instanceof HTMLTableCaptionElement)) throw new TypeError('Expected HTMLTableCaptionElement or null');
                const old = htmlChildTag(this, 'caption'); if (old) old.remove();
                if (v) this.insertBefore(v, this.firstChild);
            }
        },
        tHead: {
            enumerable: true, configurable: true,
            get() { if (!(this instanceof HTMLTableElement)) throw new TypeError('Illegal invocation'); return htmlChildTag(this, 'thead'); },
            set(v) {
                if (!(this instanceof HTMLTableElement)) throw new TypeError('Illegal invocation');
                if (v !== null && (!(v instanceof HTMLTableSectionElement) || v.localName !== 'thead')) throw new TypeError('Expected thead or null');
                const old = htmlChildTag(this, 'thead'); if (old) old.remove();
                if (v) {
                    let ref = this.firstElementChild;
                    while (ref && (ref.localName === 'caption' || ref.localName === 'colgroup')) ref = ref.nextElementSibling;
                    this.insertBefore(v, ref);
                }
            }
        },
        tFoot: {
            enumerable: true, configurable: true,
            get() { if (!(this instanceof HTMLTableElement)) throw new TypeError('Illegal invocation'); return htmlChildTag(this, 'tfoot'); },
            set(v) {
                if (!(this instanceof HTMLTableElement)) throw new TypeError('Illegal invocation');
                if (v !== null && (!(v instanceof HTMLTableSectionElement) || v.localName !== 'tfoot')) throw new TypeError('Expected tfoot or null');
                const old = htmlChildTag(this, 'tfoot'); if (old) old.remove();
                if (v) this.appendChild(v);
            }
        },
        tBodies: {
            enumerable: true, configurable: true,
            get() { if (!(this instanceof HTMLTableElement)) throw new TypeError('Illegal invocation'); return makeStaticCollection(htmlChildrenMatching(this, t => t === 'tbody')); }
        },
        rows: {
            enumerable: true, configurable: true,
            get() { if (!(this instanceof HTMLTableElement)) throw new TypeError('Illegal invocation'); return makeStaticCollection(tableRowsList(this)); }
        },
        createCaption: { enumerable: true, configurable: true, writable: true, value() {
            let c = htmlChildTag(this, 'caption');
            if (!c) { c = this.ownerDocument.createElement('caption'); this.insertBefore(c, this.firstChild); }
            return c;
        }},
        deleteCaption: { enumerable: true, configurable: true, writable: true, value() {
            const c = htmlChildTag(this, 'caption'); if (c) c.remove();
        }},
        createTHead: { enumerable: true, configurable: true, writable: true, value() {
            let h = htmlChildTag(this, 'thead');
            if (!h) { h = this.ownerDocument.createElement('thead'); this.tHead = h; }
            return h;
        }},
        deleteTHead: { enumerable: true, configurable: true, writable: true, value() {
            const h = htmlChildTag(this, 'thead'); if (h) h.remove();
        }},
        createTFoot: { enumerable: true, configurable: true, writable: true, value() {
            let f = htmlChildTag(this, 'tfoot');
            if (!f) { f = this.ownerDocument.createElement('tfoot'); this.appendChild(f); }
            return f;
        }},
        deleteTFoot: { enumerable: true, configurable: true, writable: true, value() {
            const f = htmlChildTag(this, 'tfoot'); if (f) f.remove();
        }},
        createTBody: { enumerable: true, configurable: true, writable: true, value() {
            const b = this.ownerDocument.createElement('tbody');
            const bodies = htmlChildrenMatching(this, t => t === 'tbody');
            if (bodies.length) bodies[bodies.length - 1].after(b);
            else this.appendChild(b);
            return b;
        }},
        insertRow: { enumerable: true, configurable: true, writable: true, value(index = -1) {
            const rows = tableRowsList(this);
            const idx = Math.trunc(Number(index));
            if (idx < -1 || idx > rows.length) throw new DOMException('Index out of range', 'IndexSizeError');
            const tr = this.ownerDocument.createElement('tr');
            if (!rows.length) {
                const bodies = htmlChildrenMatching(this, t => t === 'tbody');
                const target = bodies.length ? bodies[bodies.length - 1] : this.appendChild(this.ownerDocument.createElement('tbody'));
                target.appendChild(tr);
            } else if (idx === -1 || idx === rows.length) {
                rows[rows.length - 1].parentNode.appendChild(tr);
            } else {
                rows[idx].parentNode.insertBefore(tr, rows[idx]);
            }
            return tr;
        }},
        deleteRow: { enumerable: true, configurable: true, writable: true, value(index) {
            const rows = tableRowsList(this);
            let idx = Math.trunc(Number(index));
            if (idx === -1) idx = rows.length - 1;
            if (idx < 0 || idx >= rows.length) throw new DOMException('Index out of range', 'IndexSizeError');
            rows[idx].remove();
        }}
    });
    Object.defineProperties(HTMLTableSectionElement.prototype, {
        rows: {
            enumerable: true, configurable: true,
            get() { if (!(this instanceof HTMLTableSectionElement)) throw new TypeError('Illegal invocation'); return makeStaticCollection(htmlChildrenMatching(this, t => t === 'tr')); }
        },
        insertRow: { enumerable: true, configurable: true, writable: true, value(index = -1) {
            const rows = htmlChildrenMatching(this, t => t === 'tr');
            const idx = Math.trunc(Number(index));
            if (idx < -1 || idx > rows.length) throw new DOMException('Index out of range', 'IndexSizeError');
            const tr = this.ownerDocument.createElement('tr');
            if (idx === -1 || idx === rows.length) this.appendChild(tr);
            else this.insertBefore(tr, rows[idx]);
            return tr;
        }},
        deleteRow: { enumerable: true, configurable: true, writable: true, value(index) {
            const rows = htmlChildrenMatching(this, t => t === 'tr');
            let idx = Math.trunc(Number(index));
            if (idx === -1) idx = rows.length - 1;
            if (idx < 0 || idx >= rows.length) throw new DOMException('Index out of range', 'IndexSizeError');
            rows[idx].remove();
        }}
    });
    Object.defineProperties(HTMLTableRowElement.prototype, {
        cells: {
            enumerable: true, configurable: true,
            get() { if (!(this instanceof HTMLTableRowElement)) throw new TypeError('Illegal invocation'); return makeStaticCollection(htmlChildrenMatching(this, t => t === 'td' || t === 'th')); }
        },
        rowIndex: {
            enumerable: true, configurable: true,
            get() {
                if (!(this instanceof HTMLTableRowElement)) throw new TypeError('Illegal invocation');
                const p = this.parentNode;
                const table = p instanceof HTMLTableElement ? p : (p instanceof HTMLTableSectionElement && p.parentNode instanceof HTMLTableElement ? p.parentNode : null);
                return table ? tableRowsList(table).indexOf(this) : -1;
            }
        },
        sectionRowIndex: {
            enumerable: true, configurable: true,
            get() {
                if (!(this instanceof HTMLTableRowElement)) throw new TypeError('Illegal invocation');
                const p = this.parentNode;
                if (!(p instanceof HTMLTableElement || p instanceof HTMLTableSectionElement)) return -1;
                return htmlChildrenMatching(p, t => t === 'tr').indexOf(this);
            }
        },
        insertCell: { enumerable: true, configurable: true, writable: true, value(index = -1) {
            const cells = htmlChildrenMatching(this, t => t === 'td' || t === 'th');
            const idx = Math.trunc(Number(index));
            if (idx < -1 || idx > cells.length) throw new DOMException('Index out of range', 'IndexSizeError');
            const td = this.ownerDocument.createElement('td');
            if (idx === -1 || idx === cells.length) this.appendChild(td);
            else this.insertBefore(td, cells[idx]);
            return td;
        }},
        deleteCell: { enumerable: true, configurable: true, writable: true, value(index) {
            const cells = htmlChildrenMatching(this, t => t === 'td' || t === 'th');
            let idx = Math.trunc(Number(index));
            if (idx === -1) idx = cells.length - 1;
            if (idx < 0 || idx >= cells.length) throw new DOMException('Index out of range', 'IndexSizeError');
            cells[idx].remove();
        }}
    });
    Object.defineProperty(HTMLTableCellElement.prototype, 'cellIndex', {
        enumerable: true, configurable: true,
        get() {
            if (!(this instanceof HTMLTableCellElement)) throw new TypeError('Illegal invocation');
            const p = this.parentNode;
            return p instanceof HTMLTableRowElement ? htmlChildrenMatching(p, t => t === 'td' || t === 'th').indexOf(this) : -1;
        }
    });
    })();
    Object.defineProperty(HTMLImageElement.prototype, 'decode', {
        enumerable: true, configurable: true, writable: true,
        value: ({decode() {
            if (!(this instanceof HTMLImageElement)) return Promise.reject(new TypeError('Illegal invocation'));
            if (this.complete) {
                if (this.naturalWidth > 0 || this.naturalHeight > 0) return Promise.resolve();
                return Promise.reject(new DOMException('The source image cannot be decoded.', 'EncodingError'));
            }
            return new Promise((resolve, reject) => {
                const onLoad = () => {
                    this.removeEventListener('error', onError);
                    resolve();
                };
                const onError = () => {
                    this.removeEventListener('load', onLoad);
                    reject(new DOMException('The source image cannot be decoded.', 'EncodingError'));
                };
                this.addEventListener('load', onLoad, { once: true });
                this.addEventListener('error', onError, { once: true });
            });
        }}).decode
    });
    for (const ctor of [Node, Document, DocumentFragment, Element, HTMLElement, SVGElement, MathMLElement,
        TextTrack, TextTrackList, TrackEvent, HTMLTrackElement, HTMLMediaElement, HTMLAudioElement, HTMLVideoElement, HTMLPictureElement, HTMLSourceElement, HTMLBRElement, HTMLOutputElement, HTMLLIElement, HTMLHeadingElement, HTMLStyleElement, HTMLMetaElement, HTMLScriptElement, HTMLTemplateElement, HTMLImageElement, HTMLIFrameElement, HTMLEmbedElement, HTMLObjectElement, HTMLLinkElement, HTMLAnchorElement, HTMLAreaElement, HTMLBaseElement, HTMLHtmlElement, HTMLHeadElement, HTMLTitleElement, HTMLSpanElement, HTMLParagraphElement, HTMLPreElement, HTMLUListElement, HTMLOListElement, HTMLDListElement, HTMLHRElement, HTMLQuoteElement, HTMLTimeElement, HTMLDataElement, HTMLModElement, HTMLMeterElement, HTMLMenuElement, HTMLDataListElement, HTMLLegendElement, HTMLTableElement, HTMLTableSectionElement, HTMLTableRowElement, HTMLTableCellElement, HTMLTableCaptionElement, HTMLTableColElement, HTMLMapElement, HTMLDetailsElement, HTMLDivElement, CharacterData, Text, Comment, ProcessingInstruction, DocumentType])
        Object.defineProperty(ctor.prototype, Symbol.toStringTag, { value: ctor.name, configurable: true });
    const helpersObj = { DOMException, QuotaExceededError, mutationRecord: row => new MutationRecord(recordKey, row), installHandler, setContentHandler, contentHandlers, bodyContentHandlers, nativeUIObserved, native, eventTargetClass: EventTarget,
        validateRanges(value) { if ([...value].length) throw new DOMException('StaticRange is not implemented','NotSupportedError'); }, windowRecords, ownRecords, removeRecord, setAbortHooks(hooks) { abortHooks = hooks; },
        observeListeners(target, observer) { hasListenerObservers = true; listenerObservers.set(target, observer); },
        listenerCount(target, types) { const registry=records(target); return types.reduce((n,type)=>n+(registry[type]?.length||0),0); },
        namedGroup, formElements, formLength(form){return collectionRead(form,7,null,-1);}, collection, collectionRoot, setActivationHooks(hooks){this.activation=hooks;},
        setEventParent(target,parent){(eventParents??=new WeakMap()).set(target,parent);},
        dispatchTrackEvent(list, type, track) {
            const event = track === null ? new Event(type) : new TrackEvent(type,{track});
            return targetDispatch(list,event,true,true);
        },
        dispatchDatabaseEvent(target,event){return targetDispatch(target,event,true,true);},
        dispatchActivation(target,event,checkpoints=false){return native.dispatch(target,event,true,checkpoints);}
    };
    return helpersObj;
})
