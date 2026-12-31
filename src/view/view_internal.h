/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_INTERNAL_H
#define ASTER_VIEW_INTERNAL_H
#include "aster/view.h"
#include "fonts.h"
#include "web_fonts.h"
#include "box.h"
#include "document_style.h"
#include "dom_internal.h"
typedef enum { VIEW_BLOCK,VIEW_INLINE,VIEW_ATOMIC,VIEW_TEXT } ViewNodeKind;
typedef struct { double positive,negative; } ViewMargin;
typedef struct ViewParagraph ViewParagraph;
typedef struct ViewColorDraw ViewColorDraw;
typedef struct ViewTextDraw ViewTextDraw;
typedef struct ViewPointer ViewPointer;
typedef struct ViewControl ViewControl;
typedef struct ViewComposition ViewComposition;
typedef struct ViewSelect ViewSelect;
typedef enum { VIEW_PAINT_BOX,VIEW_PAINT_TEXT,VIEW_PAINT_IMAGE,VIEW_PAINT_CONTROL,VIEW_PAINT_GROUP,VIEW_PAINT_SCROLLBAR,VIEW_PAINT_OUTLINE,VIEW_PAINT_ELLIPSIS
#if SVG_ENABLE
    ,VIEW_PAINT_SVG
#endif
} ViewPaintKind;
typedef struct {
    union { ViewParagraph *paragraph; float scrollbar_range[2]; };
    uint32_t node,group,serial;
    uint8_t kind,phase;
    bool visible; /* Conservative preflight, before graphics resource creation. */
} ViewPaintItem;
typedef struct ViewScrollDraw {
    struct ViewScrollDraw *next;
    AsterDrawNode *draw;
    uint32_t node;
    uint8_t kind; /* 0 scroll, 1 transform, 2 opacity, 3/4 horizontal/vertical thumb. */
} ViewScrollDraw;
typedef struct { double x,y,target_x,target_y; uint64_t start; bool moved,gesture_end; DomScrollCompletion completion; } ViewScrollMotion;
typedef struct ViewScrollEvent {
    struct ViewScrollEvent *next;
    AsterNode *node;
    bool end,anchor_only;
    double anchor_start_y;
} ViewScrollEvent;
typedef struct ViewScroll {
    struct ViewScroll *next;
    AsterNode *node; /* Retained only while an offset is nonzero. */
    double x,y;
    double clamp_raw_x,clamp_raw_y,clamp_x,clamp_y;
    uint64_t clamp_gen;
    uint32_t clamp_node;
    bool clamp_valid;
    ViewScrollMotion *motion;
    struct ViewScrollPhysics *physics;
    AsterNode *anchor; /* Retained across replacement of the layout tree. */
    double anchor_top;
    bool anchor_suppressed;
} ViewScroll;
enum { VIEW_EDGE_LEFT=1,VIEW_EDGE_RIGHT=2 };
typedef struct { AsterRect rect; uint32_t next,line,source,group; unsigned edges; } ViewFragment;
typedef struct { uint32_t node,offset,group; bool after_space,closing; } ViewAnchor;
typedef struct {
    AsterNode *node;
    const CssComputed *style;
    uint32_t parent,first,last,next;
    uint32_t positioning_parent,changed_next,sticky_slot,classic_defer_slot;
    double relative_x,relative_y;
    uint32_t subtree_end;
    uint32_t paint_first,paint_next; /* Order-modified DOM traversal; layout owns these links. */
    uint32_t paint_order,paint_group,stack_context,paint_begin,paint_end;
    uint32_t fragment_first,fragment_last;
    uint32_t geometry_content;
    uint32_t text_run_first,text_run_last;
    uint8_t kind,pseudo,lc_ov_flags;
    bool ellipsis_hidden:1,raster_port:1,clip_dependent:1,linear_clip_dependent:1,document_selected:1;
    bool disclosure_marker:1,moved_damage:1,svg_dirty:1,paragraph_updated:1,has_bounds:1,intrinsics_valid:1,through:1,has_baseline:1,inline_metrics:1,inline_box:1,laid_out:1,hit_seen:1,needs_clear:1;
    bool lc_valid:1,lc_inner_valid:1,lc_inner_hdef:1,lc_inner_fc:1,classic_deferred:1,coords_global:1,hidden_layout_dirty:1,hidden_tree_dirty:1,deferred_card_layout:1;
    ViewBox box;
    struct ViewGridUsed *grid_used;
    double x,y,min_content,max_content,baseline,first_baseline;
    float inline_ascent,inline_descent;
    AsterRect bounds,overflow; /* Unscrolled document coordinates. */
    ViewScroll *scroll;
    CssAffine *transform; /* Allocated only on transformable boxes with transform != none. */
    ViewMargin before,after;
    ViewParagraph *paragraphs;
    union { ViewParagraph *paragraphs_tail; ViewParagraph *text_paragraph; }; /* Only boxes own paragraphs. */
    ViewControl *control;
    CssComputed *owned_style; /* Anonymous boxes own inherited-only styles. */
    AsterDrawNode *z_draw; /* Wrapper draw node for in-place z-index reorder. */
    AsterDrawNode *static_draw; /* Wrapper draw node for --aster-item: static own box. */
    double local_x,local_y;
    double lc_width,lc_height,lc_ov_w,lc_ov_h,lc_inner_w,lc_inner_h;
} ViewNode;
static inline bool view_kw_is(const CssComputed *s,CssProperty p,uint16_t kw)
{ return s->values[p].kind==CSS_COMPUTED_KEYWORD && s->values[p].keyword==kw; }
static inline bool view_fixed(const ViewNode *n)
{ return n->kind!=VIEW_TEXT && n->style && n->style->values[CSS_POSITION].keyword==CSS_POSITION_FIXED; }
static inline bool view_out_of_flow(const ViewNode *n)
{ return (!n->parent && (dom_modal(n->node) || dom_fullscreen(n->node))) || (n->kind!=VIEW_TEXT && n->style && (n->style->values[CSS_POSITION].keyword==CSS_POSITION_ABSOLUTE || n->style->values[CSS_POSITION].keyword==CSS_POSITION_FIXED)); }
static inline bool view_is_flex(const ViewNode *n)
{ return n->style && (n->kind==VIEW_BLOCK || n->kind==VIEW_ATOMIC) && (n->style->values[CSS_DISPLAY].keyword==CSS_DISPLAY_FLEX || n->style->values[CSS_DISPLAY].keyword==CSS_DISPLAY_INLINE_FLEX); }
static inline bool view_is_grid(const ViewNode *n)
{ return n->style && (n->kind==VIEW_BLOCK || n->kind==VIEW_ATOMIC) && (n->style->values[CSS_DISPLAY].keyword==CSS_DISPLAY_GRID || n->style->values[CSS_DISPLAY].keyword==CSS_DISPLAY_INLINE_GRID); }
static inline bool view_orders_items(const ViewNode *n)
{ return view_is_flex(n) || view_is_grid(n); }
static inline bool view_aster_z_wrap(const CssComputed *s)
{
    return s && ((s->aster.isolation & ASTER_ISOLATION_PAINT) != 0 ||
                 s->aster.item == ASTER_ITEM_CARD ||
                 s->aster.layer == ASTER_LAYER_FORCE ||
                 s->aster.layer == ASTER_LAYER_PAGE ||
                 s->aster.container == ASTER_CONTAINER_STRIP_X ||
                 s->aster.container == ASTER_CONTAINER_STRIP_Y);
}
static inline bool view_aster_layout_isolated(const CssComputed *s)
{ return s && (s->aster.isolation & ASTER_ISOLATION_LAYOUT) != 0; }
static inline bool view_aster_skip_effects(const CssComputed *s)
{ return s && s->aster.scroll_policy >= ASTER_SCROLL_POLICY_SKIP_EFFECTS; }
static inline bool view_node_real(const ViewNode *n){return !n->owned_style && !n->pseudo && !(n->kind==VIEW_TEXT && n->node->type==ASTER_NODE_ELEMENT);}
static inline bool view_svg(const ViewNode *n)
{
#if SVG_ENABLE
    return !n->pseudo && n->node->type==ASTER_NODE_ELEMENT && n->node->ns==ASTER_NS_SVG && !strcmp(html_string(&n->node->name),"svg");
#else
    (void)n;return false;
#endif
}
static inline bool view_bitmap_box(const ViewNode *n)
{
#if ENABLE_IFRAME
    return !n->pseudo && (dom_name_in(n->node,"img canvas video iframe") || dom_image_input(n->node));
#else
    return !n->pseudo && (dom_name_in(n->node,"img canvas video") || dom_image_input(n->node));
#endif
}
static inline bool view_replaced(const ViewNode *n){return view_bitmap_box(n) || (!n->pseudo && view_svg(n));}
typedef struct { uint32_t node; float ascent,descent; uint32_t begin,end; AsterTextSpanKind kind; } ViewRunInfo;
struct ViewParagraph {
    struct ViewParagraph *next;
    AsterTextLayout *layout;
    ViewRunInfo *runs;
    struct ViewSelectionMap *selection;
    struct ViewEllipsis *ellipsis;
    uint32_t first_line,source_length;
    ViewAnchor *anchors;
    size_t anchor_count;
    size_t count;
    uint32_t parent;
    bool empty,float_aware,vertical,coords_global;
    double x,y;
    AsterImage *paint_image;
    AsterDrawNode *paint_draw;
    uint64_t paint_generation;
    float image_x,image_y;
    double local_x,local_y;
};
enum { VIEW_DAMAGE_LIMIT=ASTER_VIEW_MAX_PRESENT_REGIONS };
typedef struct { AsterPixelRect rects[VIEW_DAMAGE_LIMIT]; unsigned count; } ViewRegions;
typedef struct { AsterPixelRect rects[VIEW_DAMAGE_LIMIT]; unsigned count; bool unknown; } ViewEffectBounds;
typedef struct ViewTextImageEntry {
    struct ViewTextImageEntry *prev,*next,*hash_next;
    AsterTextLayout *layout;
    AsterImage *image;
    uint32_t rgba;
    float scale;
    float x,y;
    size_t bytes;
} ViewTextImageEntry;
#include "compositor.h"
struct AsterView {
    ViewCompositor compositor;
    Aster *owner;
    AsterDocument *document;
    AsterGraphics *graphics;
    AsterText *text;
    ViewFonts *fonts;
    ViewWebFonts *web_fonts;
    CssDocumentStyle *styles;
    struct ViewSticky *sticky;
    size_t sticky_count,sticky_capacity;
    bool has_sticky;
    ViewNode *nodes;
    size_t count,capacity;
    ViewFragment *fragments;
    size_t fragment_count,fragment_capacity;
    uint32_t width,height,overflow_source;
    uint32_t pixel_width,pixel_height;
    double pixel_ratio;
    uint32_t layout_width,layout_height;
    ViewPaintItem *paint_items;
    size_t paint_count,paint_capacity;
    ViewScrollDraw *scroll_draws;
    struct ViewMotionSlot *motion_slots;
    struct ViewCanvasDraw *canvas_draws;
    struct ViewFilterLayer *filters;
    uint32_t filter_root,layer_root,strip_root,persp_root;
    uint32_t strip_nodes[16];
    uint32_t static_nodes[16];
    uint8_t strip_count,static_count;
    bool has_standalone_cards;
    bool backdrop_painted;
    ViewColorDraw *color_draws;
    struct ViewRangeDraw *range_draws;
    ViewTextDraw *text_draws;
    struct ViewShadowDraw *shadow_draws;
    struct ViewShadowSlot *shadow_slots;
    struct ViewTextShadowDraw *text_shadow_draws;
    struct ViewBackgroundResource *background_resources;
    struct ViewBackgroundDraw *background_draws;
    AsterTextPaint *text_paints;
    size_t text_paint_capacity;
    bool text_paints_dirty;
    uint32_t paint_canvas;
    ViewPointer *pointers;
    ViewPointer *hover_mouse; /* The one located mouse. Touch never needs stationary hover work. */
    bool hover_pending;
    uint32_t input_modifiers;
    uint64_t hover_due;
    AsterNode *spin_node; /* Retained only during a mouse spin-button gesture. */
    uint64_t spin_timer;
    int spin_direction;
    ViewComposition *composition;
    ViewSelect *selects,*picker;
    struct ViewMediaState *media_states;
    AsterNode *focus,*space_target,*focus_start;
    AsterNode *loading_fragment;
    bool fragment_geometry_changed;
    uint64_t focus_serial;
    int32_t next_pointer;
    bool keyboard_focus,focus_visible,window_focused,text_cancelled,composition_suppressed,animated_outline_stroke;
    struct ViewUI *ui;
    AsterStatus (*wait_dialog)(void *,AsterView *);
    void *dialog_context;
    AsterViewKeyDefault key_default;
    void *key_default_context;
    AsterImeCallback ime_changed;
    void *ime_context;
    AsterImeState last_ime;
    bool ime_initialized;
    AsterNavigationMode navigation_mode;
    char dialog_release_key[32];
    ViewScroll *scrolls;
    uint64_t scroll_clamp_gen;
    struct ViewClipCache *clip_cache;
    uint32_t overscan_node; /* Zero when there is no retained element scrollport. */
    uint16_t overscan_pixels;
    bool has_ellipsis,building_overscan,overscan_ready,has_raster_ports;
    bool has_windows,window_pending;
    uint32_t window_port;
    double window_low,window_high;
    AsterNode *window_query; /* Borrowed for one synchronous geometry/style read. */
    double overscan_x,overscan_y;
    ViewScrollEvent *scroll_events,*scroll_tail,*scroll_batch;
    uint64_t revision,covered_revision;
    uint32_t changed_first; /* One-based linked list through retained nodes. */
    uint32_t motion_size_nodes[16];
    unsigned motion_size_count;
    uint32_t bg_grad_nodes[8];
    unsigned bg_grad_count;
    uint32_t shadow_dirty_nodes[8];
    unsigned shadow_dirty_count;
    uint32_t bg_check_nodes[8];
    unsigned bg_check_count;
    uint32_t control_change_nodes[8];
    unsigned control_change_count;
    struct { AsterNode *parent,*child; bool inserted; } tree_ops[32];
    unsigned tree_op_count;
    AsterNode *dirty_subtrees[8];
    unsigned dirty_subtree_count;
    struct { AsterNode *node; uint8_t flags; } dirty_boundaries[16];
    unsigned dirty_boundary_count;
    bool attribute_change,range_change,motion_size_overflow,tree_op_overflow,dirty_boundary_overflow;
    uint64_t tree_builds,boxes_laid_out,local_paragraphs,context_reflows,paint_generation,scene_builds,image_change_gen;
    struct ViewClassicDefer *classic_defers;
    size_t classic_defer_count,classic_defer_capacity;
    struct ViewClassicMemo *classic_memos;
    size_t classic_memo_count,classic_memo_capacity;
    unsigned classic_spec_depth;
    AsterPixelRect damage,awaiting_present;
    ViewRegions pending_regions,present_regions;
    ViewEffectBounds effect_bounds,presented_effects;
    AsterDrawTarget retained_target;
    bool damage_all,frame_ready,background_dirty,image_layout_dirty;
    const char *damage_reason,*render_reason,*build_reason;
    uint64_t built_nodes;
    uint64_t layout_environment,layout_geometry,layout_existing_geometry,layout_non_topo_geometry;
    bool dirty,busy,paint_dirty,canvas_dirty,dispatching,motion_clip,paint_clipped;
    bool has_owned_styles,has_user_scrollable,scroll_layout_dirty,has_hidden_layout_dirty,has_deferred_card_layout;
    bool document_highlight;
    bool transparent_background;
    ViewParagraph *selection_hit; /* Owns the one reusable document caret map. */
    unsigned frame_phase;
    bool window_resize_checked,building_tree;
    uint32_t reported_width,reported_height,reported_visual_width,reported_visual_height;
    CssMotionMask pending_motion;
#if SVG_ENABLE
    bool has_svg,svg_dirty,svg_dirty_all;
    uint64_t svg_measurements;
    struct SvgScene *svg_scene;
    struct ViewSvgDraw *svg_draws;
#endif
    ViewShadowMaskEntry *shadow_first,*shadow_last;
    size_t shadow_bytes;
    ViewTextImageEntry *text_img_first,*text_img_last;
    ViewTextImageEntry **text_img_buckets;
    size_t text_img_bucket_count;
    size_t text_img_bytes;
    unsigned text_img_count;
    AsterNode *last_overscan_dom;
#if ENABLE_IFRAME
    AsterBackend configured_backend;
    AsterStatus (*iframe_register_host_fonts)(void *context, AsterView *view);
    void *iframe_host_fonts_context;
    AsterViewFont iframe_fonts[32];
    size_t iframe_fonts_count;
    AsterNode *focused_iframe;
#endif
};
#if ENABLE_IFRAME
struct DomIframe;
void view_iframe_install_hooks(AsterView *, const AsterViewConfig *);
void view_iframe_destroy_all(AsterView *);
void view_iframe_detach_hook(void *, struct DomIframe *);
void view_iframe_dirty_hook(void *, AsterNode *);
void view_iframe_release_surface(AsterView *, AsterNode *);
AsterStatus view_iframe_paint(AsterView *, ViewNode *, AsterDrawNode *);
bool view_iframe_to_local(AsterView *, AsterNode *, double vx, double vy, double *lx, double *ly);
AsterStatus view_iframe_forward_pointer(AsterView *, AsterNode *, const AsterInput *);
AsterStatus view_iframe_forward_wheel(AsterView *, AsterNode *, const AsterInput *);
AsterStatus view_iframe_forward_key_or_text(AsterView *, const AsterInput *, bool *handled);
#endif
void view_text_image_cache_clear(AsterView *v);
#if SVG_ENABLE
AsterStatus view_svg_paint(AsterView *,ViewNode *,AsterDrawNode *);
bool view_svg_repaint_in_place(AsterView *,AsterStatus *out_status);
AsterStatus view_svg_layout(AsterView *);
AsterStatus view_svg_update(AsterView *);
void view_svg_changed(AsterView *,AsterNode *);
AsterStatus view_svg_bbox(void *,AsterNode *,double out[4]);
AsterStatus view_svg_query(void *,AsterNode *,unsigned,double out[6]);
void view_svg_paint_clear(AsterView *);
void view_svg_hit_reset(AsterView *);
AsterStatus view_svg_hit(AsterView *,uint32_t,double,double,AsterHitVisitor,void *);
AsterStatus view_svg_box_hit(AsterView *,uint32_t,double,double,bool *);
bool view_svg_focusable(const AsterView *,const AsterNode *);
bool view_svg_offset(const AsterView *,const AsterNode *,double *,double *);
void view_svg_clear(AsterView *);
bool view_svg_node_rect(const AsterView *,const AsterNode *,AsterRect *);
bool view_svg_used_value(const AsterView *,const AsterNode *,unsigned,double *);
#endif
void view_tree_clear(AsterView *);
void view_scroll_anchor_prepare(AsterView *);
bool view_scroll_anchor_delta(AsterView *,ViewScroll *,uint32_t,double *);
AsterStatus view_canvas_text(void *,AsterNode *,const struct CanvasTextRequest *,struct CanvasTextMetrics *);
void view_corner_radii(const ViewNode *,double out[4][2]);
size_t view_round_rect(AsterPathCommand *,double x,double y,double w,double h,double radius[4][2]);
typedef struct {uint32_t node;CssProperty property;uint8_t mask;int8_t shade;bool stroke;} ViewPaintInk;
AsterStatus view_paint_bind_ink(AsterView *,AsterDrawNode *,ViewPaintInk);
AsterStatus view_styled_border(AsterView *,const ViewNode *,uint32_t,AsterDrawNode *,double radii[4][2]);
AsterColor view_bevel_color(AsterColor,bool dark);
double view_outline_width(const ViewNode *);
AsterRect view_outline_bounds(const ViewNode *,AsterRect);
AsterStatus view_outline_paint(AsterView *,uint32_t,AsterDrawNode *);
AsterStatus view_paint_order(AsterView *);
void view_paint_clear(AsterView *);
void view_canvas_changed(AsterView *,AsterNode *);
AsterStatus view_paint_scroll(AsterView *,uint32_t);
AsterStatus view_paint_motion(AsterView *);
AsterStatus view_strip_update_window(AsterView *);
AsterStatus view_paint_motion_slot(AsterView *,uint32_t index,bool *updated);
bool view_paint_reorder_z(AsterView *,const ViewPaintItem *before,size_t before_count);
bool view_hidden_by_opacity(const AsterView *,uint32_t index);
AsterColor view_paint_color(const CssComputed *,CssProperty);
bool view_paint_color_active(const CssComputed *,CssProperty);
AsterStatus view_paint_bind_fill(AsterView *,AsterDrawNode *,uint32_t,CssProperty,uint8_t border_mask);
AsterStatus view_paint_colors(AsterView *);
void view_paint_colors_unlink_draw(AsterView *,const AsterDrawNode *root);
void view_paint_colors_clear(AsterView *);
AsterStatus view_text_paints(AsterView *,ViewParagraph *,uint32_t,bool opaque);
typedef struct ViewClipCacheEntry {
    uint32_t key;
    uint8_t fringe;
    bool valid;
    bool has_clip;
    AsterRect rect;
} ViewClipCacheEntry;
typedef struct ViewClipCache {
    ViewClipCacheEntry entries[64];
} ViewClipCache;
void view_raster_clipped(AsterView *,uint32_t node);
bool view_paint_screen_clip(const AsterView *,uint32_t,bool fringe,AsterRect *);
bool view_paint_visible_clip(const AsterView *,uint32_t,bool fringe,AsterRect *);
bool view_paint_text_visible(const AsterView *,const ViewPaintItem *);
double view_text_decoration_pad(const AsterView *,uint32_t);
AsterStatus view_repaint_paragraph(AsterView *,ViewParagraph *,ViewParagraph *,bool *);
void view_ellipsis_free(AsterView *,ViewParagraph *);
AsterStatus view_ellipsis_prepare(AsterView *);
AsterTextLayout *view_ink_layout(const ViewParagraph *);
AsterStatus view_ellipsis_paint(AsterView *,const ViewPaintItem *,AsterDrawNode *);
bool view_ellipsis_cut(const AsterView *,const ViewNode *,uint32_t line,double *edge,bool *rtl);
AsterStatus view_paint_paragraph(AsterView *,const ViewPaintItem *,AsterDrawNode *);
/* Consumes layout only when owned is true, including failure. */
AsterStatus view_paint_styled_label(AsterView *,uint32_t,AsterDrawNode *,AsterTextLayout *,bool,const CssComputed *,AsterColor,bool,AsterRect,double,double);
AsterStatus view_paint_label(AsterView *,uint32_t,AsterDrawNode *,AsterTextLayout *,bool owned,AsterColor,bool current_color,AsterRect clip,double x,double y);
uint32_t view_input_state(void *,const AsterNode *);
AsterStatus view_input(void *,const AsterInput *);
void view_input_clear_hover(AsterView *);
void view_input_clear(AsterView *);
void view_scroll_edges(const CssComputed *,CssProperty,double,double,double edges[4]);
AsterRect view_padding_rect(const ViewNode *);
AsterRect view_client_bounds(const AsterView *,uint32_t);
AsterStatus view_image_position(void *,AsterNode *,double,double,double *,double *);
AsterStatus view_intersection(void *,AsterNode *,AsterNode *,const DomIntersectionMargin *,
                              const DomIntersectionMargin *,DomIntersectionGeometry *);
