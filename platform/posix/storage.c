/* Aster | Transactional desktop Web Storage profile | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _XOPEN_SOURCE 700
#include "storage.h"
#include <sqlite3.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>

static AsterStatus db_status(int rc)
{
    switch(rc){
    case SQLITE_DONE:case SQLITE_OK:return ASTER_OK;
    case SQLITE_NOMEM:return ASTER_NOMEM;
    case SQLITE_BUSY:case SQLITE_LOCKED:return ASTER_BUSY;
    case SQLITE_FULL:case SQLITE_TOOBIG:return ASTER_LIMIT;
    case SQLITE_NOTADB:case SQLITE_CORRUPT:return ASTER_CORRUPT;
    default:return ASTER_IO;
    }
}

/* Every statement uses the same profile, namespace and exact key bytes.
 * The metered total is updated in the same transaction as the item. */
static const char *const statements[]={
    [ASTER_STORAGE_LENGTH]="SELECT count(*) FROM items WHERE app=?1 AND origin=?2",
    [ASTER_STORAGE_KEY]="SELECT k FROM items WHERE app=?1 AND origin=?2 ORDER BY k LIMIT 1 OFFSET ?4",
    [ASTER_STORAGE_GET]="SELECT v FROM items WHERE app=?1 AND origin=?2 AND k=?3",
    [ASTER_STORAGE_SET]=("INSERT INTO items VALUES (?1,?2,?3,?4) "
        "ON CONFLICT(app,origin,k) DO UPDATE SET v=excluded.v WHERE items.v<>excluded.v"),
    [ASTER_STORAGE_REMOVE]="DELETE FROM items WHERE app=?1 AND origin=?2 AND k=?3",
    [ASTER_STORAGE_CLEAR]="DELETE FROM items WHERE app=?1 AND origin=?2",
    [ASTER_STORAGE_KEYS]="SELECT k FROM items WHERE app=?1 AND origin=?2 ORDER BY k"
};

static int prepare(sqlite3 *db,const char *sql,const AsterStorageRequest *r,sqlite3_stmt **out)
{
    int rc=sqlite3_prepare_v2(db,sql,-1,out,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int(*out,1,r->mounted_app);
    if(rc==SQLITE_OK)rc=sqlite3_bind_blob64(*out,2,r->origin,r->origin_len,SQLITE_STATIC);
    if(rc==SQLITE_OK && r->key)rc=sqlite3_bind_blob64(*out,3,r->key,r->key_len,SQLITE_STATIC);
    return rc;
}

/* Caller holds an IMMEDIATE transaction, so concurrent launchers cannot
 * both pass the quota check using the same old total. */
static AsterStatus space(sqlite3 *db,const AsterStorageRequest *r)
{
    if(r->key_len>r->quota_bytes || r->value_len>r->quota_bytes-r->key_len)return ASTER_LIMIT;
    const char *sql="SELECT coalesce((SELECT bytes FROM usage WHERE app=?1 AND origin=?2),0)"
        "-coalesce((SELECT length(k)+length(v) FROM items WHERE app=?1 AND origin=?2 AND k=?3),0)";
    sqlite3_stmt *st=NULL;int rc=prepare(db,sql,r,&st);
    if(rc==SQLITE_OK)rc=sqlite3_step(st);
    AsterStatus status=rc==SQLITE_ROW?
        (sqlite3_column_int64(st,0)>(sqlite3_int64)(r->quota_bytes-r->key_len-r->value_len)?ASTER_LIMIT:ASTER_OK):db_status(rc);
    sqlite3_finalize(st);
    return status;
}

static AsterStatus perform(void *opaque,const AsterStorageRequest *input,AsterStorageEmit emit,void *out,uint32_t *count)
{
    sqlite3 *db=opaque;
    AsterStorageRequest r=*input;
    char local_path[PATH_MAX];
    if(r.mounted_app){
        if(!realpath(r.origin,local_path))return ASTER_IO;
        r.origin=local_path;r.origin_len=strlen(local_path);
    }
    bool transaction=r.op==ASTER_STORAGE_SET;
    if(transaction){
        int rc=sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL);
        if(rc!=SQLITE_OK)return db_status(rc);
    }
    AsterStatus status=transaction?space(db,&r):ASTER_OK;
    sqlite3_stmt *st=NULL;
    if(status==ASTER_OK){
        int rc=prepare(db,statements[r.op],&r,&st);
        if(rc==SQLITE_OK && r.op==ASTER_STORAGE_KEY)rc=sqlite3_bind_int64(st,4,r.index);
        if(rc==SQLITE_OK && r.op==ASTER_STORAGE_SET)rc=sqlite3_bind_blob64(st,4,r.value,r.value_len,SQLITE_STATIC);
        if(rc==SQLITE_OK){
            while((rc=sqlite3_step(st))==SQLITE_ROW){
                if(r.op==ASTER_STORAGE_LENGTH)*count=(uint32_t)sqlite3_column_int64(st,0);
                else {
                    const char *p=sqlite3_column_blob(st,0);
                    status=emit(out,p?p:"",(size_t)sqlite3_column_bytes(st,0));
                    if(status!=ASTER_OK)break;
                }
            }
        }
        if(status==ASTER_OK)status=db_status(rc);
    }
    sqlite3_finalize(st);
    if(transaction){
        if(status==ASTER_OK)status=db_status(sqlite3_exec(db,"COMMIT",NULL,NULL,NULL));
        if(status!=ASTER_OK)sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    }
    return status;
}

