/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function fixture(source) {
    document.documentElement.style.cssText='margin:0;padding:0;border:0';
    document.body.style.cssText='margin:0;padding:0;border:0;font-size:0;line-height:0';
    document.body.innerHTML=source;
    return id=>document.getElementById(id);
}
const offsets=n=>[n.offsetLeft,n.offsetTop,n.offsetWidth,n.offsetHeight];
const clients=n=>[n.clientLeft,n.clientTop,n.clientWidth,n.clientHeight];
test(()=>{
    const $=fixture('<div id=a style="width:100px;height:30px;padding:5px;border:3px solid;margin:7px"></div>');
    assert_array_equals(offsets($('a')),[7,7,116,46]);
    assert_array_equals(clients($('a')),[3,3,110,40]);assert_equals($('a').offsetParent,document.body);
},'Block border offsets and padding client size');
test(()=>{
    const $=fixture('<div id=p style="position:relative;padding:5px;border:3px solid;margin:10px"><div id=a style="width:100px;height:20px;margin:7px"></div></div>');
    assert_equals($('a').offsetParent,$('p'));assert_array_equals(offsets($('a')),[12,12,100,20]);
},'Positioned offset parent uses padding edge');
test(()=>{
    const $=fixture('<div id=p style="padding:5px;border:3px solid;margin:10px"><div id=a style="width:100px;height:20px;margin:7px"></div></div>');
    assert_equals($('a').offsetParent,document.body);assert_array_equals(offsets($('a')),[25,25,100,20]);
},'Static ancestor is not an offset parent');
test(()=>{
    const $=fixture('<div id=p style="position:relative;padding:5px;border:3px solid"><div id=q style="position:relative;padding:4px;border:2px solid"><div id=a style="width:10px;height:20px"></div></div></div>');
    assert_equals($('a').offsetParent,$('q'));assert_array_equals(offsets($('a')),[4,4,10,20]);
    assert_equals($('q').offsetParent,$('p'));assert_equals($('q').offsetLeft,5);
},'Nearest positioned ancestor');
test(()=>{
    const $=fixture('<span id=a style="padding:5px;border:3px solid"><span style="display:inline-block;width:20px;height:10px"></span></span>');
    assert_array_equals(clients($('a')),[0,0,0,0]);assert_equals($('a').offsetWidth,36);
},'Inline box has zero client metrics');
test(()=>{
    const $=fixture('<span id=a style="display:inline-block;width:20px;height:10px;padding:5px;border:3px solid"></span>');
    assert_array_equals(clients($('a')),[3,3,30,20]);assert_array_equals(offsets($('a')),[0,0,36,26]);
},'Atomic inline has nonzero client metrics');
test(()=>{
    const $=fixture('<div style="display:flex;width:100px"><span id=a style="width:20px;height:10px;padding:5px;border:3px solid"></span></div>');
    assert_array_equals(clients($('a')),[3,3,30,20]);assert_equals($('a').offsetWidth,36);
},'Flex item blockification affects client metrics');
test(()=>{
    const $=fixture('<div style="display:none"><div id=a style="width:20px;height:10px"></div></div>');
    assert_array_equals(offsets($('a')),[0,0,0,0]);assert_array_equals(clients($('a')),[0,0,0,0]);assert_equals($('a').offsetParent,null);
},'Hidden ancestor removes metrics');
test(()=>{
    fixture('');const n=document.createElement('div');n.style.cssText='width:10px;height:20px';
    assert_array_equals(offsets(n),[0,0,0,0]);assert_array_equals(clients(n),[0,0,0,0]);assert_equals(n.offsetParent,null);
},'Detached element has zero metrics');
test(()=>{
    const $=fixture('<div id=a style="width:10px;height:20px;padding:2px"></div>');const a=$('a');
    assert_equals(a.offsetWidth,14);a.style.width='30px';assert_equals(a.offsetWidth,34);assert_equals(a.clientWidth,34);
    a.remove();assert_equals(a.offsetWidth,0);document.body.appendChild(a);assert_equals(a.offsetWidth,34);
},'Synchronous mutation detach and reattach');
test(()=>{
    fixture('');for(const n of [document.documentElement,document.body]){assert_equals(n.offsetParent,null);}
    assert_equals(document.body.offsetLeft,0);assert_equals(document.body.offsetTop,0);
},'Root and body offset parent');
test(()=>{
    const $=fixture('<div id=a style="width:20.5px;height:10.5px;margin-left:-1.5px"></div>');
    assert_array_equals(offsets($('a')),[-1,0,21,11]);assert_array_equals(clients($('a')),[0,0,21,11]);
},'Integer metrics round fractional layout values');
test(()=>{
    const $=fixture('<div style="width:25px;line-height:20px"><span id=a><span style="display:inline-block;width:20px;height:10px"></span> <span style="display:inline-block;width:20px;height:10px"></span></span></div>');
    const a=$('a'),r=a.getClientRects(),b=a.getBoundingClientRect();assert_equals(r.length,2);
    assert_equals(a.offsetTop,Math.round(r[0].y));assert_equals(a.offsetHeight,Math.round(r[1].y+r[1].height-r[0].y));
    assert_equals(a.offsetWidth,Math.round(b.width));
},'Wrapped inline uses first position and union size');
test(()=>{
    const $=fixture('<div style="width:200px"><span id=a style="padding:0 5px"><span style="display:inline-block;width:20px;height:10px"></span><div style="width:100px;height:20px"></div><span style="display:inline-block;width:30px;height:10px"></span></span></div>');
    assert_equals($('a').offsetWidth,200);
},'Block inside inline contributes offset extent');
test(()=>{
    const $=fixture('<div id=a style="width:20px;height:10px;visibility:hidden"></div>');
    assert_array_equals(offsets($('a')),[0,0,20,10]);assert_equals($('a').offsetParent,document.body);
},'Visibility hidden keeps metrics');
test(()=>{
    const $=fixture('<div id=a style="width:20px;height:10px"></div>');const n=$('a');
    for(const key of ['offsetLeft','offsetTop','offsetWidth','offsetHeight','clientLeft','clientTop','clientWidth','clientHeight','offsetParent']){
        assert_false(Reflect.set(n,key,42));const prototype=key.startsWith('offset')?HTMLElement.prototype:Element.prototype;
        const d=Object.getOwnPropertyDescriptor(prototype,key);assert_true(d.enumerable);assert_true(d.configurable);assert_equals(d.set,undefined);
    }
},'Layout metrics are readonly enumerable attributes');
test(()=>{
    for(const [prototype,key] of [[HTMLElement.prototype,'offsetWidth'],[Element.prototype,'clientWidth']]){
        const get=Object.getOwnPropertyDescriptor(prototype,key).get;
        for(const receiver of [{},document,document.createTextNode('')])assert_throws_js(TypeError,()=>get.call(receiver));
    }
    const get=Object.getOwnPropertyDescriptor(HTMLElement.prototype,'offsetParent').get;
    assert_throws_js(TypeError,()=>get.call(document.createElementNS('http://www.w3.org/2000/svg','svg')));
},'Layout metric receiver checks');
test(()=>{
    const $=fixture('<div id=a style="width:20px;height:10px"></div>');
    document.body.style.cssText+='margin:9px;border:3px solid;padding:5px';
    assert_equals($('a').offsetLeft,17);assert_equals($('a').offsetTop,17);
},'Static body coordinates remain relative to initial containing block');
test(()=>{
    const $=fixture('<div id=a style="width:20px;height:10px"></div>');
    document.body.style.cssText+='position:relative;margin:9px;border:3px solid;padding:5px';
    assert_equals($('a').offsetLeft,8);assert_equals($('a').offsetTop,8);
},'Positioned body supplies its interoperable border origin');
