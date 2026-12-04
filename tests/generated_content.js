/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function fixture(css, body='<div id=generated-target data-icon="home">DOM text</div>') {
    const host=document.createElement('section'),sheet=document.createElement('style');
    host.innerHTML=body;sheet.textContent=css;document.head.appendChild(sheet);document.body.appendChild(host);
    return {host,sheet,node:host.querySelector('#generated-target'),close(){host.remove();sheet.remove()}};
}
for(const pseudo of ['::before',':before','::after',':after']) test(()=>{
    const f=fixture(`#generated-target${pseudo}{content:"icon";color:red}`);
    const s=getComputedStyle(f.node,pseudo);assert_equals(s.content,'"icon"');assert_equals(s.color,'rgb(255, 0, 0)');
    assert_equals(f.node.textContent,'DOM text');assert_equals(f.node.childNodes.length,1);
    assert_equals(document.querySelector(`#generated-target${pseudo}`),null);assert_false(f.node.matches(pseudo));f.close();
},`Generated content and DOM separation ${pseudo}`);
test(()=>{
    const f=fixture('#generated-target{color:blue;--icon:"home";font-size:25px}#generated-target::before{content:var(--icon);font-size:2em}');
    const s=getComputedStyle(f.node,'::before');assert_equals(s.content,'"home"');assert_equals(s.fontSize,'50px');assert_equals(s.color,'rgb(0, 0, 255)');
    f.node.style.setProperty('--icon','"next"');assert_equals(s.content,'"next"');assert_equals(s.getPropertyValue('--icon'),'"next"');f.close();
},'Pseudo inherits custom properties and font, live computed style');
test(()=>{
    const f=fixture('#generated-target::before{content:attr(DATA-ICON)}');const s=getComputedStyle(f.node,'::before');
    assert_equals(s.content,'"home"');f.node.setAttribute('data-icon','next');assert_equals(s.content,'"next"');
    f.node.removeAttribute('data-icon');assert_equals(s.content,'""');f.close();
},'HTML attr names fold, values follow attribute changes');
test(()=>{
    const f=fixture('#generated-target::before{content:attr(missing, "fallback")}');const s=getComputedStyle(f.node,'::before');
    assert_equals(s.content,'"fallback"');f.node.setAttribute('missing','');assert_equals(s.content,'""');f.close();
},'attr fallback distinguishes missing and empty attributes');
test(()=>{
    const f=fixture('#generated-target::before{content:attr(data-icon raw-string)}');assert_equals(getComputedStyle(f.node,'::before').content,'"home"');f.close();
},'Explicit raw-string attr');
test(()=>{
    const f=fixture('#generated-target::before{content:"\\e000"}#generated-target::after{content:""}');
    assert_equals(getComputedStyle(f.node,'::before').content,'"\ue000"');assert_equals(getComputedStyle(f.node,'::after').content,'""');f.close();
},'Escaped private codepoint and empty generated content');
test(()=>{
    const f=fixture('#generated-target::before{content:normal}');
    assert_equals(getComputedStyle(f.node,'::before').content,'none');assert_equals(getComputedStyle(f.node,'::after').content,'none');
    assert_equals(getComputedStyle(f.node).content,'normal');f.close();
},'Normal computes to none only on pseudo-elements');
test(()=>{
    const f=fixture('#generated-target::before{content:"old"}');const s=getComputedStyle(f.node,'::before');
    f.sheet.textContent='#generated-target::before{content:"new"}';assert_equals(s.content,'"new"');f.sheet.remove();assert_equals(s.content,'none');f.close();
},'Stylesheet replacement and removal invalidate pseudo state');
test(()=>{
    const f=fixture('#generated-target::before{content:"base"}@media screen{@supports selector(::before){#generated-target::before{content:"conditional"}}}');
    assert_equals(getComputedStyle(f.node,'::before').content,'"conditional"');f.close();
},'Conditional rules participate in generated-content cascade');
test(()=>{
    const f=fixture('section > :is(div,#none)::before{content:"specific"}div::before{content:"less"}');
    assert_equals(getComputedStyle(f.node,'::before').content,'"specific"');f.close();
},'Origin combinator and functional selector specificity');
test(()=>{
    const f=fixture('#generated-target::before{content:"before"!important}#generated-target::before{content:"later"}#generated-target::after{content:"after"}');
    assert_equals(getComputedStyle(f.node,'::before').content,'"before"');assert_equals(getComputedStyle(f.node,'::after').content,'"after"');f.close();
},'Before and after have independent cascades');
test(()=>{
    const f=fixture('#generated-target{content:attr(data-icon)}#generated-target::before{content:inherit}');
    assert_equals(getComputedStyle(f.node,'::before').content,'"home"');f.close();
},'Inherited content retains resolved originating-element attr');
test(()=>{
    const f=fixture('#generated-target::before{content:"icon";width:12px}');const s=getComputedStyle(f.node,'::before');
    assert_throws_dom('NoModificationAllowedError',()=>s.setProperty('content','"changed"'));
    f.node.remove();assert_equals(s.content,'');f.host.appendChild(f.node);assert_equals(s.content,'"icon"');f.close();
},'Pseudo computed style is readonly and tracks attachment');
test(()=>{
    assert_true(CSS.supports('selector(::before)'));assert_true(CSS.supports('selector(:after)'));
    for(const value of ['"icon"','""','attr(data-icon)','attr(x,)','"a" attr(data-icon) "b"','none','normal','var(--icon)'])assert_true(CSS.supports('content',value),value);
    for(const value of ['attr()','attr(x x)','"a" garbage','1px'])assert_false(CSS.supports('content',value),value);
},'Capability queries cover implemented content grammar');
test(()=>{
    const f=fixture('');assert_equals(getComputedStyle(f.node,'::unknown').length,0);
    assert_equals(getComputedStyle(f.node,'::part(item)').length,0);
    assert_equals(getComputedStyle(f.node,'::slotted(*)').length,0);f.close();
},'Unknown and disallowed computed pseudo requests');

test(()=>{
    const f=fixture('#generated-target::before{content:"escaped"}');
    assert_equals(getComputedStyle(f.node,':\\62 efore').content,'"escaped"');
    assert_equals(getComputedStyle(f.node,'::BEFORE').content,'"escaped"');f.close();
},'Computed pseudo names use CSS escapes and ASCII case folding');
test(()=>{
    const f=fixture('#generated-target::before{content:"prefix" attr(missing,) "suffix"}');
    // Adjacent strings may serialize separately; they must represent the same text.
    const value=getComputedStyle(f.node,'::before').content;
    assert_equals(value.replace(/"\s*"/g,''),'"prefixsuffix"');f.close();
},'Empty attr fallback joins content strings');

test(()=>{
    const f=fixture('#generated-target::before{content:"comment"}');
    assert_equals(getComputedStyle(f.node,'::before  ').length,0);
    assert_equals(getComputedStyle(f.node,'::before/**/').content,'"comment"');f.close();
},'Computed pseudo request rejects trailing whitespace, accepts CSS comment');
test(()=>{
    const f=fixture('#generated-target::before{content:attr(data-Icon)}','');
    const node=document.createElementNS('urn:aster-test','item');node.id='generated-target';
    node.setAttribute('data-icon','lower');node.setAttribute('data-Icon','Case');f.host.appendChild(node);
    assert_equals(getComputedStyle(node,'::before').content,'"Case"');f.close();
},'Foreign element attr names retain case');
