# Aster | IndexedDB through public Window interfaces in isolated processes | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

PRELUDE="""
function check(ok,message){if(!ok)throw Error(message)}
const req=q=>new Promise((resolve,reject)=>{q.onsuccess=()=>resolve(q.result);q.onerror=()=>reject(q.error)});
const complete=t=>new Promise((resolve,reject)=>{t.oncomplete=resolve;t.onabort=()=>reject(t.error)});
const open=()=>{const r=indexedDB.open('library',1);r.onupgradeneeded=()=>{
  r.result.createObjectStore('objects');const tx=r.transaction;
  tx.oncomplete=()=>throws('InvalidStateError',()=>tx.abort());
};return req(r)};
function throws(name,f){try{f()}catch(e){check(e.name===name,e.name+' instead of '+name);return}throw Error('Expected '+name)}
"""
WRITE="""
const db=await open();
const tx=db.transaction('objects','readwrite'), done=complete(tx), os=tx.objectStore('objects');
let key=new Uint8Array([0,2,255]), value={nested:new Map([['name','before']])};
value.self=value;
const put=os.put(value,key);
value.nested.set('name','after');key[1]=77;
const saved=await req(put);
check(new Uint8Array(saved)[1]===2,'binary key snapshot');
const obj=await req(os.get(new Uint8Array([0,2,255])));
check(obj===obj.self && obj.nested.get('name')==='before','clone and active microtask');
for(const k of ['x',-0,new Date(42),[1,'a'],[1,'b']])os.put('value',k);
const cycle=[];cycle.push(cycle);
throws('DataError',()=>os.put(1,cycle));
throws('DataCloneError',()=>os.put(()=>{},'function'));
await done;
throws('TransactionInactiveError',()=>os.get('x'));
db.close();
"""
READ="""
const db=await open();
const catalog=await indexedDB.databases();
check(catalog.length===1 && catalog[0].name==='library' && catalog[0].version===1,'origin database catalog');
const tx=db.transaction('objects'), done=complete(tx),s=tx.objectStore('objects');
throws('ReadOnlyError',()=>s.clear());
const keys=await req(s.getAllKeys());
check(keys.length===6 && Object.is(keys[0],0) && keys[1].getTime()===42 &&
      keys[2]==='x' && new Uint8Array(keys[3])[2]===255,'ordering after reopen');
const range=IDBKeyRange.bound([1,'a'],[1,'z']);
let order=[];const scan=s.openCursor(range,'prev');
await new Promise((resolve,reject)=>{scan.onerror=reject;scan.onsuccess=()=>{
  const cursor=scan.result;if(!cursor){resolve();return}
  order.push(cursor.key[1]);check(cursor.value==='value','cursor value');cursor.continue();
}});
check(order.join('')==='ba','descending bounded cursor');
await done;
const w=db.transaction('objects','readwrite'),finished=complete(w),store=w.objectStore('objects'),events=[];
db.addEventListener('error',e=>{events.push('db');check(e.target===dupe && !e.defaultPrevented,'error target');e.preventDefault()},{once:true});
w.onerror=e=>events.push('tx');
let dupe=store.add(null,'x');dupe.onerror=e=>events.push('request');
store.put(12,'after-error');await finished;
check(events.join(',')==='request,tx,db','cancel default abort '+events);
const cancel=db.transaction('objects','readwrite'), roll=new Promise(resolve=>cancel.onabort=resolve);
const clear=cancel.objectStore('objects').clear();clear.onsuccess=()=>cancel.abort();await roll;
const restored=db.transaction('objects');
check(await req(restored.objectStore('objects').get('after-error'))===12,'abort rollback');
const del=db.transaction('objects','readwrite'), ds=del.objectStore('objects');
await req(ds.delete(IDBKeyRange.bound([1,'a'],[1,'b'],true,false)));
check(await req(ds.count(IDBKeyRange.lowerBound([1])))===1,'range deletion and count');
db.close();
"""
INDEX_SEED="""
const db=await open();
const tx=db.transaction('objects','readwrite'),done=complete(tx),s=tx.objectStore('objects');
for(const [key,expiresAt,tags] of [['b',20,['x','x','y']],['a',20,['y']],['p',90,[]],['missing',null,[]]]){
    s.put({state:{expiresAt},tags,owner:key},key);
}
await done;db.close();
"""
INDEX_BUILD="""
const q=indexedDB.open('library',2);
q.onupgradeneeded=()=>{
    const s=q.transaction.objectStore('objects');
    s.put({state:{expiresAt:10},owner:'early'},'early');
    const expiry=s.createIndex('expiresAt','state.expiresAt');
    check(expiry===s.index('expiresAt') && expiry.objectStore===s && expiry.keyPath==='state.expiresAt','index identity');
    s.createIndex('tags','tags',{multiEntry:true});s.createIndex('owner','owner',{unique:true});
    const composite=s.createIndex('compound',['owner','state.expiresAt']);
    composite.keyPath[0]='overwritten';
    s.createIndex('temporary','');s.deleteIndex('temporary');
    throws('SyntaxError',()=>s.createIndex('bad','a..b'));
    throws('ConstraintError',()=>s.createIndex('expiresAt','unused'));
    throws('InvalidAccessError',()=>s.createIndex('bad',['nested'],{multiEntry:true}));
};
const db=await req(q);db.close();
"""
INDEX_READ="""
const db=await req(indexedDB.open('library'));
const tx=db.transaction('objects','readwrite'),done=complete(tx),s=tx.objectStore('objects'),ix=s.index('expiresAt');
const expiry=ix.getAllKeys(IDBKeyRange.upperBound(21,true),250);
check(expiry.source===ix && expiry.transaction===tx && [...s.indexNames].join()==='compound,expiresAt,owner,tags','schema after reopening');
const [expired,count,tags,compound,match]=await Promise.all([
    req(expiry),req(ix.count()),req(s.index('tags').getAllKeys('x')),
    req(s.index('compound').getKey(['a',20])),req(ix.get(20))]);
check(expired.join()==='early,a,b' && count===4 && match.owner==='a','range/count and tie order');
check(tags.join()==='b' && compound==='a','multiEntry deduplication and compound path');
const conflict=s.put({state:{expiresAt:3},owner:'b'},'a');
await new Promise(resolve=>conflict.onerror=e=>{check(conflict.error.name==='ConstraintError','unique');e.preventDefault();resolve()});
check((await req(ix.getAllKeys(20))).join()==='a,b','failed overwrite was atomic');
await req(s.put({state:{expiresAt:5},owner:'a'},'a'));
check((await req(ix.getAllKeys(20))).join()==='b' && (await req(ix.getKey(5)))==='a','overwrite maintains index');
await req(s.delete('a'));check(await req(ix.count(5))===0,'delete removes entries');await done;
const upgradeName=s.name;db.close();
const bad=indexedDB.open('library',3);
bad.onupgradeneeded=()=>{const store=bad.transaction.objectStore(upgradeName);
    store.put({state:{expiresAt:20},owner:'another'},'another');store.createIndex('unique-time','state.expiresAt',{unique:true})};
try{await req(bad);throw Error('expected failed upgrade')}catch(e){check(e.name==='AbortError','upgrade abort '+e.name)}
const restored=await req(indexedDB.open('library')),r=restored.transaction(upgradeName,'readwrite'),finish=complete(r),rs=r.objectStore(upgradeName);
check(restored.version===2 && !rs.indexNames.contains('unique-time') && (await req(rs.index('expiresAt').count(20)))===1,'failed backfill rolls back changes');
await req(rs.clear());check(await req(rs.index('expiresAt').count())===0,'clear removes entries');
await finish;restored.close();
"""

