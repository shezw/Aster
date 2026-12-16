/* Aster | POSIX persistent network-file cache | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#ifdef __linux__
#define _GNU_SOURCE
#include <sys/syscall.h>
#endif
#define _XOPEN_SOURCE 700
#include "net_internal.h"
#include "../../src/net/cache_store.h"
#include <sqlite3.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum {CACHE_BYTES=64*1024*1024,CACHE_ENTRIES=2048};
static bool make_directories(char *path)
{
    for(char *p=path;;++p){
        if(*p && *p!='/')continue;
        char saved=*p;*p=0;
        bool ok=!*path || mkdir(path,0700)==0 || errno==EEXIST;
        *p=saved;
        if(!ok || !saved)return ok;
    }
}

static const char cache_schema[]=
    "CREATE TABLE IF NOT EXISTS files(url TEXT NOT NULL,variant TEXT NOT NULL,saved INTEGER NOT NULL,"
    "expires INTEGER NOT NULL,reason BLOB NOT NULL,headers BLOB NOT NULL,body BLOB NOT NULL,"
    "encoded INTEGER NOT NULL,checksum INTEGER NOT NULL,cost INTEGER NOT NULL,UNIQUE(url,variant));"
    "CREATE INDEX IF NOT EXISTS by_age ON files(saved);"
    "CREATE INDEX IF NOT EXISTS by_cost ON files(cost);";

/* Closing a raw fd for a live SQLite inode drops *all* process-owned POSIX
 * locks on it, even those held by another Aster instance. Only SQLite opens
 * the published file. Publish a closed 0600 inode without replacing a racing creator. */
static int publish_empty_file(const char *temporary,const char *path)
{
    /* FAT volumes may not support hard links. Prefer an exclusive rename. */
#if defined(__APPLE__) && defined(RENAME_EXCL)
    if(renamex_np(temporary,path,RENAME_EXCL)==0)return 0;
    if(errno!=ENOTSUP && errno!=ENOSYS && errno!=EINVAL)return -1;
#elif defined(__linux__) && defined(SYS_renameat2) && defined(RENAME_NOREPLACE)
    if(syscall(SYS_renameat2,AT_FDCWD,temporary,AT_FDCWD,path,RENAME_NOREPLACE)==0)return 0;
    if(errno!=EOPNOTSUPP && errno!=ENOSYS && errno!=EINVAL)return -1;
#endif
    return link(temporary,path);
}

static bool cache_file(const char *path,bool create)
{
    struct stat info;
    if(lstat(path,&info)==0)return S_ISREG(info.st_mode);
    if(errno!=ENOENT || !create)return false;
    char temporary[PATH_MAX];
    int length=snprintf(temporary,sizeof(temporary),"%s.XXXXXX",path);
    if(length<0 || (size_t)length>=sizeof(temporary))return false;
    int fd=mkstemp(temporary);
    if(fd<0)return false;
    bool ready=close(fd)==0 && (publish_empty_file(temporary,path)==0 || errno==EEXIST);
    unlink(temporary);
    return ready && lstat(path,&info)==0 && S_ISREG(info.st_mode);
}

static bool recover_cache(sqlite3 *db,int rc)
{
    if((rc&255)!=SQLITE_CORRUPT && (rc&255)!=SQLITE_NOTADB)return false;
    /* VACUUM under RESET_DATABASE lets SQLite lock and replace the contents.
     * Never rename/unlink an open database or reset it for BUSY, FULL or I/O errors. */
    if(!sqlite3_get_autocommit(db))return false;
    if(sqlite3_db_config(db,SQLITE_DBCONFIG_RESET_DATABASE,1,NULL)!=SQLITE_OK)return false;
    rc=sqlite3_exec(db,"VACUUM",NULL,NULL,NULL);
    int disabled=sqlite3_db_config(db,SQLITE_DBCONFIG_RESET_DATABASE,0,NULL);
    return disabled==SQLITE_OK && rc==SQLITE_OK && sqlite3_exec(db,cache_schema,NULL,NULL,NULL)==SQLITE_OK;
}

