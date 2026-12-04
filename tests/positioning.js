/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
'use strict';
document.body.style.cssText='margin:0';
function fixture(t,html){
    const root=document.createElement('div');root.innerHTML=html;document.body.append(root);
    t.add_cleanup(()=>root.remove());return id=>root.querySelector('#'+id);
}
function rect(n,x,y,w,h){const r=n.getBoundingClientRect();assert_array_equals([r.x,r.y,r.width,r.height],[x,y,w,h]);}
test(t=>{
    const $=fixture(t,'<div id=p style="position:relative;width:300px;height:200px;padding:10px;border:3px solid"><div id=a style="position:absolute;left:20px;top:30px;width:80px;height:40px"></div></div>');
    rect($('a'),23,33,80,40);const s=getComputedStyle($('a'));
    assert_array_equals([s.left,s.right,s.top,s.bottom],['20px','220px','30px','150px']);
    assert_equals($('a').offsetParent,$('p'));assert_equals($('a').offsetLeft,20);
},'Absolute used insets and offsetParent use padding containing block');
test(t=>{
    const $=fixture(t,'<div id=p style="width:200px;height:100px"><div id=a style="position:relative;left:10%;top:20%;width:50px;height:10px"></div></div>');
    rect($('a'),20,20,50,10);const s=getComputedStyle($('a'));
    assert_array_equals([s.left,s.right,s.top,s.bottom],['20px','-20px','20px','-20px']);
},'Relative used insets resolve percentages and opposite auto');
test(t=>{
    const $=fixture(t,'<div style="height:100px"><div id=a style="position:relative;width:20px;height:10px"></div></div>');
    const s=getComputedStyle($('a'));assert_array_equals([s.left,s.right,s.top,s.bottom],['0px','0px','0px','0px']);
},'Relative all-auto insets resolve to zero');
test(t=>{
    const $=fixture(t,'<div style="position:relative;width:300px;height:200px;padding:10px"><div id=a style="position:absolute;inset:0;width:80px;height:40px;margin:auto"></div></div>');
    rect($('a'),120,90,80,40);const s=getComputedStyle($('a'));
    assert_array_equals([s.marginLeft,s.marginRight,s.marginTop,s.marginBottom],['120px','120px','90px','90px']);
},'Absolute auto margin used values');
test(t=>{
    const $=fixture(t,'<div style="position:relative;width:300px;height:200px;padding:10px"><div id=a style="position:absolute;left:0;top:0;width:80px;height:40px;margin:10%"></div></div>');
    const s=getComputedStyle($('a'));assert_array_equals([s.marginLeft,s.marginRight,s.marginTop,s.marginBottom],['32px','32px','32px','32px']);
},'Absolute percentage margins use padding width');
test(t=>{
    const $=fixture(t,'<div id=p style="position:relative;width:300px;height:200px"><div id=q style="width:100px;height:80px;margin:20px"><div id=a style="position:absolute;inset:0"></div></div></div>');
    rect($('a'),0,20,300,200);$('q').style.position='relative';rect($('a'),20,20,100,80);assert_equals($('a').offsetParent,$('q'));
    $('q').style.position='static';rect($('a'),0,20,300,200);assert_equals($('a').offsetParent,$('p'));
    $('a').style.position='static';rect($('a'),20,20,100,0);
},'Containing block changes and return to normal flow');
test(t=>{
    const $=fixture(t,'<div id=s style="position:relative;width:100px;height:70px;overflow:hidden"><div style="height:200px;width:200px"></div><div id=a style="position:absolute;left:50px;top:45px;width:40px;height:30px"></div></div>');
    $('s').scrollLeft=20;$('s').scrollTop=30;rect($('a'),30,15,40,30);
    assert_equals($('a').offsetLeft,50);assert_equals($('a').offsetTop,45);
    assert_equals(document.elementFromPoint(35,20),$('a'));
},'Absolute geometry and hit testing share container scroll');
test(t=>{
    const $=fixture(t,'<div style="overflow:hidden;width:5px;height:5px"><div id=a style="position:fixed;left:110px;top:10px;width:30px;height:20px"></div></div>');
    rect($('a'),110,10,30,20);assert_equals($('a').offsetParent,null);assert_equals(document.elementFromPoint(112,12),$('a'));
},'Viewport fixed geometry escapes non-containing clip');
test(t=>{
    const $=fixture(t,'<div style="position:relative;width:100px;height:100px"><div id=a style="position:absolute;left:-50px;top:200px;width:10px;height:500px"></div></div>');
    assert_equals($('a').parentNode.scrollWidth,100);assert_equals($('a').parentNode.scrollHeight,700);
},'Absolute box contributes scroll extent to containing block');
test(t=>{
    const $=fixture(t,'<div id=p style="position:relative;width:200px;height:100px"><div id=a style="position:absolute;inset:10px"><div id=b style="width:50%;height:50%"></div></div></div>');
    rect($('b'),10,10,90,40);$('p').style.height='200px';rect($('b'),10,10,90,90);
},'Stretched height is definite for child percentage height');
