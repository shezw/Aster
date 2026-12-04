/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
'use strict';
function fixture(t,html='<div id=a style="width:100px;height:60px"></div>') {
    document.documentElement.style.cssText='margin:0;padding:0;border:0';
    document.body.style.cssText='margin:0;padding:0;border:0';
    const root=document.createElement('div');root.innerHTML=html;document.body.append(root);
    t.add_cleanup(()=>{root.remove();document.body.style.cssText='margin:0';});
    return id=>root.querySelector('#'+id);
}
function matrix(node,expected) {
    const text=getComputedStyle(node).transform;assert_true(text.startsWith('matrix('),text);
    const values=text.slice(7,-1).split(',').map(Number);assert_equals(values.length,6);
    expected.forEach((v,i)=>assert_approx_equals(values[i],v,.00001,'matrix['+i+']'));
}
const transforms=[
 ['matrix(1,2,3,4,5,6)',[1,2,3,4,5,6]],['translate(25px)',[1,0,0,1,25,0]],
 ['TRANSLATEX(25%)',[1,0,0,1,25,0]],['translateY(25%)',[1,0,0,1,0,15]],
 ['translate(calc(50% - 5px), min(10px, 50%))',[1,0,0,1,45,10]],
 ['scale(2)',[2,0,0,2,0,0]],['scale(-1, .5)',[-1,0,0,.5,0,0]],
 ['scaleX(150%)',[1.5,0,0,1,0,0]],['scaleY(50%)',[1,0,0,.5,0,0]],
 ['scale(calc(50% * 2), 2)',[1,0,0,2,0,0]],['rotate(90deg)',[0,1,-1,0,0,0]],
 ['rotate(.25turn)',[0,1,-1,0,0,0]],['rotate(100grad)',[0,1,-1,0,0,0]],
 ['rotate(calc(45deg * 2))',[0,1,-1,0,0,0]],['rotate(0)',[1,0,0,1,0,0]],
 ['skew(45deg,45deg)',[1,1,1,1,0,0]],['skewX(45deg)',[1,0,1,1,0,0]],
 ['skewY(45deg)',[1,1,0,1,0,0]],['translate(10px,20px) scale(2)',[2,0,0,2,10,20]],
 ['scale(2) translate(10px,20px)',[2,0,0,2,20,40]],['translate(10px)rotate(0)',[1,0,0,1,10,0]],
 ['translate(25px',[1,0,0,1,25,0]],['translate(calc(10px + 5px',[1,0,0,1,15,0]]
];
for(const [value,expected] of transforms)test(t=>{
    const a=fixture(t)('a');assert_true(CSS.supports('transform',value),value);a.style.transform=value;matrix(a,expected);
},'Computed 2D transform '+value);
for(const value of ['translate()','translate(1)','translate(1px 2px)','translate(1px,)','translate(1px,2px,3px)',
    'matrix(1,0,0,1,0)','matrix(1,0,0,1,0px,0)','rotate(1)','rotate(calc(0))','rotate(10%)',
    'scale(1px)','scale(1 2)','scale(calc(50% + .5), 2)','scale(calc(50% * 50%))','skew(10px)','none translate(0)','scale(2), rotate(0)','translate(1px))'])test(()=>{
    assert_false(CSS.supports('transform',value),value);
},'Invalid 2D transform '+value);
for(const [value,expected] of [['left','0px 30px'],['top','50px 0px'],['bottom right','100px 60px'],
    ['center 10px','50px 10px'],['25% 75%','25px 45px'],['left top 4px','0px 0px 4px'],
    ['calc(25% + 5px) calc(50% - 5px)','30px 25px']])test(t=>{
    const a=fixture(t)('a');a.style.transformOrigin=value;assert_equals(getComputedStyle(a).transformOrigin,expected);
},'Computed origin '+value);
for(const value of ['top 10px','10px left','left right','top bottom','left top 5%','left top 0 0'])test(()=>{
    assert_false(CSS.supports('transform-origin',value));
},'Invalid origin '+value);
test(t=>{
    const a=fixture(t)('a');a.style.transform='TRANSLATEX(0) ROTATE(0)';
    assert_equals(a.style.transform,'translateX(0px) rotate(0deg)');
    a.style.transform='translate(10px, 0px) scale(2, 2) skew(10deg, 0deg)';
    assert_in_array(a.style.transform,['translate(10px, 0px) scale(2, 2) skew(10deg, 0deg)','translate(10px) scale(2, 2) skew(10deg, 0deg)']);
    a.style.transformOrigin='top right 0px';assert_in_array(a.style.transformOrigin,['right top','right top 0px']);
},'Specified transform serialization normalizes functions, zero units and origin');
test(t=>{
    const a=fixture(t)('a');assert_equals(getComputedStyle(a).transform,'none');
    assert_equals(getComputedStyle(a).transformBox,'view-box');assert_equals(getComputedStyle(a).transformOrigin,'50px 30px');
    a.style.transform='translate(50%,25%)';matrix(a,[1,0,0,1,50,15]);a.style.width='200px';matrix(a,[1,0,0,1,100,15]);
    a.style.padding='10px';a.style.border='5px solid';matrix(a,[1,0,0,1,115,22.5]);
    a.style.transformBox='content-box';matrix(a,[1,0,0,1,100,15]);assert_equals(getComputedStyle(a).transformOrigin,'100px 30px');
},'Reference box and percentage translation respond to synchronous geometry changes');
test(t=>{
    const $=fixture(t,'<div id=p style="margin:20px;border:5px solid;padding:10px;width:200px;height:100px;transform:translate(30px,40px)"><div id=q style="position:relative;margin:10px"><div id=a style="position:fixed;left:20px;top:10px;width:40px;height:20px"></div></div></div>');
    const a=$('a');assert_equals(a.offsetParent,$('p'));assert_equals(a.offsetLeft,20);assert_equals(a.offsetTop,10);
    const r=a.getBoundingClientRect();assert_equals(r.x,75);assert_equals(r.y,75);assert_equals(a.offsetWidth,40);
    $('p').style.transform='none';assert_equals(a.offsetParent,null);assert_equals(a.getBoundingClientRect().x,20);
},'Transformed ancestor establishes fixed containing block across positioned descendant');
test(t=>{
    const $=fixture(t,'<div id=p><div id=a style="position:absolute;left:0;top:0;width:100px;height:100px;z-index:10"></div></div><div id=b style="position:absolute;left:0;top:0;width:100px;height:100px;z-index:1"></div>');
    assert_equals(document.elementFromPoint(20,20),$('a'));
    $('p').style.transform='matrix(1,0,0,1,0,0)';assert_equals(document.elementFromPoint(20,20),$('b'));
    $('p').style.transform='none';assert_equals(document.elementFromPoint(20,20),$('a'));
},'Identity matrix creates a stacking context distinct from none');
test(t=>{
    const a=fixture(t)('a');a.style.cssText+='position:absolute;left:100px;top:100px;transform:rotate(45deg);transform-origin:0 0';
    assert_equals(document.elementFromPoint(100,110),a);assert_not_equals(document.elementFromPoint(60,105),a);
    a.style.transform='scale(0)';assert_not_equals(document.elementFromPoint(100,100),a);
    const r=a.getBoundingClientRect();assert_equals(r.width,0);assert_equals(r.height,0);
    a.style.transform='scale(-1,1)';assert_equals(document.elementFromPoint(50,110),a);
},'Inverse hit testing rejects empty AABB corners and singular transforms');
test(t=>{
    const $=fixture(t,'<div id=p style="position:absolute;left:100px;top:100px;width:80px;height:80px;overflow:hidden;transform-origin:0 0;transform:rotate(90deg)"><div id=a style="width:160px;height:40px"></div></div>');
    assert_equals(document.elementFromPoint(80,160),$('a'));assert_not_equals(document.elementFromPoint(80,200),$('a'));
},'Ancestor overflow clip follows its rotated coordinate system');
test(t=>{
    const $=fixture(t,'<div id=p style="width:100px;height:100px;overflow:hidden"><div id=a style="width:100px;height:50px;transform:translate(80px,100px)"></div></div>');
    assert_equals($('p').scrollWidth,180);assert_equals($('p').scrollHeight,150);
    $('p').scrollLeft=80;$('p').scrollTop=50;const r=$('a').getBoundingClientRect();assert_equals(r.x,0);assert_equals(r.y,50);
    assert_equals(document.elementFromPoint(10,60),$('a'));
},'Transformed overflow extends scroll range and scroll updates transformed hits');
test(t=>{
    const $=fixture(t,'<div id=p style="width:100px;height:100px;overflow:hidden"><div id=a style="width:200px;height:200px;transform-origin:0 0;transform:scale(.25)"></div></div>');
    assert_equals($('p').scrollWidth,200);assert_equals($('p').scrollHeight,200);
},'Scaling down does not shrink pre-transform overflow');
test(t=>{
    const a=fixture(t)('a');document.body.style.cssText='margin:20px;border:5px solid;padding:10px;transform:translate(30px,40px)';
    a.style.cssText='position:fixed;left:20px;top:10px;width:40px;height:20px';
    assert_equals(a.offsetParent,document.body);assert_equals(a.offsetLeft,25);assert_equals(a.offsetTop,15);
},'Transformed body retains interoperable body offset origin');

