/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
'use strict';
document.body.style.cssText='margin:0';
function fixture(t){
    const root=document.createElement('div');root.innerHTML='<div id=p style="position:relative"><div id=a style="position:absolute;left:0;top:0;width:100px;height:100px;z-index:10"></div></div><div id=b style="position:absolute;left:0;top:0;width:100px;height:100px;z-index:1"></div>';
    document.body.append(root);t.add_cleanup(()=>root.remove());return id=>root.querySelector('#'+id);
}
test(t=>{
    const $=fixture(t);assert_true(CSS.supports('z-index','-10'));assert_false(CSS.supports('z-index','1.5'));
    assert_equals(getComputedStyle($('a')).zIndex,'10');$('a').style.zIndex='-2';
    assert_equals(getComputedStyle($('a')).zIndex,'-2');assert_equals(document.elementFromPoint(20,20),$('b'));
    $('a').style.zIndex='auto';assert_equals(getComputedStyle($('a')).zIndex,'auto');
},'z-index supports, serialization and live hit invalidation');
test(t=>{
    const $=fixture(t);assert_equals(document.elementFromPoint(20,20),$('a'));
    $('p').style.zIndex='0';assert_equals(document.elementFromPoint(20,20),$('b'));
    $('p').style.zIndex='auto';assert_equals(document.elementFromPoint(20,20),$('a'));
    $('p').style.opacity='.5';assert_equals(document.elementFromPoint(20,20),$('b'));
    $('p').style.opacity='1';assert_equals(document.elementFromPoint(20,20),$('a'));
},'Creating and removing contexts reparents descendant paint ownership');
test(t=>{
    const $=fixture(t);const hits=document.elementsFromPoint(20,20);
    assert_equals(hits[0],$('a'));assert_equals(hits[1],$('b'));
    assert_equals(new Set(hits).size,hits.length);
    $('a').textContent='inline text';assert_equals(document.elementFromPoint(5,5),$('a'));
    const withText=document.elementsFromPoint(5,5);assert_equals(new Set(withText).size,withText.length);
    $('a').style.pointerEvents='none';assert_equals(document.elementFromPoint(20,20),$('b'));
},'Text/background hit records deduplicate and respect pointer-events');
test(t=>{
    const $=fixture(t);$('p').style.position='fixed';assert_equals(document.elementFromPoint(20,20),$('b'));
    $('p').style.position='relative';assert_equals(document.elementFromPoint(20,20),$('a'));
    $('a').style.opacity='0';assert_equals(document.elementFromPoint(20,20),$('a'));
},'Fixed auto context and fully transparent hit target');
test(t=>{
    const root=document.createElement('div');
    root.innerHTML='<div id="back" style="position:absolute;left:0;top:0;width:160px;height:100px"></div>'+
        '<div id="clip" style="position:absolute;left:16px;top:18px;width:56px;height:40px;overflow:hidden;border-radius:12px;transform:translate(32px,12px)">'+
        '<div style="height:40px"></div><div id="row" style="position:relative;left:-10px;width:90px;height:44px;transform:translateX(3px)"></div></div>'+
        '<div id="cover" style="position:absolute;left:69px;top:48px;width:6px;height:6px;z-index:1"></div>';
    document.body.append(root);
    t.add_cleanup(()=>root.remove());
    const clip=root.querySelector('#clip'), row=root.querySelector('#row');
    const back=root.querySelector('#back'), cover=root.querySelector('#cover');
    const at=(x,y)=>document.elementFromPoint(x,y);
    assert_not_equals(at(65,50),row);
    clip.scrollTop=40;
    assert_equals(at(65,50),row);
    assert_equals(at(106,50),back); // Inside the translated row, outside the scrollport.
    assert_equals(at(49,31),back);  // Inside both rectangles, outside the rounded clip.
    const hits=document.elementsFromPoint(71,50);
    assert_equals(hits[0],cover);
    assert_equals(hits[1],row);
    assert_true(hits.indexOf(clip)>1 && hits.indexOf(back)>hits.indexOf(clip));
    cover.style.pointerEvents='none';
    assert_equals(at(71,50),row);
    clip.setAttribute('inert','');
    assert_equals(at(71,50),back);
    clip.removeAttribute('inert');
    assert_equals(at(71,50),row);
},'Transformed fragments respect scrolled rounded clips, inert ancestors and overlapping hit order');
