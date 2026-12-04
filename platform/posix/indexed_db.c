/* Aster | SQLite IndexedDB transactions and ordered object stores | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include "indexed_db.h"
#include <sqlite3.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct AsterIdbTxn {
    sqlite3 *db;
    sqlite3_int64 database;
    uint64_t version;
    AsterIdbMode mode;
    bool active, version_changed, dropping;
};

static AsterStatus status(int rc)
{
    switch(rc & 255){
    case SQLITE_OK:case SQLITE_DONE:return ASTER_OK;
    case SQLITE_BUSY:case SQLITE_LOCKED:return ASTER_BUSY;
    case SQLITE_NOMEM:return ASTER_NOMEM;
    case SQLITE_FULL:case SQLITE_TOOBIG:return ASTER_LIMIT;
    case SQLITE_CONSTRAINT:return ASTER_INVALID;
    case SQLITE_CORRUPT:case SQLITE_NOTADB:return ASTER_CORRUPT;
    default:return ASTER_IO;
    }
}

static int bind_bytes(sqlite3_stmt *s,int i,AsterIdbBytes v)
{
    if(!v.data && v.size)return SQLITE_MISUSE;
    return sqlite3_bind_blob64(s,i,v.data?v.data:"",v.size,SQLITE_STATIC);
}

static AsterIdbBytes bytes_at(sqlite3_stmt *s,int i)
{
    const void *p=sqlite3_column_blob(s,i);
    return (AsterIdbBytes){p,(size_t)sqlite3_column_bytes(s,i)};
}

static int identity(sqlite3_stmt *s,bool mounted,AsterIdbBytes origin,AsterIdbBytes name)
{
    int rc=sqlite3_bind_int(s,1,mounted);
    if(rc==SQLITE_OK)rc=bind_bytes(s,2,origin);
    if(rc==SQLITE_OK)rc=bind_bytes(s,3,name);
    return rc;
}

static AsterStatus normalize_origin(bool mounted,AsterIdbBytes *origin,char *canonical)
{
    if(!origin->data || !origin->size)return ASTER_INVALID;
    if(!mounted)return ASTER_OK;
    char input[PATH_MAX];
    if(origin->size>=sizeof(input) || memchr(origin->data,0,origin->size))return ASTER_INVALID;
    memcpy(input,origin->data,origin->size);input[origin->size]=0;
    if(!realpath(input,canonical))return ASTER_IO;
    *origin=(AsterIdbBytes){canonical,strlen(canonical)};
    return ASTER_OK;
}
static uint64_t version_at(sqlite3_stmt *s,int i)
{
    AsterIdbBytes v=bytes_at(s,i);uint64_t version=0;
    if(v.size==8 && v.data){
        const uint8_t *p=v.data;
        for(unsigned j=0;j<8;++j)version=(version<<8)|p[j];
    }
    return version;
}
static AsterStatus databases(void *context,bool mounted,AsterIdbBytes origin,AsterIdbDatabaseRow emit,void *consumer)
{
    AsterIdbTxn *t=context;
    if(!emit)return ASTER_INVALID;
    char canonical[PATH_MAX];AsterStatus st=normalize_origin(mounted,&origin,canonical);
    if(st!=ASTER_OK)return st;
    sqlite3_stmt *s=NULL;int rc=sqlite3_prepare_v2(t->db,
        "SELECT name,version FROM idb_databases WHERE mounted=?1 AND origin=?2 AND version!=zeroblob(8) ORDER BY name",-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int(s,1,mounted);
    if(rc==SQLITE_OK)rc=bind_bytes(s,2,origin);
    if(rc==SQLITE_OK){
        while((rc=sqlite3_step(s))==SQLITE_ROW){
            uint64_t version=version_at(s,1);
            st=version?emit(consumer,bytes_at(s,0),version):ASTER_CORRUPT;
            if(st!=ASTER_OK)break;
        }
    }
    sqlite3_finalize(s);return st==ASTER_OK?status(rc):st;
}
static AsterStatus begin(void *context,bool mounted,AsterIdbBytes origin,AsterIdbBytes name,
                         AsterIdbMode mode,AsterIdbTxn **out,uint64_t *old_version)
{
    AsterIdbTxn *t=context;
    if(!out || !old_version || !origin.data || !origin.size || (!name.data && name.size) ||
       mode<ASTER_IDB_READ || mode>ASTER_IDB_UPGRADE)return ASTER_INVALID;
    *out=NULL;
    if(t->active)return ASTER_BUSY;
    char canonical[PATH_MAX];
    AsterStatus site=normalize_origin(mounted,&origin,canonical);
    if(site!=ASTER_OK)return site;
    sqlite3 *db=t->db;
    int rc=sqlite3_exec(db,mode==ASTER_IDB_READ?"BEGIN":"BEGIN IMMEDIATE",NULL,NULL,NULL);
    if(rc!=SQLITE_OK)return status(rc);
    sqlite3_stmt *s=NULL;
    rc=sqlite3_prepare_v2(db,"SELECT id,version FROM idb_databases WHERE mounted=?1 AND origin=?2 AND name=?3",-1,&s,NULL);
    if(rc==SQLITE_OK)rc=identity(s,mounted,origin,name);
    if(rc==SQLITE_OK)rc=sqlite3_step(s);
    bool missing=rc==SQLITE_DONE;
    uint64_t version=0;
    sqlite3_int64 id=0;
    if(rc==SQLITE_ROW){
        id=sqlite3_column_int64(s,0);
        version=version_at(s,1);
        rc=version && id>0?SQLITE_OK:SQLITE_CORRUPT;
    }
    sqlite3_finalize(s);
    if(missing && mode==ASTER_IDB_UPGRADE){
        rc=sqlite3_prepare_v2(db,"INSERT INTO idb_databases(mounted,origin,name,version) VALUES(?1,?2,?3,zeroblob(8))",-1,&s,NULL);
        if(rc==SQLITE_OK)rc=identity(s,mounted,origin,name);
        if(rc==SQLITE_OK)rc=sqlite3_step(s);
        sqlite3_finalize(s);
        if(rc==SQLITE_DONE){id=sqlite3_last_insert_rowid(db);rc=SQLITE_OK;}
    }
    if(rc!=SQLITE_OK){
        sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
        return missing && mode!=ASTER_IDB_UPGRADE?ASTER_NOT_FOUND:status(rc);
    }
    t->database=id;t->mode=mode;t->active=true;t->version=version;
    t->version_changed=false;t->dropping=false;
    *old_version=version;*out=t;
    return ASTER_OK;
}

static AsterStatus rows(sqlite3_stmt *s,AsterIdbRow emit,void *consumer)
{
    int rc;
    if(!emit)return ASTER_INVALID;
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        AsterIdbBytes key=bytes_at(s,0),value=bytes_at(s,1);
        if(sqlite3_errcode(sqlite3_db_handle(s))==SQLITE_NOMEM)return ASTER_NOMEM;
        AsterStatus st=emit(consumer,key,value);
        if(st!=ASTER_OK)return st;
    }
    return status(rc);
}

static AsterStatus schema(AsterIdbTxn *t,const AsterIdbRequest *q,AsterIdbRow emit,void *consumer)
{
    const char *sql;
    if(q->op!=ASTER_IDB_STORES && t->mode!=ASTER_IDB_UPGRADE)return ASTER_DENIED;
    switch(q->op){
    case ASTER_IDB_STORES:sql="SELECT name,metadata FROM idb_stores WHERE db=?1 ORDER BY name";break;
    case ASTER_IDB_VERSION:
        if(q->version<=t->version)return ASTER_INVALID;
        t->version=q->version;t->version_changed=true;return ASTER_OK;
    case ASTER_IDB_DROP:t->dropping=true;return ASTER_OK;
    case ASTER_IDB_CREATE_STORE:sql="INSERT INTO idb_stores(db,name,metadata) VALUES(?1,?2,?3)";break;
    case ASTER_IDB_DROP_STORE:sql="DELETE FROM idb_stores WHERE db=?1 AND name=?2";break;
    default:return ASTER_INVALID;
    }
    sqlite3_stmt *s=NULL;int rc=sqlite3_prepare_v2(t->db,sql,-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,1,t->database);
    if(rc==SQLITE_OK && (q->op==ASTER_IDB_CREATE_STORE || q->op==ASTER_IDB_DROP_STORE))rc=bind_bytes(s,2,q->store);
    if(rc==SQLITE_OK && q->op==ASTER_IDB_CREATE_STORE)rc=bind_bytes(s,3,q->value);
    AsterStatus st=status(rc);
    if(st==ASTER_OK){
        if(q->op==ASTER_IDB_STORES)st=rows(s,emit,consumer);
        else {
            st=status(sqlite3_step(s));
            if(st==ASTER_OK && !sqlite3_changes(t->db))st=ASTER_NOT_FOUND;
        }
    }
    sqlite3_finalize(s);
    return st;
}

static AsterStatus store_id(AsterIdbTxn *t,AsterIdbBytes name,sqlite3_int64 *id)
{
    sqlite3_stmt *s=NULL;
    int rc=sqlite3_prepare_v2(t->db,"SELECT id FROM idb_stores WHERE db=?1 AND name=?2",-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,1,t->database);
    if(rc==SQLITE_OK)rc=bind_bytes(s,2,name);
    if(rc==SQLITE_OK)rc=sqlite3_step(s);
    if(rc==SQLITE_ROW)*id=sqlite3_column_int64(s,0);
    sqlite3_finalize(s);
    return rc==SQLITE_ROW?ASTER_OK:rc==SQLITE_DONE?ASTER_NOT_FOUND:status(rc);
}

typedef struct {
    sqlite3_stmt *insert;
    sqlite3_int64 store,index;
    AsterIdbBytes primary;
    bool unique;
} IndexWriter;

static AsterStatus insert_key(void *context,AsterIdbBytes key)
{
    IndexWriter *w=context;
    sqlite3_stmt *s=w->insert;
    int rc=sqlite3_bind_int64(s,1,w->index);
    if(rc==SQLITE_OK)rc=bind_bytes(s,2,key);
    if(rc==SQLITE_OK)rc=bind_bytes(s,3,w->primary);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,4,w->store);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int(s,5,w->unique);
    if(rc==SQLITE_OK)rc=sqlite3_step(s);
    sqlite3_reset(s);sqlite3_clear_bindings(s);
    return status(rc);
}

/* On creation, walk existing records for one index. On a write, walk
 * the store's indexes for one record. Never materialize the entire store. */
