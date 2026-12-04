/* Aster | IndexedDB backing-store atomicity, ranges and isolation | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include "../platform/posix/indexed_db.h"
#include <errno.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(expr) do {if(!(expr)){fprintf(stderr,"line %d: %s\n",__LINE__,#expr);exit(1);}} while(0)
#define BYTES(literal) ((AsterIdbBytes){literal,sizeof(literal)-1})
#define STORE BYTES("library\0store")
#define DB BYTES("library\0db")
#define SITE BYTES("https://one.example")
typedef struct {const char *keys;size_t count;} Expected;
static AsterStatus collect(void *opaque,AsterIdbBytes key,AsterIdbBytes value)
{
    Expected *e=opaque;
    CHECK(e->keys[e->count] && key.size==1 && *(const char *)key.data==e->keys[e->count]);
    CHECK(value.size==4 && !memcmp(value.data,"a\0bc",4));
    ++e->count;
    return ASTER_OK;
}
static AsterStatus metadata(void *opaque,AsterIdbBytes key,AsterIdbBytes value)
{
    CHECK(key.size==STORE.size && !memcmp(key.data,STORE.data,key.size));
    CHECK(value.size==3 && !memcmp(value.data,"x\0y",3));
    ++*(unsigned *)opaque;
    return ASTER_OK;
}
static AsterStatus count_database(void *opaque,AsterIdbBytes name,uint64_t version)
{
    CHECK(name.size==DB.size && !memcmp(name.data,DB.data,name.size));
    CHECK(version==UINT64_MAX);
    ++*(unsigned *)opaque;
    return ASTER_OK;
}
static void check_catalog(AsterIdbProvider *p,unsigned expected)
{
    unsigned count=0;
    CHECK(p->databases(p->context,false,SITE,count_database,&count)==ASTER_OK);
    CHECK(count==expected);
}
static AsterStatus request(AsterIdbProvider *p,AsterIdbTxn *t,AsterIdbOp op,AsterIdbBytes key)
{
    AsterIdbRequest r={.op=op,.version=UINT64_MAX,.store=STORE,.key=key,.value=BYTES("a\0bc")};
    if(op==ASTER_IDB_CREATE_STORE)r.value=BYTES("x\0y");
    return p->perform(t,&r,NULL,NULL);
}
static void scan(AsterIdbProvider *p,AsterIdbTxn *t,const char *keys,bool reverse)
{
    Expected expected={keys,0};
    AsterIdbRequest r={.op=ASTER_IDB_SCAN,.store=STORE,.lower=BYTES("a"),.upper=BYTES("d"),
        .lower_open=true,.upper_open=reverse,.reverse=reverse,.limit=reverse?1:0};
    CHECK(p->perform(t,&r,collect,&expected)==ASTER_OK);
    CHECK(expected.count==strlen(keys));
}
static void records(AsterIdbProvider *p,AsterIdbTxn *t,const char *keys)
{
    Expected expected={keys,0};
    CHECK(p->perform(t,&(AsterIdbRequest){.op=ASTER_IDB_SCAN,.store=STORE},collect,&expected)==ASTER_OK);
    CHECK(expected.count==strlen(keys));
}
static int reopen(const char *path,bool interrupted_write)
{
    AsterIdbProvider p;AsterIdbTxn *t;uint64_t version;
    CHECK(aster_posix_idb_open(path,&p)==ASTER_OK);
    CHECK(p.begin(p.context,false,SITE,DB,interrupted_write?ASTER_IDB_WRITE:ASTER_IDB_READ,&t,&version)==ASTER_OK && version==UINT64_MAX);
    records(&p,t,"abcd");
    if(interrupted_write){
        CHECK(request(&p,t,ASTER_IDB_CLEAR,BYTES(""))==ASTER_OK);
        _exit(0); /* no finish/close or process exit handlers */
    }
    CHECK(p.finish(t,true)==ASTER_OK);
    aster_posix_idb_close(&p);
    return 0;
}
static void exercise(const char *path,char *executable)
{
    AsterIdbProvider p={0},other={0};
    AsterIdbTxn *t=NULL,*reader=NULL;uint64_t version;
    CHECK(aster_posix_idb_open(path,&p)==ASTER_OK);
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_READ,&t,&version)==ASTER_NOT_FOUND);
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_UPGRADE,&t,&version)==ASTER_OK && !version);
    CHECK(request(&p,t,ASTER_IDB_CREATE_STORE,BYTES(""))==ASTER_OK);
    CHECK(p.finish(t,true)==ASTER_INVALID); /* no version was assigned */
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_WRITE,&t,&version)==ASTER_NOT_FOUND);
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_UPGRADE,&t,&version)==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_VERSION,BYTES(""))==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_CREATE_STORE,BYTES(""))==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_CREATE_STORE,BYTES(""))==ASTER_INVALID);
    CHECK(request(&p,t,ASTER_IDB_PUT,BYTES("a"))==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_ADD,BYTES("a"))==ASTER_INVALID);
    CHECK(request(&p,t,ASTER_IDB_ADD,BYTES("b"))==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_ADD,BYTES("c"))==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_ADD,BYTES("d"))==ASTER_OK);
    check_catalog(&p,0);
    CHECK(p.finish(t,true)==ASTER_OK);
    if(path){
        aster_posix_idb_close(&p);
        pid_t pid;int rc;
        extern char **environ;
        char *args[]={executable,"--interrupt-write",(char *)path,NULL};
        for(int i=0;i<2;++i){
            CHECK(posix_spawn(&pid,executable,NULL,NULL,args,environ)==0);
            CHECK(waitpid(pid,&rc,0)==pid && WIFEXITED(rc) && WEXITSTATUS(rc)==0);
            args[1]="--reopen";
        }
        CHECK(aster_posix_idb_open(path,&p)==ASTER_OK);
    }else{
        CHECK(aster_posix_idb_open(NULL,&other)==ASTER_OK);
        CHECK(other.begin(other.context,false,SITE,DB,ASTER_IDB_READ,&reader,&version)==ASTER_NOT_FOUND);
        aster_posix_idb_close(&other);
    }
    CHECK(p.begin(p.context,false,BYTES("https://two.example"),DB,ASTER_IDB_READ,&t,&version)==ASTER_NOT_FOUND);
    CHECK(p.begin(p.context,false,SITE,BYTES("library"),ASTER_IDB_READ,&t,&version)==ASTER_NOT_FOUND);
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_READ,&t,&version)==ASTER_OK && version==UINT64_MAX);
    CHECK(request(&p,t,ASTER_IDB_PUT,BYTES("x"))==ASTER_DENIED);
    CHECK(request(&p,t,ASTER_IDB_DROP_STORE,BYTES(""))==ASTER_DENIED);
    unsigned n=0;
    CHECK(p.perform(t,&(AsterIdbRequest){.op=ASTER_IDB_STORES},metadata,&n)==ASTER_OK && n==1);
    records(&p,t,"abcd");scan(&p,t,"bcd",false);scan(&p,t,"c",true);
    Expected value={"b",0};
    AsterIdbRequest get={.op=ASTER_IDB_GET,.store=STORE,.key=BYTES("b")};
    CHECK(p.perform(t,&get,collect,&value)==ASTER_OK && value.count==1);
    get.key=BYTES("absent");
    CHECK(p.perform(t,&get,collect,&value)==ASTER_OK && value.count==1);
    CHECK(p.finish(t,true)==ASTER_OK);
    if(path){
        CHECK(aster_posix_idb_open(path,&other)==ASTER_OK);
        CHECK(other.begin(other.context,false,SITE,DB,ASTER_IDB_READ,&reader,&version)==ASTER_OK);
    }
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_WRITE,&t,&version)==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_REMOVE,BYTES("c"))==ASTER_OK);
    if(path)records(&other,reader,"abcd"); /* no uncommitted deletion */
    CHECK(p.finish(t,true)==ASTER_OK);
    if(path){
        records(&other,reader,"abcd"); /* snapshot survives another writer's commit */
        CHECK(other.finish(reader,true)==ASTER_OK);
    }
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_UPGRADE,&t,&version)==ASTER_OK);
    if(path){
        aster_posix_idb_close(&other);
        CHECK(aster_posix_idb_open(path,&other)==ASTER_OK); /* existing profile can open during a write */
        CHECK(other.begin(other.context,false,SITE,DB,ASTER_IDB_WRITE,&reader,&version)==ASTER_BUSY);
    }
    CHECK(request(&p,t,ASTER_IDB_DROP_STORE,BYTES(""))==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_DROP,BYTES(""))==ASTER_OK);
    check_catalog(&p,1);
    CHECK(p.finish(t,false)==ASTER_OK);
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_WRITE,&t,&version)==ASTER_OK);
    records(&p,t,"abd");
    CHECK(request(&p,t,ASTER_IDB_CLEAR,BYTES(""))==ASTER_OK);
    if(path){
        aster_posix_idb_close(&p); /* loss of a live connection rolls back */
        CHECK(aster_posix_idb_open(path,&p)==ASTER_OK);
    }else CHECK(p.finish(t,false)==ASTER_OK);
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_UPGRADE,&t,&version)==ASTER_OK);
    records(&p,t,"abd");
    CHECK(request(&p,t,ASTER_IDB_DROP_STORE,BYTES(""))==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_CREATE_STORE,BYTES(""))==ASTER_OK);
    records(&p,t,"");
    CHECK(request(&p,t,ASTER_IDB_DROP,BYTES(""))==ASTER_OK);
    check_catalog(&p,1);
    CHECK(p.finish(t,true)==ASTER_OK);
    CHECK(p.begin(p.context,false,SITE,DB,ASTER_IDB_READ,&t,&version)==ASTER_NOT_FOUND);
    check_catalog(&p,0);
    CHECK(p.begin(p.context,true,BYTES("."),DB,ASTER_IDB_UPGRADE,&t,&version)==ASTER_OK);
    CHECK(request(&p,t,ASTER_IDB_VERSION,BYTES(""))==ASTER_OK);
    CHECK(p.finish(t,true)==ASTER_OK);
    CHECK(p.begin(p.context,true,BYTES("./."),DB,ASTER_IDB_READ,&t,&version)==ASTER_OK && version==UINT64_MAX);
    CHECK(p.finish(t,true)==ASTER_OK);
    aster_posix_idb_close(&other);aster_posix_idb_close(&p);
}
int main(int argc,char **argv)
{
    if(argc==3 && !strcmp(argv[1],"--reopen"))return reopen(argv[2],false);
    if(argc==3 && !strcmp(argv[1],"--interrupt-write"))return reopen(argv[2],true);
    char directory[]="./aster-idb-XXXXXX",path[96];
    CHECK(mkdtemp(directory));
    snprintf(path,sizeof(path),"%s/profile.sqlite",directory);
    exercise(NULL,argv[0]);exercise(path,argv[0]);
    char link[96],alias[120];
    snprintf(link,sizeof(link),"%s/alias",directory);CHECK(symlink(".",link)==0);
    snprintf(alias,sizeof(alias),"%s/profile.sqlite",link);
    AsterIdbProvider p;
    CHECK(aster_posix_idb_open(alias,&p)==ASTER_OK);aster_posix_idb_close(&p);
    CHECK(unlink(link)==0 && symlink("profile.sqlite",link)==0);
    CHECK(aster_posix_idb_open(link,&p)==ASTER_IO);
    CHECK(unlink(link)==0 && unlink(path)==0);
    const char *sidecars[]={"-wal","-shm"};
    for(unsigned i=0;i<2;++i){
        snprintf(path,sizeof(path),"%s/profile.sqlite%s",directory,sidecars[i]);
        CHECK(unlink(path)==0 || errno==ENOENT);
    }
    CHECK(rmdir(directory)==0);
    puts("IndexedDB ordered stores, durable/private commit, abort, WAL snapshots and origin isolation passed.");
    return 0;
}
