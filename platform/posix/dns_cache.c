/* Aster | Per-transport positive DNS answers | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include <string.h>

enum { CACHE_ENTRIES = 8, CACHE_ENTRIES_DESKTOP = 64 };
struct PosixDnsEntry {
    PosixDnsEntry *next;
    uint64_t expires;
    size_t charged;
    unsigned type, count;
    PosixAddress addresses[]; /* Followed by the normalized question name. */
};
static const char *name(const PosixDnsEntry *entry)
{
    return (const char *)(entry->addresses+entry->count);
}
static bool matches(const PosixDnsEntry *entry,const PosixConnection *c)
{
    return entry->type==c->query_type && !strcmp(name(entry),c->dns_name);
}
bool posix_dns_cached(PosixConnection *c)
{
    PosixNetwork *network=c->network;
    uint64_t now=aster_now_ns(c->owner);
    for(PosixDnsEntry **p=&network->cache;*p;){
        PosixDnsEntry *entry=*p;
        if(now>=entry->expires){
            *p=entry->next;
            aster_free(c->owner,entry);
            continue;
        }
        if(matches(entry,c)){
            *p=entry->next;
            entry->next=network->cache;network->cache=entry;
            c->count=entry->count;
            memcpy(c->addresses,entry->addresses,c->count*sizeof(*c->addresses));
            return true;
        }
        p=&entry->next;
    }
    return false;
}
void posix_dns_remember(PosixConnection *c,uint64_t expires)
{
    PosixNetwork *network=c->network;
    size_t kept=0;
    uint64_t now=aster_now_ns(c->owner);
    size_t cap = aster_memory_stats(c->owner).limit_bytes > 16u*1024u*1024u ? (size_t)CACHE_ENTRIES_DESKTOP : (size_t)CACHE_ENTRIES;
    for(PosixDnsEntry **p=&network->cache;*p;){
        PosixDnsEntry *entry=*p;
        if(entry->expires<=now || matches(entry,c) || (expires>now && kept>=cap-1u)){
            *p=entry->next;
            aster_free(c->owner,entry);
        }else{
            ++kept;
            p=&entry->next;
        }
    }
    if(expires<=now)return;
    size_t bytes=c->count*sizeof(*c->addresses),length=strlen(c->dns_name)+1;
    size_t before=aster_memory_stats(c->owner).live_bytes;
    PosixDnsEntry *entry=aster_allocate(c->owner,sizeof(*entry)+bytes+length);
    if(!entry)return; /* The current connection already holds the validated answer. */
    entry->next=network->cache;entry->type=c->query_type;
    entry->charged=aster_memory_stats(c->owner).live_bytes-before;
    entry->count=(unsigned)c->count;entry->expires=expires;
    memcpy(entry->addresses,c->addresses,bytes);
    memcpy(entry->addresses+c->count,c->dns_name,length);
    network->cache=entry;
}
size_t posix_dns_retained(const PosixNetwork *network)
{
    size_t bytes=0;
    for(const PosixDnsEntry *e=network->cache;e;e=e->next)bytes+=e->charged;
    return bytes;
}
void posix_dns_cache_clear(PosixNetwork *network)
{
    while(network->cache){
        PosixDnsEntry *entry=network->cache;
        network->cache=entry->next;
        aster_free(network->owner,entry);
    }
}
