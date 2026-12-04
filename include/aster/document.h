/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOCUMENT_H
#define ASTER_DOCUMENT_H
#include "aster.h"
#include "resource.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct AsterDocument AsterDocument;
typedef struct AsterNode AsterNode;
typedef struct AsterHTMLParser AsterHTMLParser;
typedef enum {
    ASTER_NODE_ELEMENT=1, ASTER_NODE_ATTRIBUTE=2, ASTER_NODE_TEXT=3, ASTER_NODE_CDATA=4, ASTER_NODE_PI=7,
    ASTER_NODE_COMMENT=8, ASTER_NODE_DOCUMENT=9, ASTER_NODE_DOCTYPE=10,
    ASTER_NODE_FRAGMENT=11
} AsterNodeType;
typedef enum { ASTER_NS_NONE, ASTER_NS_HTML, ASTER_NS_SVG, ASTER_NS_MATHML, ASTER_NS_XML, ASTER_NS_XMLNS, ASTER_NS_XLINK,
    ASTER_NS_CUSTOM_BASE=256 } AsterNamespace; /* Custom IDs are local to a document. */
typedef struct { const char *data; size_t length; } AsterStringView;
typedef struct { const char *name, *prefix; AsterNamespace ns; AsterStringView value; } AsterAttributeView;
typedef enum { ASTER_NO_QUIRKS, ASTER_LIMITED_QUIRKS, ASTER_QUIRKS } AsterDocumentMode;

AsterStatus aster_document_create(Aster *, AsterDocument **out);
/* Same-window GET navigation. Copy the borrowed request before returning and
 * replace the document after leaving the current event/JS stack. */
typedef AsterStatus (*AsterNavigationRequested)(void *,const AsterResourceLoadOptions *);
void aster_document_set_navigation_handler(AsterDocument *,AsterNavigationRequested,void *context);
/* New/named destinations. All values are borrowed for the callback. Hosts
 * choose the presentation and may decline a request by returning OK.
 * The existing navigation handler handles the current top-level context. */
typedef struct {
    AsterResourceLoadOptions source;
    AsterStringView target;
    bool noopener, noreferrer;
} AsterTargetNavigation;
typedef struct {
    void *context;
    AsterStatus (*open)(void *, const AsterTargetNavigation *);
    void (*close)(void *); /* Request only; destroy after the current JS stack. */
} AsterNavigationHost;
void aster_document_set_navigation_host(AsterDocument *, const AsterNavigationHost *);
/* Optional script window service. IDs are stable across document replacement,
 * scoped to the host, and never reused. Zero denotes a blocked/absent window.
 * Requests and strings are borrowed. A NULL source.url selects an existing
 * named context without navigating it, or an initial blank document when new.
 * Presentation and teardown take place after returning to the event loop. */
typedef struct {
    void *context;
    uint32_t self;
    AsterStatus (*open)(void *, const AsterTargetNavigation *, uint32_t *id);
    uint32_t (*opener)(void *, uint32_t id);
    bool (*closed)(void *, uint32_t id);
    void (*close)(void *, uint32_t id);
    void (*disown)(void *);
} AsterWindowHost;
void aster_document_set_window_host(AsterDocument *, const AsterWindowHost *);
bool aster_document_consume_user_activation(AsterDocument *);
/* Invalidate all document handles. BUSY while a script runtime owns/wraps it,
 * or another document's parser still holds its adopted nodes. Internally owned
 * template documents cannot be destroyed while their association is live. */
AsterStatus aster_document_destroy(AsterDocument *);
AsterNode *aster_document_node(AsterDocument *); /* Borrowed. */
AsterDocumentMode aster_document_mode(const AsterDocument *);
/* A presented document is initially visible. Detached documents are hidden.
 * Set the initial state before attaching scripting, or notify synchronously
 * on the owner thread when presentation changes, including orderly dismissal. */
bool aster_document_visible(const AsterDocument *);
AsterStatus aster_document_set_visibility(AsterDocument *,bool visible);
size_t aster_document_node_count(const AsterDocument *);
/* Decoded URL fragment, without '#'; empty clears :target. Navigation/URL
 * decoding is a host/resource-layer responsibility. */
AsterStatus aster_document_set_fragment(AsterDocument *,const char *,size_t);
/* Borrowed decoded fragment; valid until the next fragment change. */
AsterStringView aster_document_fragment(const AsterDocument *);
/* Current serialized URL, including same-document navigation. Free with aster_free. */
AsterStatus aster_document_current_url(AsterDocument *,char **out);
/* After attaching the view, reveal the loaded fragment or restore the
 * viewport saved for a traversed or reloaded history entry. */
AsterStatus aster_document_reveal_fragment(AsterDocument *);
/* Establish an initial fragment and scroll an attached view to its target. */
AsterStatus aster_document_scroll_to_fragment(AsterDocument *,const char *encoded);
/* Transfer the active browsing context's URL/scroll history to a newly
 * created document before replacing its realm. Both must share one owner. */
