/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function namedFixture(run){const root=document.createElement('div');document.body.appendChild(root);try{run(root);}finally{root.remove();}}
test(()=>{assert_true(window instanceof Window);assert_true(window instanceof EventTarget);assert_equals(Object.getPrototypeOf(window),Window.prototype);assert_equals(Object.prototype.toString.call(window),'[object Window]');assert_throws_js(TypeError,()=>new Window());},'Window prototype and illegal constructor');
test(()=>namedFixture(root=>{const e=document.createElement('div');e.id='asterNamedOne';root.appendChild(e);assert_equals(window.asterNamedOne,e);assert_equals(asterNamedOne,e);assert_true('asterNamedOne' in window);e.id='asterNamedTwo';assert_equals(window.asterNamedOne,undefined);assert_equals(window.asterNamedTwo,e);e.remove();assert_equals(window.asterNamedTwo,undefined);}), 'connected ID names follow rename and removal');
test(()=>namedFixture(root=>{for(const tag of ['form','img','object','embed']){const e=document.createElement(tag);e.setAttribute('name','asterNamedTag');root.appendChild(e);assert_equals(window.asterNamedTag,e);e.remove();}for(const tag of ['div','input','select','a']){const e=document.createElement(tag);e.setAttribute('name','asterNamedTag');root.appendChild(e);assert_equals(window.asterNamedTag,undefined);e.remove();}}),'only named form image object and embed elements participate');
test(()=>namedFixture(root=>{const e=document.createElementNS('http://www.w3.org/2000/svg','svg');e.id='asterNamedSvg';root.appendChild(e);assert_equals(window.asterNamedSvg,e);const template=document.createElement('template');template.innerHTML='<div id="asterNamedHidden"></div>';root.appendChild(template);assert_equals(window.asterNamedHidden,undefined);const other=document.implementation.createHTMLDocument();other.body.innerHTML='<div id="asterNamedOther"></div>';assert_equals(window.asterNamedOther,undefined);}), 'SVG IDs participate and inert or other documents do not');
test(()=>namedFixture(root=>{root.innerHTML='<div id="asterNamedGroup" name="first"></div><form name="asterNamedGroup" id="second"></form>';const a=root.firstChild,b=root.lastChild,c=window.asterNamedGroup;assert_true(c instanceof HTMLCollection);assert_equals(c.length,2);assert_equals(c[0],a);assert_equals(c[1],b);assert_equals(c.namedItem('second'),b);assert_equals(c.namedItem('first'),a);b.remove();assert_equals(c.length,1);assert_equals(window.asterNamedGroup,a);a.remove();assert_equals(c.length,0);assert_equals(window.asterNamedGroup,undefined);}), 'duplicate names yield live collections in tree order');
test(()=>namedFixture(root=>{const e=document.createElement('form');e.id=e.name='asterNamedSame';root.appendChild(e);assert_equals(window.asterNamedSame,e);for(const name of ['document','Object','name','toString','addEventListener']){e.id=name;assert_not_equals(window[name],e);}}),'same node is not duplicated and existing globals take precedence');
test(()=>namedFixture(root=>{const e=document.createElement('div');e.id='asterNamedOverride';root.appendChild(e);window.asterNamedOverride=42;assert_equals(window.asterNamedOverride,42);assert_true(Object.prototype.hasOwnProperty.call(window,'asterNamedOverride'));delete window.asterNamedOverride;assert_equals(window.asterNamedOverride,e);Object.defineProperty(window,'asterNamedOverride',{value:'own',configurable:true});assert_equals(window.asterNamedOverride,'own');delete window.asterNamedOverride;assert_equals(window.asterNamedOverride,e);}), 'own assignments and definitions override names and deletion restores them');
test(()=>namedFixture(root=>{const e=document.createElement('div');e.id='asterNamedLexical';root.appendChild(e);const asterNamedLexical=9;assert_equals(asterNamedLexical,9);assert_equals(window.asterNamedLexical,e);const attr=e.getAttributeNode('id');attr.value='asterNamedViaAttr';assert_equals(window.asterNamedLexical,undefined);assert_equals(window.asterNamedViaAttr,e);}), 'lexical scope takes precedence and Attr mutation changes lookup');
test(()=>{assert_equals(window.asterMissingGlobal,undefined);assert_equals(typeof asterMissingGlobal,'undefined');assert_throws_js(ReferenceError,()=>asterMissingGlobal);Object.defineProperty(window,'asterMissingGlobal',{value:undefined,writable:true,configurable:true});assert_equals(asterMissingGlobal,undefined);delete window.asterMissingGlobal;assert_throws_js(ReferenceError,()=>asterMissingGlobal);assert_throws_js(ReferenceError,()=>{'use strict';asterMissingGlobal=1;});},'missing global binding throws while ordinary missing property is undefined');

