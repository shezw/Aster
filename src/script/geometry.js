/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((scrollControl, checkVis) => {
    'use strict';
    const PromiseConstructor = Promise;
    const dictionary = value => {
        if (value == null) value = {};
        if (typeof value !== 'object' && typeof value !== 'function') throw new TypeError('DOMRectInit dictionary required');
        const height = value.height, h = height === undefined ? 0 : +height;
        const width = value.width, w = width === undefined ? 0 : +width;
        const x = value.x, a = x === undefined ? 0 : +x;
        const y = value.y, b = y === undefined ? 0 : +y;
        return [a, b, w, h];
    };
    const PointCtor = DOMPoint, RectCtor = DOMRect, pointToJSON = DOMPointReadOnly.prototype.toJSON;
    const quadSlots = new WeakMap();
    const quadState = o => { const v = quadSlots.get(o); if (!v) throw new TypeError('Illegal DOMQuad receiver'); return v; };
    class DOMQuad {
        constructor(p1 = {}, p2 = {}, p3 = {}, p4 = {}) {
            quadSlots.set(this, [PointCtor.fromPoint(p1), PointCtor.fromPoint(p2), PointCtor.fromPoint(p3), PointCtor.fromPoint(p4)]);
        }
        static fromRect(other = {}) {
            const [x, y, w, h] = dictionary(other);
            return new DOMQuad({x, y}, {x: x + w, y}, {x: x + w, y: y + h}, {x, y: y + h});
        }
        static fromQuad(other = {}) {
            if (other == null) other = {};
            if (typeof other !== 'object' && typeof other !== 'function') throw new TypeError('DOMQuadInit dictionary required');
            const p1 = PointCtor.fromPoint(other.p1);
            const p2 = PointCtor.fromPoint(other.p2);
            const p3 = PointCtor.fromPoint(other.p3);
            const p4 = PointCtor.fromPoint(other.p4);
            const q = Object.create(DOMQuad.prototype);
            quadSlots.set(q, [p1, p2, p3, p4]);
            return q;
        }
        get p1() { return quadState(this)[0]; }
        get p2() { return quadState(this)[1]; }
        get p3() { return quadState(this)[2]; }
        get p4() { return quadState(this)[3]; }
        getBounds() {
            const pts = quadState(this);
            const xs = pts.map(p => p.x), ys = pts.map(p => p.y);
            const left = Math.min(...xs), top = Math.min(...ys), right = Math.max(...xs), bottom = Math.max(...ys);
            return new RectCtor(left, top, right - left, bottom - top);
        }
        toJSON() {
            const [p1, p2, p3, p4] = quadState(this);
            return {p1: pointToJSON.call(p1), p2: pointToJSON.call(p2), p3: pointToJSON.call(p3), p4: pointToJSON.call(p4)};
        }
    }
    for (const key of Object.getOwnPropertyNames(DOMQuad.prototype))
        if (key !== 'constructor') Object.defineProperty(DOMQuad.prototype, key, {enumerable: true});
    for (const staticKey of ['fromRect', 'fromQuad'])
        Object.defineProperty(DOMQuad, staticKey, {enumerable: true});
    Object.defineProperty(DOMQuad.prototype, Symbol.toStringTag, {value: 'DOMQuad', configurable: true});
    Object.defineProperty(globalThis, 'DOMQuad', {value: DOMQuad, writable: true, configurable: true});

    Object.defineProperty(Element.prototype, 'checkVisibility', {
        configurable: true, writable: true, enumerable: true,
        value: function checkVisibility(options = {}) {
            if (options != null && typeof options !== 'object' && typeof options !== 'function')
                throw new TypeError('CheckVisibilityOptions dictionary required');
            const o = options ?? {};
            const flags = ((o.checkOpacity || o.opacityProperty) ? 1 : 0) |
                ((o.checkVisibilityCSS || o.visibilityProperty) ? 2 : 0) |
                (o.contentVisibilityAuto ? 4 : 0);
            return checkVis(this, flags);
        }
    });

    const scrollBehaviors = ['auto', 'instant', 'smooth'], alignments = ['start', 'center', 'end', 'nearest'], containers = ['all', 'nearest'];
    function enumIndex(value, allowed, fallback) {
        if (value === undefined) return fallback;
        const text = `${value}`;
        for (let i = 0; i < allowed.length; i++) if (allowed[i] === text) return i;
        throw new TypeError('Invalid scroll option');
    }
    Object.defineProperty(Element.prototype, 'scrollIntoView', {
        configurable: true, enumerable: true, writable: true,
        value: ({scrollIntoView(arg = {}) {
            return new PromiseConstructor(resolve => {
                scrollControl(this, -1);
                let block = 0, inline = 3, nearest = 0, behavior = 0;
                if (arg != null && (typeof arg === 'object' || typeof arg === 'function')) {
                    behavior = enumIndex(arg.behavior, scrollBehaviors, 0);
                    block = enumIndex(arg.block, alignments, 0);
                    nearest = enumIndex(arg.container, containers, 0);
                    inline = enumIndex(arg.inline, alignments, 3);
                } else if (arg != null && !arg) block = 2;
                scrollControl(this, 2, block, inline, nearest, behavior, resolve);
            });
        }}).scrollIntoView
    });
    function scrollArguments(args) {
        if (args.length >= 2) return [+args[0], +args[1], 3, 0];
        let options = args[0]; if (options == null) options = {};
        if (typeof options !== 'object' && typeof options !== 'function') throw new TypeError('ScrollToOptions required');
        let behavior = options.behavior;
        if (behavior === undefined) behavior = 'auto';
        else { if (typeof behavior === 'symbol') throw new TypeError('Invalid scroll behavior'); behavior = String(behavior); }
        if (!['auto', 'instant', 'smooth'].includes(behavior)) throw new TypeError('Invalid scroll behavior');
        const left = options.left, x = left === undefined ? 0 : +left;
        const top = options.top, y = top === undefined ? 0 : +top;
        return [x, y, (left === undefined ? 0 : 1) | (top === undefined ? 0 : 2), behavior === 'smooth' ? 2 : behavior === 'instant' ? 1 : 0];
    }
    for (const windowTarget of [false, true]) for (const name of ['scroll', 'scrollTo', 'scrollBy']) {
        const method = {[name](...args) {
            let target = this;
            return new PromiseConstructor(resolve => {
                if (windowTarget) { if (target != null && target !== globalThis) throw new TypeError('Window required'); target = null; }
                else scrollControl(target, -1);
                const [x, y, mask, behavior] = scrollArguments(args);
                scrollControl(target, name === 'scrollBy' ? 1 : 0, x, y, mask, behavior, resolve);
            });
        }}[name];
        Object.defineProperty(windowTarget ? globalThis : Element.prototype, name, {configurable: true, enumerable: true, writable: true, value: method});
    }
    return function shadowRootSequence(value, check) {
        if (value === null || (typeof value !== 'object' && typeof value !== 'function'))
            throw new TypeError('Expected a sequence of ShadowRoot objects');
        const roots = [];
        for (const root of value) { check(root); roots[roots.length] = root; }
        return roots;
    };
})
