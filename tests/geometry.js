/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
for(const C of [DOMRect,DOMRectReadOnly]){
    test(()=>{const r=new C();assert_array_equals([r.x,r.y,r.width,r.height],[0,0,0,0]);assert_true(r instanceof DOMRectReadOnly);},C.name+' defaults and inheritance');
    test(()=>{const r=new C(10,20,-30,-40);assert_array_equals([r.top,r.right,r.bottom,r.left],[-20,10,20,-20]);},C.name+' negative dimensions');
    test(()=>{const r=C.fromRect({x:'2',y:null,width:3,height:-4});assert_array_equals([r.x,r.y,r.width,r.height],[2,0,3,-4]);assert_true(r instanceof C);},C.name+' dictionary conversion');
    test(()=>{const calls=[],r=C.fromRect(new Proxy({},{get(o,k){calls.push(k);return 1;}}));assert_array_equals(calls,['height','width','x','y']);assert_equals(r.x,1);},C.name+' dictionary read order');
    test(()=>{for(const v of [1,'',false,Symbol(),1n])assert_throws_js(TypeError,()=>C.fromRect(v));assert_equals(C.fromRect(null).width,0);},C.name+' dictionary primitives');
    test(()=>{for(const v of [Symbol(),1n])assert_throws_js(TypeError,()=>new C(v));assert_throws_js(TypeError,()=>C());},C.name+' numeric conversion and required new');
    test(()=>{const r=new C(1,2,3,4);assert_array_equals(Object.keys(r.toJSON()),['x','y','width','height','top','right','bottom','left']);assert_equals(JSON.stringify(r),'{"x":1,"y":2,"width":3,"height":4,"top":2,"right":4,"bottom":6,"left":1}');},C.name+' serialization');
    test(()=>assert_equals(Object.prototype.toString.call(new C()),'[object '+C.name+']'),C.name+' interface tag');
}
test(()=>{const r=new DOMRectReadOnly(1);assert_false(Reflect.set(r,'x',2));assert_equals(r.x,1);},'Readonly coordinates');
test(()=>{const r=new DOMRect(1);r.x='2';r.width=-3;assert_equals(r.left,-1);assert_equals(r.right,2);assert_throws_js(TypeError,()=>{r.x=1n;});assert_equals(r.x,2);},'Mutable coordinates and failed conversion');
test(()=>{assert_throws_js(TypeError,()=>DOMRectReadOnly.prototype.toJSON.call({}));assert_throws_js(TypeError,()=>Object.getOwnPropertyDescriptor(DOMRect.prototype,'x').get.call({}));},'Geometry receiver branding');
test(()=>{const r=new DOMRect(1,2,3,4);Object.defineProperty(r,'x',{value:99});Object.defineProperty(r,'top',{get(){throw Error('shadow getter');}});assert_equals(r.toJSON().x,1);assert_equals(r.toJSON().top,2);},'Default serializer uses interface attributes rather than shadowing properties');
test(()=>{const n=document.createElement('div'),a=n.getBoundingClientRect(),b=n.getBoundingClientRect();assert_true(a instanceof DOMRect);assert_not_equals(a,b);assert_array_equals([a.x,a.y,a.width,a.height],[0,0,0,0]);a.width=50;assert_equals(b.width,0);},'Detached element zero rectangle and snapshot');
test(()=>{const get=Element.prototype.getBoundingClientRect;for(const receiver of [{},document,document.createTextNode('x')])assert_throws_js(TypeError,()=>get.call(receiver));},'Element geometry receiver branding');
test(()=>{const l=document.createElement('span').getClientRects();assert_true(l instanceof DOMRectList);assert_false(Array.isArray(l));assert_equals(l.length,0);assert_equals(l.item(0),null);assert_equals(l[0],undefined);assert_class_string(l,'DOMRectList');},'Detached client rect list');
test(()=>{assert_throws_js(TypeError,()=>new DOMRectList());assert_throws_js(TypeError,()=>DOMRectList());const l=document.createElement('div').getClientRects();assert_throws_js(TypeError,()=>l.item());assert_throws_js(TypeError,()=>l.item(1n));assert_equals(l.item(-1),null);assert_false(Reflect.set(l,'length',10));},'Client rect list conversion and read only length');
test(()=>{assert_throws_js(TypeError,()=>DOMRectList.prototype.item.call({},0));assert_throws_js(TypeError,()=>Object.getOwnPropertyDescriptor(DOMRectList.prototype,'length').get.call({}));for(const r of [{},document,document.createTextNode('x')])assert_throws_js(TypeError,()=>Element.prototype.getClientRects.call(r));},'Client rect list branding');
test(()=>{const l=document.createElement('div').getClientRects();assert_array_equals(Array.from(l),[]);assert_false(Reflect.set(l,'0',1),'indexed assignment');assert_false(Reflect.defineProperty(l,'0',{value:1}));assert_true(Reflect.deleteProperty(l,'0'));l.note=3;assert_equals(l.note,3);},'Client rect list index and expando properties');
test(()=>{const l=document.createElement('div').getClientRects();assert_false(Reflect.preventExtensions(l),'legacy platform object');assert_true(Object.isExtensible(l));},'Client rect list remains extensible');
