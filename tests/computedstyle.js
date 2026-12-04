/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function fixture(css,run) {
    const parent=document.createElement('div'),node=document.createElement('div');
    parent.style.cssText='width:200px;height:100px;font-size:16px;line-height:24px;color:blue';
    node.style.cssText=css; parent.appendChild(node); document.body.appendChild(parent);
    try { run(node,getComputedStyle(node),parent); } finally { parent.remove(); }
}
test(()=>{
    assert_throws_js(TypeError,()=>getComputedStyle());
    for (const value of [null,{},document,document.createTextNode('x')]) assert_throws_js(TypeError,()=>getComputedStyle(value));
    fixture('',(n,s)=>{assert_true(s instanceof CSSStyleDeclaration);assert_not_equals(s,getComputedStyle(n));
        assert_equals(s.cssText,'');assert_equals(s.parentRule,null);assert_equals(s.getPropertyPriority('color'),'');
        assert_throws_js(TypeError,()=>getComputedStyle(n,Symbol()));assert_equals(getComputedStyle(n,'not-a-pseudo').color,s.color);});
},'Computed declaration validation, NewObject and empty cssText');
test(()=>fixture('',(n,s)=>{
    let touched=false;const fake=new Proxy({}, {get(){touched=true;return {node:n};}});
    assert_throws_js(TypeError,()=>CSSStyleDeclaration.prototype.getPropertyValue.call(fake,'color'));assert_false(touched);
    assert_throws_js(TypeError,()=>CSSStyleDeclaration.prototype.getPropertyValue.call(new Proxy(s,{}),'color'));
    const has=WeakSet.prototype.has;
    try { WeakSet.prototype.has=()=>true;assert_throws_js(TypeError,()=>CSSStyleDeclaration.prototype.getPropertyValue.call(fake,'color'));assert_false(touched); }
    finally { WeakSet.prototype.has=has; }
}),'Computed and inline declaration brands cannot be forged through a Proxy');
test(()=>fixture('color:red',(n,s)=>{
    for (const write of [()=>s.color='blue',()=>s.cssText='',()=>s.setProperty('color','blue'),
        ()=>s.setProperty('color','','invalid'),()=>s.setProperty('unknown','bad','invalid'),()=>s.removeProperty('unknown')])
        assert_throws_dom('NoModificationAllowedError',write);
    assert_throws_js(TypeError,()=>s.setProperty('color',Symbol()));
    const converted=[];assert_throws_dom('NoModificationAllowedError',()=>s.setProperty(
        {toString(){converted.push('name');return 'color';}},{toString(){converted.push('value');return 'blue';}},
        {toString(){converted.push('priority');return 'invalid';}}));
    assert_array_equals(converted,['name','value','priority']);assert_equals(n.style.color,'red');
}),'Computed declaration readonly checks follow argument conversion');
test(()=>fixture('color:red',(n,s,p)=>{
    assert_equals(s.color,'rgb(255, 0, 0)');n.style.color='inherit';assert_equals(s.color,'rgb(0, 0, 255)');
    p.style.color='green';assert_equals(s.color,'rgb(0, 128, 0)');n.remove();assert_equals(s.color,'');assert_equals(s.length,0);
    p.appendChild(n);assert_equals(s.color,'rgb(0, 128, 0)');
}),'Computed declarations stay live across cascade, detach and reconnect');
test(()=>fixture('--A:RED;--a:blue;--empty: ;--bad:var(--missing);--cycle:var(--cycle)',(n,s,p)=>{
    p.style.setProperty('--inherited','3px');p.style.setProperty('--hidden','green');n.style.setProperty('--hidden','initial');
    assert_equals(s.getPropertyValue('--A'),'RED');assert_equals(s.getPropertyValue('--a'),'blue');
    assert_equals(s.getPropertyValue('--inherited'),'3px');assert_equals(s.getPropertyValue('--bad'),'');
    const names=Array.from(s);assert_equals(new Set(names).size,names.length);
    assert_true(names.includes('--empty'));
    assert_equals(s[0],s.item(0));assert_equals(s.item(s.length),'');assert_equals(s[s.length],undefined);
    assert_equals(s.getPropertyValue('COLOR'),'rgb(0, 0, 255)');assert_equals(s.getPropertyValue('unknown'),'');
}),'Computed enumeration includes effective valid custom properties');
test(()=>fixture('',(n,s)=>{
    const ordinary=Array.from(s).filter(v=>!v.startsWith('--'));assert_array_equals(ordinary,[...ordinary].sort());
}),'Supported longhand enumeration is lexicographical');
for(const key of ['--bad','--cycle','--hidden'])test(()=>fixture('--bad:var(--missing);--cycle:var(--cycle);--hidden:initial',(n,s,p)=>{
    p.style.setProperty('--hidden','green');assert_false(Array.from(s).includes(key),key);
}),`Guaranteed-invalid custom property omitted: ${key}`);
for(const [css,property,value] of [
    ['width:50%;height:50%','width','100px'],['width:50%;height:50%','height','50px'],
    ['width:calc(100% - 2em)','width','168px'],['width:clamp(10px,50%,150px)','width','100px'],
    ['width:100px;box-sizing:border-box;padding:10px;border:2px solid','width','100px'],
    ['height:50px;box-sizing:border-box;padding:10px;border:2px solid','height','50px'],
    ['margin:10% 5%;padding:5% 10%','margin','20px 10px'],
    ['margin:10% 5%;padding:5% 10%','padding','10px 20px'],
    ['width:100px;margin:auto','margin','0px 50px'],
    ['width:100px;margin:10px','margin-right','10px'],
    ['width:100px;margin:10%','margin-right','20px'],
    ['display:inline;width:50%;height:20px','width','50%'],
    ['display:none;width:calc(50% + 2em)','width','calc(50% + 32px)'],
    ['display:none;width:clamp(1em,50%,10em)','width','clamp(16px, 50%, 160px)'],
    ['display:none;width:min(50%,30px)','width','min(50%, 30px)'],
    ['display:none;width:min(50%,30px,75%)','width','min(50%, 30px, 75%)'],
    ['display:none;width:calc((50% + 1em)*2)','width','calc(100% + 32px)'],
    ['border:2px solid currentcolor','border','2px solid rgb(0, 0, 255)'],
    ['border-radius:10px 20%/30px 40%','border-radius','10px 20% / 30px 40%'],
    ['border-radius:10% 20%','border-top-left-radius','10%'],
    ['font-size:20px;line-height:1.5','line-height','30px'],
    ['line-height:normal','line-height','normal'],
    ['font-weight:bolder','font-weight','700'],
    ['font-style:oblique 25deg','font-style','oblique 25deg'],
    ['font-style:oblique 14deg','font-style','oblique 14deg'],
    ['word-spacing:normal','word-spacing','0px'],
    ['letter-spacing:0px','letter-spacing','normal'],
    ['min-width:auto','min-width','0px'],
    ['display:none;min-width:auto','min-width','0px'],
    ['color:rgba(10,20,30,.5)','color','rgba(10, 20, 30, 0.5)'],
    ['align-items:safe center','align-items','safe center'],
    ['align-items:first baseline','align-items','baseline'],
    ['flex:1 2 25%','flex','1 2 25%'],['gap:3px 4px','gap','3px 4px'],
    ['overflow-x:visible;overflow-y:scroll','overflow','auto scroll'],
    ['border:10px none red','border-top-width','0px']
])test(()=>fixture(css,(n,s)=>assert_equals(s.getPropertyValue(property),value)),`Resolved ${property}: ${css}`);
test(()=>fixture('width:50%;padding:5px',(n,s,p)=>{
    assert_equals(s.width,'100px');p.style.width='300px';assert_equals(s.width,'150px');
    n.style.color='red';assert_equals(s.color,'rgb(255, 0, 0)');assert_equals(n.getBoundingClientRect().width,160);
    n.style.display='none';assert_equals(s.width,'50%');n.style.display='block';assert_equals(s.width,'150px');
    p.style.display='none';assert_equals(s.width,'50%');
}),'Style-only reads and used-value reads share safe layout invalidation');
test(()=>fixture('min-width:auto;min-height:auto',(n,s,p)=>{
    p.style.display='flex';assert_equals(s.minWidth,'auto');assert_equals(s.minHeight,'auto');
    n.style.display='none';assert_equals(s.minWidth,'0px');n.style.display='block';
    p.style.display='none';assert_equals(s.minWidth,'0px');
}),'Automatic minimum size serialization follows flex participation and generated boxes');
test(()=>{
    const n=document.createElement('div'),s=getComputedStyle(n);assert_equals(s.length,0);assert_equals(s.color,'');
    assert_equals(getComputedStyle(document.body,'::unknown-pseudo').length,0);
},'Disconnected and invalid pseudo declarations are empty');
test(()=>{
    const foreign=document.implementation.createHTMLDocument('');assert_equals(getComputedStyle(foreign.body).length,0);
},'Documents without browsing contexts have empty computed declarations');

test(() => fixture('', (node, computed) => {
    assert_true(CSS.supports('background', 'linear-gradient(to right, red, blue) center / cover no-repeat'));
    node.style.background = 'linear-gradient(to right, red, blue) center / cover no-repeat';
    assert_equals(computed.backgroundSize, 'cover');
    assert_equals(computed.backgroundRepeat, 'no-repeat');
    assert_equals(computed.backgroundImage, 'linear-gradient(to right, rgb(255, 0, 0), rgb(0, 0, 255))');
    node.style.backgroundSize = '3px 5px';
    assert_equals(computed.backgroundSize, '3px 5px');
    node.style.backgroundSize = '-2px';
    assert_equals(computed.backgroundSize, '3px 5px');
    node.style.background = 'transparent';
    assert_equals(computed.backgroundImage, 'none');
    assert_equals(computed.backgroundSize, 'auto');
}), 'Authored background shorthand updates live computed style and resets layers');
