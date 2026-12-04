/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const X='http://www.w3.org/1999/xhtml',S='http://www.w3.org/2000/svg',NS='http://www.w3.org/2000/xmlns/';
const xml=(text,type='application/xml')=>new DOMParser().parseFromString(text,type);
const serialize=node=>new XMLSerializer().serializeToString(node);
test(()=>{
    const d=document.implementation.createDocument(null,'root');
    assert_true(d instanceof XMLDocument);assert_true(d instanceof Document);
    assert_equals(d.contentType,'application/xml');assert_equals(d.defaultView,null);
    assert_equals(d.documentElement.tagName,'root');assert_equals(d.documentElement.namespaceURI,null);
    assert_equals(d.createElement('MiXeD').localName,'MiXeD');
    assert_equals(document.createElement('MiXeD').localName,'mixed');
},'XML factory creates a distinct XML document');
test(()=>{
    const d=document.implementation.createDocument(X,'html');
    assert_equals(d.contentType,'application/xhtml+xml');assert_equals(d.body,null);
    const n=d.createElement('DIV');assert_equals(n.tagName,'DIV');assert_equals(n.localName,'DIV');assert_equals(n.namespaceURI,X);
    n.setAttribute('NaMe','value');assert_equals(n.getAttribute('name'),null);assert_equals(n.getAttribute('NaMe'),'value');
    d.documentElement.append(n);assert_equals(d.querySelector('div'),null);assert_equals(d.querySelector('DIV'),n);
    assert_equals(d.getElementsByTagName('div').length,0);assert_equals(d.getElementsByTagName('DIV')[0],n);
},'XHTML uses XML case rules in DOM and selectors');
test(()=>{
    const d=document.implementation.createDocument(S,'svg');assert_equals(d.contentType,'image/svg+xml');
    assert_equals(d.documentElement.namespaceURI,S);assert_equals(d.createElement('circle').namespaceURI,null);
    assert_equals(d.createElementNS(S,'circle').namespaceURI,S);
},'SVG document factory supplies document metadata without HTML defaults');
test(()=>{
    const d=document.implementation.createDocument(null,'');assert_equals(d.documentElement,null);
    const type=document.implementation.createDocumentType('root','public','system');
    const e=document.implementation.createDocument(null,'root',type);
    assert_equals(e.doctype,type);assert_equals(type.ownerDocument,e);assert_equals(type.publicId,'public');assert_equals(type.systemId,'system');
    assert_equals(serialize(e),'<!DOCTYPE root PUBLIC "public" "system"><root/>');
},'Empty XML and supplied doctype ownership');
test(()=>{
    assert_throws_dom('NamespaceError',()=>document.implementation.createDocument(null,'p:x'));
    assert_throws_dom('InvalidCharacterError',()=>document.implementation.createDocument(null,'bad name'));
    assert_throws_js(TypeError,()=>document.implementation.createDocument(null,'x',document.body));
    assert_throws_js(TypeError,()=>DOMImplementation.prototype.createDocument.call({},null,'x'));
},'XML document factories validate namespace and receiver');
test(()=>{
    const d=xml('<?xml version="1.0"?><r xmlns="urn:r" xmlns:p="urn:p"><p:Item p:A="v">a&amp;b</p:Item></r>');
    const n=d.documentElement.firstChild;
    assert_equals(n.namespaceURI,'urn:p');assert_equals(n.prefix,'p');assert_equals(n.localName,'Item');
    assert_equals(n.getAttributeNS('urn:p','A'),'v');assert_equals(n.textContent,'a&b');
    assert_equals(d.documentElement.getAttributeNS(NS,'p'),'urn:p');
},'XML parsing preserves namespaces prefixes attributes and entities');
test(()=>{
    const d=xml('<r><!--c--><?instruction value?><![CDATA[a<b]]><![CDATA[]]>text</r>'),r=d.documentElement;
    assert_equals(r.childNodes.length,5);assert_equals(r.firstChild.nodeType,8);
    assert_equals(r.childNodes[1].nodeType,7);assert_equals(r.childNodes[1].nodeName,'instruction');
    assert_true(r.childNodes[2] instanceof CDATASection);assert_true(r.childNodes[2] instanceof Text);
    assert_equals(r.childNodes[3].data,'');assert_equals(r.textContent,'a<btext');
    assert_equals(serialize(r),'<r><!--c--><?instruction value?><![CDATA[a<b]]><![CDATA[]]>text</r>');
},'Comments processing instructions and distinct CDATA sections survive parsing');
test(()=>{
    for(const input of ['<r>','<r><x></r>','<r a="1" a="2"/>','<p:r/>','<r>&missing;</r>','<a/><b/>','<r>\u0000</r>']) {
        const d=xml(input);assert_true(d.getElementsByTagName('parsererror').length>0,input);
    }
},'Malformed XML returns an error document');
test(()=>{
    const d=xml('<r xmlns="urn:r" xmlns:p="urn:p"><child/></r>'),n=d.documentElement.firstChild;
    n.innerHTML='<p:Item/>text<x/>';
    assert_equals(n.childNodes.length,3);assert_equals(n.firstChild.namespaceURI,'urn:p');assert_equals(n.lastChild.namespaceURI,'urn:r');
    const old=n.firstChild;
    assert_throws_dom('SyntaxError',()=>{n.innerHTML='<p:broken>'});assert_equals(n.firstChild,old);
    assert_throws_dom('SyntaxError',()=>{n.innerHTML='</aster-fragment><escape/>'});assert_equals(n.firstChild,old);
    n.insertAdjacentHTML('beforeend','<p:Added/>');assert_equals(n.lastChild.namespaceURI,'urn:p');
    assert_throws_dom('SyntaxError',()=>n.insertAdjacentHTML('afterbegin','<p:broken>'));
    assert_equals(n.firstChild,old);
},'XML innerHTML inherits namespaces and rejects malformed fragments atomically');
test(()=>{
    const d=xml('<r xmlns:p="urn:p"><x/></r>');d.documentElement.firstChild.outerHTML='<p:y/>tail';
    assert_equals(d.documentElement.firstChild.namespaceURI,'urn:p');assert_equals(d.documentElement.lastChild.data,'tail');
},'XML outerHTML uses the parent namespace context');
test(()=>{
    const d=document.implementation.createDocument('urn:root','r:root');
    const n=d.createElementNS('urn:child','child');n.setAttributeNS('urn:attr','value','a\t\n\r&"');d.documentElement.append(n);
    const copy=xml(serialize(d));assert_equals(copy.documentElement.namespaceURI,'urn:root');
    assert_equals(copy.documentElement.firstChild.namespaceURI,'urn:child');
    assert_equals(copy.documentElement.firstChild.getAttributeNS('urn:attr','value'),'a\t\n\r&"');
},'Serialization generates missing namespace declarations and attribute prefixes');
test(()=>{
    const d=document.implementation.createDocument('urn:r','r');d.documentElement.append(d.createElement('plain'));
    const copy=xml(serialize(d));assert_equals(copy.documentElement.firstChild.namespaceURI,null);
    d.documentElement.append(d.createTextNode('\u00a0'));assert_false(serialize(d).includes('&nbsp;'));
},'Serialization resets the default namespace and avoids HTML-only entities');
test(()=>{
    const d=xml('<r/>');const c=d.createCDATASection('data');assert_equals(c.nodeType,4);assert_equals(c.nodeName,'#cdata-section');
    d.documentElement.append(c);assert_equals(d.documentElement.textContent,'data');c.data='next';assert_equals(c.nodeValue,'next');
    assert_throws_dom('NotSupportedError',()=>document.createCDATASection('x'));
    assert_throws_dom('InvalidCharacterError',()=>d.createCDATASection(']]>'));
    assert_throws_dom('InvalidCharacterError',()=>d.createProcessingInstruction('x','?>'));
},'CDATA and processing instruction creation enforce their DOM rules');
test(()=>{
    const d=xml('<r><MiXeD A="x"/></r>'),n=d.documentElement.firstChild;
    n.memo=42;n.addEventListener('example',()=>{n.memo++});
    document.adoptNode(n);assert_equals(n.ownerDocument,document);assert_equals(n.localName,'MiXeD');n.dispatchEvent(new Event('example'));assert_equals(n.memo,43);
    const copy=d.importNode(n,true);assert_equals(copy.ownerDocument,d);assert_equals(copy.getAttribute('A'),'x');
    d.adoptNode(n);assert_equals(n.ownerDocument,d);assert_equals(n.getAttribute('A'),'x');
},'HTML XML adoption and import preserve identity expanded names and listeners');
test(()=>{
    const d=xml('<r/>','text/xml');assert_false(d instanceof XMLDocument);assert_equals(d.contentType,'text/xml');
    const h=new DOMParser().parseFromString('<title>inert</title><p>text<script>globalThis.xmlScriptExecuted=true</script>','text/html');
    assert_equals(h.contentType,'text/html');assert_equals(h.title,'inert');assert_equals(h.body.firstChild.localName,'p');
    assert_equals(globalThis.xmlScriptExecuted,undefined);
    assert_throws_js(TypeError,()=>new DOMParser().parseFromString('<r/>','text/plain'));
    assert_throws_js(TypeError,()=>DOMParser.prototype.parseFromString.call({},'<r/>','text/xml'));
},'DOMParser handles HTML inertly and validates MIME and receiver');
test(()=>{
    const d=xml('<!DOCTYPE r [<!ENTITY item "value">]><r>&item;</r>');assert_equals(d.documentElement.textContent,'value');assert_equals(d.doctype.name,'r');
},'Internal general entities are expanded by the XML parser');