void view_hit_geometry_changed(AsterView *);
AsterStatus view_refresh_hover(AsterView *,bool *changed);
void view_input_detach(AsterView *,AsterNode *);
void view_interaction_changed(AsterView *);
void view_state_changed(AsterView *,AsterNode *,unsigned);
void view_state_assign(AsterView *,AsterNode **,AsterNode *,unsigned);
bool view_background_dynamic(const ViewNode *);
AsterStatus view_capture(void *,AsterNode *,int32_t,unsigned,bool *);
AsterNode *view_active(void *);
bool view_has_focus(void *);
AsterStatus view_fragment(void *,AsterNode *);
AsterStatus view_fragment_adjust(AsterView *);
void view_fragment_cancel(AsterView *);
AsterStatus view_dialog_focus(void *,AsterNode *);
AsterStatus view_focus(void *,AsterNode *,bool,int);
AsterNode *view_focus_delegate(AsterView *,AsterNode *);
void view_focus_fixup(AsterView *);
AsterStatus view_focus_move(AsterView *,bool backwards);
AsterStatus view_focus_spatial(AsterView *,AsterFocusDirection dir,bool *moved);
void view_ime_notify(AsterView *);
bool view_focusable(AsterView *,AsterNode *);
bool view_disabled(const AsterNode *);
int32_t view_tab_index(const AsterNode *);
AsterStatus view_ui_event(AsterView *,AsterNode *,const char *,const DomUIEvent *,bool *);
void view_node_assign(AsterNode **,AsterNode *);
bool view_ancestor(const AsterNode *,const AsterNode *);

