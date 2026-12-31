/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_INTERNAL_H
#define ASTER_DOM_INTERNAL_H
#include "../resource/timing.h"
#include "intersection.h"
#include "aster/document.h"
#include "html_internal.h"
#include "widget.h"
#include "internal.h"
struct CssComputed;
/* Completion callbacks only record state; they must not execute author code.
 * immediate distinguishes an already-complete no-op from a finished scroll. */
typedef struct {
    void (*finish)(void *,bool interrupted,bool immediate);
    void *context;
    void (*retain)(void *);
} DomScrollCompletion;
typedef enum { DOM_SCROLL_START, DOM_SCROLL_CENTER, DOM_SCROLL_END, DOM_SCROLL_NEAREST } DomScrollAlignment;
typedef struct { DomScrollAlignment block, inline_axis; bool nearest_container; } DomScrollIntoOptions;
typedef enum { DOM_UI_MOUSE,DOM_UI_POINTER,DOM_UI_KEYBOARD,DOM_UI_FOCUS,DOM_UI_WHEEL,DOM_UI_COMPOSITION,DOM_UI_INPUT,DOM_UI_EVENT,DOM_UI_TRANSITION,DOM_UI_ANIMATION,DOM_UI_BASE,DOM_UI_SUBMIT,DOM_UI_HASH_CHANGE,DOM_UI_POP_STATE,DOM_UI_TOGGLE,DOM_UI_CLIPBOARD,DOM_PROMISE_REJECTION,DOM_RUNTIME_ERROR } DomUIKind;
typedef AsterStatus (*DomEventOffset)(void *view,AsterNode *,double,double,double *,double *);
typedef struct { AsterNode *node; uint32_t offset; } DomPoint;
typedef struct DomUIEvent {
    DomEventOffset resolve_offset;
    DomUIKind kind;
    const AsterInput *input;
    AsterNode *related;
    union {const char *input_type;struct DomClipboardWrite *clipboard;};
    union {const char *pseudo_element;const char *new_url;};
    union {AsterStringView data;AsterStringView old_url;};
    bool data_null,is_composing,script_initiated;
    uint64_t timestamp_ns;
    double elapsed_time;
    double page_x,page_y;
    int32_t pointer_id,detail;
    bool primary,bubbles,cancelable,composed;
} DomUIEvent;
typedef struct { HtmlBuffer name, prefix, value; AsterNamespace ns; AsterNode *node; } DomAttribute;
typedef struct DomNamespace { struct DomNamespace *next; AsterNamespace id; size_t length; char uri[]; } DomNamespace;
struct CssFontObject;
struct CanvasTextRequest;
struct CanvasTextMetrics;
enum { DOM_UNCUSTOMIZED, DOM_CUSTOM_CANDIDATE, DOM_CUSTOM, DOM_CUSTOM_FAILED };
typedef struct DomShadow {
    AsterNode *host,*root;
    struct CssShadowStyles *styles;
    bool closed,delegates_focus,clonable,serializable,manual,declarative;
} DomShadow;
enum {
    DOM_SCRIPT_TREE=1, DOM_SCRIPT_ELEMENT=2, DOM_SCRIPT_PARSER=4, DOM_SCRIPT_STARTED=8,
    DOM_SCRIPT_FORCE_ASYNC=16, DOM_MEDIA_ELEMENT=32, DOM_TRACK_ELEMENT=64, DOM_LINK_ELEMENT=128
};
enum {
    DOM_TAG_FORM_CONTROL = 1u << 0,
    DOM_TAG_FORM         = 1u << 1,
    DOM_TAG_SELECT       = 1u << 2,
    DOM_TAG_OPTION       = 1u << 3,
    DOM_TAG_OPTGROUP     = 1u << 4,
    DOM_TAG_INPUT        = 1u << 5,
    DOM_TAG_TEXTAREA     = 1u << 6,
    DOM_TAG_IMG          = 1u << 7,
    DOM_TAG_CANVAS       = 1u << 8,
    DOM_TAG_DIALOG       = 1u << 9,
    DOM_TAG_DETAILS      = 1u << 10,
    DOM_TAG_STYLE_LINK   = 1u << 11,
    DOM_TAG_SPECIAL_TREE = 1u << 12,
    DOM_TAG_SPECIAL_TEXT = 1u << 13,
    DOM_TAG_NAMED_DOC    = 1u << 14,
    DOM_TAG_META_BASE    = 1u << 15
};
enum {
    DOM_SUBTREE_SPECIAL_TREE = 1u << 0,
    DOM_SUBTREE_SELECT       = 1u << 1,
    DOM_SUBTREE_FORM_WORK    = 1u << 2,
    DOM_SUBTREE_META         = 1u << 3,
    DOM_SUBTREE_DETAILS      = 1u << 4
};
struct AsterNode {
    DomShadow *shadow; /* Shared only by the host and its distinct document fragment. */
    AsterDocument *document;
    AsterNode *parent, *first, *last, *prev, *next;
    AsterNode *all_next, *all_prev, *gc_next, *template_content, *template_host;
    HtmlBuffer name, data;
    char *prefix;
    DomAttribute *attributes;
    size_t attribute_count, attribute_capacity, references;
    uint32_t view_slot; /* Real view index plus one, zero when absent. */
    uint32_t slot_id; /* 1-based Kernel SLOT runtime index, zero when absent. */
    AsterNodeType type;
    AsterNamespace ns;
    unsigned char custom_status;
    uint8_t related_input_reads; /* CSS states read here by relational or pseudo-element selectors. */
    uint8_t script_flags; /* Includes a conservative subtree bit for post-connection steps. */
    uint8_t subtree_flags; /* Conservative subtree bits to skip empty mutation scans. */
    uint16_t dom_flags; /* Pre-classified HTML tag flags computed once in dom_new. */
    uint16_t attr_present_mask; /* Presence bitmask for hot unprefixed lowercase attribute names. */
    bool marked:1, selected:1, selection_dirty:1, controls_pending:1, attributes_initializing:1;
    bool checked:1, checked_dirty:1, indeterminate:1, firing_submission:1, in_mutation_args:1;
    bool parser_stylesheet:1, media_playing:1, user_interacted:1, internals_attached:1, popover_open:1, style_attr_dirty:1, slot_managed:1;
    AsterNode *form_owner; /* Attr: ownerElement; other nodes: Native association, including parser-only ancestors. */
    struct DomImage *image; /* Sparse image request/current decoded resource. */
    struct CanvasPaint *canvas; /* Sparse owned 2D context, independent of JS wrappers. */
#if ASTER_ENABLE_3D
    struct DomCanvas3D *canvas_3d; /* Sparse owned WebGL 1/2 or WebGPU context. */
#endif
    struct DomEdit *edit; /* Optional native form value/selection state. */
    struct DomCustomStates *custom_states; /* Sparse CustomStateSet entries for :state(). */
#if ENABLE_IFRAME
    struct DomIframe *iframe; /* Hot-plug child browsing context, only on connected <iframe>. */
#endif
    void *binding; /* Private JS wrapper bookkeeping, never a public JSValue. */
    void *style_data; /* Optional CSS cache, reclaimed through document hooks. */
    uint64_t style_revision; /* Only null-namespace style-attribute mutations. */
    uint64_t attribute_revision; /* All committed attributes, including attr() inputs. */
};
/* Only HTML slots own the ordered weak assignment list. */
typedef struct DomSlot {
    AsterNode node;
    struct DomManualLink *first,*last;
    struct DomSlot *changed_next;
    bool changed,signal_pending,measure_details;
} DomSlot;
/* Only DocumentType nodes carry public and system identifiers. */
typedef struct {
    AsterNode node;
    HtmlBuffer public_id, system_id;
} DomDocumentType;