test(() => {
    const frame = document.createElement('iframe');
    assert_true(frame instanceof HTMLIFrameElement);
    assert_true(frame instanceof HTMLElement);
    assert_false(document.body instanceof HTMLIFrameElement);
    assert_equals(frame.contentWindow, null);
    assert_equals(frame.contentDocument, null);
    assert_throws_js(TypeError, () => new HTMLIFrameElement());
}, 'detached iframe has its HTML interface and no child browsing context');

test(()=>{
    assert_true(performance instanceof Performance);
    assert_true(performance instanceof EventTarget);
    assert_throws_js(TypeError,()=>new Performance());
    performance.clearMarks();
    performance.clearMeasures();
    const older=performance.mark('repeat',{startTime:100});
    const later=performance.mark('repeat',{startTime:12});
    const equal=performance.mark('repeat',{startTime:100});
    assert_array_equals(performance.getEntriesByName('repeat'),[later,older,equal]);
    assert_equals(performance.measure('since','repeat').startTime,100);
    const result=performance.getEntriesByType('mark');
    performance.clearMarks('repeat');
    assert_array_equals(result,[later,older,equal]);
    assert_equals(performance.getEntriesByType('mark').length,0);
    assert_equals(result[0].startTime,12);
    assert_equals(performance.getEntriesByName('since','measure').length,1);
    performance.clearMeasures();
},'Timing entries retain stable time ordering, object identity and snapshots across clear');

test(()=>{
    performance.clearMarks();performance.clearMeasures();
    performance.mark('at',{startTime:14});
    let order=[];
    const detail={set:new Set([1,2])};detail.self=detail;
    const m=performance.measure('duration',{
        get detail(){order.push('detail');return detail;},
        get duration(){order.push('duration');return 4;},
        get end(){order.push('end');return 'at';},
        get start(){order.push('start');return undefined;}
    });
    assert_array_equals(order,['detail','duration','end','start']);
    assert_equals(m.startTime,10);
    assert_equals(m.duration,4);
    assert_equals(m.detail.self,m.detail);
    assert_true(m.detail.set!==detail.set && m.detail.set.has(2));
    assert_throws_js(TypeError,()=>performance.measure('bad',{start:0},'at'));
    assert_throws_js(TypeError,()=>performance.measure('bad',{duration:1}));
    assert_throws_js(TypeError,()=>performance.measure('bad',{start:1,duration:1,end:3}));
    assert_equals(performance.measure('empty',{},'at').duration,14);
    assert_equals(performance.measure('reverse',{start:10,end:2}).duration,-8);
    assert_equals(performance.getEntriesByName('bad').length,0);
    performance.clearMarks();performance.clearMeasures();
},'Timing options preserve conversion order, clone cyclic detail and validate measure bounds');

test(()=>{
    '123456789a'.match(/(1)(2)(3)(4)(5)(6)(7)(8)(9)(a)/);
    const groups=Array.from({length:9},(_,i)=>RegExp['$'+(i+1)]);
    assert_array_equals(groups,['1','2','3','4','5','6','7','8','9']);
    const match=/(東)(a)?/u.exec('x東y');
    match[1]='mutated';
    assert_equals(RegExp.$1,'東');
    assert_equals(RegExp.$2,'');
    /never/.test('missing');
    assert_equals(RegExp.$1,'東');
    /x/.test('x');
    assert_equals(RegExp.$1,'');
},'Numbered captures update only on success, survive result mutation and clear missing groups');