static sqlite3 *database(PosixNetwork *n,const char *directory,bool create)
{
    if(n->file_cache)return n->file_cache;
    char path[PATH_MAX],resolved[PATH_MAX];
    if(!realpath(directory,resolved)){
        if(!create || strlen(directory)>=sizeof(path))return NULL;
        strcpy(path,directory);
        if(!make_directories(path) || !realpath(directory,resolved))return NULL;
    }
    int length=snprintf(path,sizeof(path),"%s/http-cache-v1.sqlite3",resolved);
    if(length<0 || (size_t)length>=sizeof(path) || !cache_file(path,create))return NULL;
    sqlite3 *db=NULL;
    int options=SQLITE_OPEN_READWRITE;
#ifdef SQLITE_OPEN_NOFOLLOW
    options|=SQLITE_OPEN_NOFOLLOW;
#endif
    int rc=sqlite3_open_v2(path,&db,options,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_exec(db,"PRAGMA cache_size=-192;PRAGMA synchronous=NORMAL;PRAGMA temp_store=MEMORY;PRAGMA busy_timeout=50;",NULL,NULL,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_exec(db,cache_schema,NULL,NULL,NULL);
    if(rc!=SQLITE_OK && (!db || !recover_cache(db,rc))){sqlite3_close(db);return NULL;}
    n->file_cache=db;return db;
}

typedef struct {sqlite3_blob *blob;int status;} BodyRead;

static bool read_body(void *context,void *out,size_t size)
{
    BodyRead *source=context;
    if(!source->blob || size>(size_t)INT_MAX || (int)size!=sqlite3_blob_bytes(source->blob))return false;
    source->status=sqlite3_blob_read(source->blob,out,(int)size,0);
    return source->status==SQLITE_OK;
}

static bool cache_get(void *context,const char *dir,const char *url,const char *variant,int64_t now,
                      HttpCacheAccept accept,void *consumer)
{
    sqlite3 *db=database(context,dir,false);
    if(!db)return false;
    const char *sql="SELECT rowid,reason,headers,length(body),encoded,checksum,expires FROM files "
        "WHERE url=?1 AND variant=?2 AND saved<=?3 AND length(headers)<=1048576 "
        "AND length(reason)<=256 AND length(body)<=67108864 AND encoded BETWEEN 0 AND 67108864";
    sqlite3_stmt *st=NULL;
    int rc=sqlite3_prepare_v2(db,sql,-1,&st,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,1,url,-1,SQLITE_STATIC);
    if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,2,variant,-1,SQLITE_STATIC);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,3,now);
    bool hit=false;
    if(rc==SQLITE_OK)rc=sqlite3_step(st);
    if(rc==SQLITE_ROW){
        HttpCacheRecord v={.reason=sqlite3_column_blob(st,1),.reason_size=(size_t)sqlite3_column_bytes(st,1),
            .headers=sqlite3_column_blob(st,2),.headers_size=(size_t)sqlite3_column_bytes(st,2),
            .body_size=(size_t)sqlite3_column_int64(st,3),.encoded_size=(size_t)sqlite3_column_int64(st,4),
            .checksum=(uint32_t)sqlite3_column_int64(st,5),.fresh=sqlite3_column_int64(st,6)>now};
        BodyRead source={0};
        if(v.body_size)source.status=sqlite3_blob_open(db,"main","files","body",sqlite3_column_int64(st,0),0,&source.blob);
        if(source.status==SQLITE_OK)hit=accept(consumer,&v,read_body,&source);
        int closed=sqlite3_blob_close(source.blob);
        rc=source.status==SQLITE_OK?closed:source.status;
    }
    sqlite3_finalize(st);
    recover_cache(db,rc);
    return hit;
}

