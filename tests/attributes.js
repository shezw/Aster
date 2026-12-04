/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
test(()=>{const e=document.createElement('div');e.setAttribute('id','first');const a=e.getAttributeNode('ID');assert_true(a instanceof Attr);assert_true(a instanceof Node);assert_equals(a.nodeType,2);assert_equals(a.name,'id');assert_equals(a.nodeName,'id');assert_equals(a.localName,'id');assert_equals(a.namespaceURI,null);assert_equals(a.prefix,null);assert_equals(a.value,'first');assert_equals(a.nodeValue,'first');assert_equals(a.textContent,'first');assert_equals(a.ownerElement,e);assert_equals(a.ownerDocument,document);assert_true(a.specified);assert_equals(a.parentNode,null);assert_false(a.isConnected);assert_equals(a.childNodes.length,0);assert_equals(a.firstChild,null);assert_throws_js(TypeError,()=>new Attr());},'Attr node identity and structural properties');
test(()=>{const e=document.createElement('div');e.setAttribute('a','one');const a=e.attributes[0];a.extra=13;e.setAttribute('a','two');assert_equals(e.getAttributeNode('a'),a);assert_equals(a.value,'two');a.value=null;assert_equals(e.getAttribute('a'),'null');a.nodeValue=null;assert_equals(a.value,'');a.textContent='\ud800\u0000x';assert_equals(e.getAttribute('a'),'\ud800\u0000x');e.removeAttribute('a');assert_equals(a.ownerElement,null);assert_equals(a.value,'\ud800\u0000x');e.setAttribute('a','new');assert_not_equals(e.attributes[0],a);assert_equals(a.extra,13);},'value aliases are live and removed Attr survives independently');
test(()=>{const e=document.createElement('div');e.setAttribute('a','A');const m=e.attributes;assert_equals(m,e.attributes);assert_true(m instanceof NamedNodeMap);assert_equals(Object.prototype.toString.call(m),'[object NamedNodeMap]');assert_equals(m.length,1);assert_equals(m.a,m[0]);assert_equals(m.item(0),m.a);assert_equals(m.item(4),null);assert_equals(m[4],undefined);assert_array_equals(Object.keys(m),['0']);e.setAttribute('b','B');assert_equals(m.length,2);assert_array_equals(Array.from(m,a=>a.name),['a','b']);e.removeAttribute('a');assert_equals(m[0].name,'b');assert_equals(m.a,undefined);assert_throws_js(TypeError,()=>new NamedNodeMap());},'NamedNodeMap stable live indices and non-enumerable named access');
test(()=>{const e=document.createElement('div');e.setAttribute('length','long');e.setAttribute('item','item');e.setAttribute('0','zero');assert_equals(e.attributes.length,3);assert_equals(typeof e.attributes.item,'function');assert_equals(e.attributes[0].name,'length');assert_equals(e.attributes.getNamedItem('0').value,'zero');assert_false(Reflect.set(e.attributes,'0',null));assert_false(Reflect.deleteProperty(e.attributes,'0'));assert_true(Reflect.deleteProperty(e.attributes,'99'));assert_false(Reflect.defineProperty(e.attributes,'9',{value:1}));},'map indices and prototype names take precedence over named attributes');
test(()=>{const a=document.createAttribute('Foo:BAR');assert_equals(a.name,'foo:bar');assert_equals(a.prefix,null);assert_equals(a.localName,'foo:bar');assert_equals(a.value,'');assert_equals(a.ownerElement,null);const b=document.createAttributeNS('urn:test','p:Name');assert_equals(b.name,'p:Name');assert_equals(b.nodeName,'p:Name');assert_equals(b.namespaceURI,'urn:test');assert_equals(b.localName,'Name');assert_equals(b.prefix,'p');assert_throws_dom('NamespaceError',()=>document.createAttributeNS(null,'p:n'));assert_throws_dom('InvalidCharacterError',()=>document.createAttribute(''));},'attribute factories validate namespace and HTML case rules');
test(()=>{const e=document.createElement('div'),a=document.createAttribute('x');a.value='first';assert_equals(e.setAttributeNode(a),null);assert_equals(e.setAttributeNodeNS(a),a);const b=document.createAttribute('x');b.value='second';assert_equals(e.attributes.setNamedItem(b),a);assert_equals(a.value,'first');assert_equals(a.ownerElement,null);assert_equals(b.ownerElement,e);assert_equals(e.getAttribute('x'),'second');const other=document.createElement('div');assert_throws_dom('InUseAttributeError',()=>other.setAttributeNode(b));assert_equals(e.removeAttributeNode(b),b);assert_equals(other.attributes.setNamedItemNS(b),null);assert_equals(b.ownerElement,other);assert_throws_dom('NotFoundError',()=>e.removeAttributeNode(b));},'replacement keeps old value and attachment enforces exclusive owner');
test(()=>{const e=document.createElementNS('urn:element','e');e.setAttributeNS('urn:a','p:x','old');const a=e.getAttributeNodeNS('urn:a','x');e.setAttributeNS('urn:a','q:x','new');assert_equals(a,e.attributes.item(0));assert_equals(a.name,'p:x');assert_equals(a.value,'new');assert_equals(e.attributes.getNamedItemNS('urn:a','x'),a);assert_equals(e.attributes.removeNamedItemNS('urn:a','x'),a);assert_equals(a.ownerElement,null);assert_throws_dom('NotFoundError',()=>e.attributes.removeNamedItem('p:x'));},'setAttributeNS preserves existing prefix and namespace lookup/removal');
test(()=>{const e=document.createElement('div'),a=document.createAttributeNS('urn:a','p:UPPER');e.setAttributeNode(a);assert_equals(e.attributes['p:UPPER'],undefined);assert_false(Object.getOwnPropertyNames(e.attributes).includes('p:UPPER'));assert_equals(e.attributes.item(0),a);assert_equals(e.attributes.getNamedItemNS('urn:a','UPPER'),a);},'HTML map excludes uppercase supported property names');
test(()=>{const e=document.createElement('div');e.setAttribute('x','one');const a=e.attributes[0],copy=a.cloneNode(true);assert_not_equals(copy,a);assert_equals(copy.value,'one');assert_equals(copy.ownerElement,null);const ec=e.cloneNode(true);assert_not_equals(ec.attributes[0],a);assert_equals(ec.attributes[0].ownerElement,ec);ec.attributes[0].value='two';assert_equals(a.value,'one');assert_throws_dom('HierarchyRequestError',()=>e.appendChild(a));assert_false(e.contains(a));assert_true(a.contains(a));},'cloning and node tree operations do not treat attributes as children');
test(()=>{const other=document.implementation.createHTMLDocument();other.createElementNS('urn:padding','x');const e=document.createElement('div');e.setAttributeNS('urn:attribute','p:name','value');const a=e.attributes[0],map=e.attributes;other.adoptNode(e);assert_equals(a.ownerDocument,other);assert_equals(a.namespaceURI,'urn:attribute');assert_equals(a.ownerElement,e);assert_equals(map[0],a);document.adoptNode(a);assert_equals(a.ownerDocument,document);assert_equals(a.ownerElement,null);assert_equals(map.length,0);const copy=other.importNode(a,true);assert_equals(copy.ownerDocument,other);assert_equals(copy.namespaceURI,'urn:attribute');assert_equals(copy.name,'p:name');},'adoption updates materialized attributes and direct adoption removes owner');
test(()=>{const other=document.implementation.createHTMLDocument(),e=other.createElement('div'),a=document.createAttributeNS('urn:foreign','p:name');a.value='value';e.setAttributeNode(a);assert_equals(a.ownerDocument,other);assert_equals(a.namespaceURI,'urn:foreign');assert_equals(e.getAttributeNodeNS('urn:foreign','name'),a);assert_equals(a.ownerElement,e);},'cross-document setAttributeNode adopts the attribute without copying identity');
test(()=>{const e=document.createElement('input');e.type='text';e.setAttribute('value','a');const a=e.getAttributeNode('value');a.value='b';assert_equals(e.value,'b');e.value='dirty';a.value='c';assert_equals(e.value,'dirty');assert_equals(e.defaultValue,'c');const s=document.createElement('select');s.innerHTML='<option>A</option><option>B</option>';const selected=document.createAttribute('selected');s[1].setAttributeNode(selected);assert_equals(s.selectedIndex,1);s[1].removeAttributeNode(selected);assert_equals(s.selectedIndex,0);},'Attr mutations run existing native control hooks');
test(()=>{const e=document.createElement('div');assert_false(e.hasAttributes());e.setAttributeNS('urn:a','p:x','one');e.setAttribute('id','two');assert_true(e.hasAttributes());assert_array_equals(e.getAttributeNames(),['p:x','id']);const names=e.getAttributeNames();e.removeAttribute('id');assert_array_equals(names,['p:x','id']);},'attribute names are ordered snapshots without live nodes');
test(()=>{const e=document.createElement('div');assert_throws_js(TypeError,()=>e.getAttributeNode());assert_throws_js(TypeError,()=>e.setAttributeNode({}));assert_throws_js(TypeError,()=>e.attributes.item());assert_throws_js(TypeError,()=>e.attributes.item(1n));assert_throws_js(TypeError,()=>e.attributes.getNamedItem(Symbol()));assert_throws_js(TypeError,()=>Object.getOwnPropertyDescriptor(Attr.prototype,'value').get.call(e));assert_throws_js(TypeError,()=>NamedNodeMap.prototype.item.call({},0));},'attribute and map receiver and conversion checks');
test(()=>{const e=document.createElement('div');assert_true(e.toggleAttribute('DISABLED'));const a=e.attributes[0];assert_equals(a.name,'disabled');assert_false(e.toggleAttribute('disabled',false));assert_equals(a.ownerElement,null);assert_false(e.toggleAttribute('disabled',false));assert_true(e.toggleAttribute('disabled',true));assert_equals(e.getAttribute('disabled'),'');assert_not_equals(a,e.attributes[0]);},'toggleAttribute uses the same live attribute ownership');
if(typeof XMLDocument!=='undefined')test(()=>{class Custom extends Document{}const d=new Custom();assert_true(d instanceof Custom);assert_true(d instanceof Document);assert_false(d instanceof XMLDocument);assert_equals(d.nodeType,9);assert_equals(d.contentType,'application/xml');assert_equals(d.documentElement,null);assert_equals(d.createAttribute('UPPER').name,'UPPER');assert_equals(d.createAttributeNS('urn:a','p:x').ownerDocument,d);},'Document constructor creates an empty XML document and respects newTarget');
test(()=>{const e=document.createElement('div');e.setAttribute('style','color:red');const a=e.getAttributeNode('style');e.style.color='blue';assert_equals(e.getAttributeNode('style'),a);assert_true(a.value.includes('blue'));e.setAttribute('class','x');const c=e.getAttributeNode('class');e.classList.add('y');assert_equals(c.value,'x y');assert_equals(e.getAttributeNode('class'),c);},'CSSOM and classList update the existing Attr identity and value');
if(typeof XMLSerializer!=='undefined')test(()=>{const d=new DOMParser().parseFromString('<r xmlns:p="urn:a" p:x="a&amp;b"/>','text/xml'),a=d.documentElement.attributes.getNamedItemNS('urn:a','x');assert_equals(new XMLSerializer().serializeToString(a),'a&amp;b');},'XMLSerializer escapes standalone Attr values');

