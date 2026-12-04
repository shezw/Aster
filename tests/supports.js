/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
test(()=>{
    assert_equals(typeof CSS,'object'); assert_equals(CSS.supports.length,1);
    assert_equals(CSS.supports.name,'supports');
    assert_equals(CSS.supports.call(null,'color','red'),true);
    assert_throws_js(TypeError,()=>CSS.supports());
    assert_throws_js(TypeError,()=>new CSS.supports('color:red'));
    assert_throws_js(TypeError,()=>CSS.supports(Symbol()));
    assert_throws_js(TypeError,()=>CSS.supports('color',Symbol()));
    assert_equals(CSS.supports('color:red',undefined),false);
    assert_equals(CSS.supports('color','red','ignored'),true);
},'CSS namespace overloads and Web IDL conversions');
test(()=>{
    const calls=[];
    assert_equals(CSS.supports({toString(){calls.push('p');return 'color';}},
        {toString(){calls.push('v');return 'red';}}),true);
    assert_array_equals(calls,['p','v']);
},'Both arguments convert in order');
for(const [property,value,expected] of [
    ['color','red',true],['COLOR','red',true],[' width','5px',false],['width ','5px',false],
    ['\\63 olor','red',false],['color',' red ',true],['color','red!important',false],
    ['color','red;',false],['color','red; width:3px',false],['color','red junk',false],
    ['color','var(--missing)',true],['color','unknown(var(--x))',true],
    ['color','var(not-custom)',false],['unknown','var(--x)',false],
    ['display','flex',true],['display','grid',true],['display','made-up-layout',false],['width','calc(1px + 20%)',true],
    ['width','-1px',false],['margin','-1px 2px',true],['padding','-1px 2px',false],
    ['--theme','',true],['--','x',false],['--theme','{x: y;}',true],
    ['--theme','x!important',false],['--theme','x;y',false],['--theme','foo(',true],
    ['--theme',')',false],['--theme','"bad\n',false]
]) test(()=>assert_equals(CSS.supports(property,value),expected),`Declaration ${JSON.stringify([property,value])}`);
for(const [text,expected] of [
    ['color:red',true],['(color:red)',true],['((color:red))',true],['(\\63 olor:red)',true],
    ['color:red) and (color:blue',true],['color:red) or (unknown:x',true],
    ['(color:red !important)',true],['color:red ! important',true],['(color:red;)',false],
    ['(color:red) and (display:flex)',true],['(color:red)and/**/(display:flex)',true],
    ['(color:red)and(display:flex)',false],['NOT (unknown:value)',true],
    ['(unknown:value) or (color:red)',true],['not ((color:red) and (unknown:x))',true],
    ['(color:red) and (color:blue) or (color:red)',false],['(color:red) or rubbish',false],
    ['not not (color:red)',false],['not(color:red)',false],['not ()',true],
    ['not (something from the future)',true],['not future(!;[x])',true],
    ['not (bad])',false],['(color:red',true],['(--x:)',true],['(--x:;) ',false],
    ['selector(div > .item)',true],['selector(div,span)',false],
    ['selector(:is(.a,#b))',true],['selector(:is(.a,:unknown))',false],
    ['selector(:where())',false],['selector(:not(:unknown))',false],
    ['selector(x|p)',false],['selector(*|p)',true],['selector([x="a,b"])',true],
    ['selector(:nth-child(2n+1 of .a, .b))',true]
]) test(()=>assert_equals(CSS.supports(text),expected),`Condition ${JSON.stringify(text)}`);
test(()=>{
    const style=document.createElement('style'),node=document.createElement('div');
    node.id='supports-target';document.head.appendChild(style);document.body.appendChild(node);
    const color=()=>getComputedStyle(node).color;
    style.textContent='#supports-target { color:red } @supports (color:blue) { #supports-target { color:blue } }';
    assert_equals(color(),'rgb(0, 0, 255)');
    style.textContent+='@supports (unknown:x) { #supports-target { color:red } }';
    assert_equals(color(),'rgb(0, 0, 255)');
    style.textContent+='@supports not (unknown:x) { @media screen { @supports (display:flex) { #supports-target { color:green } } } }';
    assert_equals(color(),'rgb(0, 128, 0)');
    style.textContent+='@supports color:red { #supports-target { color:red } }';
    assert_equals(color(),'rgb(0, 128, 0)');
    style.textContent+='@media print { @supports (color:red) { #supports-target { color:red } } }';
    assert_equals(color(),'rgb(0, 128, 0)');
    style.textContent+='@supports (color:red) or invalid { #supports-target { color:red } }';
    assert_equals(color(),'rgb(0, 128, 0)');
    style.remove();node.remove();
},'Conditional groups share evaluation, cascade order and mutation invalidation');
test(()=>{
    const text='('.repeat(1000)+'color:red'+')'.repeat(1000);
    assert_equals(CSS.supports(text),true);
    assert_equals(CSS.supports('not '+text),false);
},'Deep parentheses use bounded native stack');
for(const [property,value,fallback] of [
    ['position','absolute','static'],['text-transform','uppercase','none'],
    ['border-style','solid dashed','solid'],['overflow','scroll','clip'],
    ['text-align','justify','left'],['word-break','break-all','normal'],
    ['vertical-align','top','baseline']
]) test(()=>{
    const n=document.createElement('div');
    n.style.setProperty(property,value);
    assert_equals(!!n.style.getPropertyValue(property),CSS.supports(property,value));
    n.style.cssText=`${property}:${fallback};${property}:${value}`;
    const expected=document.createElement('div');expected.style.setProperty(property,CSS.supports(property,value)?value:fallback);
    assert_equals(n.style.getPropertyValue(property),expected.style.getPropertyValue(property));
},`Unsupported declaration preserves fallback: ${property}`);
test(()=>{
    const s=document.createElement('style'),n=document.createElement('div');n.id='capability-target';
    document.head.appendChild(s);document.body.appendChild(n);
    s.textContent='#capability-target{position:static;position:absolute;text-transform:none;text-transform:uppercase}';
    assert_equals(getComputedStyle(n).position,CSS.supports('position','absolute')?'absolute':'static');
    assert_equals(getComputedStyle(n).textTransform,CSS.supports('text-transform','uppercase')?'uppercase':'none');
    // A syntactically valid variable declaration wins first; unsupported after
    // substitution becomes invalid at computed-value time, not a fall-through.
    s.textContent='#capability-target{--p:absolute;position:relative;position:var(--p)}';
    assert_equals(getComputedStyle(n).position,CSS.supports('position','absolute')?'absolute':'static');
    s.remove();n.remove();
},'Stylesheet capability filtering also checks substituted values');
test(()=>{
    const n=document.createElement('div');n.style.cssText='all:initial!important';
    assert_equals(n.style.getPropertyValue('all'),'initial');
    for(const property of n.style) {
        assert_true(CSS.supports(property,'initial'),property);
        assert_equals(n.style.getPropertyValue(property),'initial',property);
        assert_equals(n.style.getPropertyPriority(property),'important',property);
    }
    // all must neither expose unsupported longhands nor make them writable.
    for(const property of ['top','cursor','z-index']) if(!CSS.supports(property,'initial')) {
        assert_equals(n.style.getPropertyValue(property),'');
        assert_equals(n.style.getPropertyPriority(property),'');
        assert_equals(n.style.removeProperty(property),'');
    }
    assert_equals(n.style.cssText,'all: initial !important;');
},'all expansion and enumeration contain only supported properties');
