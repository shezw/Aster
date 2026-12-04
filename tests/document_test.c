/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/document.h"
#include "aster/script.h"
#include "test_memory.h"
typedef struct { Aster *owner; AsterScript *script; size_t errors, logs; bool close; } Log;
static void log_message(void *opaque,bool error,const char *text,size_t length)
{
    Log *log=opaque;
    if (error) { ++log->errors; fprintf(stderr,"JS: %.*s\n",(int)length,text); }
    else ++log->logs;
    if (log->close) {
        CHECK(aster_script_destroy(log->script)==ASTER_BUSY);
        aster_close(log->owner); CHECK(aster_destroy(log->owner)==ASTER_BUSY);
    }
}
static void evaluate(AsterScript *s,const char *source)
{ OK(aster_script_evaluate(s,source,strlen(source),"test.js",false)); }
static void parse(AsterDocument *d,const char *source,size_t chunk)
{
    AsterHTMLParser *p; AsterHTMLOptions options={.scripting=true};
    OK(aster_html_parser_create(d,NULL,&options,&p));
    size_t length=strlen(source);
    for (size_t i=0;i<length;) {
        size_t n=length-i; if (n>chunk) n=chunk;
        OK(aster_html_parser_feed(p,source+i,n,false)); i+=n;
    }
    OK(aster_html_parser_feed(p,NULL,0,true)); aster_html_parser_destroy(p);
}
static void behavior(size_t chunk)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
    Log log={.owner=a}; AsterScriptConfig config={.log=log_message,.context=&log,.stack_limit=ASTER_TEST_STACK_LIMIT,
        .execution_limit_ns=UINT64_C(10000000000)}; /* Instrumented 5,000-update stress, not the production default. */
    AsterScript *s; OK(aster_script_create(d,&config,&s)); log.script=s;
    evaluate(s,"function assert(v){if(!v)throw Error('assertion failed')} var order=[];");
    parse(d,"<!doctype html><meta charset=utf-8><body><p id=a>中文 العربية é</p>"
        "<script>document.write('<b id=w>write</b>');assert(document.getElementById('w').textContent==='write');"
        "document.write('<scr');document.write('ipt>order.push(1)</scr'+'ipt>');order.push(2);</script>"
        "<script>assert(order.join(',')==='1,2');document.getElementById('a').memo={answer:42};"
        "Promise.resolve().then(()=>order.push(3))</script><div id=z>last</div>",chunk);
    evaluate(s,"assert(order.join(',')==='1,2,3');assert(document.getElementById('a').textContent==='中文 العربية é');"
        "assert(document.getElementById('missing')===null);assert(document.querySelector('p')===document.getElementById('a'));"
        "var held=document.getElementById('a');held.remove();var heldChild=held.firstChild;held=null;");
    aster_script_collect(s);
    evaluate(s,"assert(heldChild.parentNode.memo.answer===42);assert(!heldChild.isConnected);"
        "document.body.appendChild(heldChild.parentNode);heldChild=null;");
    aster_script_collect(s);
    evaluate(s,"assert(document.getElementById('a').memo.answer===42);"
        "Promise.resolve().then(()=>order.push(4));");
    OK(aster_script_checkpoint(s)); evaluate(s,"assert(order.join(',')==='1,2,3,4')");
    evaluate(s,"var events=[];var parent=document.createElement('section');var child=document.createElement('button');"
        "document.body.appendChild(parent);parent.appendChild(child);"
        "parent.addEventListener('test',e=>{assert(e.eventPhase===1);events.push('capture')},true);"
        "child.addEventListener('test',e=>{events.push('target');parent.remove();e.preventDefault()},{once:true});"
        "parent.addEventListener('test',e=>{assert(e.eventPhase===3);events.push('bubble')});"
        "var event=new Event('test',{bubbles:true,cancelable:true});"
        "assert(child.dispatchEvent(event)===false);assert(events.join(',')==='capture,target,bubble');"
        "assert(event.target===child && event.currentTarget===null && event.eventPhase===0 && !event.isTrusted);"
        "events=[];child.dispatchEvent(new Event('test',{bubbles:true}));assert(events.join(',')==='capture,bubble');"
        "parent=null;child=null;event=null;");
    evaluate(s,"var target=new EventTarget();var passive=new Event('p',{cancelable:true});"
        "target.addEventListener('p',e=>e.preventDefault(),{passive:true});assert(target.dispatchEvent(passive));"
        "var custom=new CustomEvent('c',{detail:{v:9}});assert(custom.detail.v===9);"
        "var mutation=[];function late(){mutation.push('late')}function second(){mutation.push('second')}"
        "target.addEventListener('m',()=>{mutation.push('first');target.removeEventListener('m',second);target.addEventListener('m',late)},{once:true});"
        "target.addEventListener('m',second);target.dispatchEvent(new Event('m'));assert(mutation.join(',')==='first');"
        "target.dispatchEvent(new Event('m'));assert(mutation.join(',')==='first,late');"
        "target=null;passive=null;custom=null;");
    evaluate(s,"(()=>{let calls=0;const listener=()=>calls++;addEventListener('global-unbound',listener);"
        "dispatchEvent(new Event('global-unbound'));removeEventListener('global-unbound',listener);"
        "dispatchEvent(new Event('global-unbound'));assert(calls===1)})()");
    evaluate(s,"(()=>{const br=document.createElement('BR'),p=HTMLBRElement.prototype;"
        "assert(br instanceof HTMLBRElement && br instanceof HTMLElement && Object.getPrototypeOf(p)===HTMLElement.prototype);"
        "assert(Object.prototype.toString.call(br)==='[object HTMLBRElement]' && br.clear==='');"
        "br.clear='left';assert(br.getAttribute('clear')==='left');br.setAttribute('clear','both');assert(br.clear==='both');"
        "assert(br.cloneNode() instanceof HTMLBRElement && !(document.createElementNS('urn:test','br') instanceof HTMLBRElement));"
        "const div=document.createElement('div');div.innerHTML='<br>';assert(div.firstChild instanceof HTMLBRElement);"
        "let bad=0;try{new HTMLBRElement()}catch(e){bad+=e instanceof TypeError}"
        "try{Object.getOwnPropertyDescriptor(p,'clear').get.call(div)}catch(e){bad+=e instanceof TypeError}assert(bad===2)})()");
    /* Intrinsic paths survive author getters, detachment, GC and nested dispatch. */
    evaluate(s,"(()=>{const node=document.createElement('div'),log=[];document.body.appendChild(node);"
        "node.addEventListener('phase',e=>{log.push(1);e.stopPropagation()},true);"
        "node.addEventListener('phase',()=>log.push(2),true);node.addEventListener('phase',()=>log.push(3));"
        "node.dispatchEvent(new Event('phase',{bubbles:true}));assert(log.join(',')==='1,2');"
        "const onload=()=>log.push(4);window.addEventListener('load',onload,true);"
        "node.dispatchEvent(new Event('load',{bubbles:true}));window.removeEventListener('load',onload,true);"
        "node.remove();assert(log.length===2);let count=0;"
        "const ev=new CustomEvent('x',{get detail(){return ++count}});assert(ev.detail===1&&count===1)})()");
    evaluate(s,"(()=>{const root=document.createElement('section');let leaf=root;"
        "for(let i=0;i<20;i++)leaf=leaf.appendChild(document.createElement('div'));"
        "const e=new Event('__proto__',{bubbles:true}), seen=[];let retained;"
        "Object.defineProperty(leaf,'parentNode',{get(){throw Error('public parent getter')}});"
        "root.addEventListener('__proto__',v=>{retained=v.composedPath();root.textContent='';"
        "assert(retained.length===21&&retained[0]===leaf&&retained[20]===root);"
        "try{leaf.dispatchEvent(v);throw Error('re-entry accepted')}catch(x){assert(x.name==='InvalidStateError')}"
        "root.addEventListener('__proto__',()=>seen.push('late'));seen.push('capture')},true);"
        "leaf.addEventListener('__proto__',v=>{assert(v.currentTarget===leaf&&v.eventPhase===2);seen.push('target')});"
        "leaf.dispatchEvent(e);assert(seen.join(',')==='capture,target,late'&&e.currentTarget===null&&e.composedPath().length===0)"
        "})()");
    evaluate(s,"(()=>{class Stylus extends PointerEvent{};const reads=[];"
        "const opts=new Proxy({clientX:7.5,width:3,modifierFn:true},{get(o,k){reads.push(k);return o[k]}});"
        "const e=new Stylus('sample',opts);assert(e instanceof Stylus&&e instanceof MouseEvent&&e.type==='sample');"
        "assert(e.clientX===7.5&&e.offsetX===7.5&&e.width===3&&e.height===1&&e.getModifierState('Fn'));"
        "assert(new Set(reads).size===reads.length&&reads.indexOf('view')<reads.indexOf('clientX'));"
        "const caught={};try{new KeyboardEvent('x',{get code(){throw caught}});throw Error('getter ignored')}catch(x){assert(x===caught)};"
        "let branded=false;try{Object.getOwnPropertyDescriptor(KeyboardEvent.prototype,'ctrlKey').get.call(e)}catch(x){branded=x instanceof TypeError}assert(branded)"
        "})()");
    evaluate(s,"var nativeSeen=false;document.addEventListener('native',e=>{nativeSeen=e.isTrusted;e.preventDefault()},{once:true})");
    bool cancelled=false; OK(aster_script_dispatch_event(s,aster_document_node(d),"native",false,true,&cancelled)); CHECK(cancelled);
    evaluate(s,"assert(nativeSeen);var timers=[];var cancel=setTimeout(()=>timers.push('bad'),0);clearTimeout(cancel);"
        "queueMicrotask(()=>timers.push('micro'));setTimeout(v=>{timers.push(v);Promise.resolve().then(()=>timers.push('after'))},0,'first');"
        "setTimeout(()=>timers.push('second'),0);var interval=setInterval(()=>{timers.push('interval');clearInterval(interval)},0)");
    uint64_t next_delay; OK(aster_pump(a,8,&next_delay));
    evaluate(s,"assert(timers.join(',')==='micro,first,after,second,interval')");
    evaluate(s,"(()=>{const n=document.createElement('div'), text=document.createTextNode('text');"
        "assert(document instanceof Document && document instanceof Node && document instanceof EventTarget);"
        "assert(n instanceof HTMLElement && n instanceof Element && !(text instanceof Element));"
        "assert(text instanceof Text && text instanceof CharacterData && !('createElement' in n));"
        "assert(!('innerHTML' in document) && !('tagName' in text));"
        "assert(Object.prototype.toString.call(text)==='[object Text]');"
        "const nodes=n.childNodes,elements=n.children,spans=n.getElementsByTagName('SPAN');"
        "assert(nodes===n.childNodes && elements===n.children);"
        "assert(nodes instanceof NodeList && elements instanceof HTMLCollection && !Array.isArray(nodes));"
        "n.appendChild(text);n.innerHTML+='<span id=entry></span><span name=other></span>';"
        "assert(nodes.length===3 && elements.length===2 && spans.length===2);"
        "assert(nodes.item(3)===null && nodes[3]===undefined && nodes.item(-1)===null);"
        "assert(elements.entry===elements[0] && elements.other===elements[1]);"
        "assert(Object.keys(elements).join(',')==='0,1');assert([...spans].length===2);"
        "const fixed=n.querySelectorAll('span');n.firstElementChild.remove();assert(spans.length===1 && fixed.length===2);"
        "assert(nodes[1]===elements.other && n.childElementCount===1);n.textContent='';assert(spans.length===0);"
        "assert(Node.ELEMENT_NODE===1 && n.ELEMENT_NODE===1);"
        "for(const name of ['', '1bad', 'a b', 'x/y', 'x\\0y']){let bad=false;try{document.createElement(name)}"
        "catch(e){bad=e instanceof DOMException && e.name==='InvalidCharacterError'}assert(bad)}"
        "assert(document.createElement('中文').localName==='中文');"
        "n.setAttribute('x','v');assert(n.getAttribute('x\\0y')===null);n.removeAttribute('x\\0y');assert(n.getAttribute('x')==='v');"
        "let bad=false;try{n.setAttribute('a b','v')}catch(e){bad=e.name==='InvalidCharacterError'}assert(bad);"
        "bad=false;try{n.appendChild(n)}catch(e){bad=e.name==='HierarchyRequestError'}assert(bad);"
        "bad=false;try{n.removeChild(text)}catch(e){bad=e.name==='NotFoundError'}assert(bad);"
        "globalThis.keptCollection=n.childNodes;n.innerHTML='<b>held</b>'})()");
    aster_script_collect(s);
    evaluate(s,"assert(keptCollection[0].textContent==='held');keptCollection=null");
    evaluate(s,"(()=>{const n=document.createElement('div'),c=n.classList;assert(c===n.classList && c instanceof DOMTokenList);"
        "c.remove('x');c.toggle('x',false);assert(!n.hasAttribute('class'));"
        "n.className=' a  a b ';assert(c.length===2 && c[0]==='a' && c.item(2)===null && c[2]===undefined);"
        "assert(c.value===' a  a b ' && [...c].join(',')==='a,b');c.add('c','b');assert(n.className==='a b c');"
        "assert(c.replace('a','c') && n.className==='c b');n.className='a b c';assert(c.replace('c','a') && n.className==='a b');"
        "assert(!c.replace('x','z') && n.className==='a b');assert(c.toggle('b')===false && c.toggle('z')===true);"
        "let bad=false;try{c.add('good','bad token')}catch(e){bad=e.name==='InvalidCharacterError'}assert(bad && !c.contains('good'));"
        "bad=false;try{c.add('')}catch(e){bad=e.name==='SyntaxError'}assert(bad);"
        "let converted=false;try{c.add('',{toString(){converted=true;return 'x'}})}catch(e){}assert(converted);"
        "for(const f of [()=>c.contains(Symbol()),()=>c.item(1n),()=>n.childNodes.item(1n)]){bad=false;try{f()}catch(e){bad=e instanceof TypeError}assert(bad)}"
        "n.classList='x x y';assert(c.value==='x x y' && Object.keys(c).join(',')==='0,1');"
        "globalThis.keptTokens=c})()");
    aster_script_collect(s);
    evaluate(s,"assert(keptTokens.value==='x x y');keptTokens.add('held');assert(keptTokens[2]==='held');keptTokens=null");
    evaluate(s,"(()=>{const n=document.createElementNS('urn:aster:test','x:Thing');"
        "assert(n.localName==='Thing' && n.tagName==='x:Thing' && n.prefix==='x' && n.namespaceURI==='urn:aster:test');"
        "n.setAttributeNS('urn:attribute','a:value','one');n.setAttributeNS('urn:attribute','b:value','two');"
        "assert(n.getAttribute('a:value')==='two' && n.getAttribute('b:value')===null);"
        "assert(n.getAttributeNS('urn:attribute','value')==='two' && n.hasAttributeNS('urn:attribute','value'));"
        "const c=n.cloneNode(true);assert(c.namespaceURI===n.namespaceURI && c.prefix==='x' && c.outerHTML===n.outerHTML);"
        "n.removeAttributeNS('urn:attribute','value');assert(n.getAttributeNS('urn:attribute','value')===null);"
        "assert(n.outerHTML==='<x:Thing></x:Thing>');"
        "const h=document.createElementNS('http://www.w3.org/1999/xhtml','p:div');assert(h.tagName==='P:DIV' && h.localName==='div');"
        "assert(document.defaultView===window);let bad=false;try{document.createElementNS(null,'p:x')}catch(e){bad=e.name==='NamespaceError'}assert(bad);"
        /* DOM name validation 2026-11-15 splits only the first colon. XML output
         * has a separate QName check; this API no longer rejects the local colon. */
        "const colon=document.createElementNS('urn:x','x:y:z');assert(colon.prefix==='x' && colon.localName==='y:z');"
        "const svg=document.createElementNS('http://www.w3.org/2000/svg','linearGradient');"
        "assert(svg instanceof SVGElement && svg.matches('linearGradient') && !svg.matches('lineargradient'));"
        "assert(document.createElementNS(null,'n').matches('|n'));"
        "assert(n.matches('*|Thing') && !n.matches('|Thing'));"
        "const xml=document.createElementNS('http://www.w3.org/XML/1998/namespace','xml:lang');assert(xml.prefix==='xml')})()");
    evaluate(s,"(()=>{const n=document.createElement('DIV');n.setAttribute('DATA-X','<&\"');"
        "assert(n.getAttribute('data-x')==='<&\"');n.innerHTML='<template><b>中文</b></template><script>throw 123</script>';"
        "assert(n.firstChild.content.firstChild.textContent==='中文');const c=n.cloneNode(true);"
        "assert(c.firstChild.content!==n.firstChild.content);assert(c.outerHTML===n.outerHTML);"
        "assert(c.outerHTML.startsWith('<div data-x=\"&lt;&amp;&quot;\">'));"
        "n.innerHTML='<table><tr><td>cell</td></tr></table>';assert(n.firstChild.firstChild.localName==='tbody');"
        "n.innerHTML='<svg><linearGradient viewBox=\"0 0 1 1\"></linearGradient></svg>';"
        "assert(n.firstChild.firstChild.localName==='linearGradient');"
        "n.textContent='\\ud800😀';assert(n.textContent.charCodeAt(0)===0xd800);assert(n.innerHTML.charCodeAt(0)===0xd800);"
        "n.innerHTML='<b>\\udfff😀</b>';assert(n.firstChild.textContent.charCodeAt(0)===0xdfff);"
        "n.textContent='';assert(n.childNodes.length===0);"
        "document.body.appendChild(n);n.outerHTML='<aside id=replaced>new</aside>';assert(!n.isConnected);"
        "document.getElementById('replaced').remove()})()");
    evaluate(s,"(()=>{const n=document.createElement('div'),b=document.createElement('b');"
        "n.append('a',b,'c');assert(n.textContent==='ac' && n.childNodes.length===3);"
        "n.prepend(b,'z');assert(n.firstChild===b && n.textContent==='zac');"
        "let threw=false;try{n.append('bad',Symbol())}catch(e){threw=e instanceof TypeError}assert(threw && n.textContent==='zac');"
        "n.style.color='red';globalThis.keptStyle=n.style;})()");
    aster_script_collect(s);
    evaluate(s,"assert(keptStyle.color==='red');keptStyle.margin='2px';assert(keptStyle.marginLeft==='2px');keptStyle=null");
    aster_script_collect(s); size_t nodes=aster_document_node_count(d);
    for (size_t i=0;i<100;++i) {
        evaluate(s,"(()=>{let n=document.createElement('div');n.self=n;n.textContent='temporary';"
            "n.addEventListener('cycle',()=>n.textContent);n.classList.add('temporary');n.style.color='blue';n.style.self=n;document.body.appendChild(n);"
            "n.mouse=new MouseEvent('move',{relatedTarget:n});n.focus=new FocusEvent('focus',{relatedTarget:n});n.computed=getComputedStyle(n);n.computed.self=n;assert(n.computed.color==='rgb(0, 0, 255)');n.remove()})()");
        aster_script_collect(s); CHECK(aster_document_node_count(d)==nodes);
    }
    evaluate(s,"(()=>{for(let i=0;i<5000;i++){const n=document.createElement('div');n.innerHTML='<b>one</b><i>two</i>';"
        "n.addEventListener('cycle',()=>n.firstChild);document.body.appendChild(n);n.remove()}})()");
    aster_script_collect(s); CHECK(aster_document_node_count(d)==nodes);
    CHECK(!log.errors);
    char source[4]={'1','+','2',';'}; OK(aster_script_evaluate(s,source,sizeof(source),"un-terminated.js",false));
    log.close=true;
    CHECK(aster_script_evaluate(s,"console.log('closing')",22,"close.js",false)==ASTER_CLOSED);
    uint64_t delay; CHECK(aster_pump(a,1,&delay)==ASTER_CLOSED);
    CHECK(aster_memory_stats(a).live_blocks==1); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
}
static void observation_lifetime(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory);
    AsterDocument *d;AsterScript *s;
    AsterScriptConfig config={.stack_limit=ASTER_TEST_STACK_LIMIT};
    OK(aster_document_create(a,&d));OK(aster_script_create(d,&config,&s));
    parse(d,"<!doctype html><body></body>",5);
    aster_script_collect(s);size_t baseline=aster_document_node_count(d);
    evaluate(s,"function check(p){if(!p)throw Error('observation lifetime')} "
        "let calls=0,record;"
        "(()=>{const host=document.createElement('div'),text=document.createTextNode('a😀b');"
        "document.body.append(host);host.append(text);"
        "const observer=new MutationObserver((rows,self)=>{check(self===observer&&rows.length===2);"
        "calls++;record=rows[0];self.disconnect()});"
        "observer.observe(host,{characterDataOldValue:true,childList:true,subtree:true});"
        "check(text.length===4&&text.substringData(1,1).charCodeAt(0)===0xd83d);"
        "text.replaceData(1,2,'中');host.removeChild(text);host.remove()})()");
    aster_script_collect(s);
    OK(aster_script_checkpoint(s));
    evaluate(s,"check(calls===1&&record.oldValue==='a😀b'&&record.target.data==='a中b');"
        "check(record.addedNodes===record.addedNodes&&record.addedNodes instanceof NodeList);record=null");
    aster_script_collect(s); CHECK(aster_document_node_count(d)==baseline);
    /* A node/observer/callback cycle with no pending records can disappear.
     * A separate pending subtree batch must be releasable during shutdown. */
    evaluate(s,"(()=>{let n=document.createElement('p');"
        "new MutationObserver(()=>n).observe(n,{attributes:true})})();");
    aster_script_collect(s); CHECK(aster_document_node_count(d)==baseline);
    evaluate(s,"(()=>{let n=document.createElement('p');document.body.append(n);"
        "new MutationObserver(()=>{throw Error('ran on close')}).observe(document.body,"
        "{subtree:true,childList:true});n.remove()})()");
    OK(aster_script_destroy(s));OK(aster_document_destroy(d));OK(aster_destroy(a));
    CHECK(!memory.bytes && !memory.blocks);
}
static void creation_failures(void)
{
    const char *only=getenv("ASTER_TEST_CREATION_FAILURE");
    size_t required=0,first=only?(size_t)strtoull(only,NULL,10):0;
    for (size_t failure=first;;++failure) {
        if (getenv("ASTER_TEST_TRACE")) fprintf(stderr,"OOM position %zu\n",failure);
        TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
        size_t start=memory.calls;
        if (failure) memory.fail_at=start+failure;
        AsterScript *s=NULL; AsterScriptConfig config={.stack_limit=ASTER_TEST_STACK_LIMIT};
        AsterStatus status=aster_script_create(d,&config,&s);
        if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
        else CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        memory.fail_at=0;
        if (s) OK(aster_script_destroy(s));
        OK(aster_document_destroy(d)); CHECK(aster_memory_stats(a).live_blocks==1);
        OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
        if (only || failure==required) break;
    }
    if(only)printf("QuickJS/DOM creation: diagnostic position %zu cleaned (not full sweep)\n",first);
    else printf("QuickJS/DOM creation: %zu allocation failure positions cleaned\n",required);
}
static void operation_failures(bool script)
{
    const char *html="<!doctype html><body><b class=one><i><p>one</b>two</i><table><b>foster<tr><td>cell"
        "<template><svg><foreignObject><p>nested</p></foreignObject></svg></template></table>";
    const char *code="(()=>{class C{#x=2;value(){return this.#x}} const c=new C();"
        "switch(c.value()){case 1:throw 1;case 2:break;default:throw 2}"
        "const n=document.createElement('div');n.innerHTML='<template><b>one</b></template><i>two</i>';"
        "const copy=n.cloneNode(true);copy.addEventListener('cycle',()=>copy.childNodes);"
        "copy.dispatchEvent(new PointerEvent('cycle',{width:2,relatedTarget:n}));"
        "document.body.appendChild(copy);copy.remove();const a=[1,2,3].map(v=>v+c.value());"
        "const ns=document.createElementNS('urn:aster:fault','p:node');ns.setAttributeNS('urn:attr','a:value','test');"
        "const nc=ns.cloneNode(true);document.body.appendChild(nc);nc.remove();"
        "if(ns.getAttributeNS('urn:attr','value')!=='test')throw 4;ns.removeAttributeNS('urn:attr','value');"
        "if(a.join(',')!=='3,4,5')throw 3})()";
    size_t required=0;
    for (size_t failure=0;;++failure) {
        if (getenv("ASTER_TEST_TRACE")) fprintf(stderr,"%s OOM position %zu\n",script ? "execution" : "parser",failure);
        TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
        AsterScript *s=NULL; AsterHTMLParser *parser=NULL; Log trace_log={.owner=a};
        if (script) {
            AsterScriptConfig config={.stack_limit=ASTER_TEST_STACK_LIMIT,.log=getenv("ASTER_TEST_TRACE") ? log_message : NULL,.context=&trace_log}; OK(aster_script_create(d,&config,&s));
            parse(d,"<!doctype html><body>",7);
        }
        size_t start=memory.calls;
        if (failure) memory.fail_at=start+failure;
        AsterStatus status;
        if (script) status=aster_script_evaluate(s,code,strlen(code),"faults.js",false);
        else {
            status=aster_html_parser_create(d,NULL,NULL,&parser);
            if (status==ASTER_OK) status=aster_html_parser_feed(parser,html,strlen(html),true);
        }
        if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
        else CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        memory.fail_at=0;
        if (parser) OK(aster_html_parser_destroy(parser));
        if (script) {
            aster_script_collect(s);
            evaluate(s,"(()=>{const n=document.createElement('div');n.textContent='recovered';document.body.appendChild(n);n.remove()})()");
            OK(aster_script_destroy(s));
        }
        OK(aster_document_destroy(d)); CHECK(aster_memory_stats(a).live_blocks==1);
        /* Recovery uses the same instance, after discarding the incomplete document. */
        OK(aster_document_create(a,&d)); parse(d,"<!doctype html><p>recovered",1);
        OK(aster_document_destroy(d)); CHECK(aster_memory_stats(a).live_blocks==1);
        OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
        if (failure==required) break;
    }
    printf("%s: %zu allocation failure positions cleaned and recovered\n",script ? "JS compile/DOM mutation" : "HTML parser",required);
}
static void resource_application(const char *path)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,path));
    AsterDocument *d; OK(aster_document_create(a,&d)); Log log={.owner=a};
    AsterScriptConfig config={.log=log_message,.context=&log,.stack_limit=ASTER_TEST_STACK_LIMIT};
    AsterScript *s; OK(aster_script_create(d,&config,&s)); log.script=s;
    OK(aster_document_load(d,NULL,NULL));
    evaluate(s,"assert(document.readyState==='interactive');assert(answer===42);assert(moduleEvaluations===1)");
    uint64_t delay; OK(aster_pump(a,64,&delay));
    evaluate(s,"assert(sequence.join(',')==='classic,defer,module-start,module-end,dcl,dcl-micro,async,load');"
        "assert(document.readyState==='complete');globalThis.dynamicDone=false;"
        "import('./scripts/value.js').then(m=>{assert(m.value===42);dynamicDone=true})");
    OK(aster_script_checkpoint(s)); evaluate(s,"assert(dynamicDone && moduleEvaluations===1)");
    CHECK(!log.errors);
    AsterMemoryStats stats=aster_memory_stats(a);
    printf("Local application %s: heap peak %zu bytes\n",path,stats.peak_bytes);
    OK(aster_script_destroy(s)); OK(aster_document_destroy(d));
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
}
static void exception_cleanup(const char *path)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,path));
    AsterDocument *d; OK(aster_document_create(a,&d)); Log log={.owner=a};
    AsterScriptConfig config={.log=log_message,.context=&log,.stack_limit=ASTER_TEST_STACK_LIMIT};
    AsterScript *s; OK(aster_script_create(d,&config,&s)); log.script=s;
    parse(d,"<!doctype html><body>",1);
    evaluate(s,"var caught=false;var rejected=Promise.reject(Error('handled'));queueMicrotask(()=>rejected.catch(()=>caught=true))");
    OK(aster_script_checkpoint(s)); CHECK(!log.errors);
    evaluate(s,"if(!caught)throw Error('handler did not run');Promise.reject(Error('unhandled-test'))");
    uint64_t delay; OK(aster_script_checkpoint(s)); CHECK(!log.errors);
    OK(aster_pump(a,8,&delay)); CHECK(log.errors==1);
    CHECK(aster_script_evaluate(s,"function (",10,"invalid.js",false)==ASTER_INVALID); CHECK(log.errors==2);
    evaluate(s,"import('./does-not-exist.js')");
    OK(aster_script_checkpoint(s)); CHECK(log.errors==2);
    OK(aster_pump(a,8,&delay)); CHECK(log.errors==3);
    evaluate(s,"var eventLog=[], reason={}, p=Promise.reject(reason);"
        "onunhandledrejection=e=>{if(e.promise!==p||e.reason!==reason||!e.isTrusted||!e.cancelable||e.bubbles)throw Error('rejection payload');"
        "e.preventDefault();eventLog.push(e.type)};"
        "onrejectionhandled=e=>{if(e.promise!==p||e.reason!==reason||!e.isTrusted||e.cancelable)throw Error('late handler payload');"
        "eventLog.push(e.type)}");
    OK(aster_script_checkpoint(s));OK(aster_pump(a,8,&delay));CHECK(log.errors==3);
    evaluate(s,"if(eventLog.join()!=='unhandledrejection')throw Error('notification');p.catch(()=>{});"
        "if(eventLog.length!==1)throw Error('synchronous rejectionhandled')");
    OK(aster_pump(a,8,&delay));CHECK(log.errors==3);
    evaluate(s,"if(eventLog.join()!=='unhandledrejection,rejectionhandled')throw Error('late handler');"
        "p=Promise.reject(reason);queueMicrotask(()=>p.catch(()=>{}));");
    OK(aster_script_checkpoint(s));OK(aster_pump(a,8,&delay));CHECK(log.errors==3);
    evaluate(s,"if(eventLog.length!==2)throw Error('caught in microtask');"
        "onunhandledrejection=e=>e.preventDefault();var weakPromise,weakReason;"
        "(()=>{const r={},p=Promise.reject(r);weakPromise=new WeakRef(p);weakReason=new WeakRef(r)})();");
    OK(aster_script_checkpoint(s));OK(aster_pump(a,8,&delay));aster_script_collect(s);
    evaluate(s,"if(weakPromise.deref()||weakReason.deref())throw Error('reported rejection retained');"
        "Promise.reject({queuedAtClose:true});");
    OK(aster_script_checkpoint(s));
    evaluate(s,"globalThis.pending=new Promise(()=>{});setTimeout(()=>document.createElement('p'),60000)");
    OK(aster_script_destroy(s)); OK(aster_document_destroy(d)); CHECK(aster_memory_stats(a).live_blocks>1); /* Mounted app. */
    aster_close(a); CHECK(aster_memory_stats(a).live_blocks==1);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
}
typedef struct { Aster *a; AsterDocument *d; AsterHTMLParser *p; size_t calls; } ParseClose;
static void close_in_parse(void *opaque,const char *code,size_t line,size_t column)
{
    (void)code; (void)line; (void)column; ParseClose *c=opaque; ++c->calls;
    CHECK(aster_document_destroy(c->d)==ASTER_BUSY); CHECK(aster_html_parser_destroy(c->p)==ASTER_BUSY);
    aster_document_collect(c->d); aster_close(c->a); CHECK(aster_destroy(c->a)==ASTER_BUSY);
}
static void byte_input_and_close(void)
{
    const char source[]="<!doctype html><p>\xe2(\xa1\xed\xa0\x80\xf0\x9f\x8c\x8d\r\n";
    for (size_t chunk=1;chunk<=sizeof(source);chunk*=7) {
        TestMemory memory={0}; Aster *a=test_instance(&memory); AsterDocument *d; OK(aster_document_create(a,&d));
        parse(d,source,chunk);
        char *html; size_t length; OK(aster_node_serialize(aster_document_node(d),false,&html,&length));
        CHECK(strstr(html,"�(����🌍\n")!=NULL); aster_free(a,html);
        OK(aster_document_destroy(d)); OK(aster_document_create(a,&d));
        ParseClose close={.a=a,.d=d}; AsterHTMLOptions options={.error=close_in_parse,.context=&close};
        OK(aster_html_parser_create(d,NULL,&options,&close.p));
        CHECK(aster_html_parser_feed(close.p,"<p>",3,true)==ASTER_CLOSED); CHECK(close.calls);
        OK(aster_html_parser_destroy(close.p));
        aster_close(a); CHECK(aster_memory_stats(a).live_blocks==1); OK(aster_destroy(a)); CHECK(!memory.blocks);
    }
}
static void document_selection_lifetime(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);
    AsterDocument *doc;AsterScript *script;
    OK(aster_document_create(a,&doc));
    OK(aster_script_create(doc,&(AsterScriptConfig){.stack_limit=ASTER_TEST_STACK_LIMIT},&script));
    parse(doc,"<p id='p'>A😀BCD</p>",2);
    evaluate(script,
        "const sel=getSelection(), p=document.getElementById('p'), t=p.firstChild, r=document.createRange();"
        "function check(value,context){if(!value)throw Error(context)}"
        "r.setStart(t,1);r.setEnd(t,4);sel.addRange(r);"
        "check(sel===document.getSelection() && sel.getRangeAt(0)===r,'range identity');"
        "let tail=t.splitText(3);"
        "check(r.startContainer===t && r.endContainer===tail && r.endOffset===1 && String(r)==='😀B','split');"
        "tail.insertData(0,'*');check(r.endOffset===2 && String(sel)==='😀*B','insert');"
        "p.normalize();check(r.endContainer===t && r.endOffset===5 && String(r)==='😀*B','merge');"
        "sel.setBaseAndExtent(t,5,t,1);check(sel.anchorOffset===5 && sel.focusOffset===1,'reverse');"
        "const old=sel.getRangeAt(0);sel.collapse(t,0);check(old!==sel.getRangeAt(0) && String(old)==='😀*B','replacement');"
        "p.removeChild(t);check(sel.anchorNode===p && sel.anchorOffset===0 && r.collapsed,'removed subtree');");
    OK(aster_script_destroy(script));OK(aster_document_destroy(doc));
    CHECK(aster_memory_stats(a).live_blocks==1);
    OK(aster_destroy(a));CHECK(!memory.blocks && !memory.bytes);
}
int main(int argc,char **argv)
{
    document_selection_lifetime(); observation_lifetime(); behavior(1); behavior(7); behavior(4096); creation_failures(); operation_failures(false); operation_failures(true); byte_input_and_close();
    CHECK(argc==2); char path[2048];
    CHECK(snprintf(path,sizeof(path),"%s/document",argv[1])<(int)sizeof(path)); resource_application(path); exception_cleanup(path);
    CHECK(snprintf(path,sizeof(path),"%s/document.astp",argv[1])<(int)sizeof(path)); resource_application(path);
    puts("Document/script ownership, Unicode byte chunks, document.write and shutdown passed");
    return 0;
}