static AsterStatus populate(AsterIdbTxn *t,sqlite3_int64 store,const AsterIdbRequest *q,bool creating)
{
    sqlite3_stmt *scan=NULL;
    IndexWriter writer={.store=store};
    const char *sql=creating?"SELECT k,v FROM idb_records WHERE store=?1":
                             "SELECT id,metadata,u FROM idb_indexes WHERE store=?1";
    int rc=sqlite3_prepare_v2(t->db,sql,-1,&scan,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(scan,1,store);
    if(creating){writer.index=sqlite3_last_insert_rowid(t->db);writer.unique=q->unique;}
    AsterStatus st=ASTER_OK;
    while(rc==SQLITE_OK && (rc=sqlite3_step(scan))==SQLITE_ROW){
        if(!q->extract){st=ASTER_UNSUPPORTED;break;}
        if(!writer.insert){
            rc=sqlite3_prepare_v2(t->db,"INSERT INTO idb_entries(idx,k,p,store,u) SELECT ?1,?2,?3,?4,?5 "
                "WHERE NOT EXISTS(SELECT 1 FROM idb_entries WHERE idx=?1 AND k=?2 AND p=?3)",-1,&writer.insert,NULL);
            if(rc!=SQLITE_OK)break;
        }
        if(!creating){writer.index=sqlite3_column_int64(scan,0);writer.unique=sqlite3_column_int(scan,2)!=0;}
        writer.primary=creating?bytes_at(scan,0):q->key;
        st=q->extract(q->extract_context,creating?q->value:bytes_at(scan,1),creating?bytes_at(scan,1):q->value,insert_key,&writer);
        if(st!=ASTER_OK)break;
        rc=SQLITE_OK;
    }
    sqlite3_finalize(writer.insert);sqlite3_finalize(scan);
    return st!=ASTER_OK?st:status(rc);
}

static AsterStatus index_request(AsterIdbTxn *t,sqlite3_int64 store,const AsterIdbRequest *q,AsterIdbRow emit,void *ctx)
{
    const char *sql=NULL;
    char query[640];
    bool create=q->op==ASTER_IDB_CREATE_INDEX,drop=q->op==ASTER_IDB_DROP_INDEX;
    bool scan=q->op==ASTER_IDB_SCAN_INDEX,count=q->op==ASTER_IDB_COUNT_INDEX;
    if((create || drop) && t->mode!=ASTER_IDB_UPGRADE)return ASTER_DENIED;
    if(count && !q->count_out)return ASTER_INVALID;
    if(create)sql="INSERT INTO idb_indexes(store,name,metadata,u) VALUES(?1,?2,?3,?4)";
    else if(drop)sql="DELETE FROM idb_indexes WHERE store=?1 AND name=?2";
    else if(q->op==ASTER_IDB_INDEXES)sql="SELECT name,metadata FROM idb_indexes WHERE store=?1 ORDER BY name";
    else if(scan || count){
        snprintf(query,sizeof(query),"%s FROM idb_entries e %s WHERE idx=(SELECT id FROM idb_indexes WHERE store=?1 AND name=?2)%s%s%s%s",
            count?"SELECT count(*)":q->index_row?(q->keys_only?"SELECT e.k,e.p,NULL":"SELECT e.k,e.p,r.v"):q->keys_only?"SELECT e.p,NULL":"SELECT e.p,r.v",
            count || q->keys_only?"":"JOIN idb_records r ON r.store=e.store AND r.k=e.p",
            q->lower.size?(q->lower_open?" AND e.k>?3":" AND e.k>=?3"):"",
            q->upper.size?(q->upper_open?" AND e.k<?4":" AND e.k<=?4"):"",
            q->after_primary.size?(q->reverse?" AND (e.k,e.p)<(?4,?6)":" AND (e.k,e.p)>(?3,?6)"):"",
            !scan?"":!q->reverse?" ORDER BY e.k,e.p LIMIT ?5":q->unique_direction?" ORDER BY e.k DESC,e.p LIMIT ?5":" ORDER BY e.k DESC,e.p DESC LIMIT ?5");
        sql=query;
    }else return ASTER_INVALID;
    sqlite3_stmt *s=NULL;
    int rc=sqlite3_prepare_v2(t->db,sql,-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,1,store);
    if(rc==SQLITE_OK && q->op!=ASTER_IDB_INDEXES)rc=bind_bytes(s,2,q->index);
    if(rc==SQLITE_OK && create)rc=bind_bytes(s,3,q->value);
    if(rc==SQLITE_OK && create)rc=sqlite3_bind_int(s,4,q->unique);
    if(rc==SQLITE_OK && (count || scan) && q->lower.size)rc=bind_bytes(s,3,q->lower);
    if(rc==SQLITE_OK && (count || scan) && q->upper.size)rc=bind_bytes(s,4,q->upper);
    if(rc==SQLITE_OK && scan)rc=sqlite3_bind_int64(s,5,q->limit?(sqlite3_int64)q->limit:-1);
    if(rc==SQLITE_OK && q->after_primary.size)rc=bind_bytes(s,6,q->after_primary);
    AsterStatus st=status(rc);
    if(st==ASTER_OK){
        if(scan && q->index_row){
            while((rc=sqlite3_step(s))==SQLITE_ROW){
                st=q->index_row(ctx,bytes_at(s,0),bytes_at(s,1),bytes_at(s,2));
                if(st!=ASTER_OK)break;
            }
            if(st==ASTER_OK)st=status(rc);
        }else if(scan || q->op==ASTER_IDB_INDEXES)st=rows(s,emit,ctx);
        else if(count){
            rc=sqlite3_step(s);
            if(rc==SQLITE_ROW)*q->count_out=(uint64_t)sqlite3_column_int64(s,0);
            else st=rc==SQLITE_DONE?ASTER_CORRUPT:status(rc);
        }else st=status(sqlite3_step(s));
    }
    sqlite3_finalize(s);
    if(st==ASTER_OK && create)st=populate(t,store,q,true);
    return st;
}

static AsterStatus generate_key(sqlite3 *db,sqlite3_int64 store,AsterIdbRequest *q)
{
    sqlite3_stmt *s=NULL;
    int rc=sqlite3_prepare_v2(db,"SELECT n FROM idb_generators WHERE store=?1",-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,1,store);
    if(rc==SQLITE_OK)rc=sqlite3_step(s);
    uint64_t next=rc==SQLITE_ROW?(uint64_t)sqlite3_column_int64(s,0):1;
    sqlite3_finalize(s);
    if(rc!=SQLITE_ROW && rc!=SQLITE_DONE)return status(rc);
    if(next>(UINT64_C(1)<<53))return ASTER_INVALID;
    q->generator_floor=next+1;
    return q->generate(q->generate_context,next,&q->key,&q->value);
}
static AsterStatus advance_generator(sqlite3 *db,sqlite3_int64 store,uint64_t floor)
{
    sqlite3_stmt *s=NULL;
    int rc=sqlite3_prepare_v2(db,"INSERT INTO idb_generators(store,n) VALUES(?1,?2) "
        "ON CONFLICT(store) DO UPDATE SET n=excluded.n WHERE n<excluded.n",-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,1,store);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,2,(sqlite3_int64)floor);
    if(rc==SQLITE_OK)rc=sqlite3_step(s);
    sqlite3_finalize(s);return status(rc);
}

