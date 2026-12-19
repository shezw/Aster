/* Aster | A S T E R | HTML iframe browsing context core | 2026-12-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_IFRAME_H
#define ASTER_DOM_IFRAME_H
#include "dom_internal.h"
#if ENABLE_IFRAME
#if NET_ENABLE && HTTP_ENABLE
#include "aster/net.h"
#endif

enum {
    DOM_IFRAME_MAX_DEPTH  = 4,
    DOM_IFRAME_MAX_ACTIVE = 16
};

enum {
    DOM_SANDBOX_ACTIVE                 = 1u << 0,
    DOM_SANDBOX_ALLOW_SCRIPTS          = 1u << 1,
    DOM_SANDBOX_ALLOW_SAME_ORIGIN      = 1u << 2,
    DOM_SANDBOX_ALLOW_FORMS            = 1u << 3,
    DOM_SANDBOX_ALLOW_POPUPS           = 1u << 4,
    DOM_SANDBOX_ALLOW_TOP_NAV          = 1u << 5,
    DOM_SANDBOX_ALLOW_TOP_NAV_USER_ACT = 1u << 6
};

typedef struct DomIframe {
    struct DomIframe *next, *prev;
    AsterNode *element;         /* Borrowed while connected; cleared on detach/free. */
    AsterDocument *parent_doc;
    uint32_t frame_id;
    uint8_t depth;
    uint32_t sandbox_flags;
    bool same_origin;
    bool opaque_origin;
    bool loading;
    bool loaded;
    bool load_queued;
    bool detaching;
    bool srcdoc_mode;
    bool pending_replace;
    bool pending_nav;
    HtmlBuffer pending_url;
    HtmlBuffer pending_srcdoc;
    AsterResourceLoad *fetch_load;
    Aster *child_aster;
    AsterDocument *child_doc;
    void *child_script;
    void *view_state;           /* Owned by parent AsterView (hot-plug offscreen surface). */
    AsterDeferred load_defer;
    AsterDeferred event_defer;
    AsterDeferred child_nav_defer;
    AsterDeferred teardown_defer;
    HtmlBuffer child_nav_url;
    bool child_nav_pending;
    bool child_nav_replace;
} DomIframe;

void dom_iframe_connect_subtree(AsterNode *root);
void dom_iframe_detach_subtree(AsterNode *root);
void dom_iframe_destroy_node(AsterNode *node);
void dom_iframe_destroy_document(AsterDocument *doc);
void dom_iframe_attribute(AsterNode *node, AsterNamespace ns, const char *name);

/* Ensure a DomIframe record exists for a connected iframe without forcing about:blank. */
DomIframe *dom_iframe_ensure_record(AsterNode *node);
/* True if iframe is sandboxed opaque or currently loading/queued for a cross-origin URL. */
bool dom_iframe_is_pending_cross_origin(const DomIframe *f);
/* Ensure an about:blank browsing context exists synchronously for a connected
 * iframe (needed when script reads contentWindow/contentDocument immediately). */
DomIframe *dom_iframe_ensure(AsterNode *node);

/* Navigate an iframe to url (or srcdoc when is_srcdoc is true). */
AsterStatus dom_iframe_navigate(DomIframe *f, const char *url, bool is_srcdoc,
                                const char *srcdoc, size_t srcdoc_len, bool replace);

/* Frame tree & origin queries. */
AsterDocument *dom_iframe_top_document(AsterDocument *doc);
AsterDocument *dom_iframe_parent_document(AsterDocument *doc);
DomIframe *dom_iframe_find_by_id(AsterDocument *any_doc, uint32_t frame_id);
DomIframe *dom_iframe_find_by_name(AsterDocument *from_doc, AsterStringView name);
uint32_t dom_iframe_count(const AsterDocument *doc);
DomIframe *dom_iframe_at(const AsterDocument *doc, uint32_t index);
DomIframe *dom_iframe_named_child(const AsterDocument *doc, AsterStringView name);

bool dom_iframe_urls_same_origin(const char *a, const char *b);
bool dom_iframe_document_same_origin(const AsterDocument *a, const AsterDocument *b);
AsterStatus dom_iframe_document_origin(const AsterDocument *d, HtmlBuffer *out);
bool dom_iframe_sandbox_allows(const AsterDocument *d, uint32_t flag);
#if NET_ENABLE && HTTP_ENABLE
bool dom_iframe_check_frame_headers(const DomIframe *f, const char *final_url,
                                    const AsterHttpHeader *headers, size_t header_count);
#endif

/* Called when child document finishes loading (readyState == complete). */
void dom_iframe_fire_load(DomIframe *f);
/* Notify parent view that child iframe visuals changed. */
void dom_iframe_notify_view_dirty(DomIframe *f);

/* Navigation helper for _top, _parent, and named frame targets. Returns true if
 * handled inside the frame tree (with *out_status set). */
bool dom_iframe_route_navigation(AsterDocument *d, const char *url, bool remote,
                                 AsterStringView target, AsterNode *element,
                                 bool noreferrer, AsterStatus *out_status);

/* Internal document buffer loader reusing DomDocumentLoad (src/dom/load.c). */
AsterStatus dom_document_load_buffer(AsterDocument *d, const char *url, const char *referrer,
                                     AsterReferrerPolicy incoming_policy,
                                     AsterReferrerPolicy outgoing_policy,
                                     const char *fragment, const char *bytes, size_t length,
                                     bool plain_text, const AsterHTMLOptions *options,
                                     AsterDocumentLoaded completion, void *context);

#endif
#endif
