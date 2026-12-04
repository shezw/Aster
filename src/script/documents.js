/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((nodeState,access,xmlEnabled)=>{
    'use strict';
    const token={}, string=value=>{if(typeof value==='symbol')throw new TypeError('Symbol is not a DOMString');return String(value);};
    class DOMImplementation {
        #document;
        constructor(key,document){if(key!==token)throw new TypeError('Illegal constructor');this.#document=document;}
        createHTMLDocument(title=undefined){return access(this.#document,1,arguments.length && title!==undefined ? string(title) : undefined);}
        createDocument(namespace,qualifiedName,doctype=null){
            this.#document;if(arguments.length<2)throw new TypeError('Namespace and qualified name required');
            return access(this.#document,8,namespace==null ? '' : string(namespace),qualifiedName===null ? '' : string(qualifiedName),doctype);
        }
        createDocumentType(name,publicId,systemId){
            this.#document;if(arguments.length<3)throw new TypeError('Name and identifiers required');
            return access(this.#document,9,string(name),string(publicId),string(systemId));
        }
        hasFeature(){this.#document;return true;}
    }
    if(!xmlEnabled){delete DOMImplementation.prototype.createDocument;delete DOMImplementation.prototype.createDocumentType;}
    else for(const name of ['createDocument','createDocumentType'])Object.defineProperty(DOMImplementation.prototype,name,{enumerable:true});
    Object.defineProperty(DOMImplementation,'length',{value:0});
    for(const name of ['createHTMLDocument','hasFeature'])Object.defineProperty(DOMImplementation.prototype,name,{enumerable:true});
    Object.defineProperty(DOMImplementation.prototype,Symbol.toStringTag,{value:'DOMImplementation',configurable:true});
    Object.defineProperty(globalThis,'DOMImplementation',{value:DOMImplementation,writable:true,configurable:true});
    Object.defineProperty(Document.prototype,'implementation',{configurable:true,enumerable:true,get(){
        access(this,0);const slots=nodeState(this);return slots[4] || (slots[4]=new DOMImplementation(token,this));
    }});
    for(const [name,op] of [['adoptNode',2],['importNode',3]])Object.defineProperty(Document.prototype,name,{
        configurable:true,enumerable:true,writable:true,value:function(node,options=false){
            access(this,0);if(!arguments.length)throw new TypeError('Node required');
            access(this,7,node);
            // Current DOM's boolean/dictionary union: object selfOnly defaults
            // false. Custom-element registries are outside Alpha's profile.
            let deep=false;
            if(op===3){
                if(options===null)deep=true;
                else if(typeof options==='object' || typeof options==='function'){
                    const registry=options.customElementRegistry;
                    if(registry!==undefined)throw new TypeError('CustomElementRegistry is not supported');
                    deep=!options.selfOnly;
                }else deep=!!options;
            }
            return access(this,op,node,deep);
        }
    });
    for(const [name,field] of [['doctype',0],['title',1],['compatMode',2],['contentType',3],['characterSet',4],['charset',4],['inputEncoding',4]]) {
        const descriptor={configurable:true,enumerable:true,get(){return access(this,4,field);}};
        if(name==='title')descriptor.set=function(value){access(this,0);access(this,5,string(value));};
        Object.defineProperty(Document.prototype,name,descriptor);
    }
    for(const [name,field] of [['name',0],['publicId',1],['systemId',2]])Object.defineProperty(DocumentType.prototype,name,{
        configurable:true,enumerable:true,get(){return access(this,6,field);}
    });
})