void view_scroll_clear(AsterView *);
void view_scroll_forget_requests(void *);
AsterStatus view_scroll_request(AsterView *,AsterNode *,double,double,AsterScrollBehavior,DomScrollCompletion);
void view_scroll_detach(void *,AsterNode *);
AsterStatus view_scroll_layout(AsterView *);
AsterStatus view_scroll_hold_end(AsterView *,AsterNode *,ViewScrollEvent **);
void view_scroll_release_end(AsterView *,ViewScrollEvent **,bool);
void view_input_forget_scroll_events(AsterView *);
AsterStatus view_scroll_anchor_queue(AsterView *,ViewScroll *);
AsterStatus view_scroll_queue(AsterView *,AsterNode *,bool changed,bool complete);
void view_scroll_events_clear(void *);
AsterStatus view_scroll_pump(void *,unsigned,size_t *remaining,bool *complete);
uint64_t view_scroll_delay(void *);
uint32_t view_frame_activity(const void *);
AsterStatus view_scroll_advance(AsterView *);
uint32_t view_scroll_hit_box(const AsterView *,AsterNode *);
AsterNode *view_pan_container(const AsterView *,AsterNode *,double dx,double dy,unsigned *axis);
AsterStatus view_pan_scroll(AsterView *,AsterNode *,unsigned axis,double dx,double dy,bool *moved);
AsterStatus view_scroll_key(AsterView *, AsterNode *, const AsterInput *);
uint32_t view_scroll_chain_parent(const AsterView *,uint32_t);
bool view_scroll_chain_stops(const AsterView *,uint32_t,unsigned axis);
bool view_user_scrollable(const AsterView *,uint32_t,unsigned axis);
bool view_clips(const AsterView *,uint32_t,unsigned axis);
void view_scroll_offset(const AsterView *,uint32_t,double *,double *);
/* Scroll in the already updated layout. Does not rebuild its node indices. */
bool view_programmatic_scrollport(const AsterView *,uint32_t,unsigned axis);
const CssComputed *view_scrollport_style(const AsterView *,uint32_t);
AsterStatus view_scroll_layout_box_by(AsterView *,uint32_t,double,double,bool fragment,AsterScrollBehavior,DomScrollCompletion);
AsterStatus view_scroll_into(AsterView *,AsterNode *,const DomScrollIntoOptions *,AsterScrollBehavior,DomScrollCompletion);
/* Scrollable padding area in unscrolled document coordinates. False when the
 * box has no scrolling mechanism (including overflow:clip). */