/* Before allocating a new BLOB, charge only its net growth. For an in-place
 * header refresh the new cost is already in the table (replacement_cost < 0). */
static int make_room(sqlite3 *db,const char *url,const char *variant,sqlite3_int64 replacement_cost)
{
    for(;;){
        sqlite3_stmt *st=NULL;
        int rc=sqlite3_prepare_v2(db,"SELECT coalesce(sum(cost),0),count(*),"
            "(SELECT cost FROM files WHERE url=?1 AND variant=?2) FROM files",-1,&st,NULL);
        if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,1,url,-1,SQLITE_STATIC);
        if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,2,variant,-1,SQLITE_STATIC);
        if(rc==SQLITE_OK)rc=sqlite3_step(st);
        if(rc!=SQLITE_ROW){sqlite3_finalize(st);return rc;}
        sqlite3_int64 bytes=sqlite3_column_int64(st,0),entries=sqlite3_column_int64(st,1);
        if(replacement_cost>=0){
            bytes+=replacement_cost-sqlite3_column_int64(st,2);
            if(sqlite3_column_type(st,2)==SQLITE_NULL)++entries;
        }
        sqlite3_finalize(st);
        if(bytes<=CACHE_BYTES && entries<=CACHE_ENTRIES)return SQLITE_OK;
        rc=sqlite3_prepare_v2(db,"DELETE FROM files WHERE rowid IN (SELECT rowid FROM files "
            "WHERE NOT (url=?1 AND variant=?2) ORDER BY saved,rowid LIMIT 32)",-1,&st,NULL);
        if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,1,url,-1,SQLITE_STATIC);
        if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,2,variant,-1,SQLITE_STATIC);
        if(rc==SQLITE_OK)rc=sqlite3_step(st);
        sqlite3_finalize(st);
        if(rc!=SQLITE_DONE)return rc;
        if(!sqlite3_changes(db))return SQLITE_FULL;
    }
}

static int finish_write(sqlite3 *db,int rc)
{
    if(rc==SQLITE_OK)rc=sqlite3_exec(db,"COMMIT",NULL,NULL,NULL);
    if(rc!=SQLITE_OK && !sqlite3_get_autocommit(db))sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    return rc;
}

static int store_file(sqlite3 *db,const char *url,const char *variant,int64_t now,int64_t expires,
                      const HttpCacheRecord *v,const void *body,sqlite3_int64 cost)
{
    int rc=sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL);
    if(rc!=SQLITE_OK)return rc;
    sqlite3_stmt *st=NULL;
    const char *sql="INSERT OR REPLACE INTO files(url,variant,saved,expires,reason,headers,body,encoded,checksum,cost)"
        " VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10)";
    rc=make_room(db,url,variant,cost);
    if(rc==SQLITE_OK)rc=sqlite3_prepare_v2(db,sql,-1,&st,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,1,url,-1,SQLITE_STATIC);
    if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,2,variant,-1,SQLITE_STATIC);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,3,now);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,4,expires);
    if(rc==SQLITE_OK)rc=sqlite3_bind_blob64(st,5,v->reason,v->reason_size,SQLITE_STATIC);
    if(rc==SQLITE_OK)rc=sqlite3_bind_blob64(st,6,v->headers,v->headers_size,SQLITE_STATIC);
    if(rc==SQLITE_OK)rc=sqlite3_bind_zeroblob64(st,7,v->body_size);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,8,(sqlite3_int64)v->encoded_size);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,9,v->checksum);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,10,(sqlite3_int64)cost);
    if(rc==SQLITE_OK)rc=sqlite3_step(st);
    sqlite3_finalize(st);
    if(rc==SQLITE_DONE && v->body_size){
        /* Incremental blob I/O keeps a multi-MiB JS file out of SQLite's
         * transient SQL record buffer. It stays invisible until COMMIT. */
        sqlite3_blob *blob=NULL;
        rc=sqlite3_blob_open(db,"main","files","body",sqlite3_last_insert_rowid(db),1,&blob);
        if(rc==SQLITE_OK)rc=sqlite3_blob_write(blob,body,(int)v->body_size,0);
        int closed=sqlite3_blob_close(blob);
        if(rc==SQLITE_OK)rc=closed;
    }else if(rc==SQLITE_DONE)rc=SQLITE_OK;
    return finish_write(db,rc);
}