test(() => {
    const el=document.createElement('section');
    const prop=Object.getOwnPropertyDescriptor(HTMLElement.prototype,'hidden');
    const foreign=document.createElementNS('http://www.w3.org/2000/svg','g');
    assert_throws_js(TypeError,()=>prop.get.call(foreign));
    assert_throws_js(TypeError,()=>prop.set.call({},true));
    el.hidden={toString(){el.setAttribute('hidden','other');return 'UnTiL-FoUnD';}};
    assert_equals(el.hidden,'until-found');
    assert_equals(el.getAttribute('hidden'),'until-found');
    assert_throws_js(TypeError,()=>{el.hidden=Symbol();});
    assert_equals(el.hidden,'until-found');
    el.hidden=0n;
    assert_equals(el.hidden,true);
},'hidden uses HTMLElement branding and nullable Web IDL union conversion before committing the attribute');

test(()=>{
    const element=document.createElement('textarea'),map=element.dataset;
    assert_equals(map,element.dataset);
    map.type='wysiwyg';
    assert_true(element.matches('[data-type=wysiwyg]'));
    element.setAttribute('data-track-id','song');
    assert_equals(map.trackId,'song');
    const attr=element.getAttributeNode('data-track-id');
    map.trackId=17;
    assert_equals(attr.value,'17');
    const receiver=Object.create(map);
    receiver.trackId='child';
    assert_equals(map.trackId,'17');
    assert_equals(receiver.trackId,'child');
    map.__proto__='text';
    assert_equals(Object.getPrototypeOf(map),DOMStringMap.prototype);
    assert_equals(map.__proto__,'text');
    assert_array_equals(Object.keys(map),['type','trackId','__proto__']);
    const sym=Symbol('local');
    map[sym]=5;
    assert_equals(map[sym],5);
    assert_throws_js(TypeError,()=>{map.trackId=sym;});
    assert_false(Reflect.preventExtensions(map));
    delete map.trackId;
    assert_equals(attr.ownerElement,null);
    assert_equals(map.trackId,undefined);
},'dataset keeps one live attribute map per element, supports independent receivers and ordinary symbols');

