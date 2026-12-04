/* Aster | Persistent HTTP representation storage | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_HTTP_CACHE_STORE_H
#define ASTER_HTTP_CACHE_STORE_H
#include "aster/aster.h"

/* Values and callbacks are borrowed for one operation. Read the body directly
 * into the runtime allocation. Storage errors are cache misses. */
typedef struct {
    const char *reason,*headers;
    size_t reason_size,headers_size,body_size,encoded_size;
    uint32_t checksum;
    bool fresh;
} HttpCacheRecord;
typedef bool (*HttpCacheReadBody)(void *,void *,size_t);
typedef bool (*HttpCacheAccept)(void *,const HttpCacheRecord *,HttpCacheReadBody,void *);
typedef struct {
    bool (*get)(void *,const char *dir,const char *url,const char *variant,int64_t now,
                HttpCacheAccept,void *);
    void (*put)(void *,const char *dir,const char *url,const char *variant,
                int64_t now,int64_t expires,const HttpCacheRecord *,const void *body);
    /* Compare the original representation before refreshing metadata. A null
     * record withdraws this variant without disturbing a concurrent replacement. */
    void (*refresh)(void *,const char *dir,const char *url,const char *variant,uint32_t previous,
                    int64_t now,int64_t expires,const HttpCacheRecord *);
    void (*remove)(void *,const char *dir,const char *url);
} HttpCacheStore;
void net_http_cache_attach(Aster *,const HttpCacheStore *);
#endif
