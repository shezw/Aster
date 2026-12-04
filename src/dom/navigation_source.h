/* Aster | Main document response awaiting host navigation commit | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_NAVIGATION_SOURCE_H
#define ASTER_DOM_NAVIGATION_SOURCE_H
#include "aster/document.h"

/* Owner-thread only. Dispose before the owning instance. URL and body stay in
 * the resource handle until consumed; redirects, fragments and cookies follow
 * the same document request path as initial navigation. */
typedef struct {
    AsterResourceLoad *request;
    const char *url;
    size_t length;
    AsterStatus status;
    bool ready,plain_text;
} DomNavigationSource;
AsterStatus dom_navigation_prepare(Aster *,const AsterResourceLoadOptions *,DomNavigationSource *);
AsterStatus dom_navigation_consume(AsterDocument *,DomNavigationSource *,AsterDocumentLoaded,void *);
AsterStatus dom_navigation_blank(AsterDocument *,const AsterResourceLoadOptions *source);
void dom_navigation_dispose(DomNavigationSource *);
#endif