static AsterStatus write_record(AsterIdbTxn *t,sqlite3_int64 store,const AsterIdbRequest *request)
{
    AsterIdbRequest current=*request;
    AsterIdbRequest *q=&current;
    if(!q->key.size && !q->generate)return ASTER_INVALID;
    /* A canceled ConstraintError allows the surrounding transaction to commit.
     * The old record and its entries must survive just this failed request. */
    sqlite3 *db=t->db;
    int rc=sqlite3_exec(db,"SAVEPOINT idb_write",NULL,NULL,NULL);
    if(rc!=SQLITE_OK)return status(rc);
    sqlite3_stmt *s=NULL;
    AsterStatus generated=q->key.size?ASTER_OK:generate_key(db,store,q);
    if(generated!=ASTER_OK)rc=SQLITE_ERROR;
    if(rc==SQLITE_OK && (q->op==ASTER_IDB_PUT || q->op==ASTER_IDB_PUT_INDEXED)){
        rc=sqlite3_prepare_v2(db,"DELETE FROM idb_records WHERE store=?1 AND k=?2",-1,&s,NULL);
        if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,1,store);
        if(rc==SQLITE_OK)rc=bind_bytes(s,2,q->key);
        if(rc==SQLITE_OK)rc=sqlite3_step(s);
        sqlite3_finalize(s);s=NULL;
        if(rc==SQLITE_DONE)rc=SQLITE_OK;
    }
    if(rc==SQLITE_OK)rc=sqlite3_prepare_v2(db,"INSERT INTO idb_records(store,k,v) VALUES(?1,?2,?3)",-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,1,store);
    if(rc==SQLITE_OK)rc=bind_bytes(s,2,q->key);
    if(rc==SQLITE_OK)rc=bind_bytes(s,3,q->value);
    if(rc==SQLITE_OK)rc=sqlite3_step(s);
    sqlite3_finalize(s);
    AsterStatus st=status(rc);
    if(generated!=ASTER_OK)st=generated;
    if(st==ASTER_OK)st=populate(t,store,q,false);
    if(st==ASTER_OK && q->generator_floor)st=advance_generator(db,store,q->generator_floor);
    if(st!=ASTER_OK){
        rc=sqlite3_exec(db,"ROLLBACK TO idb_write",NULL,NULL,NULL);
        if(rc!=SQLITE_OK)return status(rc);
    }
    rc=sqlite3_exec(db,"RELEASE idb_write",NULL,NULL,NULL);
    return rc==SQLITE_OK?st:status(rc);
}

