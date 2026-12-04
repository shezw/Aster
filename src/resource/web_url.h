/* Aster | WHATWG URL records, independent of resource loading | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_WEB_URL_H
#define ASTER_WEB_URL_H
#include "../html/html_internal.h"

typedef struct {
    HtmlBuffer scheme, user, password, hostname, path, query, fragment;
    int port; /* -1 means absent */
    bool authority, opaque, has_query, has_fragment;
} WebUrl;

typedef enum {
    WEB_HREF, WEB_PROTOCOL, WEB_HOST, WEB_HOSTNAME, WEB_PORT, WEB_PATH,
    WEB_SEARCH, WEB_HASH, WEB_USER, WEB_PASSWORD, WEB_ORIGIN
} WebUrlPart;

void web_url_free(Aster *, WebUrl *);
AsterStatus web_url_parse(Aster *, const char *, size_t, const WebUrl *base, WebUrl *);
AsterStatus web_url_set(Aster *, WebUrl *, WebUrlPart, const char *, size_t);
AsterStatus web_url_read(Aster *, const WebUrl *, WebUrlPart, HtmlBuffer *);
AsterStatus web_url_host(Aster *, const char *, size_t, bool special, HtmlBuffer *);
AsterStatus web_url_domain_ascii(Aster *,const char *,size_t,HtmlBuffer *);
#endif