typedef struct DomDialog {
    AsterNode node;
    struct DomDialog *older,*newer;
    AsterNode *previous_focus; /* Weak while connected, cleared on subtree removal. */
    HtmlBuffer result;
    uint64_t group,watcher;
    bool listed,modal,cancelling;
} DomDialog;
typedef enum { DOM_POPOVER_NONE=0, DOM_POPOVER_AUTO=1, DOM_POPOVER_MANUAL=2, DOM_POPOVER_HINT=3 } DomPopoverState;
typedef struct DomPopover {
    struct DomPopover *older,*newer;
    AsterNode *node,*invoker;
    DomPopoverState state;
} DomPopover;
typedef struct DomPopoverTarget {
    struct DomPopoverTarget *next;
    AsterNode *invoker,*target;
} DomPopoverTarget;
bool dom_dialog_open(AsterNode *);
bool dom_modal(const AsterNode *);
DomPopoverState dom_popover_state(const AsterNode *);
bool dom_popover_open(const AsterNode *);
AsterStatus dom_popover_show(AsterNode *);
AsterStatus dom_popover_show_source(AsterNode *,AsterNode *source);
AsterStatus dom_popover_hide(AsterNode *,bool fire_events);
AsterStatus dom_popover_toggle(AsterNode *,int force,bool *out_open);
AsterStatus dom_popover_toggle_source(AsterNode *,int force,AsterNode *source,bool *out_open);
AsterNode *dom_popover_target_get(AsterNode *invoker,bool resolve_attr);
AsterStatus dom_popover_target_set(AsterNode *invoker,AsterNode *target);
void dom_popover_target_forget(AsterNode *node);
void dom_popover_sync(AsterNode *);
void dom_popover_detach(AsterNode *);
AsterStatus dom_popover_light_dismiss(AsterDocument *,const AsterNode *hit);
bool dom_fullscreen(const AsterNode *);
bool dom_fullscreen_allows(AsterDocument *,const AsterNode *);
void dom_fullscreen_set(AsterDocument *,AsterNode *);
void dom_fullscreen_detach(AsterNode *);
bool dom_custom_state_has(const AsterNode *, AsterStringView);
AsterStatus dom_custom_state_add(AsterNode *, AsterStringView);
bool dom_custom_state_delete(AsterNode *, AsterStringView);
void dom_custom_state_clear(AsterNode *);
void dom_custom_states_free(AsterNode *);
bool dom_dialog_allows(AsterDocument *,const AsterNode *);
const char *dom_dialog_closed_by(AsterNode *);
AsterStatus dom_dialog_escape(AsterDocument *,bool *);
void dom_dialog_sync(AsterNode *);
void dom_dialog_unlink(DomDialog *);
void dom_dialog_detach(AsterNode *);
AsterStatus dom_dialog_show(AsterNode *,bool);
AsterStatus dom_dialog_close(AsterNode *,const AsterStringView *,bool);
AsterStatus dom_dialog_result(AsterNode *,AsterStringView);
struct AsterDocument {
    struct DomNamedIndex *named;
    struct DomDocumentLists *lists;
    uint64_t named_epoch;
    DomDialog *dialogs,*top_modal;
    DomPopover *popovers;
    DomPopoverTarget *popover_targets;
    AsterNode *fullscreen;
    uint64_t watcher_serial;
    size_t allowed_close_groups;
    bool history_activation,next_close_group,ever_activated;
    AsterStatus (*toggle_or_close_task)(AsterNode *,bool close,bool opening);
    AsterStatus (*view_dialog_focus)(void *,AsterNode *);
    struct DomLiveRange *selection;
    bool selection_backward;
    void (*selection_changed)(AsterDocument *);
    void (*selection_paint)(void *);
    Aster *owner;
    AsterDocument *next, *prev;
    AsterDocument *template_document,*template_owner; /* Strong forward association; weak reverse link. */
    AsterNode *root, *nodes;
    size_t node_count,detached_nodes,shadow_count;
    uint64_t revision,sheet_changes;
    AsterDocumentMode mode;
    bool plain_text_document;
    unsigned xml_kind; /* 0 HTML, 1 application/xml, 2 text/xml, 3 XHTML, 4 SVG. */
    HtmlBuffer source_path, fragment, frozen_base;
    bool visibility_set,visible;
    bool secure_context; /* Committed top-level realm, including an inherited initial blank. */
    char *origin_host; /* Serialized tuple-origin host, NULL for an opaque origin. */
    char *clone_base; /* Document base URL override captured by cloneNode. */
    char *referrer; /* Effective referrer of the committed navigation. */
    AsterReferrerPolicy incoming_policy, outgoing_policy;
    size_t base_elements, meta_elements, details_elements, select_elements, named_elements;
    AsterNode *base_element; /* Weak while connected. */
    AsterStatus frozen_base_status;
    bool replace_navigation,queued_replace;
    char *address; /* Serialized document URL without its session-history fragment. */
    struct DomHistory *history;
    AsterNavigationRequested navigation;
    void *navigation_context;
    AsterNavigationHost navigation_host;
    AsterWindowHost window_host;
    uint64_t activation_expires;
    struct DomDocumentLoad *loading;
    AsterNode *current_script;
    struct DomImageAsset *images,*idle_images,*last_idle_image;
    size_t idle_image_bytes;
    bool (*view_cache_image)(void *,size_t);
    struct DomImageLoad *image_loads;
    size_t pending_images;
    bool image_completion_pending;
    AsterStatus (*resources_complete)(void *);
    size_t pending_fonts; /* Demanded faces, including retries between sources. */
    uint64_t font_load_epoch;
    unsigned ready_state; /* loading / interactive / complete */
    void *script;
    AsterStatus (*script_visual_event)(void *,const char *);
    AsterStatus (*script_event)(void *,AsterNode *,const char *,bool);
    AsterStatus (*script_ui_event)(void *,AsterNode *,const char *,const DomUIEvent *,bool *);
    void (*control_selection)(AsterNode *,bool select); /* Queue only, never run JS during mutation. */
    void *binding_owner; /* One JS realm may wrap multiple inert documents. */
    unsigned clipboard_shortcut; /* Matching trusted keydown during synchronous dispatch only. */
    bool script_created,xml_interface,editing_command;
    /* Installed only after the realm registers its first custom element. DOM
     * hooks enqueue work; only parser and API boundaries invoke author code. */
    void (*custom_tree)(AsterNode *,bool);
    void (*custom_attribute)(AsterNode *,const DomAttribute *,const HtmlBuffer *,const HtmlBuffer *);
    void (*custom_adopt)(AsterNode *,AsterDocument *,AsterDocument *);
    AsterStatus (*custom_parse)(AsterDocument *,const char *,AsterNode **);
    bool (*custom_shadow_disabled)(void *,AsterNode *);
    void (*custom_drain)(void *);
    unsigned custom_parser_scope;
#if SVG_ENABLE && XML_ENABLE
    bool image_document; /* Resource-owned, unlinked from the public document/GC list. */
#endif
    bool parser_referenced; /* Recomputed by the instance-wide DOM mark pass. */
    bool inert_template,gc_live,destroying;
    AsterStatus (*script_element)(void *, AsterHTMLParser *, AsterNode *);
    void (*media_source_change)(void *, AsterNode *media, AsterNode *child, bool removing);
    AsterStatus (*link_media_matches)(const AsterDocument *,AsterStringView,bool *);
    AsterStatus (*script_connected)(void *,AsterNode *parent,AsterNode *first,AsterNode *last);
    AsterStatus (*script_finish)(void *, AsterHTMLParser *);
    void (*script_abort)(void *);
    ResourceTimingReport script_resource_timing;
    void (*script_navigation_timing)(void *,const char *,const ResourceTiming *,unsigned);
    bool history_traversal_load,reload_load,queued_reload;
    AsterStatus (*script_secure_context)(void *,bool);
    AsterHTMLParser *parsers;
    DomNamespace *namespaces;
    bool has_responsive_images;
    double image_viewport_width,image_device_scale;
    AsterStatus (*image_environment)(void *,AsterStringView media,AsterStringView sizes,bool *matches,double *slot);
    void *style;
    void (*style_destroy)(void *);
    void (*style_node_destroy)(void *,AsterNode *);
    void (*style_attribute_changed)(void *,AsterNode *,const char *name,const AsterStringView *old_val);
    void (*style_control_value_changed)(void *,AsterNode *);
    void (*style_tree_changed)(void *,AsterNode *parent,AsterNode *child,bool inserted,bool connected);
    void (*style_sheet_change)(void *,AsterNode *,const char *);
    void (*style_detach)(void *,AsterNode *);
    void (*style_sync_attr)(void *,AsterNode *);
    AsterStatus (*style_adopt)(void *,AsterDocument *,AsterNode *,bool commit);
    void *view;
    bool (*view_motion_context)(void *,AsterNode *,unsigned pseudo,bool transform_changed);
    void (*anchor_style_changed)(void *,AsterNode *,const struct CssComputed *,const struct CssComputed *);
    void (*view_style_damage)(void *,AsterNode *,unsigned pseudo,unsigned scope);
    void (*view_range_change)(void *,AsterNode *);
    void (*view_control_value_change)(void *,AsterNode *);
    void (*view_content_change)(void *,AsterNode *parent,bool attribute);
    void (*view_tree_change)(void *,AsterNode *parent,AsterNode *child,bool inserted,bool connected);
    void (*view_selection)(void *,AsterNode *); /* Paint invalidation only; no JS. */
    void (*view_image_changed)(void *,AsterNode *);
    void (*view_paint_changed)(void *,AsterNode *);
    void (*view_detach)(void *,AsterNode *);
    AsterStatus (*view_validation)(void *,AsterNode *,bool *shown);
    AsterStatus (*view_widget)(void *,UiAction,DomWidget *);
    void (*view_cancel_events)(void *);
    AsterStatus (*view_destroy)(void *);
    /* Optional layout bridge; the document/script libraries never link a
     * graphics backend. Values are x/y/width/height in viewport CSS pixels. */
    AsterStatus (*view_rect)(void *,AsterNode *,double out[4]);
    bool (*view_rect_cached)(void *,AsterNode *,double out[4]);
#if SVG_ENABLE
    /* SVG query: 0 object bounds, 1 nearest viewport CTM, 2 screen CTM.
     * NOT_FOUND is a null matrix; a singular matrix remains a valid result. */
    /* 0 bbox; 1 CTM; 2 screen CTM; 3 fill / 4 stroke use the first two
     * slots as local x/y input and return a boolean in slot zero. */
    AsterStatus (*view_svg_query)(void *,AsterNode *,unsigned,double inout[6]);
#endif
    AsterStatus (*view_caret_point)(void *,double,double,DomPoint *);
    AsterStatus (*view_range_rects)(void *,DomPoint,DomPoint,AsterStatus (*)(void *,const double[4]),void *);
    AsterStatus (*view_caret_geometry)(void *,DomPoint,double out[4]);
    AsterStatus (*view_hit)(void *,double,double,bool (*)(void *,AsterNode *),void *);
    AsterStatus (*view_picker)(void *,AsterNode *);
    AsterStatus (*view_focus)(void *,AsterNode *,bool,int);
    AsterNode *(*view_active)(void *);
    uint32_t (*view_state)(void *,const AsterNode *);
    AsterStatus (*view_capture)(void *,AsterNode *,int32_t,unsigned,bool *);
    bool (*view_has_focus)(void *);
    AsterStatus (*view_fragment)(void *,AsterNode *);
    /* Installed only while a live view is following a loading document's fragment. */
    AsterStatus (*finish_fragment)(void *);
    AsterStatus (*view_rects)(void *,AsterNode *,AsterStatus (*)(void *,const double[4]),void *);
    /* offset x/y/w/h, client x/y/w/h; borrowed offset parent. */
    uint64_t resize_generation,intersection_generation;
    AsterStatus (*view_intersection)(void *,AsterNode *root,AsterNode *target,
        const DomIntersectionMargin *,const DomIntersectionMargin *,DomIntersectionGeometry *);
    void (*view_fonts_changed)(void *);
    AsterStatus (*view_font_request)(void *,struct CssFontObject *);
    AsterStatus (*view_font_match)(void *,AsterStringView,AsterStringView,AsterStatus (*)(struct CssFontObject *,void *),void *);
    bool (*view_layout_pending)(void *);
    AsterStatus (*view_resize_box)(void *,AsterNode *,double out[8]);
    AsterStatus (*view_content_size)(void *,AsterNode *,double out[2]);
    AsterStatus (*view_metrics)(void *,AsterNode *,double out[8],AsterNode **);
    double view_pixel_ratio;
    uint32_t (*view_dimension)(void *view,bool height);
    /* Scroll x/y/width/height; NULL node selects the viewport. */
    AsterStatus (*view_scroll_metrics)(void *,AsterNode *,double out[4]);
    void (*view_history_position)(void *,double *x,double *y);
    AsterStatus (*view_scroll_to)(void *,AsterNode *,double,double);
    AsterStatus (*view_scroll)(void *,AsterNode *,double,double,unsigned,const DomScrollIntoOptions *,DomScrollCompletion);
    void (*view_forget_scroll_requests)(void *);
    AsterStatus (*view_scrolling_element)(void *,AsterNode **);
    /* Flush before borrowing CSS values. A style-only flush discards retained
     * layout references first; used-value queries are allocation-free. */
    AsterStatus (*view_query_node)(void *,AsterNode *);
    AsterStatus (*view_flush)(void *,bool layout);
    AsterStatus (*view_canvas_text)(void *,AsterNode *,const struct CanvasTextRequest *,struct CanvasTextMetrics *);
    AsterStatus (*view_invalidate)(void *); /* Drop borrowed styles and retained nodes before adoption. */
    AsterStatus (*view_grid_used_value)(void *,AsterNode *,unsigned pseudo,unsigned property,HtmlBuffer *);
    bool (*view_pseudo_used_value)(void *,AsterNode *,unsigned pseudo,unsigned property,double *);
    DomEventOffset view_image_position;
    bool (*view_used_value)(void *,AsterNode *,unsigned property,double *);
    bool updating_controls,controls_pending,has_explicit_form,a11y_busy;
#if ENABLE_IFRAME
    bool iframe_opaque_origin;
    struct DomIframe *host_iframe; /* Non-NULL if this document is hosted inside an <iframe>. */
    struct DomIframe *iframes;     /* Active child iframes in DOM order. */
    struct DomIframe *iframe_zombies; /* Detached iframes awaiting JS stack unwind. */
    uint32_t iframe_total_count;   /* Tree-wide active iframe count (maintained on top doc). */
    uint32_t iframe_next_id;       /* Tree-wide monotonic frame ID (maintained on top doc). */
    AsterStatus (*script_attach_iframe)(void *parent_script, AsterDocument *child_doc, bool same_origin, void **out_child_script);
    AsterStatus (*script_destroy_iframe)(void *child_script);
    AsterStatus (*script_post_message)(void *target_script, uint32_t source_frame_id, bool source_is_top,
                                       const char *source_origin, const char *target_origin,
                                       const uint8_t *payload, size_t payload_len);
    AsterStatus (*view_attach_iframe)(void *parent_view, struct DomIframe *iframe);
    void (*view_detach_iframe)(void *parent_view, struct DomIframe *iframe);
    void (*view_iframe_dirty)(void *parent_view, AsterNode *iframe_node);
#endif
};
static inline void dom_sync_style_attr(const AsterNode *n)
{
    if (n && n->style_attr_dirty && n->document->style_sync_attr)
        n->document->style_sync_attr(n->document->style, (AsterNode *)n);
}
static inline bool dom_is_image_document(const AsterDocument *d)
{
#if SVG_ENABLE && XML_ENABLE
    return d->image_document;
#else
    (void)d;return false;
#endif
}
#if SVG_ENABLE && XML_ENABLE
AsterStatus dom_image_document_create(Aster *,AsterDocument **);
#endif
static inline bool dom_html_element(const AsterNode *n) { return n->ns==ASTER_NS_HTML && !n->document->xml_kind; }
/* The JS realm owns graph edges and can be absent on a native-only host. */
static inline void dom_binding_changed(AsterNode *n)
{
    if (n && n->binding && n->document->owner->binding_changed)
        n->document->owner->binding_changed(n->binding);
}
enum { DOM_DAMAGE_GLOBAL, DOM_DAMAGE_PAINT, DOM_DAMAGE_PAINT_REBUILD, DOM_DAMAGE_TRANSFORM, DOM_DAMAGE_BACKGROUND, DOM_DAMAGE_MOTION_SIZE, DOM_DAMAGE_GEOMETRY, DOM_DAMAGE_BG_GRADIENT, DOM_DAMAGE_BOX_SHADOW, DOM_DAMAGE_BG_DYNAMIC, DOM_DAMAGE_OPAQUE_BACKGROUND };
static inline void dom_changed(AsterDocument *d) { ++d->revision; ++d->sheet_changes; ++d->owner->document_revision; }
static inline void dom_changed_dom(AsterDocument *d) { ++d->revision; ++d->owner->document_revision; }
void dom_text_changed(AsterDocument *,AsterNode *parent,AsterNode *child);
void dom_text_data_changed(AsterDocument *,AsterNode *parent,AsterNode *child);
void dom_attribute_changed(AsterNode *,const char *name);
void dom_attribute_changed_old(AsterNode *,const char *name,const AsterStringView *old_val);
bool dom_image_input(const AsterNode *);
void dom_image_environment_changed(AsterDocument *,double width,double dpr);
void dom_image_siblings(AsterNode *parent,AsterNode *from);
AsterStatus dom_image_attribute(AsterNode *,AsterNamespace,const char *,bool was_image_input);
void dom_image_destroy(AsterNode *);
AsterStatus dom_image_adopt(AsterNode *,AsterDocument *,unsigned phase,bool keep_parent); /* 0 prepare, 1 commit, 2 rollback */
bool dom_image_active(const AsterNode *);
AsterStatus dom_document_init(Aster *,AsterDocument *); /* Initialize caller-owned storage before publication. */
AsterStatus dom_document_destroy(AsterDocument *); /* Unpublished/unreachable document or guarded public destruction. */
AsterStatus dom_adopt(AsterDocument *,AsterNode *);
AsterStatus dom_copy(AsterDocument *,AsterNode *,bool deep,AsterNode **);
AsterStatus dom_clone_document(AsterDocument *,bool deep,AsterDocument **);
AsterStatus dom_template_document(AsterDocument *,AsterDocument **);
AsterNode *dom_new(AsterDocument *, AsterNodeType, AsterNamespace, const char *, const char *, size_t);
typedef enum {DOM_CHILD_LIST=1,DOM_ATTRIBUTES=2,DOM_CHARACTER_DATA=4,DOM_DETACH=8} DomMutationKind;
typedef struct DomMutation {
    DomMutationKind kind;
    AsterNode *target,*added_first,*added_last,*removed_first,*removed_last,*previous,*next;
    const HtmlBuffer *name,*old;
    AsterNamespace ns;
} DomMutation;
static inline void dom_notify(const DomMutation *m)
{
    Aster *a=m->target->document->owner;
    if(a->observe_mutation)a->observe_mutation(a->script,m);
}
AsterStatus dom_adopt_fragment_children(AsterDocument *,AsterNode *);
typedef enum {
    DOM_APPEND, DOM_PREPEND, DOM_REPLACE_CHILDREN, DOM_BEFORE, DOM_AFTER, DOM_REPLACE_WITH, DOM_REMOVE
} DomTreeEdit;
typedef struct {
    AsterNode *node;
    AsterStringView text;
} DomTreeArgument;
AsterStatus dom_edit_nodes(AsterNode *,DomTreeEdit,DomTreeArgument *,size_t);
AsterStatus dom_replace_all(AsterNode *,AsterNode *);
void dom_unlink(AsterNode *);
static inline AsterStatus dom_script_changed(AsterNode *n)
{
    if(!n || !n->document->script_connected || !(n->script_flags & DOM_SCRIPT_ELEMENT) ||
       (n->script_flags & (DOM_SCRIPT_PARSER|DOM_SCRIPT_STARTED)))return ASTER_OK;
    return n->document->script_connected(n->document->script,n,NULL,NULL);
}
void dom_insert(AsterNode *parent, AsterNode *node, AsterNode *before);
AsterStatus dom_attributes_reserve(AsterNode *,size_t count);
AsterStatus dom_attribute(AsterNode *, AsterNamespace, const char *prefix, const char *name, const char *value, size_t);
AsterStatus dom_remove_attribute_at(AsterNode *,size_t);
bool dom_attribute_matches(const AsterNode *,const DomAttribute *,const char *);
AsterNode *dom_attribute_node(AsterNode *,size_t);
AsterStatus dom_attribute_attach(AsterNode *,AsterNode *,AsterNode **);
AsterStatus dom_attribute_detach(AsterNode *);
void dom_attribute_release(Aster *,DomAttribute *);
void dom_attribute_forget(AsterNode *); /* Unmaterialize during node destruction. */
void dom_rehome(AsterDocument *,AsterNode *); /* Namespace mappings already prepared. */
AsterNode *dom_clone(AsterNode *);
AsterNode *dom_clone_tree(AsterNode *);
AsterStatus dom_serialize(AsterNode *, bool include_self, HtmlBuffer *);
AsterStatus dom_controls_flush(AsterDocument *);
static inline void dom_select_pending(AsterNode *select)
{ select->controls_pending=true; select->document->controls_pending=true; }
void dom_controls_changed(AsterNode *);
bool dom_contains_token(AsterStringView value,AsterStringView token,bool fold);
static inline bool dom_modulepreload_rel(AsterStringView value)
{ return dom_contains_token(value,(AsterStringView){"modulepreload",13},true); }
bool dom_has_classes(const AsterNode *,AsterStringView query);
AsterStringView dom_control_attr(const AsterNode *,const char *,bool *);
bool dom_control_disabled(const AsterNode *);
bool dom_form_associated(const AsterNode *);
void dom_form_tree_changed(AsterNode *);
void dom_form_attribute(AsterNode *,AsterNamespace,const char *);
void dom_form_parser_owner(AsterNode *,AsterNode *);
void dom_checked_set(AsterNode *,bool,bool dirty);
bool dom_radio_value_missing(AsterNode *);
bool dom_radio_group(const AsterNode *,const AsterNode *);
AsterNode *dom_radio_checked(AsterNode *);
AsterNode *dom_label_control(AsterNode *);
AsterNode *dom_label_at(AsterNode *, int64_t index, int64_t *count);
AsterStatus dom_form_reset(AsterNode *);
unsigned dom_activation_kind(const AsterNode *);
AsterStatus dom_follow_link(AsterNode *,bool checkpoints);
AsterStringView dom_navigation_target(AsterDocument *, AsterStringView);
void dom_notify_activation(AsterDocument *);
bool dom_transient_activation(const AsterDocument *);
bool dom_picker_mutable(const AsterNode *);
AsterStatus dom_show_picker(AsterNode *,AsterDocument *realm);
AsterStatus dom_picker_if_applicable(AsterNode *,AsterDocument *realm);
AsterStatus dom_window_open(AsterDocument *,AsterStringView url,AsterStringView target,
                            AsterStringView features,uint32_t *id,bool *self);
