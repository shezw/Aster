/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(native => {
    'use strict';
    const Uint8 = Uint8Array, Buffer = ArrayBuffer, isView = Buffer.isView;
    const freeze = Object.freeze, define = Object.defineProperty, PromiseClass = Promise;
    const snapshot = value => {
        for (const f of value.fields) {
            if (f.data instanceof Buffer) value.values[f.name] = f.data = new Uint8(f.data);
            freeze(f);
        }
        freeze(value.fields); freeze(value.values); return freeze(value);
    };
    const info = value => snapshot({...value, kind: kinds[value.kind] || 'custom'});
    /* DEVICE_BINDINGS */
    class Device {
        #handle;
        constructor(handle) {
            this.#handle = handle;
            const identity = info(handle.info);
            define(this, 'info', {value: identity, enumerable: true});
            define(this, 'name', {value: identity.name, enumerable: true});
            define(this, 'kind', {value: identity.kind, enumerable: true});
            for (const [bit, operation, name, args, result] of methods(this.kind)) {
                const mask = 1n << BigInt(bit);
                if (identity.syncMethods & mask) define(this, name + 'Sync', {value: (...input) => result(this.#invoke(8, operation, args(...input)))});
                if (identity.asyncMethods & mask) define(this, name, {value: (...input) => {
                    try {
                        const request = this.#invoke(3, operation, args(...input));
                        const promise = request.promise.then(result);
                        define(promise, 'cancel', {value: () => native(6, request.id)});
                        return promise;
                    } catch (error) {
                        const promise = PromiseClass.reject(error);
                        define(promise, 'cancel', {value: () => false});
                        return promise;
                    }
                }});
            }
        }
        get state() { return snapshot(native(7, this.#handle)); }
        #invoke(mode, operation, options) {
            const bytes = options.data === undefined ? new Uint8(0) : options.data;
            const data = isView(bytes) ? bytes : bytes instanceof Buffer ? new Uint8(bytes) : null;
            if (!data) throw new TypeError('Device data must be an ArrayBuffer or view');
            return native(mode, this.#handle, operation, options.selector ?? 0, options.value ?? 0,
                data.buffer, options.capacity ?? 0, options.timeout ?? 0, data.byteOffset, data.byteLength);
        }
        subscribe(event, listener, {capacity = 256, slots = 4} = {}) {
            if (typeof listener !== 'function') throw new TypeError('Device listener must be a function');
            const state = event === 'statechange';
            const code = state ? 6 : (events[this.kind] || {})[event];
            if (!Number.isInteger(code)) throw new TypeError('Unsupported device event: ' + event);
            const id = native(4, this.#handle, code,
                result => listener(state ? snapshot(result) : {value: result.value, data: new Uint8(result.data), timestamp: result.timestamp}), capacity, slots);
            return () => native(5, id);
        }
        close() { native(2, this.#handle); }
    }
    const device = freeze({apiVersion: 3,
        list: () => native(0).map(info),
        open(name) { return new Device(native(1, String(name))); },
        errors: freeze({INVALID: 2, NOMEM: 3, IO: 4, NOT_FOUND: 5, UNSUPPORTED: 7,
            DENIED: 8, CLOSED: 9, BUSY: 10, LIMIT: 11, CANCELLED: 12, TIMEOUT: 13})});
    const root={};define(root,'device',{value:device,enumerable:true});
    define(globalThis, 'aster', {value: root, enumerable: true});
})
