/* Aster | CSSOM interfaces, indexed lists and Web IDL ObservableArray | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((access,nodeState,makeStyle,ruleStyle)=>{
    'use strict';
    const NEW=0,STATE=1,DISABLED=2,SET_DISABLED=3,LENGTH=4,ITEM=5,REPLACE=6,LOCK=7,UNLOCK=8,
        INSERT=9,DELETE=10,ADOPT=11,TRUNCATE=12,PARENT=13,SELECTOR=14,SET_SELECTOR=15,TEXT=16,
        TYPE=17,MEDIA=18,SET_MEDIA=19,VALIDATE=20;
    const BRAND_DOC=21,APPEND_MEDIUM=22,DELETE_MEDIUM=23,LIST_LENGTH=24,LIST_ITEM=25,FOR_STYLE=26,
        FOR_LINK=27,OWNER=28,HREF=29,TITLE=30,CHECK_RULES=31,
        PARENT_RULE=32,CHILD_COUNT=33,CHILD_ITEM=34,RULE_INSERT=35,RULE_DELETE=36,LAYER_NAMES=37,
        KEYFRAME_APPEND=38,KEYFRAME_DELETE=39,KEYFRAME_FIND=40;
    const secret={},define=Reflect.defineProperty;
    const string=value=>{if(typeof value==='symbol')throw new TypeError('DOMString required');return String(value);};
    const uint=value=>(+value)>>>0;
    const idx=key=>typeof key==='string' && key!=='' && String(uint(key))===key && key!=='4294967295'?Number(key):-1;
    const needed=count=>{if(!count)throw new TypeError('Argument required');};
    const descriptor=value=>({__proto__:null,value,writable:true,enumerable:true,configurable:true});
    class StyleSheet {
        constructor(key){if(key!==secret)throw new TypeError('Illegal constructor');}
        get type(){access(DISABLED,this);return 'text/css';}
        get href(){return access(HREF,this);}
        get title(){return access(TITLE,this);}
        get parentStyleSheet(){access(DISABLED,this);return null;}
        get ownerNode(){return access(OWNER,this);}
        get disabled(){return access(DISABLED,this);}
        set disabled(value){access(SET_DISABLED,this,!!value);}
        get media(){const s=access(STATE,this);return s.media??=indexed(new MediaList(secret,this),true);}
        set media(value){this.media.mediaText=string(value);}
    }
    class CSSStyleSheet extends StyleSheet {
        constructor(options={}){
            super(secret);
            if(options!==null && typeof options!=='object' && typeof options!=='function')throw new TypeError('Dictionary required');
            let base=options?.baseURL;if(base!==undefined)base=string(base);
            const disabled=!!options?.disabled,media=options?.media;
            return access(NEW,Object.getPrototypeOf(this),base,disabled,media===undefined?'':string(media));
        }
        get ownerRule(){access(DISABLED,this);return null;}
        get rules(){return this.cssRules;}
        get cssRules(){access(CHECK_RULES,this);const s=access(STATE,this);return s.rules??=indexed(new CSSRuleList(secret,this));}
        insertRule(rule,index=0){needed(arguments.length);rule=string(rule);return access(INSERT,this,uint(index),rule);}
        deleteRule(index){needed(arguments.length);access(DELETE,this,uint(index));}
        replaceSync(text){needed(arguments.length);access(REPLACE,this,string(text));}
        async replace(text){
            needed(arguments.length);text=string(text);access(LOCK,this);
            try{await undefined;}finally{access(UNLOCK,this);}
            access(REPLACE,this,text);
            return this;
        }
    }
    class CSSRule {
        constructor(){throw new TypeError('Illegal constructor');}
        get parentStyleSheet(){return access(PARENT,this);}
        get parentRule(){return access(PARENT_RULE,this,protos);}
        get type(){return access(TYPE,this);}
        get cssText(){return access(TEXT,this);}
        set cssText(value){access(TYPE,this);string(value);}
    }
    class CSSGroupingRule extends CSSRule {
        get cssRules(){const s=access(STATE,this,2);return s.rules??=indexed(new CSSRuleList(secret,this,true));}
        insertRule(rule,index=0){needed(arguments.length);return access(RULE_INSERT,this,string(rule),uint(index));}
        deleteRule(index){needed(arguments.length);access(RULE_DELETE,this,uint(index));}
    }
    class CSSConditionRule extends CSSGroupingRule {
        get conditionText(){return access(SELECTOR,this);}
    }
    class CSSMediaRule extends CSSConditionRule {
        get media(){
            const rule=this;
            const s=access(STATE,this,2);
            return s.media??={
                get mediaText(){return access(SELECTOR,rule);},
                get length(){const t=access(SELECTOR,rule).trim();return t?t.split(',').length:0;},
                item(i){const t=access(SELECTOR,rule).trim();if(!t)return null;const parts=t.split(',').map(x=>x.trim());return parts[uint(i)]??null;},
                toString(){return access(SELECTOR,rule);},
                *[Symbol.iterator](){const t=access(SELECTOR,rule).trim();if(!t)return;for(const part of t.split(','))yield part.trim();}
            };
        }
    }
    class CSSSupportsRule extends CSSConditionRule {}
    class CSSContainerRule extends CSSConditionRule {
        get containerName(){
            const t=access(SELECTOR,this).trim();
            const i=t.indexOf('(');
            if(i<=0)return '';
            const head=t.slice(0,i).trim();
            return /^(?:not|and|or)$/i.test(head)?'':head;
        }
        get containerQuery(){
            const t=access(SELECTOR,this).trim();
            const n=this.containerName;
            return n?t.slice(n.length).trim():t;
        }
    }
    class CSSLayerBlockRule extends CSSGroupingRule {
        get name(){return access(SELECTOR,this);}
    }
    class CSSLayerStatementRule extends CSSRule {
        get nameList(){return Object.freeze(access(LAYER_NAMES,this));}
    }
    class CSSFontFaceRule extends CSSRule {
        get style(){const s=access(STATE,this,1);return s.style??=makeStyle(this,ruleStyle);}
    }
    class CSSKeyframesRule extends CSSRule {
        get name(){return access(SELECTOR,this);}
        get cssRules(){const s=access(STATE,this,2);return s.rules??=indexed(new CSSRuleList(secret,this,true));}
        appendRule(rule){needed(arguments.length);access(KEYFRAME_APPEND,this,string(rule));}
        deleteRule(select){needed(arguments.length);access(KEYFRAME_DELETE,this,string(select));}
        findRule(select){needed(arguments.length);return access(KEYFRAME_FIND,this,string(select),protos);}
    }
    class CSSKeyframeRule extends CSSRule {
        get keyText(){return access(SELECTOR,this);}
        get style(){const s=access(STATE,this,1);return s.style??=makeStyle(this,ruleStyle);}
    }
    class CSSStyleRule extends CSSGroupingRule {
        get selectorText(){return access(SELECTOR,this);}
        set selectorText(value){access(SET_SELECTOR,this,string(value));}
        get style(){const s=access(STATE,this,1);return s.style??=makeStyle(this,ruleStyle);}
        set style(text){this.style.cssText=text;}
    }
    const protos=[CSSStyleRule.prototype,CSSMediaRule.prototype,CSSFontFaceRule.prototype,CSSKeyframesRule.prototype,
        CSSKeyframeRule.prototype,CSSSupportsRule.prototype,CSSLayerBlockRule.prototype,CSSLayerStatementRule.prototype,
        CSSContainerRule.prototype];
    class ListBrand extends class {constructor(object){return object;}} {
        #sheet;#nested;
        constructor(obj,sheet,nested=false){super(obj);this.#sheet=sheet;this.#nested=nested;}
        static sheet(obj){return obj.#sheet;}
        static nested(obj){return obj.#nested;}
    }
    class CSSRuleList {
        constructor(key,sheet,nested=false){if(key!==secret)throw new TypeError('Illegal constructor');new ListBrand(this,sheet,nested);}
        get length(){return access(ListBrand.nested(this)?CHILD_COUNT:LENGTH,ListBrand.sheet(this));}
        item(i){needed(arguments.length);return access(ListBrand.nested(this)?CHILD_ITEM:ITEM,ListBrand.sheet(this),uint(i),protos);}
        *[Symbol.iterator](){for(let i=0;i<this.length;++i)yield this.item(i);}
    }
    class StyleSheetList {
        constructor(key,root){if(key!==secret)throw new TypeError('Illegal constructor');new ListBrand(this,root);}
        get length(){return access(LIST_LENGTH,ListBrand.sheet(this));}
        item(i){needed(arguments.length);return access(LIST_ITEM,ListBrand.sheet(this),uint(i),CSSStyleSheet.prototype);}
        *[Symbol.iterator](){for(let i=0;i<this.length;++i)yield this.item(i);}
    }
    class MediaList {
        constructor(key,sheet){if(key!==secret)throw new TypeError('Illegal constructor');new ListBrand(this,sheet);}
        get mediaText(){return access(MEDIA,ListBrand.sheet(this));}
        set mediaText(text){access(SET_MEDIA,ListBrand.sheet(this),text===null?'':string(text));}
        get length(){return access(MEDIA,ListBrand.sheet(this),-1);}
        item(i){needed(arguments.length);return access(MEDIA,ListBrand.sheet(this),uint(i));}
        appendMedium(value){needed(arguments.length);access(APPEND_MEDIUM,ListBrand.sheet(this),string(value));}
        deleteMedium(value){needed(arguments.length);access(DELETE_MEDIUM,ListBrand.sheet(this),string(value));}
        toString(){return this.mediaText;}
        *[Symbol.iterator](){for(let i=0;i<this.length;++i)yield this.item(i);}
    }
    function indexed(list,media=false){
        const sheet=ListBrand.sheet(list),nested=ListBrand.nested(list);
        const catalog=list instanceof StyleSheetList;
        const length=()=>catalog?access(LIST_LENGTH,sheet):media?access(MEDIA,sheet,-1):access(nested?CHILD_COUNT:LENGTH,sheet);
        const item=i=>catalog?access(LIST_ITEM,sheet,i,CSSStyleSheet.prototype):
            media?access(MEDIA,sheet,i):access(nested?CHILD_ITEM:ITEM,sheet,i,protos);
        const proxy=new Proxy(list,{
            get(t,k,r){const i=idx(k);return i<0?Reflect.get(t,k,r):item(i)??undefined;},
            has(t,k){const i=idx(k);return i<0?Reflect.has(t,k):i<length();},
            ownKeys(t){return Array.from({length:length()},(_,i)=>String(i)).concat(Reflect.ownKeys(t));},
            getOwnPropertyDescriptor(t,k){const i=idx(k);return i<0?Reflect.getOwnPropertyDescriptor(t,k):
                i<length()?{value:item(i),enumerable:true,configurable:true,writable:false}:undefined;},
            set(t,k,v,r){return idx(k)<0 && Reflect.set(t,k,v,r);},
            defineProperty(t,k,d){return idx(k)<0 && define(t,k,d);},
            deleteProperty(t,k){return idx(k)<0?Reflect.deleteProperty(t,k):idx(k)>=length();},
            preventExtensions(){return false;}
        });
        new ListBrand(proxy,sheet,nested);
        return proxy;
    }
    // Array exotic identity comes from the Array target. Mutations go through native adoption:
    // a realloc/validation error rolls back the private dense slot before returning to script.
    function adopted(doc){
        const state=nodeState(doc);
        if(state.adoptedSheets)return state.adoptedSheets;
        const target=[];
        let owner=doc.ownerDocument;
        function syncOwner(){
            if(doc.ownerDocument!==owner){target.length=0;owner=doc.ownerDocument;}
        }
        const truncate=value=>{
            const length=uint(value);
            if(length!==+value)throw new RangeError('Invalid array length');
            if(length>target.length)return false;
            access(TRUNCATE,doc,length);
            target.length=length;return true;
        };
        const write=(i,value)=>{
            if(i>target.length)return false;
            access(VALIDATE,doc,i,value);
            const oldLength=target.length,old=i<oldLength?target[i]:null;
            if(!define(target,String(i),descriptor(value)))return false;
            try{access(ADOPT,doc,i,value);}
            catch(e){if(i===oldLength)target.length=oldLength;else define(target,String(i),descriptor(old));throw e;}
            return true;
        };
        const proxy=new Proxy(target,{
            get(t,k,r){syncOwner();return Reflect.get(t,k,r);},
            has(t,k){syncOwner();return Reflect.has(t,k);},
            ownKeys(t){syncOwner();return Reflect.ownKeys(t);},
            getOwnPropertyDescriptor(t,k){syncOwner();return Reflect.getOwnPropertyDescriptor(t,k);},
            set(t,k,v,r){syncOwner();if(k==='length')return truncate(v);const i=idx(k);return i<0?Reflect.set(t,k,v,r):write(i,v);},
            defineProperty(t,k,d){
                const i=idx(k);
                syncOwner();
                if(i<0 && k!=='length')return define(t,k,d);
                if('get' in d || 'set' in d || d.writable===false)return false;
                if(k==='length'){
                    if(d.configurable || d.enumerable)return false;
                    return !('value' in d) || truncate(d.value);
                }
                if(d.configurable===false || d.enumerable===false)return false;
                return write(i,d.value);
            },
            deleteProperty(t,k){
                const i=idx(k);
                if(i<0)return Reflect.deleteProperty(t,k);
                syncOwner();
                if(i>=t.length)return true;
                return i===t.length-1 && truncate(i);
            },
            preventExtensions(){return false;}
        });
        return state.adoptedSheets=proxy;
    }
    for(const proto of [Document.prototype,ShadowRoot.prototype])Object.defineProperty(proto,'adoptedStyleSheets',{enumerable:true,configurable:true,
        get(){access(BRAND_DOC,this);return adopted(this);},
        set(values){
            access(BRAND_DOC,this);
            const next=[];
            for(const value of values){access(DISABLED,value);define(next,String(next.length),descriptor(value));}
            const array=adopted(this);array.length=0;
            for(let i=0;i<next.length;++i)array[array.length]=next[i];
        }});
    for(const proto of [Document.prototype,ShadowRoot.prototype])
        Object.defineProperty(proto,'styleSheets',{enumerable:true,configurable:true,get(){
            access(BRAND_DOC,this);
            return nodeState(this).sheetList??=indexed(new StyleSheetList(secret,this));
        }});
    for(const [proto,op] of [[HTMLStyleElement.prototype,FOR_STYLE],[HTMLLinkElement.prototype,FOR_LINK]])
        Object.defineProperty(proto,'sheet',{enumerable:true,configurable:true,get(){return access(op,this,CSSStyleSheet.prototype);}});
    Object.defineProperty(HTMLStyleElement.prototype,'disabled',{enumerable:true,configurable:true,
        get(){return access(FOR_STYLE,this,CSSStyleSheet.prototype)?.disabled??false;},
        set(value){const sheet=access(FOR_STYLE,this,CSSStyleSheet.prototype);if(sheet)sheet.disabled=value;}});
    for(const cls of [StyleSheet,CSSStyleSheet,CSSRule,CSSGroupingRule,CSSConditionRule,CSSMediaRule,CSSSupportsRule,CSSContainerRule,
        CSSLayerBlockRule,CSSLayerStatementRule,CSSFontFaceRule,CSSKeyframesRule,CSSKeyframeRule,CSSStyleRule,CSSRuleList,StyleSheetList,MediaList]){
        for(const key of Object.getOwnPropertyNames(cls.prototype))if(key!=='constructor')
            Object.defineProperty(cls.prototype,key,{enumerable:true});
        Object.defineProperty(cls.prototype,Symbol.toStringTag,{value:cls.name,configurable:true});
        Object.defineProperty(globalThis,cls.name,{value:cls,configurable:true,writable:true});
    }
    for(const [name,value] of Object.entries({STYLE_RULE:1,IMPORT_RULE:3,MEDIA_RULE:4,FONT_FACE_RULE:5,
        PAGE_RULE:6,KEYFRAMES_RULE:7,KEYFRAME_RULE:8,MARGIN_RULE:9,NAMESPACE_RULE:10,
        COUNTER_STYLE_RULE:11,SUPPORTS_RULE:12,FONT_FEATURE_VALUES_RULE:14}))
        for(const obj of [CSSRule,CSSRule.prototype])Object.defineProperty(obj,name,{value,enumerable:true});
})