static void cache_put(void *context,const char *dir,const char *url,const char *variant,
                      int64_t now,int64_t expires,const HttpCacheRecord *v,const void *body)
{
    if(v->body_size>CACHE_BYTES || v->encoded_size>CACHE_BYTES || v->headers_size>1048576)return;
    size_t cost=strlen(url)+strlen(variant)+v->headers_size+v->reason_size+v->body_size+64;
    if(cost>CACHE_BYTES)return;
    sqlite3 *db=database(context,dir,true);
    if(!db)return;
    int rc=store_file(db,url,variant,now,expires,v,body,(sqlite3_int64)cost);
    if(recover_cache(db,rc))store_file(db,url,variant,now,expires,v,body,(sqlite3_int64)cost);
}

static void cache_refresh(void *context,const char *dir,const char *url,const char *variant,uint32_t previous,
                          int64_t now,int64_t expires,const HttpCacheRecord *v)
{
    sqlite3 *db=database(context,dir,false);
    if(!db)return;
    int rc=sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL);
    if(rc!=SQLITE_OK){recover_cache(db,rc);return;}
    /* The decoded body has not changed. Retain its BLOB and check the old
     * checksum in the same SQL statement that changes or withdraws the row. */
    const char *sql=v?"UPDATE files SET saved=?4,expires=?5,headers=?6,checksum=?7,cost=cost-length(headers)+length(?6) "
        "WHERE url=?1 AND variant=?2 AND checksum=?3":
        "DELETE FROM files WHERE url=?1 AND variant=?2 AND checksum=?3";
    sqlite3_stmt *st=NULL;
    rc=sqlite3_prepare_v2(db,sql,-1,&st,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,1,url,-1,SQLITE_STATIC);
    if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,2,variant,-1,SQLITE_STATIC);
    if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,3,previous);
    if(rc==SQLITE_OK && v){
        rc=sqlite3_bind_int64(st,4,now);
        if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,5,expires);
        if(rc==SQLITE_OK)rc=sqlite3_bind_blob64(st,6,v->headers,v->headers_size,SQLITE_STATIC);
        if(rc==SQLITE_OK)rc=sqlite3_bind_int64(st,7,v->checksum);
    }
    if(rc==SQLITE_OK)rc=sqlite3_step(st);
    sqlite3_finalize(st);
    if(rc==SQLITE_DONE)rc=(v && sqlite3_changes(db))?make_room(db,url,variant,-1):SQLITE_OK;
    recover_cache(db,finish_write(db,rc));
}

static void cache_remove(void *context,const char *dir,const char *url)
{
    sqlite3 *db=database(context,dir,false);
    if(!db)return;
    sqlite3_stmt *st=NULL;
    int rc=sqlite3_prepare_v2(db,"DELETE FROM files WHERE url=?1",-1,&st,NULL);
    if(rc==SQLITE_OK)rc=sqlite3_bind_text(st,1,url,-1,SQLITE_STATIC);
    if(rc==SQLITE_OK)rc=sqlite3_step(st);
    sqlite3_finalize(st);
    recover_cache(db,rc);
}

void posix_http_cache_install(PosixNetwork *n)
{
    static const HttpCacheStore store={cache_get,cache_put,cache_refresh,cache_remove};
    net_http_cache_attach(n->owner,&store);
}

void posix_http_cache_close(PosixNetwork *n)
{sqlite3_close(n->file_cache);}
