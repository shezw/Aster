/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const makeStyle = text => { const n = document.createElement('div'); if (text !== undefined) n.setAttribute('style', text); return n; };
test(() => {
    const n=makeStyle(),s=n.style; assert_equals(n.style,s); assert_true(s instanceof CSSStyleDeclaration);
    assert_equals(s.parentRule,null); assert_equals(s.length,0); assert_equals(s.item(0),''); assert_equals(s[0],undefined);
    assert_equals(n.hasAttribute('style'),false);
    assert_throws_js(TypeError,()=>new CSSStyleDeclaration());
    assert_throws_js(TypeError,()=>CSSStyleDeclaration.prototype.getPropertyValue.call({},'color'));
},'SameObject, branding, initially absent attribute');
test(()=>assert_equals(Object.prototype.toString.call(makeStyle().style),'[object CSSStyleProperties]'),'CSSStyleProperties interface introduced by current CSSOM');
test(() => {
    const n=makeStyle('color:RED!important;color:blue;margin:1px 2px 3px 2px;ignored:x;padding:bad'),s=n.style;
    assert_equals(s.color,'red'); assert_equals(s.getPropertyPriority('COLOR'),'important');
    assert_equals(s.margin,'1px 2px 3px'); assert_equals(s.marginLeft,'2px');
    assert_array_equals(Array.from(s),['margin-top','margin-right','margin-bottom','margin-left','color']);
    assert_equals(s.cssText,'margin: 1px 2px 3px; color: red !important;');
    s.color='blue'; assert_equals(s.color,'blue'); assert_equals(s.getPropertyPriority('color'),'');
    assert_equals(n.getAttribute('style'),s.cssText);
},'Parse importance, expansion, enumeration, canonical attribute update');
test(() => {
    const n=makeStyle(),s=n.style; s['background-color']='RED'; assert_equals(s.backgroundColor,'red');
    s.setProperty('padding','3px','IMPORTANT'); assert_equals(s.getPropertyPriority('padding'),'important');
    s.removeProperty('padding'); assert_equals(s.paddingTop,'');
    assert_equals(s.removeProperty('unknown'),''); s.setProperty('color','blue','no'); assert_equals(s.color,'');
    s.padding='-1px'; assert_equals(s.padding,''); s.foo='expando'; assert_equals(s.foo,'expando');
    assert_equals(s.getPropertyValue('foo'),''); assert_equals(s.length,1);
},'Aliases, setters, priority, invalid values and expandos');
test(()=>{const s=makeStyle('padding:3px!important').style;assert_equals(s.removeProperty('padding'),'3px');},'CSSOM removeProperty returns the prior shorthand value');
test(() => {
    const n=makeStyle('color:red'),s=n.style;
    n.setAttribute('style','color:blue; padding:4px'); assert_equals(s.color,'blue'); assert_equals(s.padding,'4px');
    n.removeAttribute('style'); assert_equals(s.cssText,'');
    n.setAttributeNS(null,'style','color:green'); assert_equals(s.color,'green');
    n.removeAttributeNS(null,'style'); assert_equals(s.length,0);
    n.style='color: purple'; assert_equals(s.color,'purple'); assert_equals(n.style,s);
    s.cssText='height:12px'; assert_equals(s.color,''); assert_equals(s.height,'12px');
},'External attribute replacement/removal and cssText forwarding remain live');
test(() => {
    const n=makeStyle('--m:2px 4px;margin:var(--m)'),s=n.style;
    assert_equals(s.margin,'var(--m)'); assert_equals(s.marginTop,'');
    s.marginLeft='10px'; assert_equals(s.margin,''); assert_equals(s.length,5);
    assert_equals(s.cssText,'--m: 2px 4px; margin-top: ; margin-right: ; margin-bottom: ; margin-left: 10px;');
    assert_equals(s.removeProperty('margin-top'),''); assert_equals(s.length,4);
    const text=n.getAttribute('style'); s.cssText=text;
    assert_equals(s.length,2); assert_equals(s.marginLeft,'10px');
},'Pending shorthand entries survive setters and are reparsed on cssText assignment');
test(()=>{
    const n=makeStyle('--m:2px 4px;margin:var(--m)'),s=n.style;s.marginLeft='10px';
    n.setAttribute('style',n.getAttribute('style'));assert_equals(s.length,2);
},'CSSOM attribute change steps reparse an identical style string');
test(() => {
    const s=makeStyle().style; s.setProperty('--Case','red'); s.setProperty('--case','blue');
    assert_equals(s.getPropertyValue('--Case'),'red'); assert_equals(s.getPropertyValue('--case'),'blue');
    s.setProperty('--empty',' '); assert_equals(s.getPropertyValue('--empty'),''); assert_equals(s.length,3);
    s.setProperty('--Case','initial'); assert_equals(s.getPropertyValue('--Case'),'initial');
    s.setProperty('--Case','var(--case)'); assert_equals(s.getPropertyValue('--Case'),'var(--case)');
    assert_equals(s.removeProperty('--case'),'blue'); assert_equals(s.length,2);
},'Custom property case, empty token stream and unresolved values');
test(() => {
    const s=makeStyle('margin:2px').style; assert_equals(s[0],'margin-top'); assert_equals(s.item(-1),'');
    assert_equals(s.item(4294967296),'margin-top'); assert_equals(s.item(NaN),'margin-top');
    assert_array_equals(Object.keys(s).filter(k=>/^[0-9]+$/.test(k)),['0','1','2','3']); assert_true('0' in s); assert_false('4' in s);
    assert_throws_js(TypeError,()=>s.item(1n)); assert_throws_js(TypeError,()=>s.item(Symbol()));
},'Indexed declaration access and Web IDL unsigned-long conversion');
test(()=>{const s=makeStyle('color:red').style;assert_false(Reflect.set(s,'0','width'));},'Readonly index rejects assignment');
test(()=>{const s=makeStyle('color:red').style;assert_false(Reflect.deleteProperty(s,'0'));},'Readonly index rejects deletion');
test(() => {
    const s=makeStyle('color:red').style;
    for(const run of [()=>s.getPropertyValue(),()=>s.getPropertyPriority(),()=>s.setProperty('x'),()=>s.removeProperty(),()=>s.item(),()=>s.setProperty(Symbol(),'x'),()=>s.setProperty('color',Symbol()),()=>s.setProperty('color','red',Symbol()),()=>{s.color=Symbol();}])
        assert_throws_js(TypeError,run);
    assert_equals(s.color,'red'); s.setProperty('color',null); assert_equals(s.color,'');
    s.color='red'; s.color=null; assert_equals(s.color,'');
    s.color='red'; s.setProperty('color','blue',null); assert_equals(s.color,'blue');
    const calls=[]; s.setProperty({toString(){calls.push('name');return 'color';}},{toString(){calls.push('value');return 'green';}},{toString(){calls.push('priority');return '';}});
    assert_array_equals(calls,['name','value','priority']); assert_equals(s.color,'green');
},'Required arguments, null/symbol conversions, conversion order');
for(const [source,name,value] of [
    ['border:2px solid #f00','border','2px solid rgb(255, 0, 0)'],
    ['border-radius:10px 20px/30px 40px','border-radius','10px 20px / 30px 40px'],
    ['flex:1','flex','1 1 0%'],['gap:3px 3px','gap','3px'],['margin:0','margin','0px'],
    ['font-family:My Font, SERIF','font-family','"My Font", serif'],
    ['font-family:"My Font",sans-serif','font-family','"My Font", sans-serif'],
    ['color:hsl(120,100%,50%)','color','rgb(0, 255, 0)'],
    ['color:rgba(255,0,0,.5)','color','rgba(255, 0, 0, 0.5)'],
    ['padding:1px;padding-left:2px!important','padding','']
]) test(()=>assert_equals(makeStyle(source).style.getPropertyValue(name),value),'Specified serialization '+source);
for(const [value,expected] of [['a b','a\\ b'],['0a','\\30 a'],['-1a','-\\31 a'],['-','\\-'],['--x','--x'],['\0','�'],['a\n','a\\a '],['中','中']])
    test(()=>assert_equals(CSS.escape(value),expected),'CSS.escape '+JSON.stringify(value));
