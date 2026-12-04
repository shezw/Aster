/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
test(()=>{
    const i=document.implementation,d=i.createHTMLDocument();
    assert_equals(document.implementation,i);assert_true(i instanceof DOMImplementation);assert_not_equals(d.implementation,i);
    assert_equals(d.implementation,d.implementation);assert_equals(Object.prototype.toString.call(i),'[object DOMImplementation]');
    assert_throws_js(TypeError,()=>new DOMImplementation());assert_throws_js(TypeError,()=>i.createHTMLDocument.call({}));
    assert_true(i.hasFeature('nothing','99'));assert_throws_js(TypeError,()=>i.hasFeature.call({}));
    assert_equals(DOMImplementation.length,0);assert_equals(i.createHTMLDocument.length,0);
    assert_throws_js(TypeError,()=>Object.getOwnPropertyDescriptor(Document.prototype,'implementation').get.call(document.body));
},'DOMImplementation identity, private receiver and constructor');
test(()=>{
    const d=document.implementation.createHTMLDocument('title');
    assert_equals(d.ownerDocument,null);assert_equals(d.defaultView,null);assert_true(d.isConnected);
    assert_equals(d.compatMode,'CSS1Compat');assert_equals(d.contentType,'text/html');assert_equals(d.characterSet,'UTF-8');
    assert_equals(d.charset,'UTF-8');assert_equals(d.inputEncoding,'UTF-8');assert_equals(d.childNodes.length,2);
    assert_equals(d.doctype.name,'html');assert_equals(d.doctype.publicId,'');assert_equals(d.doctype.systemId,'');
    assert_equals(d.doctype.ownerDocument,d);assert_equals(d.documentElement.ownerDocument,d);assert_equals(d.body.ownerDocument,d);
    assert_equals(d.documentElement.namespaceURI,'http://www.w3.org/1999/xhtml');assert_equals(d.head.firstChild.localName,'title');
    assert_equals(d.title,'title');
},'Inert HTML document has independent tree, metadata and no browsing context');
test(()=>assert_equals(document.implementation.createHTMLDocument().readyState,'complete'),'Inert document readiness');
test(()=>assert_equals(getComputedStyle(document.implementation.createHTMLDocument().body).color,''),'Inert document computed style');
for(const [value,expected,given] of [[undefined,'',false],['','',true],[null,'null',true],[0,'0',true],[' a\t b\n c ','a b c',true]])
    test(()=>{const d=document.implementation.createHTMLDocument(value);assert_equals(d.title,expected);
        assert_equals(d.head.childNodes.length,given ? 1 : 0);if(given)assert_equals(d.head.firstChild.firstChild.nodeType,Node.TEXT_NODE);
    },'Optional title '+String(value));