test(()=>{
    for(const tag of ['div','bdi','input']){
        const e=document.createElement(tag);
        assert_equals(e.dir,'');
        for(const [raw,expected] of [['LtR','ltr'],['RTL','rtl'],['AuTo','auto'],[' rtl',''],['rtl\u0000',''],['inherit',''],['','']]){
            e.dir=raw;
            assert_equals(e.getAttribute('dir'),raw);
            assert_equals(e.dir,expected);
        }
        e.setAttribute('dir','RtL');
        assert_equals(e.dir,'rtl');
        e.removeAttribute('dir');
        assert_equals(e.dir,'');
    }
},'dir reflects exactly the three ASCII case-insensitive HTML keywords');

test(()=>{
    const e=document.createElement('div');
    e.setAttributeNS('urn:other','dir','rtl');
    assert_equals(e.dir,'');
    e.dir='lTr';
    assert_equals(e.getAttributeNS(null,'dir'),'lTr');
    assert_equals(e.getAttributeNS('urn:other','dir'),'rtl');
    const child=e.appendChild(document.createElement('span'));
    assert_equals(child.dir,'');
    const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
    assert_false('dir' in svg);
    const d=Object.getOwnPropertyDescriptor(HTMLElement.prototype,'dir');
    assert_true(d.enumerable && d.configurable);
    assert_throws_js(TypeError,()=>d.get.call(svg));
    assert_throws_js(TypeError,()=>d.set.call(document,'rtl'));
},'dir uses the unqualified attribute and brands the HTML element receiver');

