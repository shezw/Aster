/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_DOCUMENT_STYLE_INTERNAL_H
#define ASTER_CSS_DOCUMENT_STYLE_INTERNAL_H
#include "computed_store.h"
#include "document_style.h"
#include "font_registry.h"
#include "transition.h"
#include "imports.h"
#include "layers.h"
#include "dom_internal.h"
#include "web_playback.h"
#include "selector_internal.h"
#include "invalidation.h"
#include "sheet_cache.h"
AsterStatus css_image_source(void *,AsterStringView,AsterStringView,bool *,double *);
typedef struct CssNodeAnimations CssNodeAnimations;
typedef struct CssNodeMotion {
    CssTransition *values[CSS_MOTION_VALUE_COUNT];
    CssNodeAnimations *animations;
    double width,height;
} CssNodeMotion;
typedef struct CssMotionEvent CssMotionEvent;
typedef struct CssLinkedSheet CssLinkedSheet;
typedef struct CssStyleReuse CssStyleReuse;
typedef struct CssSource {
    CssSheet *sheet;
    struct CssSource *next;
    CssLayerBinding *layers;
} CssSource;
typedef struct {
    CssSource source;
    struct CssConstructed *handle;
} CssAdoption;
typedef struct CssShadowStyles {
    CssSource *first,*last;
    CssLayerBinding *layer_storage;
    CssAdoption *adoptions;
    AsterNode **owners;
    size_t owner_count,owner_capacity;
    bool collect_owners;
    size_t adoption_count,adoption_capacity;
} CssShadowStyles;
typedef struct NodeStyle {
    CssSource source;
    AsterNode *node;
    CssComputed *computed;
    struct NodeStyle *style_next,*style_parent;
    union { struct NodeStyle *pseudos; struct NodeStyle *pseudo_next; };
    CssPseudo pseudo;
    uint8_t background_states,other_states,bg_color_states,shadow_states;
    CssNodeMotion *motion;
    bool window_candidate,window_open,window_explicit;
    bool rendered; /* Motion eligibility; own animated display may still be none. */
    bool geometry_transform,geometry_context; /* Last fully sampled frame. */
    CssDeclarationBlock *inline_block;
    HtmlBuffer sheet_source;
    CssLinkedSheet *linked;
    struct CssConstructed *association;
    bool sheet_opaque;
    CssInputReads input_reads;
    uint64_t generation,inline_revision;
    CssStyleReuse *reuse;
    uint64_t computed_version,visual_version,inherited_version,inherited_prev_version;
    bool inherited_vis_pe_only,inherited_vars_only,vis_damaged;
    uint8_t inline_fast_mask,rule_important_fast;
    uint16_t inline_other_count;
    uint64_t inline_other_hash;
    float container_width,container_height;
    uint8_t container_valid;
    struct NodeStyle *motion_prev,*motion_next;
    uint32_t order_index;
    uint32_t chain_id;
    uint64_t motion_sample_tick;
    uint64_t descendant_classes[4];
    uint64_t descendant_classes_gen;
    bool in_motion_list,motion_sync_needed,sig_static_safe,sig_no_pseudos,chain_has_state;
} NodeStyle;
#if SVG_ENABLE
typedef struct {
    uint64_t hash;
    HtmlBuffer key;
    CssSheet *sheet;
} SvgHintCacheEntry;
#endif
struct CssDocumentStyle {
    struct DomValidityMemo *validity_memo; /* Borrowed during one cascade. */
    CssFontRegistry font_registry;
    CssWindowPolicy window_policy;
    void *window_context;
    CssValuePool value_pool;
    AsterDocument *document;
    Aster *owner;
    CssComputeEnvironment environment;
    AsterSelectorContext selectors;
    CssSheet *ua,*html_direction,*details_slot[2];
#if SVG_ENABLE
    CssSheet *svg_ua;
    SvgHintCacheEntry svg_hints_cache[32];
#endif
    bool destroying,celadon,theme_dirty;
    CssComputed *initial;
    CssCascade *cascade;
    CssShadowStyles sheet_scope;
    size_t associated_count;
    NodeStyle *ordered,*ordered_tail;
    struct CssWebEffect *web_effects;
    CssMotionEvent *motion_events,*motion_tail,*motion_batch;
    AsterNode *attribute_scopes[64]; /* Weak, only valid for the recorded consecutive DOM revisions. */
    /* Above the inline limit only pure SELF edits may use the ordered buffer.
     * Ownership remains here. Its weak references expire at the next flush. */
    AsterNode **self_scopes;
    uint32_t attribute_scope_count,self_capacity;
    bool attribute_scope_overflow,attribute_scope_style_only,attribute_scope_exact,attribute_scope_has_tree,scoped_flush;
    uint64_t attribute_revision;
    AsterNode *state_roots[8]; /* Cleared before a general flush or node destruction. */
    uint64_t relational_attributes,observed_attributes;
    uint8_t state_count,selection_states,interaction_states;
    bool local_cascade,local_motion_structure,style_attribute_siblings,sibling_selectors,observed_ready;
    CssMotionMask local_motion_changes;
    uint64_t transition_generation;
    uint64_t frame_ns,animation_serial;
    bool frame_valid,motion_active,motion_dispatching;
    uint64_t revision,generation;
    uint64_t reuse_epoch,computed_serial,reuse_root_version;
    uint64_t geometry_revision,existing_geometry_revision,non_topo_geometry_revision;
    uint64_t source_revision,source_generation;
    size_t pending_sheets,active_sheet_downloads;
    struct CssSheetFile *sheet_wait_head,*sheet_wait_tail;
    AsterDeferred sheet_admission;
    bool dirty,animation_dirty,custom_animation_dirty,busy,defaults_dirty,paint_fast_only,existing_paint_fast_only,paint_z_changed,has_containers,has_window_candidates;
    unsigned pseudo_mask;
    AsterStatus motion_error; /* Deferred cancellation queue allocation failure. */
    /* CSS.1 Selector Invalidation Set per-scope filters (appended for ABI stability). */
    uint64_t attribute_scope_desc[64];
    uint8_t attribute_scope_flags[64];
    bool attribute_scope_has_state;
    bool inv_has_class_attr,inv_has_style_attr,inv_has_rel_style,inv_has_rel_empty,inv_has_has,inv_has_tree_structural,has_custom_keyframes;
    CssSheetCache *sheet_cache;
    bool sheet_cache_probed;
    NodeStyle *motion_nodes_head,*motion_nodes_tail;
    size_t motion_count;
    uint32_t order_counter,class_generation;
    uint64_t motion_sample_tick;
    CssMotionMask inherited_motion_bits;
    bool motion_prev_inherited;
};
void css_document_append_source(CssShadowStyles *,CssSource *);
void css_adopt_append_sources(CssDocumentStyle *,CssShadowStyles *);
void css_adopt_clear(CssDocumentStyle *,CssShadowStyles *);
CssShadowStyles *css_shadow_styles(AsterDocument *,DomShadow *);
CssSource *css_element_sources(CssDocumentStyle *,const AsterNode *);
AsterStatus css_document_sources(CssDocumentStyle *);
AsterStatus css_link_sheet(CssDocumentStyle *,AsterNode *,NodeStyle *,bool matching);
AsterStatus css_inline_sheet(CssDocumentStyle *,AsterNode *,NodeStyle *,AsterStringView,bool matching);
void css_link_forget(CssDocumentStyle *,NodeStyle *);
void css_sheet_disassociate(NodeStyle *);
void css_link_sweep(CssDocumentStyle *);
bool css_link_pending(const CssDocumentStyle *,bool blocking_only);
void css_document_motion_detach(void *,AsterNode *);
AsterStatus css_document_motion_take_error(CssDocumentStyle *);
void css_document_motion_forget(CssDocumentStyle *,NodeStyle *);
void css_document_motion_reset(CssDocumentStyle *);
AsterStatus css_document_motion_reconcile(CssDocumentStyle *,NodeStyle *,const CssComputedValue *,bool,const CssComputeEnvironment *);
AsterStatus css_motion_sample_node(CssDocumentStyle *,NodeStyle *,uint64_t,CssMotionMask *,bool *,bool *);
AsterStatus css_document_motion_apply(CssDocumentStyle *,uint64_t,bool,CssMotionMask *,bool *);
void css_document_motion_track(CssDocumentStyle *,NodeStyle *);
void css_document_motion_untrack(CssDocumentStyle *,NodeStyle *);
void css_document_animations_destroy(CssDocumentStyle *,CssNodeAnimations *);
AsterStatus css_document_animations_reconcile(CssDocumentStyle *,NodeStyle *,CssNodeAnimations **,const CssComputeEnvironment *);
AsterStatus css_document_animations_refresh(CssDocumentStyle *,NodeStyle *,const CssComputeEnvironment *);
AsterStatus css_document_animations_cascade(CssDocumentStyle *,NodeStyle *,CssNodeAnimations *,const CssComputeEnvironment *);
bool css_document_animations_specified(const CssComputed *);
bool css_document_animations_idle_static(const CssNodeAnimations *,const CssComputed *,uint64_t);
AsterStatus css_document_motion_after(CssDocumentStyle *,NodeStyle *,const CssComputedValue *,bool,const CssComputeEnvironment *);
AsterStatus css_document_motion_actual(CssDocumentStyle *,NodeStyle *,const CssComputeEnvironment *);
bool css_document_animations_custom_dirty(const CssNodeAnimations *,uint64_t);
void css_document_animations_restore(CssNodeAnimations *,CssComputed *);
CssMotionMask css_document_animations_mask(const CssNodeAnimations *,uint64_t);
AsterStatus css_document_animations_prepare(CssDocumentStyle *,NodeStyle *,CssNodeAnimations *,bool *);
AsterStatus css_document_animations_sample(CssNodeAnimations *,CssComputed *,unsigned,double,double);
AsterStatus css_document_animation_event(CssDocumentStyle *,NodeStyle *,AsterStringView,const char *,double,CssAnimationEventTime,size_t,uint64_t);
void css_document_animation_order(CssDocumentStyle *,uint64_t,size_t,bool);
AsterStatus css_keyframe_playback_visit(NodeStyle *,uint64_t,const CssPlaybackKey *,CssPlaybackVisit,void *);
AsterStatus css_keyframe_playback_cancel(CssDocumentStyle *,NodeStyle *,uint64_t);
AsterStatus css_transition_playback_cancel(CssDocumentStyle *,NodeStyle *,CssProperty,uint64_t);
#endif
