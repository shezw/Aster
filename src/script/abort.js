/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(helpers => {
    'use strict';
    const Target = EventTarget, EventClass = Event, Exception = DOMException;
    const timer = setTimeout, cancelTimer = clearTimeout, clock = performance.now.bind(performance);
    const token = {}, cleanup = new FinalizationRegistry(callback => callback());
    let state;
    function refresh(signal) {
        const data=state(signal), active=!data.aborted && (data.algorithms.size>0 || data.retained.size>0 || helpers.listenerCount(signal,['abort'])>0);
        if(data.timerAnchor)data.timerAnchor.signal=active?signal:null;
        for(const ref of data.sources){const source=ref.deref();if(source){const set=state(source).retained;active?set.add(signal):set.delete(signal);refresh(source);}}
    }
    function run(signal) {
        const data = state(signal);
        for (const callback of [...data.algorithms]) if (data.algorithms.has(callback)) callback();
        data.algorithms.clear();
        for (const stop of data.detach) stop();
        data.detach.length = 0; refresh(signal);
        helpers.dispatchActivation(signal, new EventClass('abort'));
    }
    function abort(signal, reason) {
        const data = state(signal); if (data.aborted) return;
        data.aborted = true; data.reason = reason === undefined ? new Exception('The operation was aborted', 'AbortError') : reason;
        const dependents = [];
        for (const ref of data.dependents) {
            const child = ref.deref(); if (!child) { data.dependents.delete(ref); continue; }
            const next = state(child);
            if (!next.aborted) { next.aborted = true; next.reason = data.reason; dependents.push(child); }
        }
        data.dependents.clear(); data.retained.clear(); run(signal);
        for (const child of dependents) run(child);
    }
    function subscribe(signal, callback) {
        const data = state(signal);
        if (!data.aborted) data.algorithms.add(callback);refresh(signal);
        const ref=new WeakRef(signal);
        return () => {const live=ref.deref();if(live){state(live).algorithms.delete(callback);refresh(live);}};
    }
    class AbortSignal extends Target {
        #data;
        static { state = value => value.#data; }
        constructor(key) {
            if (key !== token) throw new TypeError('Illegal constructor');
            super(); this.#data = {aborted: false, reason: undefined, algorithms: new Set(),
                dependent: false, sources: new Set(), dependents: new Set(), retained:new Set(), detach: []};
            helpers.observeListeners(this,refresh);
        }
        get aborted() { return state(this).aborted; }
        get reason() { return state(this).reason; }
        throwIfAborted() { const data = state(this); if (data.aborted) throw data.reason; }
        static abort(reason) { const signal = new AbortSignal(token); abort(signal, reason); return signal; }
        static timeout(milliseconds) {
            if (!arguments.length) throw new TypeError('Timeout required');
            const n = +milliseconds;
            if (!Number.isFinite(n) || n < 0 || n >= 2 ** 64) throw new TypeError('Timeout is outside unsigned long long range');
            const signal = new AbortSignal(token), due = clock() + Math.trunc(n);
            const ref=new WeakRef(signal), anchor={signal:null};state(signal).timerAnchor=anchor;
            let id;
            const stop=()=>{cancelTimer(id);anchor.signal=null;};
            const fire=()=>{
                const live=anchor.signal||ref.deref();if(!live)return;
                const left=due-clock();
                if(left>0)id=timer(fire,Math.min(left,2147483647));
                else abort(live,new Exception('The operation timed out','TimeoutError'));
            };
            id=timer(fire,Math.min(Math.trunc(n),2147483647));
            state(signal).detach.push(stop);cleanup.register(signal,stop);
            return signal;
        }
        static any(signals) {
            if (!arguments.length) throw new TypeError('Signals required');
            const items = [...signals]; for (const signal of items) state(signal);
            const result = new AbortSignal(token), data = state(result); data.dependent = true;
            for (const signal of items) if (state(signal).aborted) { abort(result, state(signal).reason); return result; }
            const sources = new Set();
            for (const signal of items) {
                const input = state(signal);
                if (!input.dependent) sources.add(signal);
                else for (const ref of input.sources) { const source = ref.deref(); if (source) sources.add(source); }
            }
            for (const source of sources) {
                const sourceData = state(source), ref = new WeakRef(result);
                sourceData.dependents.add(ref); data.sources.add(new WeakRef(source));
                const sourceRef = new WeakRef(source);
                const stop = () => { const live = sourceRef.deref(); if (live) state(live).dependents.delete(ref); };
                cleanup.register(result, stop); data.detach.push(stop);
            }
            return result;
        }
    }
    class AbortController {
        #signal = new AbortSignal(token);
        get signal() { return this.#signal; }
        abort(reason) { abort(this.#signal, reason); }
    }
    helpers.installHandler(AbortSignal.prototype, 'abort');
    for (const value of [AbortController, AbortSignal]) {
        Object.defineProperty(value.prototype, Symbol.toStringTag, {value: value.name, configurable: true});
        Object.defineProperty(globalThis, value.name, {value, configurable: true, writable: true});
    }
    const hooks = {state, subscribe}; helpers.setAbortHooks(hooks); return hooks;
})
