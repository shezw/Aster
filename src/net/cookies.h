/* Aster | Web cookie session shared by document and HTTP | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_COOKIES_H
#define ASTER_COOKIES_H
#include "aster/net.h"
typedef enum { COOKIE_OMIT, COOKIE_SAME_ORIGIN, COOKIE_INCLUDE } WebCredentials;
typedef struct {
    const char *document_url;
    WebCredentials credentials;
    bool navigation, cross_site_redirect, cross_origin_redirect;
    bool cache_bypass_read,cache_bypass_write,cache_revalidate;
} WebCookieRequest;
/* The public raw HTTP client remains independent of Web session state. */
AsterStatus net_web_http_start(Aster *,const AsterHttpRequest *,const WebCookieRequest *,
                               AsterHttpCompletion,void *,uint64_t *);
AsterStatus net_web_http_receive(Aster *,const AsterHttpRequest *,const WebCookieRequest *,
                                 AsterHttpCompletion,void *,uint64_t *,unsigned char **body_recipient);
AsterStatus net_cookie_document_get(Aster *,const char *,char **);
AsterStatus net_cookie_document_set(Aster *,const char *,const char *,size_t);
/* Canonical URL hosts. Includes ICANN and private PSL entries. */
bool net_registrable_suffix(const char *host,const char *candidate);
bool net_url_trustworthy(const char *url);
bool cookie_urls_same_site(const char *,const char *);
bool cookie_urls_same_origin(const char *,const char *);
#if ASTER_INSPECTOR_ENABLE
typedef struct {
    const char *name,*value,*domain,*path;
    size_t name_len,value_len,domain_len,path_len;
    uint64_t expiry;
    const char *same_site;
    bool host_only,secure,http_only;
} NetCookieInfo;
void net_cookie_inspect(Aster *,void (*visitor)(void *,const NetCookieInfo *),void *ctx);
bool net_cookie_delete_one(Aster *,const char *name,const char *domain,const char *path);
uint32_t net_cookie_clear_all(Aster *,const char *domain_filter);
#endif
#endif