test(()=>{
    assert_throws_js(TypeError,()=>document.implementation.createHTMLDocument(Symbol()));
    const d=document.implementation.createHTMLDocument();d.title=' a  b\n c ';assert_equals(d.title,'a b c');
    assert_equals(d.head.firstChild.textContent,' a  b\n c ');d.title='';assert_equals(d.head.firstChild.childNodes.length,0);
    d.head.remove();d.title='ignored';assert_equals(d.title,'');
},'Title creation, normalization and mutation');
test(()=>{
    const d=document.implementation.createHTMLDocument();d.body.innerHTML='<section><b id=foreign>hi</b></section>';
    const n=d.getElementById('foreign');assert_equals(n.ownerDocument,d);assert_equals(n.firstChild.ownerDocument,d);
    assert_equals(document.getElementById('foreign'),null);assert_equals(d.querySelector('section').firstChild,n);
    n.outerHTML='<i id=next>new</i>';assert_equals(d.getElementById('next').ownerDocument,d);
    d.body.prepend('first');assert_equals(d.body.firstChild.ownerDocument,d);
},'Fragment parsing and string insertion use the receiving document');
test(()=>{
    const d=document.implementation.createHTMLDocument(),n=d.createElement('div');let calls=0;
    n.expando={value:42};n.addEventListener('ping',()=>calls++);n.innerHTML='<span>text</span>';d.body.appendChild(n);
    const c=n.firstChild,s=n.style;n.style.color='red';
    try {assert_equals(document.body.appendChild(n),n);assert_equals(n.ownerDocument,document);assert_equals(c.ownerDocument,document);
        assert_equals(c.firstChild.ownerDocument,document);assert_equals(n.style,s);assert_equals(s.color,'red');
        assert_equals(n.expando.value,42);n.dispatchEvent(new Event('ping'));assert_equals(calls,1);assert_equals(d.body.childNodes.length,0);
        assert_equals(d.adoptNode(n),n);assert_equals(n.parentNode,null);assert_equals(n.ownerDocument,d);assert_equals(c.ownerDocument,d);
    }finally{n.remove();}
},'Adoption preserves identity, wrappers, listeners and descendants');
test(()=>{
    const a=document.implementation.createHTMLDocument(),b=document.implementation.createHTMLDocument();
    a.createElementNS('urn:one','x:first');b.createElementNS('urn:other','z:occupied');
    const n=a.createElementNS('urn:two','x:item');n.setAttributeNS('urn:attribute','a:value','kept');a.body.appendChild(n);
    b.adoptNode(n);assert_equals(n.namespaceURI,'urn:two');assert_equals(n.prefix,'x');assert_equals(n.getAttributeNS('urn:attribute','value'),'kept');
    assert_equals(n.ownerDocument,b);assert_true(n.matches('*|item'));
    n.setAttributeNS('urn:attribute','q:value','changed');assert_equals(n.getAttributeNS('urn:attribute','value'),'changed');
},'Adoption remaps document-local element and attribute namespace IDs');
test(()=>{
    const d=document.implementation.createHTMLDocument(),n=d.createElement('div');n.innerHTML='<b>child</b>';
    const c=document.importNode(n,true);assert_not_equals(c,n);assert_equals(c.ownerDocument,document);assert_equals(c.firstChild.ownerDocument,document);
    assert_equals(c.outerHTML,n.outerHTML);assert_equals(n.ownerDocument,d);assert_equals(document.importNode(n,false).childNodes.length,0);
    assert_throws_dom('NotSupportedError',()=>document.importNode(d));assert_throws_dom('NotSupportedError',()=>document.adoptNode(d));
},'Import copies into the receiver without moving the original');
test(()=>{
    const d=document.implementation.createHTMLDocument(),f=d.createDocumentFragment(),a=d.createElement('div'),b=d.createElement('span');
    f.append(a,b);try {document.body.appendChild(f);assert_equals(f.ownerDocument,d);assert_equals(a.ownerDocument,document);
        assert_equals(b.ownerDocument,document);assert_equals(f.childNodes.length,0);assert_equals(a.nextSibling,b);
    }finally{a.remove();b.remove();}
},'Foreign fragment insertion adopts its descendants and empties the fragment');
test(()=>{
    const d=document.implementation.createHTMLDocument(),n=d.createElement('div');n.innerHTML='<b>text</b>';
    assert_equals(document.importNode(n).childNodes.length,0);assert_equals(document.importNode(n,undefined).childNodes.length,0);
    assert_equals(document.importNode(n,null).childNodes.length,1);
    assert_equals(document.importNode(n,{}).childNodes.length,1);
    assert_equals(document.importNode(n,{selfOnly:true}).childNodes.length,0);
    let order=[];document.importNode(n,{get customElementRegistry(){order.push('registry');return undefined},get selfOnly(){order.push('self');return false}});
    assert_array_equals(order,['registry','self']);
    order=[];assert_throws_js(TypeError,()=>document.importNode({}, {get selfOnly(){order.push('bad')}}));assert_array_equals(order,[]);
},'Import boolean and dictionary conversion, and invalid-node precedence');
test(()=>{
    const d=document.implementation.createHTMLDocument(),n=d.createElement('div');d.body.appendChild(n);
    assert_throws_dom('HierarchyRequestError',()=>document.appendChild(n));assert_equals(n.ownerDocument,d);assert_equals(n.parentNode,d.body);
    const f=d.createDocumentFragment();f.append(d.createElement('i'),d.createElement('b'));
    assert_throws_dom('HierarchyRequestError',()=>document.appendChild(f));assert_equals(f.childNodes.length,2);assert_equals(f.ownerDocument,d);
},'Invalid insertion checks precede cross-document adoption');
test(()=>{
    const d=document.implementation.createHTMLDocument(),n=d.createElement('div'),s=n.style;
    s.cssText='--m:2px 4px;margin:var(--m)';s.marginLeft='10px';assert_equals(s.length,5);
    try {document.body.appendChild(n);assert_equals(n.style,s);assert_equals(s.length,5);assert_equals(s.marginTop,'');
        assert_equals(getComputedStyle(n).marginTop,'2px');assert_equals(getComputedStyle(n).marginLeft,'10px');
        d.adoptNode(n);assert_equals(s.length,5);assert_equals(s.marginLeft,'10px');
    }finally{n.remove();}
},'Adoption preserves pending shorthand entries rather than reparsing cssText');
test(()=>{
    const d=document.implementation.createHTMLDocument(),a=d.createElement('div'),b=d.createElement('div');d.body.append(a,b);
    assert_equals(d.adoptNode(a),a);assert_equals(a.parentNode,null);assert_equals(a.ownerDocument,d);assert_equals(d.body.firstChild,b);
},'Same-document adoption detaches the node');
test(()=>{
    const a=document.createElement('template'),b=document.createElement('template'),inert=a.content.ownerDocument;
    assert_not_equals(inert,document);assert_equals(inert,b.content.ownerDocument);assert_equals(a.ownerDocument,document);
    assert_equals(inert.defaultView,null);assert_equals(inert.documentElement,null);assert_equals(inert.doctype,null);
    assert_equals(inert.body,null);assert_equals(inert.contentType,'text/html');assert_equals(a.content.parentNode,null);
    assert_false(a.content.isConnected);
},'Templates in one HTML document share a distinct inert owner');
test(()=>{
    const a=document.createElement('template');a.innerHTML='<div>text<template><b>nested</b></template></div>';
    const inert=a.content.ownerDocument,div=a.content.firstChild,nested=div.lastChild;
    assert_equals(div.ownerDocument,inert);assert_equals(div.firstChild.ownerDocument,inert);
    assert_equals(nested.ownerDocument,inert);assert_equals(nested.content.ownerDocument,inert);
    assert_equals(nested.content.firstChild.ownerDocument,inert);
    assert_equals(inert.createElement('template').content.ownerDocument,inert);
},'Nested template contents reuse the existing inert document');
test(()=>{
    const a=document.implementation.createHTMLDocument(),b=document.implementation.createHTMLDocument();
    const t=a.createElement('template');t.innerHTML='<i>text<template><b>nested</b></template></i>';
    const content=t.content,child=content.firstChild,nested=child.lastChild,old=content.ownerDocument;
    const ordinary=a.createElement('span');t.appendChild(ordinary);const destination=b.createElement('template').content.ownerDocument;
    b.adoptNode(t);assert_equals(t.ownerDocument,b);assert_equals(t.content,content);assert_equals(child,content.firstChild);
    assert_not_equals(content.ownerDocument,old);assert_equals(content.ownerDocument,destination);
    assert_equals(child.ownerDocument,destination);assert_equals(child.firstChild.ownerDocument,destination);
    assert_equals(nested.content.ownerDocument,destination);assert_equals(nested.content.firstChild.ownerDocument,destination);
    assert_equals(ordinary.ownerDocument,b);
},'Adopting a template separates ordinary children from inert contents');
test(()=>{
    const a=document.implementation.createHTMLDocument(),t=a.createElement('template');
    t.innerHTML='<div><template><b>nested</b></template></div>';
    const content=t.content;assert_equals(document.adoptNode(content),content);assert_equals(t.content,content);
    assert_equals(content.ownerDocument,document);assert_equals(content.firstChild.ownerDocument,document);
    const inert=document.createElement('template').content.ownerDocument;
    assert_equals(content.firstChild.firstChild.content.ownerDocument,inert);
    document.adoptNode(t);assert_equals(t.content,content);assert_equals(content.ownerDocument,inert);
},'Explicitly adopted template fragment and later host adoption use separate steps');
test(()=>{
    const a=document.implementation.createHTMLDocument(),t=a.createElement('template');t.innerHTML='<div><template><b>text</b></template></div>';
    const shallow=document.importNode(t,false),deep=document.importNode(t,true),local=t.cloneNode(true);
    const inert=document.createElement('template').content.ownerDocument;
    assert_equals(shallow.content.childNodes.length,0);assert_equals(shallow.content.ownerDocument,inert);
    assert_equals(deep.ownerDocument,document);assert_equals(deep.content.ownerDocument,inert);
    assert_equals(deep.content.firstChild.ownerDocument,inert);assert_equals(deep.content.firstChild.firstChild.content.firstChild.ownerDocument,inert);
    assert_equals(deep.innerHTML,t.innerHTML);assert_equals(local.content.ownerDocument,t.content.ownerDocument);
    assert_not_equals(local.content,t.content);assert_not_equals(local.content.firstChild,t.content.firstChild);
},'Template cloning and import preserve contents and choose destination inert owners');
test(()=>{
    const a=document.implementation.createHTMLDocument(),t=a.createElement('template');t.innerHTML='<b>text</b>';
    const inert=t.content.ownerDocument;try{
        document.body.appendChild(t.content);assert_equals(t.content.ownerDocument,inert);assert_equals(t.content.childNodes.length,0);
        assert_equals(document.body.lastChild.ownerDocument,document);assert_equals(document.body.lastChild.textContent,'text');
    }finally{document.body.lastChild.remove();}
},'Inserting template contents transfers children without adopting the fragment');
test(()=>{
    const a=document.implementation.createHTMLDocument(),b=document.implementation.createHTMLDocument();
    const t=a.createElement('template'),inert=t.content.ownerDocument;
    const item=inert.createElementNS('urn:item','i:item');item.setAttributeNS('urn:attribute','a:value','kept');t.content.appendChild(item);
    b.createElement('template').content.ownerDocument.createElementNS('urn:occupied','o:item');
    b.adoptNode(t);assert_equals(item.ownerDocument,t.content.ownerDocument);assert_equals(item.namespaceURI,'urn:item');
    assert_equals(item.prefix,'i');assert_equals(item.getAttributeNS('urn:attribute','value'),'kept');
},'Template adoption remaps namespace IDs into the inert destination');
test(()=>{
    const a=document.implementation.createHTMLDocument(),t=a.createElement('template'),inert=t.content.ownerDocument;
    t.innerHTML='<b>text</b>';document.adoptNode(t.content);
    const copy=t.cloneNode(true);assert_equals(copy.content.ownerDocument,inert);assert_equals(copy.content.firstChild.ownerDocument,inert);
    assert_equals(t.content.ownerDocument,document);assert_equals(copy.innerHTML,t.innerHTML);
},'Cloning a template whose contents were independently adopted restores inert ownership');