test(()=>{assert_throws_js(TypeError,()=>CSS.escape());assert_throws_js(TypeError,()=>CSS.escape(Symbol()));},'CSS.escape argument conversion');

test(() => {
    const n=makeStyle('--gap:0px; width:10px; margin:1px 2px'), style=n.style;
    const original=n.getAttribute('style');
    const observer=new MutationObserver(()=>{});
    observer.observe(n,{attributes:true,attributeOldValue:true});
    style.setProperty('--gap','0px');
    style.width='10.0px';
    style.margin='1px 2px';
    assert_equals(observer.takeRecords().length,0);
    assert_equals(n.getAttribute('style'),original);
    style.setProperty('--gap','0px','important');
    const records=observer.takeRecords();
    assert_equals(records.length,1);
    assert_equals(records[0].oldValue,original);
    style.setProperty('--gap','1px','important');
    assert_equals(observer.takeRecords().length,1);
    style.setProperty('--gap','1px','important');
    assert_equals(observer.takeRecords().length,0);
    observer.disconnect();
},'Repeated specified declarations preserve authored style text and mutation records');
test(() => {
    const n=makeStyle('margin-left:1px;margin-inline-start:2px');
    const observer=new MutationObserver(()=>{});
    observer.observe(n,{attributes:true});
    n.style.marginLeft='1px';
    assert_equals(observer.takeRecords().length,1);
    assert_equals(n.style.item(n.style.length-1),'margin-left');
    n.style.marginLeft='1px';
    assert_equals(observer.takeRecords().length,0);
    n.setAttribute('style',n.getAttribute('style'));
    assert_equals(observer.takeRecords().length,1);
    n.style.cssText=n.style.cssText;
    assert_equals(observer.takeRecords().length,1);
    observer.disconnect();
},'Logical mapping order, setAttribute and cssText retain observable writes');
test(() => {
    const n=makeStyle('margin:var(--space)');
    n.style.marginLeft='3px';
    n.style.setProperty('margin','var(--space)');
    assert_equals(n.style.margin,'var(--space)');
    assert_equals(n.style.marginLeft,'');
    n.style.setProperty('margin','var(--other)');
    assert_equals(n.style.margin,'var(--other)');
},'Setting a partially replaced pending shorthand reunites its longhands');