static AsterStatus perform(AsterIdbTxn *t,const AsterIdbRequest *q,AsterIdbRow emit,void *consumer)
{
    if(!t || !t->active || t->dropping || !t->database || sqlite3_get_autocommit(t->db))return ASTER_CLOSED;
    if(!q)return ASTER_INVALID;
    if(q->op==ASTER_IDB_CAPABILITIES){
        if(!q->count_out)return ASTER_INVALID;
        *q->count_out=ASTER_IDB_HAS_INDEXES|ASTER_IDB_HAS_GENERATORS;return ASTER_OK;
    }
    if(q->op<=ASTER_IDB_STORES)return schema(t,q,emit,consumer);
    sqlite3_int64 store=0;
    AsterStatus st=store_id(t,q->store,&store);
    if(st!=ASTER_OK)return st;
    if(q->op>=ASTER_IDB_INDEXES && q->op<=ASTER_IDB_COUNT_INDEX)return index_request(t,store,q,emit,consumer);
    if(q->op!=ASTER_IDB_GET && q->op!=ASTER_IDB_SCAN && q->op!=ASTER_IDB_COUNT && t->mode==ASTER_IDB_READ)return ASTER_DENIED;
    if(q->op==ASTER_IDB_ADD_INDEXED || q->op==ASTER_IDB_PUT_INDEXED)return write_record(t,store,q);
    if(q->op==ASTER_IDB_ADD || q->op==ASTER_IDB_PUT){
        AsterIdbRequest legacy={.op=q->op,.store=q->store,.key=q->key,.value=q->value};
        return write_record(t,store,&legacy);
    }
    char range_sql[180];const char *sql;
    switch(q->op){
    case ASTER_IDB_GET:sql="SELECT k,v FROM idb_records WHERE store=?1 AND k=?2";break;
    case ASTER_IDB_REMOVE:sql="DELETE FROM idb_records WHERE store=?1 AND k=?2";break;
    case ASTER_IDB_CLEAR:sql="DELETE FROM idb_records WHERE store=?1";break;
    case ASTER_IDB_COUNT:case ASTER_IDB_REMOVE_RANGE:case ASTER_IDB_SCAN:{
        const char *selection=q->op==ASTER_IDB_COUNT?"SELECT count(*) FROM":q->op==ASTER_IDB_REMOVE_RANGE?"DELETE FROM":
            q->keys_only?"SELECT k,NULL FROM":"SELECT k,v FROM";
        if(q->op==ASTER_IDB_COUNT && !q->count_out)return ASTER_INVALID;
        snprintf(range_sql,sizeof(range_sql),"%s idb_records WHERE store=?1%s%s%s",selection,
            q->lower.size?(q->lower_open?" AND k>?2":" AND k>=?2"):"",
            q->upper.size?(q->upper_open?" AND k<?3":" AND k<=?3"):"",
            q->op!=ASTER_IDB_SCAN?"":q->reverse?" ORDER BY k DESC LIMIT ?4":" ORDER BY k LIMIT ?4");
        sql=range_sql;break;
    }
    default:return ASTER_INVALID;
    }
    sqlite3_stmt *s=NULL;int rc=sqlite3_prepare_v2(t->db,sql,-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,1,store);
    if(q->op==ASTER_IDB_SCAN || q->op==ASTER_IDB_REMOVE_RANGE || q->op==ASTER_IDB_COUNT){
        if(rc==SQLITE_OK && q->lower.size)rc=bind_bytes(s,2,q->lower);
        if(rc==SQLITE_OK && q->upper.size)rc=bind_bytes(s,3,q->upper);
        if(rc==SQLITE_OK && q->op==ASTER_IDB_SCAN)rc=sqlite3_bind_int64(s,4,q->limit?(sqlite3_int64)q->limit:-1);
    }else if(q->op!=ASTER_IDB_CLEAR){
        if(rc==SQLITE_OK)rc=q->key.size?bind_bytes(s,2,q->key):SQLITE_CONSTRAINT;
    }
    st=status(rc);
    if(st==ASTER_OK && q->op==ASTER_IDB_COUNT){
        rc=sqlite3_step(s);
        if(rc==SQLITE_ROW)*q->count_out=(uint64_t)sqlite3_column_int64(s,0);
        else st=rc==SQLITE_DONE?ASTER_CORRUPT:status(rc);
    }else if(st==ASTER_OK)st=q->op==ASTER_IDB_GET || q->op==ASTER_IDB_SCAN?rows(s,emit,consumer):status(sqlite3_step(s));
    sqlite3_finalize(s);
    return st;
}

