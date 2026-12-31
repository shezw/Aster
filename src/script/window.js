/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((read,helpers,navigate,viewportSize,closeWindow,locationAccess,bindNavigator,preferredLanguage,storageAccess,historyState,mediaQuery,fillRandom,timing,openTarget,relation,bindScreen,bindViewport,taskBridge,frameBridge)=>{
    'use strict';
    const global=globalThis,base=EventTarget.prototype;
    const own=Function.call.bind(Object.prototype.hasOwnProperty),has=Reflect.has;
    class Window {constructor(){throw new TypeError('Illegal constructor');}}
    const prototype=Window.prototype;
    const isIndexKey=k=>typeof k==='string'&&k.length>0&&k.length<=10&&/^(0|[1-9][0-9]*)$/.test(k);
    function frameIndex(key){
        if(!frameBridge||!isIndexKey(key))return undefined;
        const idx=+key;
        return idx<frameBridge(3,-1)?frameBridge(4,-1,idx):undefined;
    }
    function frameNamed(key){
        if(!frameBridge||typeof key!=='string'||key===''||own(global,key)||own(prototype,key)||has(base,key))return undefined;
        return frameBridge(5,key);
    }
    function visible(key){return typeof key==='string'&&key!==''&&!own(global,key)&&!own(prototype,key)&&!has(base,key)&&read(0,key)>0;}
    function value(key){
        if(!visible(key))return undefined;
        if(read(0,key)===1)return read(1,key,0);
        return helpers.collection((i,name)=>i===-1?read(0,key):i===-2?read(3,key,name):read(1,key,i),true);
    }
    // Web IDL named properties object: dynamic names live in the prototype
    // chain, so ordinary globals and lexical bindings retain precedence.
    const named=new Proxy(Object.create(base),{
        get(t,key,receiver){
            const fi=frameIndex(key);if(fi!==undefined)return fi;
            const fn=frameNamed(key);if(fn!==undefined)return fn;
            return visible(key)?value(key):Reflect.get(t,key,receiver);
        },
        has(t,key){return frameIndex(key)!==undefined||frameNamed(key)!==undefined||visible(key)||has(t,key);},
        ownKeys(){
            const keys=[...new Set(read(2))].filter(visible);
            if(frameBridge){const n=frameBridge(3,-1);for(let i=0;i<n;++i)keys.push(String(i));}
            return keys;
        },
        getOwnPropertyDescriptor(t,key){
            const fi=frameIndex(key);if(fi!==undefined)return{value:fi,writable:false,enumerable:true,configurable:true};
            const fn=frameNamed(key);if(fn!==undefined)return{value:fn,writable:true,enumerable:false,configurable:true};
            return visible(key)?{value:value(key),writable:true,enumerable:false,configurable:true}:undefined;
        },
        defineProperty(){return false;},deleteProperty(t,key){return !visible(key);},
        preventExtensions(){return false;},setPrototypeOf(t,p){return p===base;}
    });
    Object.setPrototypeOf(prototype,named);
    Object.setPrototypeOf(global,prototype);
    Object.defineProperty(prototype,Symbol.toStringTag,{value:'Window',configurable:true});
    Object.defineProperty(global,Symbol.toStringTag,{value:'Window',configurable:true});
    Object.defineProperty(global,'Window',{value:Window,writable:true,configurable:true});
    function parsePostOrigin(targetOriginOrOptions){
        if(targetOriginOrOptions===undefined)return '/';
        if(typeof targetOriginOrOptions==='object'&&targetOriginOrOptions!==null){
            return targetOriginOrOptions.targetOrigin===undefined?'/':String(targetOriginOrOptions.targetOrigin);
        }
        return String(targetOriginOrOptions);
    }
    let xoriginHandles;
    function xoriginWindow(id){
        if(!frameBridge)return null;
        if(!xoriginHandles)xoriginHandles=new Map();
        const cached=xoriginHandles.get(id)?.deref();
        if(cached)return cached;
        for(const [k,ref] of xoriginHandles)if(!ref.deref())xoriginHandles.delete(k);
        const locReplace=url=>{frameBridge(8,id,String(url),true);};
        const xloc=new Proxy(Object.create(null),{
            get(_,k){
                if(k==='replace')return locReplace;
                if(k==='then'||k===Symbol.toStringTag||k===Symbol.hasInstance||k===Symbol.isConcatSpreadable)return undefined;
                throw new DOMException('Blocked a frame from accessing a cross-origin frame.','SecurityError');
            },
            set(_,k,v){
                if(k==='href'){frameBridge(8,id,String(v),false);return true;}
                throw new DOMException('Blocked a frame from accessing a cross-origin frame.','SecurityError');
            },
            defineProperty(){return false;},deleteProperty(){return false;},
            setPrototypeOf(){return false;},preventExtensions(){return false;}
        });
        const postMsg=(message,targetOriginOrOptions='/')=>{
            if(!arguments.length && message===undefined){}
            frameBridge(6,id,message,parsePostOrigin(targetOriginOrOptions));
        };
        const noop=()=>{};
        const proxy=new Proxy(Object.create(null),{
            get(_,key){
                switch(key){
                case 'window':case 'self':case 'frames':return proxy;
                case 'top':return frameBridge(10,id);
                case 'parent':return frameBridge(9,id);
                case 'length':return frameBridge(3,id);
                case 'closed':return frameBridge(7,id);
                case 'close':case 'focus':case 'blur':return noop;
                case 'postMessage':return postMsg;
                case 'location':return xloc;
                case 'then':case Symbol.toStringTag:case Symbol.hasInstance:
                case Symbol.isConcatSpreadable:return undefined;
                default:
                    if(isIndexKey(key)){const idx=+key;if(idx<frameBridge(3,id))return frameBridge(4,id,idx);}
                    throw new DOMException('Blocked a frame from accessing a cross-origin frame.','SecurityError');
                }
            },
            set(_,key,v){
                if(key==='location'){frameBridge(8,id,String(v),false);return true;}
                throw new DOMException('Blocked a frame from accessing a cross-origin frame.','SecurityError');
            },
            defineProperty(){return false;},deleteProperty(){return false;},
            setPrototypeOf(){return false;},preventExtensions(){return false;}
        });
        xoriginHandles.set(id,new WeakRef(proxy));
        return proxy;
    }
    Object.defineProperty(global,'top',{get(){return frameBridge?frameBridge(0):global;},enumerable:true});
    Object.defineProperty(global,'parent',{get(){return frameBridge?frameBridge(1):global;},enumerable:true,configurable:true,
        set(value){Object.defineProperty(this,'parent',{value,writable:true,enumerable:true,configurable:true});}});
    Object.defineProperty(global,'frameElement',{get(){return frameBridge?frameBridge(2):null;},enumerable:true,configurable:true});
    Object.defineProperty(global,'frames',{get(){checkWindow(this);return global;},enumerable:true,configurable:true,
        set(value){checkWindow(this);Object.defineProperty(this,'frames',{value,writable:true,enumerable:true,configurable:true});}});
    Object.defineProperty(global,'length',{get(){checkWindow(this);return frameBridge?frameBridge(3,-1):0;},enumerable:true,configurable:true,
        set(value){checkWindow(this);Object.defineProperty(this,'length',{value,writable:true,enumerable:true,configurable:true});}});
    Object.defineProperty(global,'postMessage',{writable:true,enumerable:true,configurable:true,
        value:function postMessage(message,targetOriginOrOptions='/'){
            if(!arguments.length)throw new TypeError('Message required');
            const origin=parsePostOrigin(targetOriginOrOptions);
            if(frameBridge){frameBridge(6,this===undefined||this===null?global:this,message,origin);return;}
            const cloned=global.structuredClone(message);
            const curOrigin=global.location?.origin??'null';
            if(origin==='*'||origin==='/'||origin===curOrigin){
                taskBridge(0,()=>{helpers.native.dispatch(global,new MessageEvent('message',{data:cloned,origin:curOrigin,source:global}),true,true);});
            }
        }});
    // IDs never escape these closures. Documents in other runtimes cannot
    // donate JS objects to this realm. Keep identity while a handle is live.
    let handles;
    function related(id){
        if(!id)return null;
        if(id===relation(0,0))return global;
        if(!handles)handles=new Map();
        const cached=handles.get(id)?.deref();
        if(cached)return cached;
        for(const [key,ref] of handles)if(!ref.deref())handles.delete(key);
        const close=()=>relation(3,id);
        const handle=new Proxy(Object.create(null),{
            get(_,key){
                switch(key){
                case 'window':case 'self':case 'top':case 'parent':return handle;
                case 'opener':return related(relation(1,id));
                case 'closed':return relation(2,id);
                case 'close':return close;
                case 'then':case Symbol.toStringTag:case Symbol.hasInstance:
                case Symbol.isConcatSpreadable:return undefined;
                default:throw new DOMException('Window member unavailable across realms','SecurityError');
                }
            },
            set(){throw new DOMException('Window member unavailable across realms','SecurityError');},
            defineProperty(){return false;},deleteProperty(){return false;},
            setPrototypeOf(){return false;},preventExtensions(){return false;}
        });
        handles.set(id,new WeakRef(handle));
        return handle;
    }
    Object.defineProperty(global,'opener',{enumerable:true,configurable:true,
        get(){return related(relation(1,0));},
        set(value){
            if(value===null){relation(4,0);return;}
            Object.defineProperty(this,'opener',{value,writable:true,enumerable:true,configurable:true});
        }});
    Object.defineProperty(global,'closed',{enumerable:true,configurable:true,get(){return relation(2,0);}});
    Object.defineProperty(global,'open',{writable:true,enumerable:true,configurable:true,
        value:function open(url='',target='_blank',features=''){
            checkWindow(this);
            const id=openTarget(url,target,features);
            return id===global?global:related(id);
        }});
    const ownerDocument=Object.getOwnPropertyDescriptor(Node.prototype,'ownerDocument').get;
    const defaultView=Object.getOwnPropertyDescriptor(Document.prototype,'defaultView').get;
    function handlerWindow(element){return defaultView.call(ownerDocument.call(element));}
    function windowContentHandler(element,source,type){
        const win=handlerWindow(element);
        if(win)helpers.setContentHandler(win,source,type);
    }
    for(const type of ['load','error','blur','focus','resize','scroll','hashchange','popstate','unhandledrejection','rejectionhandled']){
        helpers.bodyContentHandlers[type]=windowContentHandler;
        const key='on'+type,descriptor=Object.getOwnPropertyDescriptor(global,key);
        for(const ctor of [HTMLBodyElement,HTMLFrameSetElement]){
            Object.defineProperty(ctor.prototype,key,{enumerable:true,configurable:true,
                get(){
                    const win=handlerWindow(this);
                    return win?descriptor.get.call(win):null;
                },
                set(value){
                    const win=handlerWindow(this);
                    if(win)descriptor.set.call(win,value);
                }});
        }
    }
    Object.defineProperty(global,'close',{value:closeWindow,writable:true,enumerable:true,configurable:true});
    class Navigator {constructor(){throw new TypeError('Illegal constructor');}}
    const navigator=Object.create(Navigator.prototype);
    const activationState=bindNavigator(Navigator.prototype,navigator,Object.freeze([preferredLanguage]));
    class UserActivation {
        constructor(){throw new TypeError('Illegal constructor');}
        get isActive(){return activationValue(this,false);}
        get hasBeenActive(){return activationValue(this,true);}
    }
    const activation=Object.create(UserActivation.prototype);
    function activationValue(receiver,sticky){
        if(receiver!==activation)throw new TypeError('Illegal UserActivation receiver');
        return activationState(sticky);
    }
    for(const name of ['hasBeenActive','isActive'])Object.defineProperty(UserActivation.prototype,name,{enumerable:true});
    Object.defineProperty(UserActivation.prototype,Symbol.toStringTag,{value:'UserActivation',configurable:true});
    Object.defineProperty(global,'UserActivation',{value:UserActivation,writable:true,configurable:true});
    Object.defineProperty(Navigator.prototype,'userActivation',{enumerable:true,configurable:true,get(){
        if(this!==navigator)throw new TypeError('Illegal Navigator receiver');
        return activation;
    }});
    Object.defineProperty(Navigator.prototype,'hardwareConcurrency',{enumerable:true,configurable:true,get(){
        if(this!==navigator)throw new TypeError('Illegal Navigator receiver');
        return 4;
    }});
    Object.defineProperty(Navigator.prototype,'sendBeacon',{enumerable:true,configurable:true,writable:true,
        value:function sendBeacon(url,data=null){
            if(this!==navigator)throw new TypeError('Illegal Navigator receiver');
            if(!arguments.length)throw new TypeError('URL required');
            const target=usv(url);
            const net=helpers.network || (helpers.ensureNetwork && helpers.ensureNetwork());
            const resolved=net?net.resolve(target):new URL(target,location.href).href;
            if(!/^https?:/i.test(resolved))throw new TypeError('sendBeacon requires an http(s) URL');
            let body=null,type=null;
            if(data!==null && data!==undefined && net){
                const extracted=net.extract(data);
                body=extracted.bytes;type=extracted.type;
                if(body && body.length>65536)return false;
            }
            if(typeof global.fetch==='function'){
                const init={method:'POST',credentials:'include',mode:'no-cors'};
                if(body!==null){init.body=body;if(type)init.headers={'content-type':type};}
                try{global.fetch(resolved,init).catch(()=>{});}catch{return false;}
            }
            return true;
        }});
    Object.defineProperty(Navigator.prototype,Symbol.toStringTag,{value:'Navigator',configurable:true});
    Object.defineProperty(global,'Navigator',{value:Navigator,writable:true,configurable:true});
    const checkWindow=receiver=>{
        if(receiver!==global && receiver!==undefined && receiver!==null)throw new TypeError('Illegal Window receiver');
    };
    const navigatorGetter=function(){checkWindow(this);return navigator;};
    class Screen {constructor(){throw new TypeError('Illegal constructor');}}
    const screen=Object.create(Screen.prototype);
    bindScreen(Screen.prototype,screen);
    Object.defineProperty(Screen.prototype,Symbol.toStringTag,{value:'Screen',configurable:true});
    Object.defineProperty(global,'Screen',{value:Screen,writable:true,configurable:true});
    Object.defineProperty(global,'screen',{enumerable:true,configurable:true,
        get(){checkWindow(this);return screen;},
        set(value){
            checkWindow(this);
            Object.defineProperty(global,'screen',{value,writable:true,enumerable:true,configurable:true});
        }
    });
    class VisualViewport extends EventTarget {
        constructor(){throw new TypeError('Illegal constructor');}
    }
    // Construct with EventTarget's private listener storage in this realm.
    const viewport=Reflect.construct(EventTarget,[],VisualViewport);
    bindViewport(VisualViewport.prototype,viewport);
    Object.defineProperty(VisualViewport.prototype,Symbol.toStringTag,{value:'VisualViewport',configurable:true});
    for(const type of ['resize','scroll','scrollend']){
        const key='on'+type;
        helpers.installHandler(VisualViewport.prototype,type);
        const {get,set}=Object.getOwnPropertyDescriptor(VisualViewport.prototype,key);
        Object.defineProperty(VisualViewport.prototype,key,{
            get(){if(this!==viewport)throw new TypeError('Illegal VisualViewport receiver');return get.call(this);},
            set(value){if(this!==viewport)throw new TypeError('Illegal VisualViewport receiver');set.call(this,value);}
        });
    }
    Object.defineProperty(global,'VisualViewport',{value:VisualViewport,writable:true,configurable:true});
    Object.defineProperty(global,'visualViewport',{enumerable:true,configurable:true,
        get(){checkWindow(this);return viewport;},
        set(value){
            checkWindow(this);
            Object.defineProperty(global,'visualViewport',{value,writable:true,enumerable:true,configurable:true});
        }
    });
    const areas=[];
    const areaKind=object=>{
        if(object && object===areas[0])return false;
        if(object && object===areas[1])return true;
        throw new TypeError('Illegal Storage receiver');
    };
    const required=(args,count)=>{if(args.length<count)throw new TypeError('Missing storage argument');};
    class Storage {
        constructor(){throw new TypeError('Illegal constructor');}
        get length(){return storageAccess(1,areaKind(this));}
        key(index){const area=areaKind(this);required(arguments,1);return storageAccess(2,area,index>>>0);}
        getItem(key){const area=areaKind(this);required(arguments,1);return storageAccess(3,area,`${key}`);}
        setItem(key,value){const area=areaKind(this);required(arguments,2);storageAccess(4,area,`${key}`,`${value}`);}
        removeItem(key){const area=areaKind(this);required(arguments,1);storageAccess(5,area,`${key}`);}
        clear(){storageAccess(6,areaKind(this));}
    }
    for(const name of ['length','key','getItem','setItem','removeItem','clear'])
        Object.defineProperty(Storage.prototype,name,{enumerable:true});
    Object.defineProperty(Storage.prototype,Symbol.toStringTag,{value:'Storage',configurable:true});
    Object.defineProperty(global,'Storage',{value:Storage,writable:true,configurable:true});
    function storageObject(session){
        const i=Number(session);
        storageAccess(0,session);
        if(areas[i])return areas[i];
        const target=Object.create(Storage.prototype);
        const named=key=>typeof key==='string' && !Reflect.has(target,key);
        const get=key=>storageAccess(3,session,key);
        const put=(key,value)=>{storageAccess(4,session,key,`${value}`);return true;};
        areas[i]=new Proxy(target,{
            get(t,key,receiver){return named(key)?get(key)??undefined:Reflect.get(t,key,receiver);},
            has(t,key){return named(key)?get(key)!==null:Reflect.has(t,key);},
            getOwnPropertyDescriptor(t,key){
                if(!named(key))return Reflect.getOwnPropertyDescriptor(t,key);
                const value=get(key);
                return value===null?undefined:{value,writable:true,enumerable:true,configurable:true};
            },
            ownKeys(t){return [...storageAccess(7,session).filter(named),...Reflect.ownKeys(t)];},
            set(t,key,value,receiver){
                return typeof key==='string' && receiver===areas[i]?put(key,value):Reflect.set(t,key,value,receiver);
            },
            deleteProperty(t,key){
                if(named(key)){storageAccess(5,session,key);return true;}
                return Reflect.deleteProperty(t,key);
            },
            defineProperty(t,key,desc){
                if(typeof key==='symbol')return Reflect.defineProperty(t,key,desc);
                return !('get' in desc || 'set' in desc) && put(key,desc.value);
            },
            preventExtensions(){return false;}
        });
        return areas[i];
    }
    for(const name of ['localStorage','sessionStorage'])
        Object.defineProperty(global,name,{configurable:true,enumerable:true,get(){
            checkWindow(this);return storageObject(name==='sessionStorage');
        }});
    Object.defineProperty(global,'navigator',{get:navigatorGetter,enumerable:true,configurable:true});
    Object.defineProperty(global,'clientInformation',{get:navigatorGetter,enumerable:true,configurable:true,set(value){
        checkWindow(this);
        Object.defineProperty(global,'clientInformation',{value,writable:true,enumerable:true,configurable:true});
    }});
    Object.defineProperty(global,'originAgentCluster',{configurable:true,enumerable:true,
        get(){if(this!=null && this!==global)throw new TypeError('Window receiver required');return true;}});
    Object.defineProperty(global,'crossOriginIsolated',{configurable:true,enumerable:true,
        get(){if(this!=null && this!==global)throw new TypeError('Window receiver required');return false;}});
    if(typeof Error.captureStackTrace!=='function'){
        Object.defineProperty(Error,'captureStackTrace',{
            value:function captureStackTrace(target,constructorOpt){
                if(target===null || (typeof target!=='object' && typeof target!=='function'))
                    throw new TypeError('invalid_argument');
                const raw=new Error().stack||'';
                const lines=raw.split('\n');
                let drop=1;
                if(typeof constructorOpt==='function' && constructorOpt.name){
                    const marker='at '+constructorOpt.name+' ';
                    const idx=lines.findIndex((l,i)=>i>=1 && l.includes(marker));
                    if(idx>=0)drop=idx+1;
                }
                Object.defineProperty(target,'stack',{value:lines.slice(drop).join('\n'),writable:true,enumerable:false,configurable:true});
            },
            writable:true,enumerable:false,configurable:true
        });
    }
    for(const [metric,key] of ['innerWidth','innerHeight','devicePixelRatio'].entries()){
        Object.defineProperty(global,key,{
            configurable:true,enumerable:true,
            get(){
                if(this!==global && this!==undefined && this!==null)throw new TypeError('Illegal invocation');
                return viewportSize(metric);
            },
            set(value){
                if(this!==global && this!==undefined && this!==null)throw new TypeError('Illegal invocation');
                Object.defineProperty(global,key,{value,writable:true,enumerable:true,configurable:true});
            }
        });
    }
    for(const [metric,key] of [[0,'outerWidth'],[1,'outerHeight']]){
        Object.defineProperty(global,key,{
            configurable:true,enumerable:true,
            get(){checkWindow(this);return viewportSize(metric);},
            set(value){checkWindow(this);Object.defineProperty(global,key,{value,writable:true,enumerable:true,configurable:true});}
        });
    }
    for(const key of ['screenX','screenY','screenLeft','screenTop']){
        Object.defineProperty(global,key,{
            configurable:true,enumerable:true,
            get(){checkWindow(this);return 0;},
            set(value){checkWindow(this);Object.defineProperty(global,key,{value,writable:true,enumerable:true,configurable:true});}
        });
    }
    for(const name of ['moveTo','moveBy','resizeTo','resizeBy']){
        Object.defineProperty(global,name,{
            configurable:true,enumerable:true,writable:true,
            value:({[name](x=0,y=0){checkWindow(this);}})[name]
        });
    }
    class Location { constructor(){throw new TypeError('Illegal constructor');} }
    Object.defineProperty(Location.prototype,Symbol.toStringTag,{value:'Location',configurable:true});
    const target=Object.create(Location.prototype);
    const location=new Proxy(target,{
        preventExtensions(){return false;},
        setPrototypeOf(t,p){return Object.getPrototypeOf(t)===p;}
    });
    const checkLocation=receiver=>{
        if(receiver!==location)throw new TypeError('Illegal Location receiver');
    };
    const usv=value=>{
        if(typeof value==='symbol')throw new TypeError('Symbol cannot be converted to USVString');
        return String(value).toWellFormed();
    };
    for(const [index,name] of ['href','origin','protocol','host','hostname','port','pathname','search','hash'].entries()){
        const descriptor={enumerable:true,get(){checkLocation(this);return locationAccess(index);}};
        if(index!==1)descriptor.set=function(value){checkLocation(this);locationAccess(index,usv(value));};
        Object.defineProperty(target,name,descriptor);
    }
    for(const [name,method] of Object.entries({
        assign(url){checkLocation(this);if(!arguments.length)throw new TypeError('URL required');locationAccess(9,usv(url));},
        replace(url){checkLocation(this);if(!arguments.length)throw new TypeError('URL required');locationAccess(10,usv(url));},
        reload(){checkLocation(this);locationAccess(11,'');},
        toString(){checkLocation(this);return locationAccess(0);}
    }))Object.defineProperty(target,name,{value:method,enumerable:true});
    Object.defineProperty(target,'valueOf',{value:Object.prototype.valueOf});
    Object.defineProperty(target,Symbol.toPrimitive,{value:undefined});
    Object.defineProperty(global,'Location',{value:Location,writable:true,configurable:true});
    Object.defineProperty(global,'location',{enumerable:true,get(){return location;},set(value){location.href=value;}});
    const checked=(receiver)=>{if(receiver!==history)throw new TypeError('Illegal invocation');};
    function changeHistory(receiver,args,replace){
        checked(receiver);
        if(args.length<2)throw new TypeError('History state and title required');
        // Web IDL converts the unused title before the optional URL.
        if(typeof args[1]==='symbol')throw new TypeError('Invalid title');
        String(args[1]);
        historyState(replace,args[0],args[2]==null?null:usv(args[2]));
    }
    class History {
        constructor(){throw new TypeError('Illegal constructor');}
        get length(){checked(this);return navigate();}
        get state(){checked(this);return historyState();}
        get scrollRestoration(){checked(this);return historyState(0)?'manual':'auto';}
        set scrollRestoration(value){checked(this);if(typeof value==='symbol')throw new TypeError('Invalid scroll mode');
            value=String(value);if(value==='manual'||value==='auto')historyState(0,value==='manual');}
        pushState(data,unused){changeHistory(this,arguments,false);}
        replaceState(data,unused){changeHistory(this,arguments,true);}
        back(){checked(this);navigate(-1);}
        forward(){checked(this);navigate(1);}
        go(delta=0){checked(this);navigate(delta);}
    }
    for(const key of ['length','state','scrollRestoration','pushState','replaceState','back','forward','go']){
        const descriptor=Object.getOwnPropertyDescriptor(History.prototype,key);
        Object.defineProperty(History.prototype,key,{...descriptor,enumerable:true});
    }
    Object.defineProperty(History.prototype,Symbol.toStringTag,{value:'History',configurable:true});
    const history=Object.create(History.prototype);
    Object.defineProperty(global,'History',{value:History,writable:true,configurable:true});
    Object.defineProperty(global,'history',{get(){return history;},enumerable:true,configurable:true});
    Object.defineProperty(global,'name',{value:'',writable:true,enumerable:true,configurable:true});
    const mediaKey={}, mediaHandles=new WeakMap();
    class MediaQueryList extends EventTarget {
        constructor(key,handle){
            super();if(key!==mediaKey)throw new TypeError('Illegal constructor');
            mediaHandles.set(this,handle);
            helpers.observeListeners(this,target=>mediaQuery(3,handle,
                helpers.listenerCount(target,['change'])?target:null));
        }
        get media(){return mediaQuery(1,mediaHandles.get(this));}
        get matches(){return mediaQuery(2,mediaHandles.get(this));}
        addListener(callback){if(!arguments.length)throw new TypeError('Missing callback');this.addEventListener('change',callback);}
        removeListener(callback){if(!arguments.length)throw new TypeError('Missing callback');this.removeEventListener('change',callback);}
    }
    helpers.installHandler(MediaQueryList.prototype,'change');
    class MediaQueryListEvent extends Event {
        #media;#matches;
        constructor(type,init={}){
            if(!arguments.length)throw new TypeError('Missing event type');
            super(type,init);
            this.#matches=!!init?.matches;
            this.#media=init?.media===undefined?'':String(init.media);
        }
        get media(){return this.#media;}
        get matches(){return this.#matches;}
    }
    const QuotaError = global.QuotaExceededError;
    class Crypto {
        constructor() { throw new TypeError('Illegal constructor'); }
        getRandomValues(array) {
            if (this !== cryptoObject) throw new TypeError('Illegal invocation');
            const result = fillRandom(array);
            if (result === null) throw new QuotaError('Random byte request exceeds 65536 bytes');
            return result;
        }
    }
    const cryptoObject = Object.create(Crypto.prototype);
    Object.defineProperty(global, 'crypto', { configurable: true, enumerable: true,
        get() { if (this !== global) throw new TypeError('Illegal invocation'); return cryptoObject; }
    });
    const clock=global.performance.now;
    const stringValue=value=>{
        if(typeof value==='symbol')throw new TypeError('Expected a DOMString');
        return String(value);
    };
    const requiredName=(args,value)=>{
        if(!args)throw new TypeError('Missing timing name');
        return stringValue(value);
    };
    const optionalName=value=>value===undefined?undefined:stringValue(value);
    const entryType=value=>value===undefined?0:value==='mark'?1:value==='measure'?2:value==='resource'?3:value==='navigation'?4:-1;
    const finite=value=>{
        if(value===undefined)return undefined;
        const n=+value;
        if(!Number.isFinite(n))throw new TypeError('Expected a finite time');
        return n;
    };
    function markArgs(name,options,prototype,buffer) {
        if(options!=null && typeof options!=='object' && typeof options!=='function')
            throw new TypeError('Expected mark options');
        const detail=options?.detail,start=finite(options?.startTime);
        return buffer?timing.mark(name,start,detail,prototype):timing.construct(name,start,detail,prototype);
    }
    class PerformanceEntry {
        constructor(){throw new TypeError('Illegal constructor');}
        get name(){return timing.name(this);}
        get entryType(){return timing.type(this);}
        get startTime(){return timing.start(this);}
        get duration(){return timing.duration(this);}
        toJSON(){return {name:timing.name(this),entryType:timing.type(this),startTime:timing.start(this),duration:timing.duration(this)};}
    }
    const entryJSON=Function.prototype.call.bind(PerformanceEntry.prototype.toJSON);
    const metricKey={},metricLists=new WeakMap(),freezeMetrics=Object.freeze;
    class PerformanceServerTiming {
        #name;#duration;#description;
        constructor(key,name,duration,description){
            if(key!==metricKey)throw new TypeError('Illegal constructor');
            this.#name=name;this.#duration=duration;this.#description=description;
        }
        get name(){return this.#name;}
        get duration(){return this.#duration;}
        get description(){return this.#description;}
        toJSON(){return {name:this.#name,duration:this.#duration,description:this.#description};}
    }
    const metricObject=(name,duration,desc)=>new PerformanceServerTiming(metricKey,name,duration,desc);
    const lookupMetrics=Function.prototype.call.bind(WeakMap.prototype.get);
    const saveMetrics=Function.prototype.call.bind(WeakMap.prototype.set);
    function serverTiming(entry){
        let list=lookupMetrics(metricLists,entry);
        if(list===undefined){
            list=freezeMetrics(timing.serverMetrics(entry,metricObject));
            saveMetrics(metricLists,entry,list);
        }
        return list;
    }
    function resourceJSON(entry){
        const result=timing.resourceJSON(entry,entryJSON(entry));
        result.serverTiming=serverTiming(entry);
        return result;
    }
    class PerformanceResourceTiming extends PerformanceEntry {
        get serverTiming(){return serverTiming(this);}
        toJSON(){return resourceJSON(this);}
    }
    const navigationFields=['domInteractive','domContentLoadedEventStart','domContentLoadedEventEnd',
        'domComplete','loadEventStart','loadEventEnd','redirectCount','type'];
    class PerformanceNavigationTiming extends PerformanceResourceTiming {
        toJSON(){
            const value=resourceJSON(this);
            for(let i=0;i<navigationFields.length;i++)value[navigationFields[i]]=timing.navigation(this,i);
            return value;
        }
    }
    for(let i=0;i<navigationFields.length;i++)Object.defineProperty(PerformanceNavigationTiming.prototype,
        navigationFields[i],{get(){return timing.navigation(this,i);},configurable:true,enumerable:true});
    const supportedTypes=Object.freeze(['mark','measure','navigation','resource']);
    class PerformanceObserverEntryList {
        constructor(){throw new TypeError('Illegal constructor');}
        getEntries(){return timing.listEntries(this,undefined,0);}
        getEntriesByType(type){return timing.listEntries(this,undefined,entryType(requiredName(arguments.length,type)));}
        getEntriesByName(name,type=undefined){
            return timing.listEntries(this,requiredName(arguments.length,name),entryType(optionalName(type)));
        }
    }
    class PerformanceObserver {
        constructor(callback){
            const proto=new.target.prototype;
            return timing.newObserver(proto!==null && (typeof proto==='object' || typeof proto==='function')
                ?proto:PerformanceObserver.prototype,callback);
        }
        static get supportedEntryTypes(){return supportedTypes;}
        observe(options=undefined){
            if(options!=null && typeof options!=='object' && typeof options!=='function')throw new TypeError('Expected observer options');
            const buffered=options?.buffered;
            const duration=options?.durationThreshold;
            if(duration!==undefined)finite(duration);
            const sequence=options?.entryTypes;
            let mask=0;
            if(sequence!==undefined){
                if(sequence===null || (typeof sequence!=='object' && typeof sequence!=='function'))throw new TypeError('Expected entry types sequence');
                for(const item of sequence){const id=entryType(stringValue(item));if(id>0)mask|=1<<id;}
            }
            const type=optionalName(options?.type);
            if(sequence!==undefined){
                if(buffered!==undefined || duration!==undefined || type!==undefined)throw new TypeError('entryTypes cannot be combined with other options');
                return timing.observe(this,2,mask,false);
            }
            if(type===undefined)throw new TypeError('Missing entry type');
            const id=entryType(type);
            return timing.observe(this,1,id>0?1<<id:0,!!buffered);
        }
        disconnect(){return timing.disconnect(this);}
        takeRecords(){return timing.takeRecords(this);}
    }
    Object.defineProperty(PerformanceObserver,'supportedEntryTypes',{enumerable:true});
    timing.bindEntryList(PerformanceObserverEntryList.prototype);
    class PerformanceMark extends PerformanceEntry {
        constructor(name,options=undefined){
            name=requiredName(arguments.length,name);
            const proto=new.target.prototype;
            const usable=proto!==null && (typeof proto==='object' || typeof proto==='function');
            return markArgs(name,options,usable?proto:PerformanceMark.prototype,false);
        }
        get detail(){return timing.markDetail(this);}
    }
    class PerformanceMeasure extends PerformanceEntry {
        get detail(){return timing.measureDetail(this);}
    }
    function checkPerformance(receiver){
        if(receiver!==performanceObject)throw new TypeError('Illegal invocation');
    }
    const endpoint=value=>typeof value==='number'?finite(value):optionalName(value);
    const legacyTimingFields=['navigationStart','unloadEventStart','unloadEventEnd','redirectStart','redirectEnd',
        'fetchStart','domainLookupStart','domainLookupEnd','connectStart','connectEnd','secureConnectionStart',
        'requestStart','responseStart','responseEnd','domLoading','domInteractive','domContentLoadedEventStart',
        'domContentLoadedEventEnd','domComplete','loadEventStart','loadEventEnd'];
    const legacyTimingFallback=new Set(['fetchStart','domainLookupStart','domainLookupEnd','connectStart',
        'connectEnd','requestStart','responseStart','responseEnd']);
    function navEntry(){
        const list=timing.entries(undefined,4);
        return list&&list.length?list[0]:null;
    }
    function legacyTime(name){
        const origin=Math.floor(timing.epoch());
        if(name==='navigationStart')return origin;
        if(name==='unloadEventStart'||name==='unloadEventEnd')return 0;
        const nav=navEntry();
        if(name==='domLoading'){
            const end=nav?Number(nav.responseEnd):0;
            return end>0?Math.floor(origin+end):origin;
        }
        const value=nav?Number(nav[name]):0;
        if(value>0)return Math.floor(origin+value);
        return legacyTimingFallback.has(name)?origin:0;
    }
    class PerformanceTiming {
        constructor(){throw new TypeError('Illegal constructor');}
        toJSON(){
            if(this!==timingObject)throw new TypeError('Illegal invocation');
            const out={};
            for(const field of legacyTimingFields)out[field]=legacyTime(field);
            return out;
        }
    }
    for(const field of legacyTimingFields)Object.defineProperty(PerformanceTiming.prototype,field,{
        get(){if(this!==timingObject)throw new TypeError('Illegal invocation');return legacyTime(field);},
        configurable:true,enumerable:true
    });
    class PerformanceNavigation {
        constructor(){throw new TypeError('Illegal constructor');}
        get type(){
            if(this!==navigationObject)throw new TypeError('Illegal invocation');
            const nav=navEntry();
            const t=nav?nav.type:'navigate';
            return t==='reload'?1:t==='back_forward'?2:0;
        }
        get redirectCount(){
            if(this!==navigationObject)throw new TypeError('Illegal invocation');
            const nav=navEntry();
            return nav?Number(nav.redirectCount)||0:0;
        }
        toJSON(){
            if(this!==navigationObject)throw new TypeError('Illegal invocation');
            return {type:this.type,redirectCount:this.redirectCount};
        }
    }
    for(const [k,v] of [['TYPE_NAVIGATE',0],['TYPE_RELOAD',1],['TYPE_BACK_FORWARD',2],['TYPE_RESERVED',255]]){
        Object.defineProperty(PerformanceNavigation,k,{value:v,enumerable:true});
        Object.defineProperty(PerformanceNavigation.prototype,k,{value:v,enumerable:true});
    }
    const timingObject=Object.create(PerformanceTiming.prototype);
    const navigationObject=Object.create(PerformanceNavigation.prototype);
    class Performance extends EventTarget {
        constructor(){throw new TypeError('Illegal constructor');}
        now(){checkPerformance(this);return clock();}
        get timeOrigin(){checkPerformance(this);return timing.epoch();}
        get timing(){checkPerformance(this);return timingObject;}
        get navigation(){checkPerformance(this);return navigationObject;}
        toJSON(){checkPerformance(this);return {timeOrigin:timing.epoch(),timing:timingObject.toJSON(),navigation:navigationObject.toJSON()};}
        mark(name,options=undefined){
            checkPerformance(this);
            return markArgs(requiredName(arguments.length,name),options,PerformanceMark.prototype,true);
        }
        measure(name,startOrOptions=undefined,endMark=undefined){
            checkPerformance(this);
            name=requiredName(arguments.length,name);
            const dictionary=startOrOptions==null || typeof startOrOptions==='object' || typeof startOrOptions==='function';
            let detail,duration,end,start;
            if(dictionary){
                detail=startOrOptions?.detail;
                duration=finite(startOrOptions?.duration);
                end=endpoint(startOrOptions?.end);
                start=endpoint(startOrOptions?.start);
            }else start=stringValue(startOrOptions);
            return timing.measure(name,start,duration,end,detail,optionalName(endMark),PerformanceMeasure.prototype,dictionary);
        }
        clearResourceTimings(){checkPerformance(this);timing.clear(undefined,3);}
        setResourceTimingBufferSize(size){checkPerformance(this);if(!arguments.length)throw new TypeError('Missing buffer size');timing.bufferSize(size);}
        clearMarks(name=undefined){checkPerformance(this);timing.clear(optionalName(name),1);}
        clearMeasures(name=undefined){checkPerformance(this);timing.clear(optionalName(name),2);}
        getEntries(){checkPerformance(this);return timing.entries(undefined,0);}
        getEntriesByType(type){checkPerformance(this);return timing.entries(undefined,entryType(requiredName(arguments.length,type)));}
        getEntriesByName(name,type=undefined){
            checkPerformance(this);return timing.entries(requiredName(arguments.length,name),entryType(optionalName(type)));
        }
    }
    const performanceObject=Reflect.construct(EventTarget,[],Performance);
    helpers.installHandler(Performance.prototype,'resourcetimingbufferfull');
    const ResourceEvent=Event;
    timing.bindResource(PerformanceResourceTiming.prototype,()=>helpers.native.dispatch(performanceObject,new ResourceEvent('resourcetimingbufferfull'),true,true),PerformanceNavigationTiming.prototype);
    Object.defineProperty(global,'performance',{configurable:true,enumerable:true,
        get(){if(this!==global)throw new TypeError('Illegal invocation');return performanceObject;},
        set(value){Object.defineProperty(this,'performance',{configurable:true,enumerable:true,writable:true,value});}
    });
    for(const ctor of [MediaQueryList,MediaQueryListEvent,Crypto,PerformanceEntry,PerformanceServerTiming,PerformanceResourceTiming,PerformanceNavigationTiming,
        PerformanceObserverEntryList,PerformanceObserver,PerformanceMark,PerformanceMeasure,PerformanceTiming,PerformanceNavigation,Performance]){
        Object.defineProperty(global,ctor.name,{value:ctor,configurable:true,writable:true});
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
        for(const name of Object.getOwnPropertyNames(ctor.prototype))if(name!=='constructor')
            Object.defineProperty(ctor.prototype,name,{enumerable:true});
    }
    Object.defineProperty(global,'matchMedia',{configurable:true,enumerable:true,writable:true,
        value:function matchMedia(query){
            if(!arguments.length||typeof query==='symbol')throw new TypeError('Media query string required');
            return new MediaQueryList(mediaKey,mediaQuery(0,String(query)));
        }});
    const idleSecret={};
    class IdleDeadline {
        #token;#didTimeout;
        constructor(key,token,didTimeout){
            if(key!==idleSecret)throw new TypeError('Illegal constructor');
            this.#token=token;this.#didTimeout=didTimeout;
        }
        get didTimeout(){return this.#didTimeout;}
        timeRemaining(){return taskBridge(3,this.#token);}
    }
    Object.defineProperty(IdleDeadline.prototype,Symbol.toStringTag,{value:'IdleDeadline',configurable:true});
    Object.defineProperty(global,'IdleDeadline',{value:IdleDeadline,configurable:true,writable:true});
    Object.defineProperty(global,'requestIdleCallback',{configurable:true,enumerable:true,writable:true,
        value:function requestIdleCallback(callback,options=undefined){
            if(typeof callback!=='function')throw new TypeError('IdleRequestCallback required');
            let timeout=0,hasTimeout=false;
            if(options!=null){
                if(typeof options!=='object' && typeof options!=='function')throw new TypeError('IdleRequestOptions dictionary required');
                if(options.timeout!==undefined){timeout=Math.max(0,(+options.timeout)|0);hasTimeout=true;}
            }
            return taskBridge(1,(token,didTimeout)=>callback(new IdleDeadline(idleSecret,token,didTimeout)),timeout,hasTimeout);
        }});
    Object.defineProperty(global,'cancelIdleCallback',{configurable:true,enumerable:true,writable:true,
        value:function cancelIdleCallback(handle){
            taskBridge(2,handle|0);
        }});
    const msgString=v=>{if(typeof v==='symbol')throw new TypeError('DOMString required');return String(v);};
    class MessageEvent extends Event {
        #data;#origin;#lastEventId;#source;#ports;
        constructor(type,init={}){
            if(!arguments.length)throw new TypeError('Event type required');
            super(type,init);
            init=init??{};
            this.#data=init.data===undefined?null:init.data;
            this.#origin=msgString(init.origin??'');
            this.#lastEventId=msgString(init.lastEventId??'');
            this.#source=init.source??null;
            this.#ports=Object.freeze([...(init.ports??[])]);
        }
        get data(){if(!(#data in this))throw new TypeError('Illegal MessageEvent receiver');return this.#data;}
        get origin(){if(!(#origin in this))throw new TypeError('Illegal MessageEvent receiver');return this.#origin;}
        get lastEventId(){if(!(#lastEventId in this))throw new TypeError('Illegal MessageEvent receiver');return this.#lastEventId;}
        get source(){if(!(#source in this))throw new TypeError('Illegal MessageEvent receiver');return this.#source;}
        get ports(){if(!(#ports in this))throw new TypeError('Illegal MessageEvent receiver');return this.#ports;}
    }
    const portSecret={},portStates=new WeakMap();
    const portState=o=>{const s=portStates.get(o);if(!s)throw new TypeError('Illegal MessagePort receiver');return s;};
    function schedulePortDrain(port){
        const s=portStates.get(port);
        if(!s || s.closed || !s.started || s.draining || !s.queue.length)return;
        s.draining=true;
        taskBridge(0,()=>{
            s.draining=false;
            if(s.closed || !s.started || !s.queue.length)return;
            const item=s.queue.shift();
            if(s.queue.length)schedulePortDrain(port);
            helpers.native.dispatch(port,new MessageEvent('message',{data:item.data,ports:item.ports}),true,true);
        });
    }
    class MessagePort extends EventTarget {
        constructor(key){
            if(key!==portSecret)throw new TypeError('Illegal constructor');
            super();
            portStates.set(this,{peer:null,started:false,closed:false,draining:false,queue:[]});
        }
        postMessage(message,transferOrOptions=undefined){
            const s=portState(this);
            if(!arguments.length)throw new TypeError('Message required');
            let transfer=[];
            if(transferOrOptions!=null){
                if(typeof transferOrOptions[Symbol.iterator]==='function')transfer=[...transferOrOptions];
                else if(typeof transferOrOptions==='object' && transferOrOptions.transfer!=null)transfer=[...transferOrOptions.transfer];
            }
            const cloned=global.structuredClone(message);
            const peer=s.peer;
            if(s.closed || !peer)return;
            const ps=portStates.get(peer);
            if(!ps || ps.closed)return;
            const transferredPorts=transfer.filter(x=>portStates.has(x));
            ps.queue.push({data:cloned,ports:transferredPorts});
            schedulePortDrain(peer);
        }
        start(){
            const s=portState(this);
            if(s.started)return;
            s.started=true;
            schedulePortDrain(this);
        }
        close(){
            const s=portState(this);
            if(s.closed)return;
            s.closed=true;
            s.queue.length=0;
            const peer=s.peer;
            s.peer=null;
            if(peer){const ps=portStates.get(peer);if(ps && ps.peer===this)ps.peer=null;}
        }
    }
    helpers.installHandler(MessagePort.prototype,'message');
    helpers.installHandler(MessagePort.prototype,'messageerror');
    {
        const desc=Object.getOwnPropertyDescriptor(MessagePort.prototype,'onmessage');
        Object.defineProperty(MessagePort.prototype,'onmessage',{
            enumerable:true,configurable:true,
            get(){return desc.get.call(this);},
            set(v){desc.set.call(this,v);this.start();}
        });
    }
    const channelStates=new WeakMap();
    class MessageChannel {
        constructor(){
            const p1=new MessagePort(portSecret),p2=new MessagePort(portSecret);
            portStates.get(p1).peer=p2;portStates.get(p2).peer=p1;
            channelStates.set(this,{port1:p1,port2:p2});
        }
        get port1(){const s=channelStates.get(this);if(!s)throw new TypeError('Illegal MessageChannel receiver');return s.port1;}
        get port2(){const s=channelStates.get(this);if(!s)throw new TypeError('Illegal MessageChannel receiver');return s.port2;}
    }
    const broadcastRegistry=new Map(),broadcastStates=new WeakMap();
    class BroadcastChannel extends EventTarget {
        constructor(name){
            if(!arguments.length)throw new TypeError('Channel name required');
            super();
            const key=msgString(name);
            let set=broadcastRegistry.get(key);
            if(!set){set=new Set();broadcastRegistry.set(key,set);}
            set.add(this);
            broadcastStates.set(this,{name:key,closed:false});
        }
        get name(){const s=broadcastStates.get(this);if(!s)throw new TypeError('Illegal BroadcastChannel receiver');return s.name;}
        postMessage(message){
            const s=broadcastStates.get(this);
            if(!s)throw new TypeError('Illegal BroadcastChannel receiver');
            if(!arguments.length)throw new TypeError('Message required');
            if(s.closed)throw new DOMException('BroadcastChannel is closed','InvalidStateError');
            const set=broadcastRegistry.get(s.name);
            if(!set)return;
            const origin=global.location?.origin??'';
            const targets=[...set].filter(ch=>ch!==this && !broadcastStates.get(ch)?.closed);
            for(const target of targets){
                const cloned=global.structuredClone(message);
                taskBridge(0,()=>{
                    const ts=broadcastStates.get(target);
                    if(!ts || ts.closed)return;
                    helpers.native.dispatch(target,new MessageEvent('message',{data:cloned,origin}),true,true);
                });
            }
        }
        close(){
            const s=broadcastStates.get(this);
            if(!s)throw new TypeError('Illegal BroadcastChannel receiver');
            if(s.closed)return;
            s.closed=true;
            const set=broadcastRegistry.get(s.name);
            if(set){set.delete(this);if(!set.size)broadcastRegistry.delete(s.name);}
        }
    }
    helpers.installHandler(BroadcastChannel.prototype,'message');
    helpers.installHandler(BroadcastChannel.prototype,'messageerror');
    helpers.installHandler(global,'message');
    helpers.installHandler(global,'messageerror');
    if(frameBridge){
        frameBridge(11,(data,origin,source)=>{
            helpers.native.dispatch(global,new MessageEvent('message',{data,origin,source}),true,true);
        },xoriginWindow);
    }
    for(const ctor of [MessageEvent,MessagePort,MessageChannel,BroadcastChannel]){
        Object.defineProperty(global,ctor.name,{value:ctor,configurable:true,writable:true});
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
        for(const name of Object.getOwnPropertyNames(ctor.prototype))if(name!=='constructor')
            Object.defineProperty(ctor.prototype,name,{enumerable:true});
    }
    return (target,media,matches)=>helpers.native.dispatch(target,new MediaQueryListEvent('change',{media,matches}),true,true);
})
