/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(access=>{
    'use strict';
    const string=v=>{if(typeof v==='symbol')throw new TypeError('Symbol is not a DOMString');return String(v);};
    const wellFormed=Function.prototype.call.bind(String.prototype.toWellFormed);
    const types=['text/html','application/xml','text/xml','application/xhtml+xml','image/svg+xml'];
    class DOMParser {
        #brand=true;
        parseFromString(source,type) {
            this.#brand;if(arguments.length<2)throw new TypeError('Source and type required');
            source=string(source);type=string(type);
            const kind=types.indexOf(type);if(kind<0)throw new TypeError('Unsupported document type');
            // XML parses UTF-8 bytes: replace unpaired UTF-16 surrogates before
            // encoding. HTML takes DOMString code points directly instead.
            return access(0,null,kind ? wellFormed(source) : source,kind);
        }
    }
    class XMLSerializer {
        #brand=true;
        serializeToString(node) {this.#brand;if(!arguments.length)throw new TypeError('Node required');return access(1,node);}
    }
    Object.defineProperties(Document.prototype,{
        createCDATASection:{enumerable:true,configurable:true,writable:true,value:function(data){
            access(4,this);if(!arguments.length)throw new TypeError('Data required');return access(2,this,string(data));
        }},
        createProcessingInstruction:{enumerable:true,configurable:true,writable:true,value:function(target,data){
            access(4,this);if(arguments.length<2)throw new TypeError('Target and data required');return access(3,this,string(target),string(data));
        }}
    });
    for(const ctor of [DOMParser,XMLSerializer,XMLDocument,CDATASection])
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
    for(const [ctor,name] of [[DOMParser,'parseFromString'],[XMLSerializer,'serializeToString']])
        Object.defineProperty(ctor.prototype,name,{enumerable:true});
    for(const ctor of [DOMParser,XMLSerializer])Object.defineProperty(globalThis,ctor.name,{value:ctor,writable:true,configurable:true});
})