bool view_scroll_area(const AsterView *,uint32_t,AsterRect *);
AsterStatus view_paint_bind_scroll(AsterView *,AsterDrawNode *,uint32_t);
AsterRect view_client_rect(const AsterView *,uint32_t,AsterRect);
AsterStatus view_tree_build(AsterView *);
AsterStatus view_reserve_nodes(AsterView *,size_t required);
AsterStatus view_tree_build_children(AsterView *,uint32_t parent);
AsterStatus view_layout(AsterView *);
/* Unculled submission is retained as the internal pixel/reference path. */
AsterStatus view_paint(AsterView *,bool cull);
AsterStatus view_render_region(AsterView *,AsterPixelRect); /* Empty region renders the full target. */
AsterStatus view_prepare_paint(AsterView *); /* Caller holds the view busy guard. */
AsterStatus view_geometry(AsterView *);
AsterStatus view_geometry_range(AsterView *,uint32_t,uint32_t);
bool view_has_transform(const ViewNode *);
bool view_has_clip_path(const ViewNode *);
bool view_has_clip_rect(const ViewNode *);
bool view_has_clip_shape(const ViewNode *);
bool view_clip_path_empty(const ViewNode *);
AsterStatus view_clip_shape_apply(AsterView *,uint32_t,AsterDrawNode *,AsterDrawNode **);
bool view_clip_path_contains(const AsterView *,uint32_t,double local_x,double local_y);
bool view_clip_rect_contains(const AsterView *,uint32_t,double local_x,double local_y);
bool view_clip_shape_contains(const AsterView *,uint32_t,double local_x,double local_y);
bool view_contains_contents(const ViewNode *);
bool view_contains_paint(const ViewNode *);
bool view_window_candidate(void *,AsterNode *,const CssComputed *,const CssComputed *,CssWindowCursor *,bool *);
void view_window_scrolled(AsterView *,uint32_t port);
bool view_window_refresh(AsterView *,uint32_t scrollport);
AsterStatus view_update_for_box(AsterView *,AsterNode *);
bool view_input_pointer_dragging(const AsterView *,const AsterNode *container);
AsterStatus view_update_for_node(AsterView *,AsterNode *);
bool view_viewport_fixed(const AsterView *,uint32_t);
AsterRect view_transform_reference(const ViewNode *);
AsterStatus view_transforms(AsterView *,bool sampled_only);
AsterRect view_matrix_rect(CssAffine,AsterRect);
CssAffine view_scroll_destination_matrix(const AsterView *,uint32_t node,uint32_t space,const void *request);
CssAffine view_relative_matrix(const AsterView *,uint32_t node,uint32_t space);
AsterStatus view_sticky_layout(AsterView *);
void view_sticky_scroll(AsterView *,uint32_t);
bool view_sticky_inset(const AsterView *,uint32_t,CssProperty,double *);
bool view_sticky_tracks(const AsterView *,uint32_t node,uint32_t port);
void view_sticky_offset(const AsterView *,uint32_t,double *,double *);
CssAffine view_visual_matrix(const AsterView *,uint32_t);
CssAffine view_client_matrix(const AsterView *,uint32_t);
bool view_local_point(const AsterView *,uint32_t,double *,double *);
uint32_t view_effect_parent(const AsterView *,uint32_t);
void view_inline_shift(const AsterView *,uint32_t,uint32_t,double *,double *);
void view_coordinates(AsterView *,uint32_t,uint32_t,bool);
AsterStatus view_positioned_layout(AsterView *);
AsterStatus view_positioned_layout_node(AsterView *,uint32_t);
AsterStatus view_repaint_z_group(AsterView *,uint32_t);
bool view_reorder_z_siblings(AsterView *,uint32_t,uint8_t);
void view_paint_remap_nodes(AsterView *,uint32_t pos,int32_t delta);
void view_paint_unlink_range(AsterView *,uint32_t first,uint32_t end);
void view_paint_colors_unlink_range(AsterView *,uint32_t first,uint32_t end);
void view_paint_colors_remap_nodes(AsterView *,uint32_t pos,int32_t delta);
void view_shadow_remap_nodes(AsterView *,uint32_t pos,int32_t delta);
void view_text_shadow_unlink_range(AsterView *,uint32_t first,uint32_t end);
void view_text_shadow_remap_nodes(AsterView *,uint32_t pos,int32_t delta);
void view_background_unlink_range(AsterView *,uint32_t first,uint32_t end);
void view_background_remap_nodes(AsterView *,uint32_t pos,int32_t delta);
void view_range_remap_nodes(AsterView *,uint32_t pos,int32_t delta);
void view_group_remap_nodes(ViewCompositor *,uint32_t pos,int32_t delta);
void view_layers_remap_nodes(ViewCompositor *,uint32_t pos,int32_t delta);
enum { VIEW_DIRTY_PAINT = 1u, VIEW_DIRTY_LAYOUT = 2u, VIEW_DIRTY_TREE = 4u };
AsterStatus view_tree_build_node(AsterView *,AsterNode *node,uint32_t parent,uint32_t *out);
AsterStatus view_mount_z_group(AsterView *,uint32_t index,bool *mounted);
bool view_unmount_z_group(AsterView *,uint32_t index);
uint32_t view_dirty_boundary_for(const AsterView *,uint32_t index,bool allow_self);
bool view_record_dirty_boundary(AsterView *,uint32_t boundary_idx,uint8_t flags);
AsterStatus view_apply_dirty_boundaries(AsterView *,bool *handled);
#if SVG_ENABLE
void view_svg_remap_nodes(AsterView *,uint32_t pos,int32_t delta);
void view_svg_unlink_range(AsterView *,uint32_t first,uint32_t end);
void view_svg_remove_range(AsterView *,uint32_t first,uint32_t end);
bool view_svg_has_color_motion(const AsterView *);
bool view_svg_subtree_drawn(const AsterView *,uint32_t first,uint32_t end);
#endif
void view_tree_change(void *,AsterNode *parent,AsterNode *child,bool inserted,bool connected);
AsterStatus view_apply_tree_ops(AsterView *,uint64_t now,bool *handled);
bool view_hidden_became_visible(const AsterView *);
uint32_t view_hidden_abs_container(const AsterView *,AsterNode *);
bool view_position_value(const AsterView *,uint32_t,CssProperty,double *);
void view_bounds_add(ViewNode *,AsterRect);
void view_layout_clear(AsterView *,uint32_t root);
void view_layout_clear_self(AsterView *,uint32_t index);
typedef struct {
    double width,height; /* Content sizes; NAN keeps the normal sizing rules. */
    bool formatting_context,shrink_width,height_definite,measure_height,intrinsic_width;
} ViewOverride;
static inline uint8_t view_override_flags(const ViewOverride *ov)
{
    if(!ov)return 0;
    return (uint8_t)(1u | (ov->formatting_context?2u:0u) | (ov->height_definite?4u:0u) |
                     (ov->shrink_width?8u:0u) | (ov->measure_height?16u:0u) | (ov->intrinsic_width?32u:0u));
}
void view_image_changed(void *,AsterNode *);
AsterStatus view_image_intrinsics(AsterView *,ViewNode *);
AsterStatus view_image_layout(AsterView *,ViewNode *,double,double,const ViewOverride *,bool normal_block);
AsterStatus view_layout_box(AsterView *,uint32_t,double containing_width,double containing_height,const ViewOverride *,unsigned depth);
bool view_floats(const AsterView *,uint32_t);
bool view_text_style_stable(AsterView *);
bool view_commit_text_style(AsterView *);
AsterStatus view_frame_styles(AsterView *);
void view_range_draws_clear(AsterView *);
void view_range_mark(AsterView *,uint32_t);
AsterStatus view_range_refresh(AsterView *);
void view_damage_full(AsterView *);
void view_damage_pixel_rect(AsterView *,AsterPixelRect);
bool view_node_screen_rect(const AsterView *,uint32_t,AsterPixelRect *);
void view_tree_clear_preserve_damage(AsterView *);
void view_effect_bounds(AsterView *,uint32_t,AsterRect);
bool view_effects_intersect_damage(const AsterView *);
void view_damage_reason(AsterView *,const char *);
void view_repaint_full(AsterView *);
void view_damage_scroll(AsterView *,uint32_t);
void view_damage_node(AsterView *,const AsterNode *);
bool view_has_retained_target(const AsterView *);
void view_damage_visible_bounds(AsterView *,uint32_t,AsterRect);
void view_damage_paragraph(AsterView *,const ViewParagraph *);
bool view_motion_context(void *,AsterNode *,unsigned pseudo,bool transform_changed);
void view_damage_style(void *,AsterNode *,unsigned pseudo,unsigned scope);
void view_damage_box(AsterView *,uint32_t index);
void view_range_change(void *,AsterNode *);
void view_control_value_change(void *,AsterNode *);
void view_content_change(void *,AsterNode *,bool);
void view_changes_clear(AsterView *);
AsterStatus view_update_content(AsterView *,uint64_t now,bool *handled);
AsterStatus view_motion_reflow(AsterView *,bool *reflowed,uint32_t out_boundaries[16],unsigned *out_count);
AsterStatus view_flex_layout(AsterView *,uint32_t,double containing_height,bool fixed_height,bool measure_height,bool intrinsic_width,unsigned depth);
#endif