GENERATED_KEYS="""
const opening=indexedDB.open('generated');
opening.onupgradeneeded=()=>{
    const db=opening.result;
    db.createObjectStore('items',{keyPath:'meta.id',autoIncrement:true}).createIndex('code','code',{unique:true});
    db.createObjectStore('external',{autoIncrement:true});
    db.createObjectStore('compound',{keyPath:['label','id']});
    db.createObjectStore('special',{keyPath:'__proto__.id',autoIncrement:true});
};
const db=await req(opening),tx=db.transaction([...db.objectStoreNames],'readwrite'),done=complete(tx);
const s=tx.objectStore('items'),ext=tx.objectStore('external'),compound=tx.objectStore('compound');
const source={code:'first'};let calls=0;
Object.defineProperty(source,'observed',{get(){++calls;return true},enumerable:true});
throws('DataError',()=>s.add({meta:{id:undefined}}));
throws('DataError',()=>s.add({meta:2}));throws('DataError',()=>s.add({},10));
const first=s.add(source),explicit=s.add({code:'second',meta:{id:8.9}});
check(await req(first)===1 && calls===1 && !source.meta && await req(explicit)===8.9,'clone once / explicit numeric key');
const dupe=s.add({code:'second'});await new Promise(resolve=>dupe.onerror=e=>{e.preventDefault();resolve()});
check(await req(s.add({code:'third'}))===9,'failed add preserves generator');
check((await req(s.get(9))).meta.id===9 && (await req(s.index('code').getKey('third')))===9,'generated key persisted');
check(await req(ext.add('first'))===1 && await req(ext.add('far',15))===15 && await req(ext.add('next'))===16,'external generator');
await req(ext.add('last-explicit',2**53-1));check(await req(ext.add('last-generated'))===2**53,'generator maximum');
const overflow=ext.add('exhausted');await new Promise(resolve=>overflow.onerror=e=>{e.preventDefault();check(overflow.error.name==='ConstraintError','exhausted generator');resolve()});
check((await req(compound.put({id:4,label:'L'}))).join()==='L,4','inline compound key');
const special=tx.objectStore('special');check(await req(special.add({}))===1,'own special key');
const v=await req(special.get(1));check(Object.hasOwn(v,'__proto__') && v.__proto__.id===1 && ({}).id===undefined,'own path only');
const move=s.openCursor(9);await new Promise((resolve,reject)=>{move.onerror=reject;move.onsuccess=()=>{
    const c=move.result;throws('DataError',()=>c.update({code:'bad',meta:{id:10}}));resolve();
}});
await done;
const aborted=db.transaction('items','readwrite'),stop=new Promise(resolve=>aborted.onabort=resolve);
check(await req(aborted.objectStore('items').add({code:'rolled back'}))===10,'abort setup');aborted.abort();await stop;
const reused=db.transaction('items','readwrite'),finished=complete(reused);
check(await req(reused.objectStore('items').add({code:'after abort'}))===10,'rollback restores sequence');
await finished;db.close();
"""
CURSORS="""
const op=indexedDB.open('cursors');op.onupgradeneeded=()=>{
    const s=op.result.createObjectStore('items');s.createIndex('group','group');
    for(const [p,group] of [['b',2],['a',2],['x',3],['w',3]])s.add({group},p);
};
const db=await req(op);
async function visit(dir,keyOnly){
    const tx=db.transaction('items'),done=complete(tx),ix=tx.objectStore('items').index('group');
    const r=keyOnly?ix.openKeyCursor(undefined,dir):ix.openCursor(undefined,dir),seen=[];
    await new Promise((resolve,reject)=>{r.onerror=reject;r.onsuccess=()=>{
        const c=r.result;if(!c){resolve();return}
        check(c.source===ix && c.request===r && (keyOnly || c.value.group===c.key),'cursor source and mapped value');
        seen.push(c.key+'/'+c.primaryKey);c.continue();
    }});await done;return seen.join();
}
check(await visit('next',true)==='2/a,2/b,3/w,3/x','next duplicate order');
check(await visit('prev',false)==='3/x,3/w,2/b,2/a','previous duplicate order');
check(await visit('nextunique',false)==='2/a,3/w' && await visit('prevunique',true)==='3/w,2/a','unique directions');
const tx=db.transaction('items','readwrite'),done=complete(tx),s=tx.objectStore('items'),r=s.index('group').openCursor(2);
const changed=await new Promise(resolve=>r.onsuccess=()=>resolve(r.result.update({group:5})));
check(await req(changed)==='a' && await req(s.index('group').getKey(5))==='a','index cursor update addresses primary key');
await done;db.close();
"""