test(()=>{
    const d=document.implementation.createHTMLDocument('other'),range=d.createRange();
    const table=d.createElement('table'),text=d.createTextNode('x');
    table.appendChild(text);
    const markup={toString(){range.setStart(text,1);return '<tr><td>row</td></tr>';}};
    const fragment=range.createContextualFragment(markup);
    assert_equals(fragment.ownerDocument,d);
    assert_equals(fragment.firstChild.localName,'tbody');
    assert_equals(fragment.querySelector('td').textContent,'row');
    assert_equals(text.parentNode,table);
    assert_equals(table.childNodes.length,1);
    const box=d.createElement('textarea'),comment=d.createComment('');
    box.appendChild(comment);range.selectNodeContents(comment);
    assert_equals(range.createContextualFragment('<b>&amp;</b>').firstChild.data,'<b>&</b>');
    range.selectNodeContents(d.createDocumentFragment());
    assert_equals(range.createContextualFragment('\uD800').firstChild.data,'\uD800');
    assert_throws_js(TypeError,()=>Range.prototype.createContextualFragment.call({},''));
},'Range uses the start node after string conversion and preserves the node document');
test(()=>{
    const container=document.createElement('div'),range=document.createRange();
    document.body.appendChild(container);
    window.fragmentCalls=0;
    try{
        range.selectNodeContents(container);
        const source='<script>window.fragmentCalls++<'+ '/script>';
        const fragment=range.createContextualFragment(source), script=fragment.firstChild;
        assert_equals(window.fragmentCalls,0);
        assert_true(script.async);
        container.appendChild(fragment);
        assert_equals(window.fragmentCalls,1);
        script.remove();container.appendChild(script);
        assert_equals(window.fragmentCalls,1);
        container.innerHTML=source;container.insertAdjacentHTML('beforeend',source);
        assert_equals(window.fragmentCalls,1);
    }finally{container.remove();delete window.fragmentCalls;}
},'Range fragment scripts run on connection once and markup setters retain their original behavior');
test(()=>{
    let constructed=0,connected=0;
    class FragmentCard extends HTMLElement {
        constructor(){super();constructed++;}
        connectedCallback(){connected++;}
    }
    customElements.define('contextual-fragment-card',FragmentCard);
    const fragment=document.createRange().createContextualFragment('<contextual-fragment-card></contextual-fragment-card>');
    assert_true(fragment.firstChild instanceof FragmentCard);
    assert_equals(constructed,1);assert_equals(connected,0);
    const box=document.createElement('div');document.body.appendChild(box);
    try{box.appendChild(fragment);assert_equals(constructed,1);assert_equals(connected,1);}
    finally{box.remove();}
},'Contextual fragment upgrades custom elements separately from their connected callback');
