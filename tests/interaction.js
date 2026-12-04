/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function fixture(html='<button id=a>One</button><button id=b>Two</button>'){
    document.documentElement.style.cssText='margin:0;padding:0';document.body.style.cssText='margin:0;padding:0';
    document.body.innerHTML=html;return [document.getElementById('a'),document.getElementById('b')];
}
for(const name of ['UIEvent','MouseEvent','PointerEvent','KeyboardEvent','FocusEvent','WheelEvent','CompositionEvent'])test(()=>{
    const C=globalThis[name],e=new C('custom',{bubbles:true,cancelable:true,composed:true});
    assert_true(e instanceof Event);assert_true(e instanceof UIEvent);assert_equals(e.type,'custom');
    assert_true(e.bubbles&&e.cancelable&&e.composed);assert_false(e.isTrusted);assert_equals(e.view,null);assert_equals(e.detail,0);
    assert_equals(Object.prototype.toString.call(e),'[object '+name+']');assert_throws_js(TypeError,()=>new C());
    e.preventDefault();assert_true(e.defaultPrevented);assert_throws_js(TypeError,()=>new C('x',3));
},name+' constructor, inheritance and base event flags');
test(()=>{
    const e=new PointerEvent('pointermove',{pointerId:42,pointerType:'touch',isPrimary:true,width:8,height:10,pressure:.5,clientX:12.5,clientY:24,button:-1,buttons:1,ctrlKey:true,modifierCapsLock:true});
    assert_true(e instanceof MouseEvent);assert_equals(e.pointerId,42);assert_equals(e.pointerType,'touch');assert_true(e.isPrimary);
    assert_equals(e.pressure,.5);assert_equals(e.width,8);assert_equals(e.height,10);assert_equals(e.x,12.5);assert_equals(e.y,24);assert_equals(e.button,-1);assert_equals(e.buttons,1);
    assert_true(e.getModifierState('Control'));assert_true(e.getModifierState('CapsLock'));assert_false(e.getModifierState('Shift'));
    assert_throws_js(TypeError,()=>new PointerEvent('x',{clientX:Infinity}));
    assert_equals(Object.getOwnPropertyDescriptor(MouseEvent.prototype,'clientX').set,undefined);
    assert_throws_js(TypeError,()=>Object.getOwnPropertyDescriptor(MouseEvent.prototype,'clientX').get.call({}));
},'Pointer coordinates, buttons, modifiers and readonly brands');
test(()=>{
    const e=new KeyboardEvent('keydown',{key:'中',code:'KeyA',location:2,repeat:true,shiftKey:true,isComposing:true});
    assert_equals(e.key,'中');assert_equals(e.code,'KeyA');assert_equals(e.location,2);assert_true(e.repeat&&e.isComposing&&e.getModifierState('Shift'));
    assert_equals(KeyboardEvent.DOM_KEY_LOCATION_NUMPAD,3);assert_equals(new WheelEvent('wheel',{deltaX:1.5,deltaY:20}).deltaY,20);
    assert_equals(WheelEvent.DOM_DELTA_PIXEL,0);assert_equals(new CompositionEvent('compositionupdate',{data:'组合'}).data,'组合');
},'Keyboard, wheel and composition data');
test(()=>{
    const order=[],options=new Proxy({altKey:1,clientX:12},{get(t,key){order.push(key);return t[key];}});
    new MouseEvent({toString(){order.push('type');return 'x';}},options);
    assert_equals(order.shift(),'type');
    const known=['bubbles','cancelable','composed','detail','view',
        'altKey','ctrlKey','metaKey','shiftKey','button','buttons','clientX','clientY','movementX','movementY','relatedTarget','screenX','screenY'];
    // Compare the common IDL members; engines also expose extension dictionaries.
    assert_array_equals(order.filter(k=>known.includes(k)),known);
},'UI event dictionary reads ancestors first and each level in lexicographic order');
test(()=>{
    const [a,b]=fixture('<div id=a style="width:100px;height:80px;background:red"><div id=b style="width:60px;height:40px"></div></div>');
    assert_equals(document.elementFromPoint(10,10),b);assert_array_equals(document.elementsFromPoint(10,10),[b,a,document.body,document.documentElement]);
    assert_equals(document.elementFromPoint(90,70),a);assert_equals(document.elementFromPoint(-1,0),null);assert_array_equals(document.elementsFromPoint(-1,0),[]);
    assert_equals(document.elementFromPoint(500,400),document.documentElement);
    assert_throws_js(TypeError,()=>document.elementFromPoint(1));assert_throws_js(TypeError,()=>document.elementFromPoint(NaN,0));
    assert_throws_js(TypeError,()=>Document.prototype.elementFromPoint.call({},0,0));
},'Hit testing returns the ordered box stack and checks viewport/arguments');
test(()=>{
    const [a,b]=fixture('<div id=a style="width:100px;height:80px;pointer-events:none"><div id=b style="width:60px;height:40px;pointer-events:auto;opacity:0"></div></div>');
    assert_equals(document.elementFromPoint(10,10),b);assert_false(document.elementsFromPoint(10,10).includes(a));
    b.style.pointerEvents='none';assert_equals(document.elementFromPoint(10,10),document.body);assert_true(CSS.supports('pointer-events','none'));
    a.style.visibility='hidden';b.style.cssText+=';visibility:visible;pointer-events:auto';assert_equals(document.elementFromPoint(10,10),b);
    b.style.display='none';assert_equals(document.elementFromPoint(10,10),document.body);
},'Pointer-events inheritance, visibility override and transparent targets');
test(()=>{
    const [a,b]=fixture('<div id=a style="width:100px;height:80px;overflow:hidden;border-radius:20px"><div style="height:120px"></div><div id=b style="width:100px;height:40px;background:red"></div></div>');
    assert_not_equals(document.elementFromPoint(40,130),b);a.scrollTop=100;
    assert_equals(document.elementFromPoint(40,50),b);assert_not_equals(document.elementFromPoint(1,1),b);
    a.style.overflow='visible';a.style.borderRadius='0';assert_equals(document.elementFromPoint(40,130),b);
},'Hit testing follows scroll offsets and ancestor rounded clipping');
test(()=>{
    const [a,b]=fixture('<div style="display:flex;width:160px"><div id=a style="width:100px;flex-shrink:0;height:80px;order:1;margin-left:-40px"></div><div id=b style="width:100px;flex-shrink:0;height:80px"></div></div>');
    assert_equals(document.elementFromPoint(80,20),a);a.style.order='-1';assert_equals(document.elementFromPoint(80,20),b);
},'Overlapping flex items use order-modified painting order');
test(()=>{
    const [a,b]=fixture(),order=[];
    for(const n of [a,b])for(const type of ['focus','focusin','blur','focusout'])n.addEventListener(type,e=>order.push([type,n.id,e.relatedTarget&&e.relatedTarget.id,e instanceof FocusEvent,e.isTrusted,e.bubbles,document.activeElement.id]));
    assert_equals(document.activeElement,document.body);a.focus({preventScroll:true});assert_equals(document.activeElement,a);
    assert_true(a.matches(':focus'));assert_true(document.body.matches(':focus-within'));b.focus({preventScroll:true});b.blur();
    assert_array_equals(order.map(r=>r.slice(0,3).join(':')),['focus:a:','focusin:a:','blur:a:b','focusout:a:b','focus:b:a','focusin:b:a','blur:b:','focusout:b:']);
    assert_true(order.every(r=>r[3]&&r[4]));assert_array_equals(order.map(r=>r[5]),[false,true,false,true,false,true,false,true]);
    assert_equals(order[2][6],'');assert_equals(order[4][6],'b');assert_equals(document.activeElement,document.body);
},'Focus transition order, relatedTarget, activeElement and selectors');
test(()=>{
    const [a,b]=fixture('<div id=a tabindex=-1></div><button id=b disabled>Disabled</button>');
    a.style.cssText='width:20px;height:20px';a.focus({preventScroll:true});assert_equals(document.activeElement,a);assert_equals(a.tabIndex,-1);
    b.focus();assert_equals(document.activeElement,a);a.remove();assert_equals(document.activeElement,document.body);
    b.removeAttribute('disabled');b.focus({preventScroll:true});assert_equals(document.activeElement,b);b.style.display='none';
    const detached=document.createElement('button');detached.focus();assert_not_equals(document.activeElement,detached);
    assert_equals(document.implementation.createHTMLDocument('inert').hasFocus(),false);
},'Focusable negative tabindex, disabled and detached controls');
test(()=>{
    const [a,b]=fixture();a.tabIndex=4;assert_equals(a.getAttribute('tabindex'),'4');assert_equals(a.tabIndex,4);
    a.setAttribute('tabindex','invalid');assert_equals(a.tabIndex,0);
    a.focus({preventScroll:true});a.onblur=()=>a.focus({preventScroll:true});b.focus({preventScroll:true});assert_equals(document.activeElement,a);
},'Tabindex reflection and focus reentry');
test(()=>{
    const [a,b]=fixture();let fired=0;a.onblur=()=>fired++;a.focus({preventScroll:true});a.remove();assert_equals(fired,0);
    assert_false(a.hasPointerCapture(99));assert_throws_dom('NotFoundError',()=>b.setPointerCapture(99));
    assert_throws_dom('NotFoundError',()=>b.releasePointerCapture(99));
},'Removing focus avoids a synthetic blur and inactive capture ids reject');
test(()=>{
    const [a]=fixture('<div style="height:80px;width:120px;overflow:auto"><div style="height:300px"></div><button id=a>Offscreen</button><div style="height:300px"></div></div>');
    const s=a.parentNode;a.focus({preventScroll:true});assert_equals(s.scrollTop,0);a.blur();a.focus();assert_true(s.scrollTop>0);
    const r=a.getBoundingClientRect(),p=s.getBoundingClientRect();assert_true(r.y>=p.y&&r.y+r.height<=p.y+p.height);
},'Default focus reveals an offscreen control; preventScroll keeps position');

