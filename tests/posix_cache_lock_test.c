/* Aster | POSIX HTTP cache multi-instance writer lock | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include "../platform/posix/net_internal.h"
#include "../src/net/cache_store.h"
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(expr) do { if(!(expr)){fprintf(stderr,"Failed at line %d: %s\n",__LINE__,#expr);return 1;} } while(0)

static const HttpCacheStore *store;

/* Exercise the host store through its normal registration boundary. */
void net_http_cache_attach(Aster *owner,const HttpCacheStore *value)
{(void)owner;store=value;}

static int competing_writer(const char *path)
{
    sqlite3 *db=NULL;
    CHECK(sqlite3_open_v2(path,&db,SQLITE_OPEN_READWRITE,NULL)==SQLITE_OK);
    int rc=sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL);
    sqlite3_close(db);
    CHECK(rc==SQLITE_BUSY);
    return 0;
}

int main(int argc,char **argv)
{
    if(argc==2)return competing_writer(argv[1]);
    char dir[]="/tmp/aster-cache-lock-XXXXXX",path[128];
    CHECK(mkdtemp(dir));
    snprintf(path,sizeof(path),"%s/http-cache-v1.sqlite3",dir);
    PosixNetwork first={0},second={0};
    posix_http_cache_install(&first);
    HttpCacheRecord row={.reason="OK",.reason_size=3,.headers="",.headers_size=1};
    store->put(&first,dir,"https://example.test/a","variant",1,2,&row,NULL);
    CHECK(first.file_cache);
    CHECK(sqlite3_exec(first.file_cache,"BEGIN IMMEDIATE",NULL,NULL,NULL)==SQLITE_OK);
    /* Opening another host in this process must leave the first writer's lock intact. */
    store->remove(&second,dir,"https://example.test/missing");
    CHECK(second.file_cache);
    pid_t pid=fork();
    CHECK(pid>=0);
    if(pid==0){execlp(argv[0],argv[0],path,(char *)NULL);_exit(127);}
    int status=0;
    CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0);
    CHECK(sqlite3_exec(first.file_cache,"COMMIT",NULL,NULL,NULL)==SQLITE_OK);
    posix_http_cache_close(&second);
    posix_http_cache_close(&first);
    CHECK(unlink(path)==0 && rmdir(dir)==0);
    return 0;
}