test(()=>{
    'ab水😀'.replace(/(.)/gu,'x');
    assert_equals(RegExp.$1,'😀');
    '123'.replace(/(Q)/g,'x');
    assert_equals(RegExp.$1,'😀');
    '12-'.replace(/(\d)|(-)/g,'x');
    assert_equals(RegExp.$1,'');
    assert_equals(RegExp.$2,'-');
    '123'.replace(/./g,'x');
    assert_equals(RegExp.$2,'');
    const re=/(a)/y;re.lastIndex=1;
    assert_equals('ba'.replace(re,'b'),'bb','sticky replacement matched at lastIndex=1');
    assert_equals(RegExp.$1,'a','sticky replacement capture at lastIndex=1');
},'String replacement fast path preserves final captures and failed or ungrouped match semantics');

test(() => {
    assert_equals(typeof navigator.pdfViewerEnabled, 'boolean');
    assert_false(navigator.javaEnabled());
    for (const [property, type] of [['plugins', PluginArray], ['mimeTypes', MimeTypeArray]]) {
        const list = navigator[property];
        assert_true(list instanceof type);
        assert_equals(navigator[property], list);
        assert_equals(Object.prototype.toString.call(list), '[object ' + type.name + ']');
        assert_equals(type.prototype[Symbol.iterator], Array.prototype.values);
        assert_array_equals([...list], Array.from({length: list.length}, (_, i) => list[i]));
        assert_throws_js(TypeError, () => new type());
        assert_throws_js(TypeError, () => list.item());
        assert_throws_js(TypeError, () => list.namedItem());
        assert_throws_js(TypeError, () => list.item.call(Object.create(type.prototype), 0));
        assert_throws_js(TypeError, () => Object.getOwnPropertyDescriptor(Navigator.prototype, property).get.call({}));
        let converted = '';
        assert_equals(list.item({valueOf() {converted += 'i'; return 500;}}), null);
        assert_equals(list.namedItem({toString() {converted += 'n'; return 'unknown-format';}}), null);
        assert_equals(converted, 'in');
        list.asterExtra = 1;
        assert_equals(list.asterExtra, 1);
        delete list.asterExtra;
        assert_equals(navigator.pdfViewerEnabled, list.length > 0);
    }
    assert_equals(navigator.plugins.refresh(), undefined);
    assert_throws_js(TypeError, () => MimeTypeArray.prototype.item.call(navigator.plugins, 0));
    assert_throws_js(TypeError, () => new Plugin());
    assert_throws_js(TypeError, () => new MimeType());
}, 'Navigator PDF capability exposes stable branded collections and Web IDL lookup semantics');


test(() => {
    for (const list of [navigator.plugins, navigator.mimeTypes]) {
        assert_false(Reflect.set(list, 500, 'invalid'), 'no indexed setter');
        assert_throws_js(TypeError, () => {'use strict'; list[500] = 1;});
        assert_equals(Function('list','list[500] = 1; return list[500]')(list), undefined);
        assert_false(Reflect.defineProperty(list, '501', {value: true}));
    }
}, 'Navigator collections reject definitions at unsupported indices');

test(() => {
    for (const list of [navigator.plugins, navigator.mimeTypes]) {
        Object.defineProperty(list, 'asterProperty', {value: 1, configurable: false});
        assert_false(Object.getOwnPropertyDescriptor(list, 'asterProperty').configurable, 'ordinary expando');
        assert_false(Reflect.deleteProperty(list, 'asterProperty'));
    }
}, 'Navigator collections respect ordinary named property descriptors');

test(() => {
    for (const list of [navigator.plugins, navigator.mimeTypes]) {
        assert_false(Reflect.preventExtensions(list), 'legacy platform object');
    }
}, 'Navigator collections remain extensible');