test(()=>{
    const [a,b]=fixture('<button id=a style="box-sizing:border-box;width:100px;height:60px;border:0;padding:0;font:16px/20px Test"><span id=b style="display:inline-block;width:20px;height:10px;vertical-align:top"></span></button>');
    const outer=a.getBoundingClientRect(),inner=b.getBoundingClientRect();
    assert_equals(outer.width,100);assert_equals(outer.height,60);assert_approx_equals(inner.x-outer.x,40,.1);
    assert_true(inner.y>outer.y&&inner.y+inner.height<outer.y+outer.height);
    a.style.display='block';assert_equals(a.getBoundingClientRect().width,100);
},'Button lays out and centers its real descendant boxes');
test(()=>{
    const [a,b]=fixture('<div id=a style="width:100px;height:80px" inert><button id=b>B</button></div>');
    assert_false(document.elementsFromPoint(10,10).includes(a));assert_false(document.elementsFromPoint(10,10).includes(b));
    b.focus();assert_equals(document.activeElement,document.body);
},'Inert descendants cannot receive focus or hit testing');

test(()=>{
    const target=new EventTarget(), seen=[];
    for(let i=0;i<16;++i) target.addEventListener('other'+i,()=>assert_unreached('wrong type'));
    const later=()=>seen.push('later'), removed=()=>assert_unreached('removed listener');
    target.addEventListener('hit',()=>{
        seen.push('once');
        target.removeEventListener('hit',removed);
        target.addEventListener('hit',later);
        target.dispatchEvent(new Event('hit'));
    },{once:true});
    target.addEventListener('hit',removed);
    target.dispatchEvent(new Event('hit'));
    target.dispatchEvent(new Event('hit'));
    assert_array_equals(seen,['once','later','later']);
},'Delegated event roots preserve once, removal, and nested listener snapshots');