/* Keep catalog changes at the commit boundary. Enumeration can run while an
 * upgrade callback is pending, including on a private in-memory connection. */
static AsterStatus publish_catalog(AsterIdbTxn *t)
{
    if(!t->dropping && !t->version_changed)return t->version?ASTER_OK:ASTER_INVALID;
    const char *sql=t->dropping?"DELETE FROM idb_databases WHERE id=?1":
                                "UPDATE idb_databases SET version=?2 WHERE id=?1";
    sqlite3_stmt *s=NULL;
    int rc=sqlite3_prepare_v2(t->db,sql,-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(s,1,t->database);
    unsigned char encoded[8];
    if(rc==SQLITE_OK && !t->dropping){
        for(unsigned i=0;i<8;++i)encoded[7-i]=(unsigned char)(t->version>>(8*i));
        rc=bind_bytes(s,2,(AsterIdbBytes){encoded,sizeof(encoded)});
    }
    if(rc==SQLITE_OK)rc=sqlite3_step(s);
    sqlite3_finalize(s);
    return status(rc);
}

static AsterStatus finish(AsterIdbTxn *t,bool commit)
{
    if(!t || !t->active)return ASTER_CLOSED;
    AsterStatus st=ASTER_OK;
    if(sqlite3_get_autocommit(t->db))st=commit?ASTER_IO:ASTER_OK;
    else{
        if(commit && t->mode==ASTER_IDB_UPGRADE)st=publish_catalog(t);
        if(commit && st==ASTER_OK)st=status(sqlite3_exec(t->db,"COMMIT",NULL,NULL,NULL));
        if(!sqlite3_get_autocommit(t->db)){
            AsterStatus rollback=status(sqlite3_exec(t->db,"ROLLBACK",NULL,NULL,NULL));
            if(st==ASTER_OK)st=rollback;
        }
    }
    t->active=false;
    return st;
}

static AsterStatus setup(sqlite3 *db)
{
    int rc=sqlite3_exec(db,"PRAGMA foreign_keys=ON;PRAGMA cache_size=-128;PRAGMA synchronous=FULL",NULL,NULL,NULL);
    sqlite3_stmt *s=NULL;
    if(rc==SQLITE_OK)rc=sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&s,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_step(s);
    int format=rc==SQLITE_ROW?sqlite3_column_int(s,0):-1;
    sqlite3_finalize(s);
    if(rc!=SQLITE_ROW)return status(rc);
    if(format==2)return ASTER_OK;
    if(format!=0 && format!=1)return ASTER_UNSUPPORTED;
    return status(sqlite3_exec(db,"PRAGMA journal_mode=WAL;BEGIN IMMEDIATE;"
        "CREATE TABLE IF NOT EXISTS idb_databases(id INTEGER PRIMARY KEY,mounted INTEGER NOT NULL,"
        "origin BLOB NOT NULL,name BLOB NOT NULL,version BLOB NOT NULL,UNIQUE(mounted,origin,name));"
        "CREATE TABLE IF NOT EXISTS idb_stores(id INTEGER PRIMARY KEY,db INTEGER NOT NULL REFERENCES idb_databases ON DELETE CASCADE,"
        "name BLOB NOT NULL,metadata BLOB NOT NULL,UNIQUE(db,name));"
        "CREATE TABLE IF NOT EXISTS idb_records(store INTEGER NOT NULL REFERENCES idb_stores ON DELETE CASCADE,"
        "k BLOB NOT NULL,v BLOB NOT NULL,PRIMARY KEY(store,k)) WITHOUT ROWID;"
        "CREATE TABLE IF NOT EXISTS idb_generators(store INTEGER PRIMARY KEY REFERENCES idb_stores ON DELETE CASCADE,n INTEGER NOT NULL);"
        "CREATE TABLE IF NOT EXISTS idb_indexes(id INTEGER PRIMARY KEY,store INTEGER NOT NULL REFERENCES idb_stores ON DELETE CASCADE,"
        "name BLOB NOT NULL,metadata BLOB NOT NULL,u INTEGER NOT NULL,UNIQUE(store,name));"
        "CREATE TABLE IF NOT EXISTS idb_entries(idx INTEGER NOT NULL REFERENCES idb_indexes ON DELETE CASCADE,"
        "k BLOB NOT NULL,p BLOB NOT NULL,store INTEGER NOT NULL,u INTEGER NOT NULL,PRIMARY KEY(idx,k,p),"
        "FOREIGN KEY(store,p) REFERENCES idb_records(store,k) ON DELETE CASCADE) WITHOUT ROWID;"
        "CREATE INDEX IF NOT EXISTS idb_entry_owner ON idb_entries(store,p);"
        "CREATE UNIQUE INDEX IF NOT EXISTS idb_entry_unique ON idb_entries(idx,k) WHERE u=1;"
        "PRAGMA user_version=2;COMMIT;",NULL,NULL,NULL));
}

AsterStatus aster_posix_idb_open(const char *path,AsterIdbProvider *out)
{
    if(!out)return ASTER_INVALID;
    *out=(AsterIdbProvider){0};
    char filename[PATH_MAX];
    if(path){
        char parent[PATH_MAX],canonical[PATH_MAX];const char *slash=strrchr(path,'/');
        const char *name=slash?slash+1:path;
        size_t n=slash?(size_t)(slash-path):0;
        if(!*name || n>=sizeof(parent))return ASTER_INVALID;
        if(n){memcpy(parent,path,n);parent[n]=0;}
        else strcpy(parent,slash?"/":".");
        if(!realpath(parent,canonical))return ASTER_IO;
        int length=snprintf(filename,sizeof(filename),"%s/%s",canonical,name);
        if(length<0 || (size_t)length>=sizeof(filename))return ASTER_LIMIT;
        int fd=open(filename,O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
        if(fd<0)return ASTER_IO;
        struct stat info;bool regular=fstat(fd,&info)==0 && S_ISREG(info.st_mode);
        close(fd);
        if(!regular)return ASTER_INVALID;
    }
    AsterIdbTxn *t=calloc(1,sizeof(*t));
    if(!t)return ASTER_NOMEM;
    int flags=SQLITE_OPEN_READWRITE;
#ifdef SQLITE_OPEN_NOFOLLOW
    flags|=SQLITE_OPEN_NOFOLLOW;
#endif
    int rc=sqlite3_open_v2(path?filename:":memory:",&t->db,flags,NULL);
    AsterStatus st=rc==SQLITE_OK?setup(t->db):status(rc);
    if(st!=ASTER_OK){sqlite3_close(t->db);free(t);return st;}
    *out=(AsterIdbProvider){t,begin,perform,finish,databases};
    return ASTER_OK;
}
void aster_posix_idb_close(AsterIdbProvider *provider)
{
    if(!provider || !provider->context)return;
    AsterIdbTxn *t=provider->context;
    if(t->active)(void)finish(t,false);
    sqlite3_close(t->db);free(t);
    *provider=(AsterIdbProvider){0};
}