def run(binary,app,body,profile,stack_limit):
    (app/'index.html').write_text('<!doctype html><script>'+PRELUDE+'\n(async()=>{'+body+
        "\nconsole.log('DATABASE_OK')})().catch(e=>console.log('DATABASE_FAIL',e.name,e.message,e.stack))</script>")
    cmd=[binary,'--app',app,'--run-ms','1400','--memory-limit','8M']
    if stack_limit:cmd+=['--stack-limit',str(stack_limit)]
    if profile:cmd+=['--storage-profile',profile]
    result=subprocess.run(cmd,capture_output=True,text=True,timeout=12)
    records=list(map(json.loads,result.stdout.splitlines()))
    messages=[r.get('message') for r in records]
    assert result.returncode==0 and 'DATABASE_OK' in messages and records[-1]['closed_live']==records[-1]['instance_live'],(messages,records[-1])

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('binary',type=Path)
    parser.add_argument('--stack-limit',type=int)
    args=parser.parse_args()
    with TemporaryDirectory() as temp:
        root=Path(temp);app=root/'app';app.mkdir();other=root/'other';other.mkdir()
        profile=root/'profile';binary=args.binary.resolve()
        run(binary,app,WRITE,profile,args.stack_limit);run(binary,app,READ,profile,args.stack_limit)
        empty="const db=await open();check(await req(db.transaction('objects').objectStore('objects').count())===0,'isolated profile');db.close();"
        run(binary,other,empty,profile,args.stack_limit);run(binary,app,empty,None,args.stack_limit)
        indexes=root/'indexes';indexes.mkdir()
        for page in (INDEX_SEED,INDEX_BUILD,INDEX_READ,GENERATED_KEYS,CURSORS):
            run(binary,indexes,page,profile,args.stack_limit)
    print('IndexedDB Window persistence, index backfill, unique rollback, generated keys and cursor order passed.')

if __name__=='__main__':main()