AsterStatus aster_document_transfer_history(AsterDocument *from,AsterDocument *to,const char *destination);
/* Request traversal of this document's session-history entries. Positive
 * deltas go forward, negative deltas go back. Traversal is queued; a missing
 * destination has no effect. Zero asks the navigation host for a reload. */
AsterStatus aster_document_history_go(AsterDocument *,int32_t delta);
/* Collect the instance graph, including cross-document template/parser edges.
 * An orphaned internal template document may itself be reclaimed. */
void aster_document_collect(AsterDocument *);

/* Creation returns a retained node; release when the C caller no longer needs it.
 * Traversal results are borrowed, valid until collection/document destruction.
 * Retaining a node preserves its ancestors, descendants and template contents. */
AsterStatus aster_node_create(AsterDocument *, AsterNodeType, AsterNamespace,
                              const char *name, const char *data, size_t length, AsterNode **out);
AsterStatus aster_node_retain(AsterNode *);
void aster_node_release(AsterNode *);
AsterNodeType aster_node_type(const AsterNode *);
AsterNamespace aster_node_namespace(const AsterNode *);
AsterStringView aster_node_namespace_uri(const AsterNode *);
const char *aster_node_name(const AsterNode *);
AsterDocument *aster_node_document(const AsterNode *);
AsterNode *aster_node_parent(const AsterNode *);
/* Ordinary traversal remains within one DOM tree. */
AsterNode *aster_node_open_shadow_root(const AsterNode *);
AsterNode *aster_shadow_root_host(const AsterNode *);
AsterNode *aster_node_first_child(const AsterNode *);
AsterNode *aster_node_next_sibling(const AsterNode *);
AsterNode *aster_node_template_content(const AsterNode *);
AsterStringView aster_node_data(const AsterNode *);
AsterStatus aster_node_set_data(AsterNode *, const char *, size_t);
/* Insertion/replacement adopt foreign nodes within the same Aster instance.
 * Inserting a fragment adopts only its children, keeping the fragment owner. */
AsterStatus aster_node_insert(AsterNode *parent, AsterNode *node, AsterNode *before);
AsterStatus aster_node_replace(AsterNode *parent, AsterNode *node, AsterNode *old);
AsterStatus aster_node_remove(AsterNode *);
size_t aster_node_attribute_count(const AsterNode *);
AsterAttributeView aster_node_attribute_at(const AsterNode *, size_t);
AsterStringView aster_node_attribute(const AsterNode *, const char *name, bool *present);
AsterStatus aster_node_set_attribute(AsterNode *, const char *name, const char *value, size_t length);
AsterStatus aster_node_remove_attribute(AsterNode *, const char *name);
/* Caller frees the serialized WTF-8 bytes with aster_free(owner, *out).
 * A NULL/zero-length result is valid for an empty fragment. */
AsterStatus aster_node_serialize(AsterNode *, bool include_self, char **out, size_t *length);

typedef void (*AsterParseError)(void *, const char *code, size_t line, size_t column);
typedef struct { bool scripting; AsterParseError error; void *context; } AsterHTMLOptions;
/* Empty document for full parsing; context selects fragment parsing in its
 * namespace. The resulting fragment is owned by the supplied document. */
AsterStatus aster_html_parser_create(AsterDocument *, AsterNode *context,
                                     const AsterHTMLOptions *, AsterHTMLParser **out);
/* OK accepts the entire byte block. A script awaiting its source or CSS may pause tree
 * construction; later feeds return BUSY without consuming bytes until resumed
 * by the script loader through aster_pump. */
AsterStatus aster_html_parser_feed(AsterHTMLParser *, const char *, size_t, bool final);
bool aster_html_parser_paused(const AsterHTMLParser *);
/* Borrowed result; retain a detached fragment before destroying its parser. */
AsterNode *aster_html_parser_result(AsterHTMLParser *);
AsterStatus aster_html_parser_destroy(AsterHTMLParser *); /* BUSY inside feed callbacks. */
/* Stream a UTF-8 local resource into an empty document. NULL path selects
 * index.html. A leading UTF-8 BOM is consumed at this byte-resource boundary.
 * A script awaiting its source or CSS retains the parser/file and continues through pump;
 * OK then means accepted, and loading() remains true until parsing completes. */
AsterStatus aster_document_load(AsterDocument *, const char *relative_path, const AsterHTMLOptions *);
bool aster_document_loading(const AsterDocument *);
typedef void (*AsterDocumentLoaded)(AsterDocument *,AsterStatus,void *);
/* Load local or HTTP(S) HTML into an empty document through the bounded source
 * layer. Callback follows HTML parsing, not window.load. Destroy/instance close
 * suppress callbacks; cancel completes later with CANCELLED. External asset
 * scheduling remains the responsibility of the document's resource consumers.
 * A 204, 205 or attachment completes with NO_DOCUMENT, leaving the target empty. */
AsterStatus aster_document_load_async(AsterDocument *,const AsterResourceLoadOptions *,
    const AsterHTMLOptions *,AsterDocumentLoaded,void *);
bool aster_document_load_cancel(AsterDocument *);
#ifdef __cplusplus
}
#endif
#endif
