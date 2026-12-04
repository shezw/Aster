/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((nodeState, access, registerProperties, escapeIdentifier, computedAccess, supportsNative) => {
    'use strict';
    // A global WeakMap value retaining its key through node.style forms an
    // ephemeron cycle this QuickJS version cannot collect. Stamp private state
    // on the proxy itself: it is traced normally and supplies an unforgeable
    // receiver brand without a per-access native WeakMap/WeakSet call.
    class StyleState extends class { constructor(object) { return object; } } {
        #data;
        constructor(object,data) { super(object); this.#data=data; }
        static get(object) { return object.#data; }
    }
    const state=StyleState.get;
    const string = value => { if (typeof value === 'symbol') throw new TypeError('Symbol is not a DOMString'); return String(value); };
    const nullable = value => value === null ? '' : string(value);
    const read = (data,op,key,value,priority) => {
        if (data.ruleAccess) return data.ruleAccess(data.node,op,key,value,priority);
        if (!data.computed) return access(data.node,op,key,value,priority);
        if (op===1) {
            const i=key, length=computedAccess(data.node,0,data.pseudo);
            if (i>=length) return '';
            return i<longhands.length ? longhands[i] : computedAccess(data.node,1,data.pseudo,i-longhands.length);
        }
        return computedAccess(data.node,op,data.pseudo,key);
    };
    const writable = data => { if (data.computed) throw new DOMException('Computed style is read-only','NoModificationAllowedError'); };
    const index = key => typeof key === 'string' && /^(0|[1-9][0-9]*)$/.test(key) && Number(key) < 4294967295 ? Number(key) : -1;
    class CSSStyleDeclaration {
        constructor() { throw new TypeError('Illegal constructor'); }
        get cssText() { return read(state(this), 4); }
        set cssText(value) { const data = state(this); value=string(value); writable(data); read(data, 7, value); }
        get length() { return read(state(this), 0); }
        get parentRule() { const d=state(this); return d.ruleAccess ? d.node : null; }
        item(i) {
            const data = state(this); if (!arguments.length) throw new TypeError('Index required');
            return read(data, 1, (+i) >>> 0);
        }
        getPropertyValue(name) {
            const data = state(this); if (!arguments.length) throw new TypeError('Property required');
            return read(data, 2, string(name));
        }
        getPropertyPriority(name) {
            const data = state(this); if (!arguments.length) throw new TypeError('Property required');
            return read(data, 3, string(name));
        }
        setProperty(name, value, priority = '') {
            const data = state(this); if (arguments.length < 2) throw new TypeError('Property and value required');
            name = string(name); value = nullable(value); priority = nullable(priority);
            writable(data);
            // CSSOM removes an empty value before inspecting the priority.
            if (!value) { read(data, 5, name, '', false); return; }
            if (priority && !/^important$/i.test(priority)) return;
            read(data, 5, name, value, !!priority);
        }
        removeProperty(name) {
            const data = state(this); if (!arguments.length) throw new TypeError('Property required');
            name=string(name); writable(data); return read(data, 6, name);
        }
        *[Symbol.iterator]() { state(this); for (let i = 0; i < this.length; i++) yield this.item(i); }
    }
    class CSSStyleProperties extends CSSStyleDeclaration {
        get cssFloat() { return read(state(this), 2, 'float'); }
        set cssFloat(value) { const data=state(this); value=nullable(value); writable(data); read(data, 5, 'float', value, false); }
    }
    for (const prototype of [CSSStyleDeclaration.prototype,CSSStyleProperties.prototype])
        for (const key of Object.getOwnPropertyNames(prototype)) if (key !== 'constructor')
            Object.defineProperty(prototype,key,{enumerable:true});
    const longhands = registerProperties(CSSStyleProperties.prototype, name => ({
        get() { return read(state(this), 2, name); },
        set(value) { const data = state(this); value=nullable(value); writable(data); read(data, 5, name, value, false); }
    })).sort();
    function createStyle(node,computed=false,pseudo=false,ruleAccess) {
        const data={node,computed,pseudo,ruleAccess},target=Object.create(CSSStyleProperties.prototype);
        const length = () => read(data,0), item = i => read(data,1,i);
        const proxy = new Proxy(target, {
            get(t, key, receiver) { const i = index(key); return i >= 0 ? (i < length() ? item(i) : undefined) : Reflect.get(t, key, receiver); },
            has(t, key) { const i = index(key); return i >= 0 ? i < length() : Reflect.has(t, key); },
            ownKeys(t) { const keys = []; for (let i = 0, n = length(); i < n; i++) keys.push(String(i)); return keys.concat(Reflect.ownKeys(t)); },
            getOwnPropertyDescriptor(t, key) {
                const i = index(key); return i >= 0 && i < length() ? { value: item(i), writable: false, enumerable: true, configurable: true } : Reflect.getOwnPropertyDescriptor(t, key);
            },
            set(t, key, value, receiver) { return index(key) >= 0 ? false : Reflect.set(t, key, value, receiver); },
            defineProperty(t, key, descriptor) { return index(key) >= 0 ? false : Reflect.defineProperty(t, key, descriptor); },
            deleteProperty(t, key) { const i = index(key); return i >= 0 && i < length() ? false : Reflect.deleteProperty(t, key); },
            preventExtensions() { return false; }
        });
        new StyleState(proxy,data); return proxy;
    }
    for (const proto of [HTMLElement.prototype, SVGElement.prototype, MathMLElement.prototype])
        Object.defineProperty(proto, 'style', { configurable: true, enumerable: true, get() {
            if (!(this instanceof HTMLElement || this instanceof SVGElement || this instanceof MathMLElement)) throw new TypeError('Element required');
            const slots = nodeState(this); if (slots[3]) return slots[3];
            return slots[3] = createStyle(this);
        }, set(value) { this.style.cssText = value; } });
    Object.defineProperty(CSSStyleDeclaration.prototype, Symbol.toStringTag, { value: 'CSSStyleDeclaration', configurable: true });
    Object.defineProperty(CSSStyleProperties.prototype, Symbol.toStringTag, { value: 'CSSStyleProperties', configurable: true });
    Object.defineProperty(globalThis, 'CSSStyleDeclaration', { value: CSSStyleDeclaration, configurable: true, writable: true });
    Object.defineProperty(globalThis, 'CSSStyleProperties', { value: CSSStyleProperties, configurable: true, writable: true });
    Object.defineProperty(globalThis,'getComputedStyle',{configurable:true,writable:true,enumerable:true,value:function getComputedStyle(element,pseudo=null) {
        if (!arguments.length) throw new TypeError('Element required');
        computedAccess(element,8,false);
        if (pseudo!==null) pseudo=string(pseudo);
        return createStyle(element,true,computedAccess(element,8,pseudo));
    }});
    const CSS = {
        escape(value) { if (!arguments.length) throw new TypeError('Identifier required'); return escapeIdentifier(string(value)); },
        supports(property) {
            if (!arguments.length) throw new TypeError('Condition required');
            property=string(property);
            return arguments.length<2 ? supportsNative(property) : supportsNative(property,string(arguments[1]));
        }
    };
    Object.defineProperty(CSS, Symbol.toStringTag, { value: 'CSS', configurable: true });
    Object.defineProperty(globalThis, 'CSS', { value: CSS, configurable: true, writable: true });
    return (rule,ruleAccess) => createStyle(rule,false,false,ruleAccess);
})