test(()=>{
    const value='中文😀é'.repeat(1800),d=xml('<root>'+value+'</root>');
    assert_equals(d.documentElement.textContent,value);assert_equals(xml(serialize(d)).documentElement.textContent,value);
},'XML UTF-8 multibyte characters survive internal feed boundaries');
test(()=>{
    const d=xml('<?xml version="1.0" encoding="UTF-16"?><r>中文</r>');
    assert_equals(d.documentElement.localName,'r');assert_equals(d.documentElement.textContent,'中文');
},'DOMParser treats its input as an already decoded string');
test(()=>{
    const original=String.prototype.toWellFormed;
    try {
        String.prototype.toWellFormed=()=>{throw new Error('Application replacement must not run');};
        for(const type of ['text/xml','application/xml','application/xhtml+xml','image/svg+xml']) {
            const d=xml('<r a="\ud800">\udc00\ud83d\ude00<![CDATA[\ud800]]></r>',type);
            assert_equals(d.documentElement.localName,'r');
            assert_equals(d.documentElement.getAttribute('a'),'\ufffd');
            assert_equals(d.documentElement.textContent,'\ufffd😀\ufffd');
        }
        const h=new DOMParser().parseFromString('<p>\ud800😀\udc00</p>','text/html');
        assert_equals(h.body.firstChild.textContent,'\ud800😀\udc00');
    } finally {String.prototype.toWellFormed=original;}
},'XML replaces lone surrogates while HTML preserves DOMString code units');
test(()=>{
    const d=xml('<r><![CDATA[text]]></r>');assert_false(d.documentElement.matches(':empty'));
    const n=document.createElementNS(X,'div');n.append(d.createCDATASection('text'));assert_equals(n.textContent,'text');
},'CDATA is text for selectors and after adoption into HTML');
test(()=>{
    const d=document.implementation.createDocument(null,'root'),n=d.createElementNS('urn:context','p:context');
    d.documentElement.append(n);n.innerHTML='<p:child/>';assert_equals(n.firstChild.namespaceURI,'urn:context');
    assert_equals(xml(serialize(d)).documentElement.firstChild.firstChild.namespaceURI,'urn:context');
},'XML fragments infer the context element prefix without an explicit xmlns attribute');