test(t=>{
    const a=fixture(t)('a');a.style.cssText+='transform:translate(50%, 10px);transform-origin:25% 2em;display:none';
    assert_equals(getComputedStyle(a).transform,'none');assert_equals(getComputedStyle(a).transformOrigin,'25% 32px');
    a.style.display='block';matrix(a,[1,0,0,1,50,10]);assert_equals(getComputedStyle(a).transformOrigin,'25px 32px');
    a.parentNode.style.display='none';assert_equals(getComputedStyle(a).transform,'none');
    a.style.transformOrigin='calc(25% + 2em) 2px';assert_equals(getComputedStyle(a).transformOrigin,'calc(25% + 32px) 2px');
},'Hidden boxes retain computed origin percentages and resolve transform to none');

for(const C of [DOMMatrix,DOMMatrixReadOnly]){
    test(()=>{
        const a=new DOMMatrix([1,0,0,1,7,9]), copy=new C(a);
        a.e=15;
        assert_array_equals([copy.e,copy.f],[7,9]);
        const log=[], obj={get [Symbol.iterator](){log.push('iterator');return null;},
            get length(){throw Error('array-like path');},
            [Symbol.toPrimitive](hint){log.push(hint);return 'translate(2px,4px) scale(2)';}};
        const matrix=new C(obj);
        assert_array_equals(log,['iterator','string']);
        assert_array_equals([matrix.a,matrix.d,matrix.e,matrix.f],[2,2,2,4]);
        assert_throws_dom('SyntaxError',()=>new C(null));
        assert_throws_js(TypeError,()=>new C(Symbol()));
    },C.name+' copies a matrix through its stringifier and selects the correct Web IDL union member');
    test(()=>{
        const log=[], src={get [Symbol.iterator](){
            log.push('iterator');return function(){
                assert_equals(this,src);let i=0;
                return {get next(){log.push('next');return ()=>i<6?{value:++i}:{done:true};}};
            };
        },toString(){throw Error('unexpected coercion');}};
        assert_array_equals(Array.from(new C(src).toFloat64Array()).slice(12,14),[5,6]);
        assert_array_equals(log,['iterator','next']);
        const sentinel=Error('late coercion');
        const many=Array(20).fill(0);many.push({valueOf(){throw sentinel;}});
        let caught;try{new C(many);}catch(e){caught=e;}assert_equals(caught,sentinel);
        assert_throws_js(TypeError,()=>new C(Array(17).fill(0)));
    },C.name+' reads each iterator method once and converts every sequence value before checking length');
}
test(()=>{
    const m=new DOMMatrix('translateY(calc(2 * 24px)) scale(50%) scaleX(4)');
    assert_array_equals([m.a,m.d,m.e,m.f],[2,.5,0,48]);
    for(const bad of ['translateX(0em)','translateY(10%)','translateX(calc(1rem + 2px))',
                      'rotate(5)','matrix(,,1,0,0,1)',' ']){
        assert_throws_dom('SyntaxError',()=>m.setMatrixValue(bad));
        assert_array_equals([m.a,m.d,m.e,m.f],[2,.5,0,48]);
    }
    m.setMatrixValue('matrix(1,0,0,1,4294967296,-4294967296)');
    assert_equals(m.e,4294967296);assert_equals(m.f,-4294967296);
},'DOMMatrix uses absolute CSS units and typed arithmetic, preserves doubles and rolls back on syntax errors');

test(()=>{
    assert_equals(new DOMMatrix('translateY(calc(1in / 2))').f,48);
},'DOMMatrix resolves division of an absolute CSS length');