AsterStatus aster_posix_storage_open(const char *path,AsterStorageProvider *provider)
{
    *provider=(AsterStorageProvider){0};
    /* A newly created profile holds private origin data. */
    int fd=open(path,O_CREAT|O_RDWR|O_CLOEXEC,0600);
    if(fd<0)return ASTER_IO;
    close(fd);
    sqlite3 *db=NULL;int rc=sqlite3_open_v2(path,&db,SQLITE_OPEN_READWRITE,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_busy_timeout(db,5000);
    const char *schema="PRAGMA journal_mode=WAL;PRAGMA synchronous=FULL;PRAGMA cache_size=-256;BEGIN IMMEDIATE;"
        "CREATE TABLE IF NOT EXISTS items(app INTEGER,origin BLOB,k BLOB,v BLOB NOT NULL,PRIMARY KEY(app,origin,k)) WITHOUT ROWID;"
        "CREATE TABLE IF NOT EXISTS usage(app INTEGER,origin BLOB,bytes INTEGER NOT NULL,PRIMARY KEY(app,origin)) WITHOUT ROWID;"
        "CREATE TRIGGER IF NOT EXISTS item_added AFTER INSERT ON items BEGIN "
        "INSERT INTO usage VALUES(new.app,new.origin,length(new.k)+length(new.v)) ON CONFLICT(app,origin) DO UPDATE SET bytes=bytes+excluded.bytes;END;"
        "CREATE TRIGGER IF NOT EXISTS item_updated AFTER UPDATE OF v ON items BEGIN "
        "UPDATE usage SET bytes=bytes+length(new.v)-length(old.v) WHERE app=new.app AND origin=new.origin;END;"
        "CREATE TRIGGER IF NOT EXISTS item_deleted AFTER DELETE ON items BEGIN "
        "UPDATE usage SET bytes=bytes-length(old.k)-length(old.v) WHERE app=old.app AND origin=old.origin;"
        "DELETE FROM usage WHERE app=old.app AND origin=old.origin AND bytes=0 AND NOT EXISTS("
        "SELECT 1 FROM items WHERE app=old.app AND origin=old.origin);END;COMMIT;";
    if(rc==SQLITE_OK)rc=sqlite3_exec(db,schema,NULL,NULL,NULL);
    if(rc!=SQLITE_OK){sqlite3_close(db);return db_status(rc);}
    *provider=(AsterStorageProvider){db,perform};return ASTER_OK;
}

void aster_posix_storage_close(AsterStorageProvider *p)
{
    if(p && p->context){sqlite3_close(p->context);*p=(AsterStorageProvider){0};}
}

AsterStatus aster_posix_storage_default(AsterStorageProvider *provider)
{
    const char *base=getenv("XDG_DATA_HOME"),*suffix="/aster";
    if(!base || *base!='/'){
        base=getenv("HOME");
#ifdef __APPLE__
        suffix="/Library/Application Support/Aster";
#else
        suffix="/.local/share/aster";
#endif
    }
    if(!base || *base!='/')return ASTER_IO;
    char path[PATH_MAX];
    int n=snprintf(path,sizeof(path),"%s%s/web-storage.sqlite3",base,suffix);
    if(n<0 || (size_t)n>=sizeof(path))return ASTER_LIMIT;
    for(char *s=path+1;*s;++s){
        if(*s!='/')continue;
        *s=0;
        int result=mkdir(path,0700);
        if(result<0 && errno!=EEXIST)return ASTER_IO;
        *s='/';
    }
    return aster_posix_storage_open(path,provider);
}

#ifdef ASTER_INDEXED_DB
AsterStatus aster_posix_idb_acquire(void *opaque,const AsterIdbProvider **out)
{
    AsterPosixIdbProfile *p=opaque;
    if(!p->database.context){
        char sidecar[PATH_MAX];const char *path=NULL;
        if(p->web && p->web->context){
            const char *file=sqlite3_db_filename(p->web->context,"main");
            if(!file || !*file)return ASTER_IO;
            int n=snprintf(sidecar,sizeof(sidecar),"%s.idb",file);
            if(n<0 || (size_t)n>=sizeof(sidecar))return ASTER_LIMIT;
            path=sidecar;
        }
        AsterStatus st=aster_posix_idb_open(path,&p->database);
        if(st!=ASTER_OK)return st;
    }
    *out=&p->database;return ASTER_OK;
}
#endif