test(()=>{
    const d=document.implementation.createDocument(null,undefined);assert_equals(d.documentElement.localName,'undefined');
    const n=d.createElementNS('urn:x','prefix:local:colon');assert_equals(n.prefix,'prefix');assert_equals(n.localName,'local:colon');
    assert_throws_dom('InvalidStateError',()=>n.outerHTML);
},'Current DOM names and strict XML serialization have separate validation rules');

test(()=>{
    const d=xml('<html xmlns="'+X+'"><template><b>text</b><template><i>nested</i></template></template></html>','application/xhtml+xml');
    const t=d.documentElement.firstChild;assert_equals(t.childNodes.length,0);assert_equals(t.content.firstChild.localName,'b');
    const inert=t.content.ownerDocument;assert_not_equals(inert,d);assert_equals(inert.contentType,'application/xml');
    assert_equals(t.content.firstChild.ownerDocument,inert);assert_equals(t.content.lastChild.content.ownerDocument,inert);assert_equals(t.content.lastChild.content.firstChild.localName,'i');
    const copy=xml(serialize(d),'application/xhtml+xml');assert_equals(copy.documentElement.firstChild.content.firstChild.textContent,'text');
    const host=document.implementation.createHTMLDocument();host.adoptNode(t);assert_not_equals(t.content.ownerDocument,host);
    d.adoptNode(t);assert_equals(t.content.ownerDocument,inert);assert_equals(t.content.lastChild.content.ownerDocument,inert);
},'XML template parsing serialization and adoption preserve template contents');

