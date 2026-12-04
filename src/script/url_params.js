/* Aster | URLSearchParams Web IDL iterable and record conversion | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((create, at, append, scalar) => {
    const apply = Reflect.apply;
    const iterator = Symbol.iterator;
    const objectKeys = Reflect.ownKeys;
    const descriptor = Object.getOwnPropertyDescriptor;
    const define = Object.defineProperty;
    const iteratorPrototype = Object.getPrototypeOf(Object.getPrototypeOf([][iterator]()));
    const iteratorStates = new WeakMap();
    const proto = Object.create(iteratorPrototype);
    define(proto, Symbol.toStringTag, {value: "URLSearchParams Iterator", configurable: true});
    define(proto, "next", {configurable: true, enumerable: true, writable: true, value: function next() {
        const state = iteratorStates.get(this);
        if (!state) throw new TypeError("URLSearchParams iterator required");
        const pair = state.list && at(state.list, state.index);
        if (!pair) {
            state.list = null;
            return {value: undefined, done: true};
        }
        ++state.index;
        return {value: state.kind === 2 ? pair : pair[state.kind], done: false};
    }});
    function iterate(list, kind) {
        at(list, -1);
        const it = Object.create(proto);
        iteratorStates.set(it, {list, index: 0, kind});
        return it;
    }
    class URLSearchParams {
        constructor(init = "") {
            if (init === null || (typeof init !== "object" && typeof init !== "function"))
                return create(new.target.prototype, init);
            const result = create(new.target.prototype, "");
            const method = init[iterator];
            if (method !== undefined && method !== null) {
                if (typeof method !== "function") throw new TypeError("Expected iterable");
                for (const entry of {[iterator]: () => apply(method, init, [])}) {
                    if (entry === null || (typeof entry !== "object" && typeof entry !== "function"))
                        throw new TypeError("Expected a pair");
                    const fields = [];
                    for (const field of entry) fields.push(scalar(field));
                    if (fields.length !== 2) throw new TypeError("Expected two fields");
                    append(result, fields[0], fields[1]);
                }
            } else {
                // Record conversion collapses keys that map to the same scalar value string.
                const record = new Map();
                for (const key of objectKeys(init)) {
                    if (descriptor(init, key)?.enumerable) record.set(scalar(key), scalar(init[key]));
                }
                for (const [name, value] of record) append(result, name, value);
            }
            return result;
        }
        entries() { return iterate(this, 2); }
        keys() { return iterate(this, 0); }
        values() { return iterate(this, 1); }
        forEach(callback) {
            at(this, -1);
            if (typeof callback !== "function") throw new TypeError("Expected callback");
            for (let i = 0, pair; (pair = at(this, i)); ++i)
                apply(callback, arguments[1], [pair[1], pair[0], this]);
        }
    }
    for (const key of ["entries","keys","values","forEach"])
        define(URLSearchParams.prototype, key, {enumerable:true});
    define(URLSearchParams.prototype, iterator, {value:URLSearchParams.prototype.entries, configurable:true, writable:true});
    return URLSearchParams;
})