void dom_meta_referrer_changed(AsterNode *,bool subtree);
void dom_base_changed(AsterNode *,bool attribute);
AsterStatus dom_address_fallback(AsterDocument *,HtmlBuffer *);
AsterStatus dom_navigation_source(AsterDocument *,const char *,bool,AsterResourceLoadOptions *);
AsterStatus dom_request_navigation(AsterDocument *,const char *url,bool remote,
                                   AsterStringView target,AsterNode *source);
typedef enum { LOC_HREF,LOC_ORIGIN,LOC_PROTOCOL,LOC_HOST,LOC_HOSTNAME,LOC_PORT,LOC_PATH,LOC_SEARCH,LOC_HASH,LOC_ASSIGN,LOC_REPLACE,LOC_RELOAD } DomLocationPart;
AsterStatus dom_location_read(AsterDocument *,DomLocationPart,HtmlBuffer *);
AsterStatus dom_location_write(AsterDocument *,DomLocationPart,const char *);
AsterStatus dom_origin_from_url(Aster *,const char *url,char **host);
AsterStatus dom_inherit_origin(AsterDocument *,const AsterDocument *);
AsterStatus dom_derived_document(AsterDocument *creator,AsterDocument **);
AsterStatus dom_set_context_origin(AsterDocument *,const char *address,const char *host);
AsterStatus dom_address_install(AsterDocument *,const char *,const char *);
const char *dom_address_fragment(const AsterDocument *);
AsterStatus dom_address_base(AsterDocument *,HtmlBuffer *);
AsterStatus dom_address_resolve(AsterDocument *,const char *,const char *,bool,HtmlBuffer *);
AsterStatus dom_address_navigate(AsterDocument *,const char *,bool,bool,bool noreferrer);
uint32_t dom_history_length(const AsterDocument *);
const uint8_t *dom_history_state(const AsterDocument *,size_t *size,uint64_t *revision);
bool dom_history_manual_scroll(const AsterDocument *);
AsterStatus dom_load_subresource(AsterDocument *,const AsterResourceLoadOptions *,const char *kind,AsterResourceLoaded,void *,AsterResourceLoad **);
const char *dom_resource_path(const AsterDocument *);
AsterStatus dom_history_set_manual_scroll(AsterDocument *,bool manual);
AsterStatus dom_history_update(AsterDocument *,bool replace,const char *url,const uint8_t *state,size_t size);
void dom_history_destroy(AsterDocument *);
AsterNode *dom_fragment_element(AsterDocument *,const char *,size_t);
const char *dom_button_type(const AsterNode *);
AsterNode *dom_form_default_button(AsterNode *form);
AsterNode *dom_form_next_control(AsterNode *form,AsterNode *previous);
typedef AsterStatus (*DomFormEntry)(void *,AsterStringView name,AsterStringView value,bool empty_file);
AsterStatus dom_form_entries(AsterNode *,AsterNode *submitter,DomFormEntry,void *);
bool dom_submit_button(const AsterNode *);
AsterStatus dom_form_submit(AsterNode *form,AsterNode *submitter,bool direct,bool checkpoints);
AsterStatus dom_form_implicit(AsterNode *form);
AsterStatus dom_activate_unobserved(AsterNode *);
bool dom_signed_int_attribute(const AsterNode *,const char *,int32_t *);
bool dom_tab_attribute(const AsterNode *,int32_t *);
bool dom_content_editable(const AsterNode *);
bool dom_editing_host(const AsterNode *);
bool dom_default_focus(const AsterNode *);
int32_t dom_tab_index(const AsterNode *);
/* Only unpublished, detached, unreferenced nodes may be discarded directly. */
AsterStatus dom_set_rendered_text(AsterNode *,AsterStringView,bool outer);
void dom_discard(AsterNode *);
void dom_collect(AsterDocument *); /* Internal safe points; public collect defers inside callbacks. */
void dom_collect_all(Aster *);
void dom_collect_managed(Aster *);
typedef enum { DOM_DIR_UNDEFINED,DOM_DIR_LTR,DOM_DIR_RTL,DOM_DIR_AUTO } DomDirection;
typedef const AsterNode *(*DomDirectionParent)(const AsterNode *,void *);
DomDirection dom_dir_state(const AsterNode *);
DomDirection dom_direction(const AsterNode *,DomDirectionParent,void *,AsterStatus *);
static inline bool dom_is(const AsterNode *n, const char *name)
{ return n && n->type==ASTER_NODE_ELEMENT && n->ns==ASTER_NS_HTML && n->name.data && n->name.data[0]==name[0] && !strcmp(n->name.data,name); }
bool dom_html_heading(const AsterNode *);
bool dom_name_in(const AsterNode *, const char *space_delimited_names);
AsterStatus dom_namespace(AsterDocument *,const char *,size_t,bool create,AsterNamespace *);
enum {
    DOM_POSITION_DISCONNECTED=1, DOM_POSITION_PRECEDING=2, DOM_POSITION_FOLLOWING=4,
    DOM_POSITION_CONTAINS=8, DOM_POSITION_CONTAINED_BY=16, DOM_POSITION_IMPLEMENTATION_SPECIFIC=32
};
unsigned dom_compare_position(const AsterNode *reference,const AsterNode *other);
bool dom_equal_node(const AsterNode *,const AsterNode *);
AsterStringView dom_namespace_uri(const AsterDocument *,AsterNamespace);
/* QName validates XML Name characters and a single optional colon. */
bool dom_qname(const char *,size_t,size_t *prefix_length);
bool dom_xml_name(const char *,size_t);
/* DOM APIs use the current WHATWG relaxed names; XML syntax stays strict. */
static inline AsterNode *dom_shadow_host(const AsterNode *n)
{ return n && n->shadow && n->type==ASTER_NODE_FRAGMENT?n->shadow->host:NULL; }
static inline AsterNode *dom_shadow_root(const AsterNode *n)
{ return n && n->shadow && n->type==ASTER_NODE_ELEMENT?n->shadow->root:NULL; }
AsterNode *dom_tree_root(AsterNode *,bool composed);
AsterNode *dom_retarget(AsterNode *,AsterNode *against);
/* Preorder traversal within one DOM tree, without entering shadow trees. */
AsterNode *dom_subtree_next(AsterNode *,AsterNode *boundary);
AsterNode *dom_including_next(AsterNode *,AsterNode *boundary);
AsterNode *dom_flat_first(AsterNode *);
AsterNode *dom_flat_next(AsterNode *);
AsterNode *dom_flat_parent(AsterNode *);
AsterNode *dom_assigned_slot(AsterNode *);
AsterStatus dom_manual_assign(AsterNode *slot,AsterNode **nodes,size_t count);
AsterNode *dom_manual_slot(AsterNode *node,AsterNode *root);
AsterNode *dom_manual_first(AsterNode *slot,AsterNode *host);
AsterNode *dom_manual_next(AsterNode *node);
void dom_manual_forget(AsterNode *);
void dom_manual_tree_change(AsterNode *parent,AsterNode *child);
AsterStatus dom_details_create(AsterNode *);
AsterStatus dom_details_group(AsterNode *,bool opened);
AsterNode *dom_details_summary(const AsterNode *);
AsterNode *dom_summary_owner(const AsterNode *);
bool dom_details_closed_content(const AsterNode *);
AsterStatus dom_details_activate(AsterNode *);
AsterStatus dom_details_reveal(AsterNode *);
AsterStatus dom_create_shadow(AsterNode *,const DomShadow *,AsterNode **);
AsterStatus dom_attach_shadow(AsterNode *,const DomShadow *,AsterNode **);
bool dom_custom_name(const char *,size_t);
bool dom_local_name(const char *,size_t,bool attribute);
bool dom_api_qname(const char *,size_t,bool attribute,size_t *prefix_length);
AsterStatus dom_resource_name(Aster *,const char *base,const char *request,HtmlBuffer *out);
void dom_load_destroy(AsterDocument *);
/* Parser owns a blocked script's cancellation hook until resume. The source
 * becomes ready asynchronously; resume executes it at the saved insertion point. */
AsterStatus html_parser_suspend(AsterHTMLParser *,AsterStatus (*)(void *,AsterHTMLParser *),void (*)(void *),void *);
AsterStatus html_parser_resume_script(AsterHTMLParser *);
AsterStatus html_parser_begin_plain_text(AsterHTMLParser *);
void html_parser_script_offsets(const AsterHTMLParser *,uint32_t *,uint32_t *);
void html_parser_abort_script(AsterHTMLParser *);
void html_parser_progress(AsterHTMLParser *,AsterStatus (*)(void *,AsterStatus),void *);
void dom_parser_roots(AsterDocument *, void (*mark)(AsterNode *, AsterNode **), AsterNode **);
bool dom_parser_holds(AsterDocument *); /* Roots held by another document's parser. */
#if XML_ENABLE
AsterStatus dom_xml_parse(AsterDocument *,AsterNode *context,const char *,size_t,AsterNode **);
AsterStatus dom_xml_serialize(AsterNode *,bool include_self,bool require_well_formed,HtmlBuffer *);
#endif
#endif