test(()=>{
    const doc=document.implementation.createHTMLDocument('');
    const old=doc.documentElement;
    doc.dir='RTL';
    assert_equals(old.getAttribute('dir'),'RTL');
    assert_equals(doc.dir,'rtl');
    const fresh=doc.createElement('html');
    doc.dir={toString(){doc.replaceChild(fresh,old);return 'Ltr';}};
    assert_equals(fresh.dir,'ltr');
    assert_equals(old.dir,'rtl');
    fresh.remove();
    let conversions=0;
    doc.dir={toString(){conversions++;return 'auto';}};
    assert_equals(conversions,1);
    assert_equals(doc.dir,'');
    const body=doc.appendChild(doc.createElement('body'));
    doc.dir='rtl';
    assert_false(body.hasAttribute('dir'));
    const d=Object.getOwnPropertyDescriptor(Document.prototype,'dir');
    assert_throws_js(TypeError,()=>d.get.call(fresh));
    assert_throws_js(TypeError,()=>d.set.call(fresh,'ltr'));
},'Document.dir follows the live HTML root after Web IDL string conversion');

test(()=>{
    const doc=new Document();
    const plain=doc.appendChild(doc.createElement('html'));
    doc.dir='rtl';
    assert_equals(doc.dir,'');
    assert_false(plain.hasAttribute('dir'));
    const xhtml=doc.createElementNS('http://www.w3.org/1999/xhtml','x:html');
    doc.replaceChild(xhtml,plain);
    doc.dir='AuTo';
    assert_equals(xhtml.getAttribute('dir'),'AuTo');
    assert_equals(doc.dir,'auto');
},'Document.dir accepts an XHTML root in XML and ignores an unqualified html element');

test(()=>{
    const values=[];
    customElements.define('dir-record',class extends HTMLElement {
        static get observedAttributes(){return ['dir'];}
        attributeChangedCallback(name,oldValue,newValue){values.push([oldValue,newValue,this.dir]);}
    });
    const e=document.createElement('dir-record');
    e.dir='RtL';
    assert_equals(JSON.stringify(values),JSON.stringify([[null,'RtL','rtl']]));
    assert_throws_js(TypeError,()=>{e.dir=Symbol();});
    assert_equals(e.getAttribute('dir'),'RtL');
    assert_equals(values.length,1);
},'dir runs custom-element reactions and preserves the old value on conversion failure');
