/* Aster | IndexedDB Web IDL and event callback bindings | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(function(helpers,start,schema,queue,abort,commit,encode,decode,cmp,check){
    const token={}, state=new WeakMap(), connections=new Map();
    const str=v=>{if(typeof v==='symbol')throw new TypeError('Expected DOMString');return String(v)};
    const fail=name=>{throw new DOMException('IndexedDB operation could not be performed',name)};
    const needed=(n,min)=>{if(n<min)throw new TypeError('Missing required argument')};
    function init(owner,secret,fields){
        if(secret!==token)throw new TypeError('Illegal constructor');
        state.set(owner,fields);
    }
    function idb(o,kind){const s=state.get(o);if(!s || s.kind!==kind)throw new TypeError('Illegal invocation');return s}
    function emit(target,type,options){
        const ev=options && 'oldVersion' in options?new IDBVersionChangeEvent(type,options):new Event(type,options);
        const status=helpers.dispatchDatabaseEvent(target,ev);
        return type==='error'?status===1:status===0;
    }
    class IDBVersionChangeEvent extends Event {
        constructor(type,init={}){super(type,init);state.set(this,{kind:'version',old:Number(init?.oldVersion??0),next:init?.newVersion==null?null:Number(init.newVersion)})}
        get oldVersion(){return idb(this,'version').old}
        get newVersion(){return idb(this,'version').next}
    }
    class DOMStringList {
        constructor(secret){init(this,secret,{kind:'names',list:[]})}
        get length(){return idb(this,'names').list.length}
        item(index){needed(arguments.length,1);return idb(this,'names').list[Number(index)>>>0]??null}
        contains(name){needed(arguments.length,1);return idb(this,'names').list.includes(str(name))}
        [Symbol.iterator](){return idb(this,'names').list.values()}
    }
    function names(items,list=new DOMStringList(token)){
        const s=idb(list,'names'),old=s.list.length;
        s.list=[...new Set(items)].sort();
        for(let i=s.list.length;i<old;++i)delete list[i];
        for(let i=0;i<s.list.length;++i)Object.defineProperty(list,i,{value:s.list[i],enumerable:true,configurable:true});
        return list;
    }
    class IDBKeyRange {
        constructor(secret,lo,hi,lopen,hopen){init(this,secret,{kind:'range',lo,hi,lopen,hopen})}
        static only(key){needed(arguments.length,1);const k=encode(key);return new IDBKeyRange(token,k,k,false,false)}
        static lowerBound(key,open=false){needed(arguments.length,1);return new IDBKeyRange(token,encode(key),undefined,!!open,true)}
        static upperBound(key,open=false){needed(arguments.length,1);return new IDBKeyRange(token,undefined,encode(key),true,!!open)}
        static bound(lower,upper,lo=false,hi=false){
            needed(arguments.length,2);const l=encode(lower),u=encode(upper),n=cmp(l,u);
            if(n>0 || (!n && (lo||hi)))fail('DataError');
            return new IDBKeyRange(token,l,u,!!lo,!!hi);
        }
        get lower(){const s=idb(this,'range');return s.lo && (s.lower??=decode(s.lo))}
        get upper(){const s=idb(this,'range');return s.hi && (s.upper??=decode(s.hi))}
        get lowerOpen(){return idb(this,'range').lopen}
        get upperOpen(){return idb(this,'range').hopen}
        includes(value){
            needed(arguments.length,1);const s=idb(this,'range'),k=encode(value);
            return (!s.lo || cmp(k,s.lo)>=(s.lopen?1:0)) && (!s.hi || cmp(k,s.hi)<=(s.hopen?-1:0));
        }
    }
    function range(q,optional){
        if(q==null && optional)return {};
        if(state.get(q)?.kind==='range')return idb(q,'range');
        const k=encode(q);return {lo:k,hi:k};
    }
    class IDBRequest extends EventTarget {
        constructor(secret,source=null,tx=null){super();init(this,secret,{kind:'req',source,tx,done:false,result:undefined,error:null});if(tx)helpers.setEventParent(this,tx)}
        get source(){return idb(this,'req').source}
        get transaction(){return idb(this,'req').tx}
        get readyState(){return idb(this,'req').done?'done':'pending'}
        get result(){const s=idb(this,'req');if(!s.done)fail('InvalidStateError');return s.result}
        get error(){const s=idb(this,'req');if(!s.done)fail('InvalidStateError');return s.error}
    }
    class IDBOpenDBRequest extends IDBRequest {}
    class IDBFactory {
        constructor(secret){init(this,secret,{kind:'factory'})}
        open(name,version){
            idb(this,'factory');needed(arguments.length,1);name=str(name);
            if(version!==undefined){
                version=Math.trunc(+version);
                if(!Number.isFinite(version)||version<1||version>=2**64)throw new TypeError('Invalid database version');
            }
            const req=new IDBOpenDBRequest(token),s=idb(req,'req');
            s.name=name;s.id=start(3,name,version??0,req);return req;
        }
        deleteDatabase(name){
            idb(this,'factory');needed(arguments.length,1);name=str(name);
            const req=new IDBOpenDBRequest(token),s=idb(req,'req');
            s.name=name;s.id=start(4,name,0,req);return req;
        }
        databases(){
            idb(this,'factory');
            return new Promise((resolve,reject)=>{const target={};state.set(target,{kind:'catalog',resolve,reject});start(5,'',0,target)});
        }
        cmp(a,b){idb(this,'factory');needed(arguments.length,2);return cmp(encode(a),encode(b))}
    }
    class IDBDatabase extends EventTarget {
        constructor(secret,name,version,stores){
            super();init(this,secret,{kind:'db',name,version,names:names(stores.map(entry=>entry[0])),indexes:new Map(stores.map(([name,list])=>[name,new Map(list)])),
                primary:new Map(stores.map(([name,,schema])=>[name,schema??[null,false]])),closing:false,txs:0,upgrade:null});
            const refs=connections.get(name)||new Set();refs.add(new WeakRef(this));connections.set(name,refs);
        }
        get name(){return idb(this,'db').name}
        get version(){return idb(this,'db').version}
        get objectStoreNames(){return idb(this,'db').names}
        createObjectStore(name,options={}){
            needed(arguments.length,1);name=str(name);const auto=!!options?.autoIncrement,raw=options?.keyPath,path=raw==null?null:convertPath(raw);
            const s=idb(this,'db'),tx=s.upgrade;
            if(!tx)fail('InvalidStateError');
            const t=idb(tx,'tx');check(t.id);
            if(path!==null)validatePath(path);
            if(s.names.contains(name))fail('ConstraintError');
            if(auto && (path==='' || Array.isArray(path)))fail('InvalidAccessError');
            const definition=[path,auto];schema(t.id,0,name,undefined,path!==null || auto?definition:undefined,auto);
            s.primary.set(name,definition);s.indexes.set(name,new Map());names([...s.names,name],s.names);
            const handle=storeHandle(tx,name);
            t.undo.push(()=>{idb(handle,'store').deleted=true;t.handles.delete(name);s.primary.delete(name);s.indexes.delete(name);names(s.indexes.keys(),s.names)});
            return handle;
        }
        deleteObjectStore(name){
            needed(arguments.length,1);name=str(name);const s=idb(this,'db');
            if(!s.upgrade)fail('InvalidStateError');const t=idb(s.upgrade,'tx');
            check(t.id);if(!s.names.contains(name))fail('NotFoundError');
            const definitions=s.indexes.get(name),primary=s.primary.get(name);
            schema(t.id,1,name);s.indexes.delete(name);s.primary.delete(name);
            const handle=t.handles.get(name);if(handle)idb(handle,'store').deleted=true;t.handles.delete(name);
            names([...s.names].filter(n=>n!==name),s.names);
            t.undo.push(()=>{
                s.indexes.set(name,definitions);s.primary.set(name,primary);names(s.indexes.keys(),s.names);
                if(handle){idb(handle,'store').deleted=false;t.handles.set(name,handle)}
            });
        }
        transaction(stores,mode='readonly',options={}){
            needed(arguments.length,1);const s=idb(this,'db');
            const scope=typeof stores==='object' && stores!==null && typeof stores[Symbol.iterator]==='function'
                ?Array.from(stores,str):[str(stores)];
            mode=str(mode);
            if(!['readonly','readwrite','versionchange'].includes(mode))throw new TypeError('Invalid transaction mode');
            const durability=str(options?.durability??'default');
            if(!['default','strict','relaxed'].includes(durability))throw new TypeError('Invalid durability');
            if(s.upgrade || s.closing)fail('InvalidStateError');
            if(scope.some(n=>!s.names.contains(n)))fail('NotFoundError');
            if(!scope.length)fail('InvalidAccessError');
            if(mode==='versionchange')throw new TypeError('Invalid transaction mode');
            const tx=new IDBTransaction(token,this,mode,names(scope),durability),t=idb(tx,'tx');
            t.id=start(mode==='readwrite'?1:0,s.name,s.version,tx);++s.txs;return tx;
        }
        close(){idb(this,'db').closing=true}
    }
    class IDBTransaction extends EventTarget {
        constructor(secret,db,mode,scope,durability){
            super();init(this,secret,{kind:'tx',db,mode,scope,durability,error:null,finished:false,handles:new Map()});helpers.setEventParent(this,db);
        }
        get mode(){return idb(this,'tx').mode}
        get db(){return idb(this,'tx').db}
        get durability(){return idb(this,'tx').durability}
        get error(){return idb(this,'tx').error}
        get objectStoreNames(){return idb(this,'tx').scope}
        objectStore(name){
            needed(arguments.length,1);name=str(name);const t=idb(this,'tx');
            if(t.finished)fail('InvalidStateError');
            if(!t.scope.contains(name))fail('NotFoundError');
            return storeHandle(this,name);
        }
        abort(){const t=idb(this,'tx');abort(t.id);restoreUpgrade(t)}
        commit(){commit(idb(this,'tx').id)}
    }
    function restoreUpgrade(t){
        if(!t.undo)return;
        while(t.undo.length)t.undo.pop()();
        idb(t.db,'db').version=t.previous;
    }
    function storeHandle(tx,name){
        const t=idb(tx,'tx');
        if(!t.handles.has(name))t.handles.set(name,new IDBObjectStore(token,tx,name));
        return t.handles.get(name);
    }
    function ready(store,write){
        const s=idb(store,'store'),t=idb(s.tx,'tx');
        if(s.deleted)fail('InvalidStateError');
        check(t.id);if(write&&t.mode==='readonly')fail('ReadOnlyError');
        return s;
    }
    function submit(store,op,r,limit,value,dir,req,index,afterPrimary){
        const s=idb(store,'store'),t=idb(s.tx,'tx');
        req??=new IDBRequest(token,store,s.tx);
        const flags=(r.lopen?1:0)|(r.hopen?2:0)|(dir?.startsWith('prev')?4:0)|(dir?.endsWith('unique')?8:0);
        queue(t.id,op,s.name,req,r.lo,r.hi,flags,limit,value,index,afterPrimary,s.primary[0],s.primary[1]);
        const pending=idb(req,'req');pending.done=false;
        if(dir){pending.range=r;pending.dir=dir;pending.op=op;}
        return req;
    }
    function read(store,op,q,optional,limit=0){
        ready(store,false);return submit(store,op,range(q,optional),limit);
    }
    function write(store,op,value,key){
        const s=ready(store,true);
        if(s.primary[0]!==null && key!==undefined || s.primary[0]===null && !s.primary[1] && key===undefined)fail('DataError');
        return submit(store,op,{lo:key===undefined?undefined:encode(key)},0,value);
    }
    function countLimit(value){
        if(value===undefined)return 0;
        const n=Math.trunc(+value);if(!Number.isFinite(n)||n<0||n>0xffffffff)throw new TypeError('Invalid count');
        return n;
    }
    function cursor(store,q,direction,op,index){
        direction=str(direction);if(!['next','prev','nextunique','prevunique'].includes(direction))throw new TypeError('Invalid cursor direction');
        ready(store,false);
        const request=index?new IDBRequest(token,index,store.transaction):undefined;
        return submit(store,op,range(q,true),1,undefined,direction,request,index?.name);
    }
    class IDBObjectStore {
        constructor(secret,tx,name){
            const definitions=idb(tx.db,'db').indexes.get(name);
            init(this,secret,{kind:'store',tx,name,definitions,primary:idb(tx.db,'db').primary.get(name),indexes:names(definitions.keys()),handles:new Map()});
        }
        get name(){return idb(this,'store').name}
        get transaction(){return idb(this,'store').tx}
        get keyPath(){
            const s=idb(this,'store'),path=s.primary[0];
            return Array.isArray(path)?(s.exposedPath??=path.slice()):path;
        }
        get autoIncrement(){return idb(this,'store').primary[1]}
        get indexNames(){return idb(this,'store').indexes}
        get(q){needed(arguments.length,1);return read(this,0,q,false)}
        getKey(q){needed(arguments.length,1);return read(this,1,q,false)}
        add(value,key){needed(arguments.length,1);return write(this,2,value,key)}
        put(value,key){needed(arguments.length,1);return write(this,3,value,key)}
        delete(q){
            needed(arguments.length,1);ready(this,true);const r=range(q,false);
            return submit(this,4,r,0);
        }
        clear(){ready(this,true);return submit(this,5,{},0)}
        getAll(q,count){return read(this,6,q,true,countLimit(count))}
        getAllKeys(q,count){return read(this,7,q,true,countLimit(count))}
        count(q){return read(this,8,q,true)}
        openCursor(q,direction='next'){return cursor(this,q,direction,9)}
        openKeyCursor(q,direction='next'){return cursor(this,q,direction,10)}
        createIndex(name,keyPath,options={}){
            needed(arguments.length,2);name=str(name);const path=convertPath(keyPath);
            const multi=!!options?.multiEntry,unique=!!options?.unique;
            const store=upgradeStore(this);
            if(store.definitions.has(name))fail('ConstraintError');
            validatePath(path);
            if(multi && Array.isArray(path))fail('InvalidAccessError');
            const definition=[path,unique,multi];
            schema(idb(store.tx,'tx').id,2,store.name,name,definition,unique);
            store.definitions.set(name,definition);names(store.definitions.keys(),store.indexes);
            const handle=indexHandle(this,name,store);
            idb(store.tx,'tx').undo.push(()=>{
                idb(handle,'index').deleted=true;store.handles.delete(name);store.definitions.delete(name);names(store.definitions.keys(),store.indexes);
            });
            return handle;
        }
        deleteIndex(name){
            needed(arguments.length,1);name=str(name);const store=upgradeStore(this);
            if(!store.definitions.has(name))fail('NotFoundError');
            schema(idb(store.tx,'tx').id,3,store.name,name);
            const definition=store.definitions.get(name),handle=store.handles.get(name);
            if(handle)idb(handle,'index').deleted=true;
            store.handles.delete(name);store.definitions.delete(name);names(store.definitions.keys(),store.indexes);
            idb(store.tx,'tx').undo.push(()=>{
                store.definitions.set(name,definition);names(store.definitions.keys(),store.indexes);
                if(handle){idb(handle,'index').deleted=false;store.handles.set(name,handle)}
            });
        }
        index(name){
            needed(arguments.length,1);name=str(name);const store=idb(this,'store');
            if(store.deleted || idb(store.tx,'tx').finished)fail('InvalidStateError');
            if(!store.definitions.has(name))fail('NotFoundError');
            return indexHandle(this,name,store);
        }
    }
    function indexHandle(objectStore,name,store){
        if(!store.handles.has(name))store.handles.set(name,new IDBIndex(token,objectStore,name,store.definitions.get(name)));
        return store.handles.get(name);
    }
    function convertPath(path){
        return path!==null && (typeof path==='object' || typeof path==='function') && typeof path[Symbol.iterator]==='function'
            ?Array.from(path,str):str(path);
    }
    function validatePath(path){
        const valid=key=>key==='' || key.split('.').every(part=>/^[$_\p{ID_Start}][$\u200C\u200D_\p{ID_Continue}]*$/u.test(part));
        if(!(Array.isArray(path)?path.every(valid):valid(path)))fail('SyntaxError');
    }
    function upgradeStore(handle){
        const store=idb(handle,'store'),tx=idb(store.tx,'tx');
        if(tx.mode!=='versionchange' || store.deleted)fail('InvalidStateError');
        check(tx.id);return store;
    }
    function readIndex(handle,op,q,optional,limit=0){
        const index=idb(handle,'index');
        if(index.deleted)fail('InvalidStateError');
        const store=ready(index.store,false);
        const request=new IDBRequest(token,handle,store.tx);
        return submit(index.store,op,range(q,optional),limit,undefined,undefined,request,index.name);
    }
    class IDBIndex {
        constructor(secret,store,name,definition){
            init(this,secret,{kind:'index',store,name,definition,deleted:false});
        }
        get name(){return idb(this,'index').name}
        get objectStore(){return idb(this,'index').store}
        get keyPath(){
            const i=idb(this,'index'),path=i.definition[0];
            return Array.isArray(path)?(i.exposedPath??=path.slice()):path;
        }
        get unique(){return idb(this,'index').definition[1]}
        get multiEntry(){return idb(this,'index').definition[2]}
        get(q){needed(arguments.length,1);return readIndex(this,0,q,false)}
        getKey(q){needed(arguments.length,1);return readIndex(this,1,q,false)}
        getAll(q,count){return readIndex(this,6,q,true,countLimit(count))}
        getAllKeys(q,count){return readIndex(this,7,q,true,countLimit(count))}
        count(q){return readIndex(this,8,q,true)}
        openCursor(q,direction='next'){return indexCursor(this,q,direction,9)}
        openKeyCursor(q,direction='next'){return indexCursor(this,q,direction,10)}
    }
    function indexCursor(handle,q,direction,op){
        const index=idb(handle,'index');if(index.deleted)fail('InvalidStateError');
        return cursor(index.store,q,direction,op,handle);
    }
    function cursorStore(request){
        const source=state.get(request.source);
        if(source.kind!=='index')return request.source;
        if(source.deleted)fail('InvalidStateError');
        return source.store;
    }
    class IDBCursor {
        constructor(secret,req){init(this,secret,{kind:'cursor',req,position:false})}
        get request(){return idb(this,'cursor').req}
        get source(){return this.request.source}
        get direction(){return idb(this.request,'req').dir}
        get key(){return idb(this,'cursor').key}
        get primaryKey(){return idb(this,'cursor').primary}
        update(value){
            needed(arguments.length,1);
            const c=idb(this,'cursor'),request=idb(c.req,'req'),store=cursorStore(request);
            ready(store,true);
            if(!c.position || request.op===10)fail('InvalidStateError');
            return submit(store,3,{lo:c.primaryEncoded},0,value,undefined,new IDBRequest(token,this,store.transaction));
        }
        delete(){
            const c=idb(this,'cursor'),request=idb(c.req,'req'),store=cursorStore(request);
            ready(store,true);
            if(!c.position || request.op===10)fail('InvalidStateError');
            return submit(store,4,{lo:c.primaryEncoded,hi:c.primaryEncoded},0,undefined,undefined,new IDBRequest(token,this,store.transaction));
        }
        continue(key){
            const c=idb(this,'cursor'),q=idb(c.req,'req'),store=cursorStore(q);
            ready(store,false);if(!c.position)fail('InvalidStateError');
            const rev=q.dir.startsWith('prev'),provided=key!==undefined,k=provided?encode(key):c.encoded;
            if(provided && (rev?cmp(k,c.encoded)>=0:cmp(k,c.encoded)<=0))fail('DataError');
            const index=state.get(q.source).kind==='index'?q.source:undefined;
            const duplicate=index && !provided && !q.dir.endsWith('unique');
            const r={...q.range};
            if(rev){r.hi=k;r.hopen=!provided && !duplicate}else{r.lo=k;r.lopen=!provided && !duplicate}
            submit(store,q.op,r,1,undefined,q.dir,c.req,index?.name,duplicate?c.primaryEncoded:undefined);c.position=false;
        }
    }
    class IDBCursorWithValue extends IDBCursor {get value(){return idb(this,'cursor').value}}
    for(const [proto,types] of [[IDBRequest.prototype,['success','error']],
        [IDBOpenDBRequest.prototype,['upgradeneeded','blocked']],[IDBDatabase.prototype,['abort','error','close','versionchange']],
        [IDBTransaction.prototype,['abort','complete','error']]]){
        for(const type of types)helpers.installHandler(proto,type);
    }
    for(const ctor of [IDBVersionChangeEvent,DOMStringList,IDBKeyRange,IDBRequest,IDBOpenDBRequest,
        IDBFactory,IDBDatabase,IDBTransaction,IDBObjectStore,IDBIndex,IDBCursor,IDBCursorWithValue]){
        Object.defineProperty(globalThis,ctor.name,{value:ctor,writable:true,configurable:true});
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
    }
    const factory=new IDBFactory(token);
    Object.defineProperty(globalThis,'indexedDB',{configurable:true,enumerable:true,get(){return factory}});
    return function(target,event,a,b,c){
        const r=state.get(target);
        switch(event){
        case 0:{
            const db=new IDBDatabase(token,r.name,b,c),d=idb(db,'db'),tx=new IDBTransaction(token,db,'versionchange',d.names,'default');
            const t=idb(tx,'tx');t.id=r.id;t.previous=a;t.undo=[];d.upgrade=tx;d.txs=1;
            r.previous=a;r.tx=tx;r.done=true;r.result=db;
            return emit(target,'upgradeneeded',{oldVersion:a,newVersion:b});
        }
        case 1:
            r.done=true;r.tx=null;
            if(r.result && idb(r.result,'db').closing){
                r.result=undefined;r.error=new DOMException('The database connection was closed','AbortError');
                return emit(target,'error',{bubbles:true,cancelable:true});
            }
            r.result??=new IDBDatabase(token,r.name,a,b);
            return emit(target,'success');
        case 2:r.done=true;return emit(target,'success',{oldVersion:a,newVersion:null});
        case 3:
            r.done=true;r.error=null;r.result=a;
            if(r.dir){
                r.result=null;
                if(a){
                    r.cursor??=r.op===9?new IDBCursorWithValue(token,target):new IDBCursor(token,target);
                    const cur=idb(r.cursor,'cursor');cur.key=a[0];cur.encoded=encode(a[0]);cur.value=a[1];
                    cur.primary=a.length>2?a[2]:cur.key;cur.primaryEncoded=a.length>2?encode(cur.primary):cur.encoded;cur.position=true;
                    r.result=r.cursor;
                }
            }
            return emit(target,'success');
        case 4:if(r.kind==='catalog'){r.reject(new DOMException(a,a));return true}r.done=true;r.result=undefined;r.error=new DOMException(a,a);
            return emit(target,'error',{bubbles:true,cancelable:true});
        case 5:case 6:{
            const tx=r.kind==='tx'?target:r.tx;
            const t=idb(tx,'tx'),db=idb(t.db,'db');t.finished=true;--db.txs;
            t.error=a?new DOMException(a,a):null;
            if(r.kind==='req'){
                db.upgrade=null;r.tx=null;
                if(event===6){restoreUpgrade(t);db.closing=true;}
                t.undo=undefined;
            }
            return emit(tx,event===5?'complete':'abort',event===6?{bubbles:true}:undefined);
        }
        case 7:{
            let blocked=false;const refs=connections.get(r.name);r.notified??=new WeakSet();
            if(refs)for(const ref of refs){
                const db=ref.deref();if(!db){refs.delete(ref);continue}
                const d=idb(db,'db');
                if(!d.closing && !r.notified.has(db)){
                    r.notified.add(db);emit(db,'versionchange',{oldVersion:a,newVersion:b});
                }
                if(!d.closing||d.txs)blocked=true;
            }
            return blocked;
        }
        case 10:if(r.tx)restoreUpgrade(idb(r.tx,'tx'));return true;
        case 9:r.resolve(a);return true;
        case 8:return emit(target,'blocked',{oldVersion:a,newVersion:b});
        }
    };
})