test(()=>{
    const d=xml('<r xmlns:p="urn:outer"><template xmlns="'+X+'"><p:child p:attr="x"/><template><p:nested/></template></template></r>');
    const t=d.documentElement.firstChild,c=t.content.firstChild;
    assert_equals(c.namespaceURI,'urn:outer');assert_equals(c.getAttributeNS('urn:outer','attr'),'x');
    assert_equals(t.content.lastChild.content.firstChild.namespaceURI,'urn:outer');
    t.innerHTML='<p:replacement xmlns:p="urn:replacement"/>';
    assert_equals(t.content.firstChild.namespaceURI,'urn:replacement');assert_equals(t.content.firstChild.ownerDocument,t.content.ownerDocument);
    const copy=xml(serialize(d));assert_equals(copy.documentElement.firstChild.content.firstChild.namespaceURI,'urn:replacement');
},'XML template nodes retain their own document namespace mappings');

test(()=>{
    const d=xml('<root/>');
    for(const name of [':','p:a:b','_a','日本語'])assert_equals(d.createProcessingInstruction(name,'').target,name);
    for(const name of ['', '1a','bad name','a/b'])assert_throws_dom('InvalidCharacterError',()=>d.createProcessingInstruction(name,''));
    d.documentElement.append(d.createProcessingInstruction('p:a:b',''));assert_throws_dom('InvalidStateError',()=>d.documentElement.innerHTML);
},'Processing instruction uses XML Name while strict serialization rejects colon targets');

test(()=>{
    const d=xml('<root/>'),r=d.documentElement;r.setAttribute('xmlns','urn:wrong');
    const n=d.createElement('child');n.setAttribute('xmlns','urn:wrong');r.append(n);
    const copy=xml(serialize(r));assert_equals(copy.documentElement.namespaceURI,null);assert_equals(copy.documentElement.firstChild.namespaceURI,null);
    assert_throws_dom('InvalidStateError',()=>r.outerHTML);
},'Ordinary xmlns attributes cannot change node namespaces during XMLSerializer roundtrip');

test(()=>{
    const d=xml('<r xmlns:p="urn:p"><p:Item/><Item/></r>');
    const nodes=d.getElementsByTagName('p:Item');assert_equals(nodes.length,1);assert_equals(nodes[0],d.documentElement.firstChild);
    assert_equals(d.getElementsByTagName('Item').length,1);assert_equals(d.getElementsByTagName('p:item').length,0);
    d.documentElement.append(d.createElementNS('urn:p','p:Item'));assert_equals(nodes.length,2);
},'Tag name collections match qualified names and remain live in XML');

test(()=>{
    const parser=new DOMParser();
    const doc=parser.parseFromString('<root xmlns="urn:example" xmlns:q="urn:other"><node/></root>','application/xml');
    const range=doc.createRange();range.selectNodeContents(doc.documentElement.firstChild);
    const f=range.createContextualFragment('<q:leaf/>text<plain/>');
    assert_equals(f.ownerDocument,doc);
    assert_equals(f.firstChild.namespaceURI,'urn:other');
    assert_equals(f.lastChild.namespaceURI,'urn:example');
    assert_throws_dom('SyntaxError',()=>range.createContextualFragment('<bad>'));
    assert_equals(doc.documentElement.firstChild.childNodes.length,0);
},'Range fragment in an XML document inherits namespace bindings and reports malformed input');
