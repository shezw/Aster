/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SCRIPT_INTERNAL_H
#define ASTER_SCRIPT_INTERNAL_H
#include "aster/script.h"
#include "dom_internal.h"
#include "quickjs.h"
#include "../canvas/paint.h"
struct DomClipboardWrite;
int script_editor_commands_init(AsterScript *);
bool script_is_transfer(JSValueConst);
JSValue script_new_transfer(JSContext *);
JSValue script_new_transfer_text(JSContext *,const char *text,size_t length,bool read_only);
AsterStatus script_finish_transfer(AsterScript *,JSValueConst,struct DomClipboardWrite *,bool);
AsterStatus script_clipboard_event_finish(AsterScript *,JSValueConst,struct DomClipboardWrite *,bool);
JSValue script_eval_builtin(JSContext *, const unsigned char *, size_t);
JSValue script_storage_access(JSContext *,JSValueConst,int,JSValueConst *);
AsterStatus script_evaluate_classic(AsterScript *, const char *, size_t, const char *, AsterScriptBytecode,bool muted,uint32_t line,uint32_t column);
JSValue script_canvas_draw_image(JSContext *,AsterNode *,int,JSValueConst *);
JSValue script_canvas_text_state(JSContext *,AsterNode *,int,JSValueConst *);
JSValue script_canvas_text(JSContext *,AsterNode *,int,int,JSValueConst *);
typedef struct ScriptNode ScriptNode;
typedef struct ScriptRegistration ScriptRegistration;
typedef struct ScriptPendingObserver ScriptPendingObserver;
typedef struct ScriptTimer ScriptTimer;
typedef struct ScriptFrame ScriptFrame;
typedef struct ScriptSource ScriptSource;
typedef struct ScriptPromise ScriptPromise;
typedef struct ScriptRejection ScriptRejection;
typedef struct ScriptModule ScriptModule;
typedef struct ScriptModuleGraph ScriptModuleGraph;
typedef struct ScriptScrollRequest ScriptScrollRequest;
typedef struct ScriptControlEvent ScriptControlEvent;
enum { SCRIPT_NODE_EDGES=10,
#if SVG_ENABLE
    SCRIPT_SVG_GRAPHICS=25, SCRIPT_SVG_GEOMETRY=26, SCRIPT_SVG_ROOT=27, SCRIPT_CANVAS=28,
#else
    SCRIPT_CANVAS=25,
#endif
    SCRIPT_PROGRESS, SCRIPT_IFRAME, SCRIPT_DIALOG, SCRIPT_BODY, SCRIPT_FRAMESET, SCRIPT_UNKNOWN, SCRIPT_LINK, SCRIPT_ANCHOR, SCRIPT_AREA, SCRIPT_BASE, SCRIPT_FIELDSET, SCRIPT_EMBED, SCRIPT_OBJECT, SCRIPT_SHADOW_ROOT, SCRIPT_SLOT, SCRIPT_SCRIPT, SCRIPT_META, SCRIPT_STYLE, SCRIPT_HEADING, SCRIPT_LI, SCRIPT_OUTPUT, SCRIPT_BR, SCRIPT_PICTURE, SCRIPT_SOURCE, SCRIPT_MEDIA, SCRIPT_AUDIO, SCRIPT_VIDEO, SCRIPT_TRACK, SCRIPT_DETAILS, SCRIPT_DIV,
    SCRIPT_HTML, SCRIPT_HEAD, SCRIPT_TITLE, SCRIPT_SPAN, SCRIPT_PARAGRAPH, SCRIPT_PRE, SCRIPT_ULIST, SCRIPT_OLIST, SCRIPT_DLIST, SCRIPT_HR, SCRIPT_QUOTE, SCRIPT_TIME, SCRIPT_DATA, SCRIPT_MOD, SCRIPT_METER, SCRIPT_MENU, SCRIPT_DATALIST, SCRIPT_LEGEND, SCRIPT_TABLE, SCRIPT_TABLE_SECTION, SCRIPT_TABLE_ROW, SCRIPT_TABLE_CELL, SCRIPT_TABLE_CAPTION, SCRIPT_TABLE_COL, SCRIPT_MAP,
    SCRIPT_PROTOTYPES
};
#if SVG_ENABLE
unsigned script_svg_prototype(const AsterNode *);
int script_svg_init(AsterScript *);
#endif
struct ScriptNode {
    AsterScript *script;
    AsterNode *node;
    ScriptNode *prev, *next, *pending_next;
    ScriptRegistration *observers;
    struct ResizeWatch *resize_watches;
    struct IntersectionWatch *intersection_watches;
    struct CustomState *custom;
    bool exposed;
    uint8_t control_guard;
    JSValue weak, hold, activity, edges[SCRIPT_NODE_EDGES], listeners, state, style, class_list, attrs, dataset, child_nodes, children;
};
struct AsterScript {
    AsterDocument *document;
    Aster *owner;
    JSRuntime *runtime;
    JSContext *context;
    AsterScriptConfig config;
    AsterNode *checking_ordinary;
    ScriptNode *nodes, *nodes_tail, *pending, *pending_tail;
    struct PlaybackTask *playback_tasks, *playback_tail;
    struct TrackTask *track_tasks;
    size_t playback_delays;
    ScriptTimer *timers;
    struct ScriptWebMotion *web_motions;
    struct ScriptWebNotification *web_notice,*web_notice_tail;
    JSValue web_notify;
    uint64_t web_timeline_time;
    ScriptFrame *frames,*frames_tail,*frame_batch;
    struct ResizeState *resize;
    struct IntersectionState *intersection;
    JSValue font_set,font_ready,font_resolve,font_prototype;
    struct ScriptFontFace *font_faces;
    uint64_t font_promise_epoch,font_layout_epoch;
    bool font_layout_seen;
    uint32_t next_frame;
    bool frame_dispatching,resize_wait_frame,ran_frame_callbacks;
    ScriptSource *deferred, *deferred_tail, *async_scripts,*blocking_scripts,*ordered,*ordered_tail;
    uint64_t load_task;
    ScriptPromise *promises;
    ScriptRejection *rejections,*rejections_tail;
    struct RejectionTask *rejection_tasks;
    ScriptModuleGraph *module_graph;
    struct ScriptMapEntry *import_map,*resolved_specifiers;
    bool has_import_integrity;
    struct ScriptBlobUrl *blob_urls;
    size_t blob_url_count;
    uint64_t blob_serial;
    struct ScriptWidget *widgets,*widgets_ready,*widgets_tail;
    bool waiting_dialog;
    JSValue ui_api;
    uint32_t widget_serial;
    ScriptScrollRequest *scroll_requests,*scroll_ready,*scroll_ready_tail;
    bool settling_scroll;
    ScriptControlEvent *control_events;
    void *emb_binding,*network_binding,*media_binding;
#if ASTER_RTC_ENABLE
    void *rtc_binding;
#endif
#if ASTER_ENABLE_3D
    void *webgl_binding,*webgpu_binding,*canvas_export_binding;
#endif
    struct ScriptCrypto *crypto_state;
    struct Playback *playback_nodes;
    uint64_t playback_listener_id;
#ifdef ASTER_INDEXED_DB
    struct ScriptIdb *idb;
#endif
    AsterStatus control_error;
    JSValue crypto,crypto_prototype;
    JSValue navigator_plugins,navigator_mime_types;
    JSValue html_constructor,helpers,location_get,location_set,navigator,navigator_languages,screen,visual_viewport;
    JSValue history_state, selection_object, selection_range;
    JSValue nodelist_proto, htmlcoll_proto, radio_proto, form_controls_proto, options_coll_proto, options_write_fn;
    uint64_t history_revision;
    struct ScriptMediaQuery *media_list;
    uint64_t media_generation, media_serial;
    JSValue media_notify;
    JSValue prototypes[SCRIPT_PROTOTYPES];
    JSClassID node_class,exotic_node_class,observer_class;
    ScriptPendingObserver *observer_head,*observer_tail;
    struct ScriptPendingSlot *slot_head,*slot_tail;
    size_t registrations;
    struct CustomDefinition *definitions;
    struct CustomPromise *custom_promises;
    struct CustomTarget *custom_head,*custom_tail;
    struct CustomTarget *custom_backup,*custom_backup_tail;
    bool defining_element,custom_oom,custom_job;
    unsigned custom_parser_depth;
    uint64_t observer_serial;
    bool observer_job,observer_oom;
    JSAtom click_atom,load_atom;
    JSAtom atom_length,atom_flags,atom_callback,atom_handle_event,atom_window_records;
    JSAtom atom_activation,atom_begin,atom_finish,atom_event_prototypes;
    AsterHTMLParser *parser;
    uint64_t deadline, enter_now;
    uint64_t checkpoint_elapsed_ns;
    uint64_t time_origin;
    int64_t wall_time_origin_ms;
    struct ScriptTimingEntry *first_timing,*last_timing,*pending_resource,*last_pending_resource;
    JSValue resource_prototype,resource_buffer_event,navigation_prototype;
    struct ScriptTimingEntry *navigation_entry;
    struct PerformanceWatch *first_performance_watch,*last_performance_watch;
    AsterDeferred performance_delivery;
    uint64_t dropped_resources;
    uint32_t resource_count,resource_capacity;
    size_t pending_resource_count;
    uint64_t resource_buffer_timer;
    AsterDeferred resource_buffer_fallback;
    bool resource_event_pending;
    uint32_t next_timer, timer_nesting;
    size_t gc_nodes;
    size_t qjs_alloc_since_gc;
#if ASTER_DESKTOP_ENABLE && !MCU_OPTIMIZE
    AsterScriptLimits limits;
#endif
    uint64_t collected_revision;
    unsigned executing;
    AsterStatus native_event_status;
    JSValue current_window_event; /* Borrowed from the synchronously active listener. */
    bool reporting_error, synchronizing, closing, document_finished, rejection_lost, interrupted, interrupt_logged;
    bool checkpoint_pending, checkpoint_failed;
    bool parsing_finished,draining_scripts,loading_progress,draining_ordered,executing_async;
    uint32_t lazy_builtins,lazy_loading;
    bool hotpath_enabled;
    AsterHotpathStats hotpath;
    struct AsterSlotRuntime *slot;
    /* Unthrottled MessagePort/BroadcastChannel macrotasks & C11 idle queue. */
    struct ScriptPortTask *port_tasks, *port_tasks_tail;
    AsterDeferred port_deferred;
    struct ScriptIdleTask *idle_tasks, *idle_tasks_tail;
    uint32_t next_idle_id, active_idle_token;
    uint64_t active_idle_deadline_ns;
    bool in_idle_callback;
    /* Yieldable script queue continuation & deferred post-microtask load event. */
    ScriptSource *pending_script_finish;
    bool pending_script_failed;
    AsterDeferred loading_resume;
#if ENABLE_IFRAME
    bool shared_runtime;
    AsterScript *rt_owner;
    AsterScript *rt_active;
    AsterScript *prev_rt_active;
    JSValue iframe_handles;
    JSValue iframe_dispatch_msg;
    JSValue iframe_wrap_xorigin;
    struct ScriptPostMsg *post_msgs, *post_msgs_tail;
    AsterDeferred post_msg_defer;
#endif
};
static inline int script_ensure_class(JSRuntime *rt, JSClassID id, const JSClassDef *def)
{ return JS_IsRegisteredClass(rt, id) ? 0 : JS_NewClass(rt, id, def); }
#define SCRIPT_IDL_METHOD(name, arity, fn) \
    { name, JS_PROP_C_W_E, JS_DEF_CFUNC, 0, .u.func = { arity, JS_CFUNC_generic, { .generic = fn } } }
#define SCRIPT_IDL_METHOD_MAGIC(name, arity, fn, magic) \
    { name, JS_PROP_C_W_E, JS_DEF_CFUNC, magic, .u.func = { arity, JS_CFUNC_generic_magic, { .generic_magic = fn } } }
#define SCRIPT_IDL_GETTER(name, get_fn) \
    { name, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = { .get.getter = get_fn, .set.setter = NULL } }
#define SCRIPT_IDL_GETSET(name, get_fn, set_fn) \
    { name, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET, 0, .u.getset = { .get.getter = get_fn, .set.setter = set_fn } }
#define SCRIPT_IDL_GETTER_MAGIC(name, get_fn, magic) \
    { name, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, magic, .u.getset = { .get.getter_magic = get_fn, .set.setter_magic = NULL } }
#define SCRIPT_IDL_GETSET_MAGIC(name, get_fn, set_fn, magic) \
    { name, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE, JS_DEF_CGETSET_MAGIC, magic, .u.getset = { .get.getter_magic = get_fn, .set.setter_magic = set_fn } }
JSValue script_create_options_collection(AsterScript *, JSValueConst select_obj, bool all_options);
JSValue script_options_collection_root(JSContext *, JSValueConst self);
#if ENABLE_IFRAME
AsterStatus script_create_with_runtime(AsterDocument *, const AsterScriptConfig *, JSRuntime *shared_rt, AsterScript **out);
void script_detach_all_wrappers(AsterScript *);
void script_iframe_install_hooks(AsterScript *);
void script_iframe_destroy_state(AsterScript *);
JSValue script_iframe_bridge(JSContext *, JSValueConst, int, JSValueConst *);
JSValue script_iframe_content_window(AsterScript *, AsterNode *);
JSValue script_iframe_content_document(AsterScript *, AsterNode *);
int script_iframe_dom_init(AsterScript *);
#endif
JSValue script_wrap(AsterScript *, AsterNode *);
JSValue script_wrap_pending(AsterScript *,AsterNode *);
int script_node_mutations_init(AsterScript *);
JSValue script_custom_api(JSContext *,JSValueConst,int,JSValueConst *);
JSValue script_html_constructor(JSContext *,JSValueConst,int,JSValueConst *);
bool script_custom_shadow_disabled(AsterScript *,AsterNode *);
void script_custom_flush(AsterScript *);
void script_custom_close(AsterScript *);
void script_custom_node_free(ScriptNode *);
void script_custom_node_mark(JSRuntime *,ScriptNode *,JS_MarkFunc *);
JSValue script_custom_create(AsterScript *,AsterDocument *,const char *,const char *);
void script_custom_candidates(AsterScript *,AsterNode *);
JSValue script_observer_bindings(AsterScript *);
void script_observer_node_free(ScriptNode *);
void script_observer_node_mark(JSRuntime *,ScriptNode *,JS_MarkFunc *);
void script_observers_close(AsterScript *);
int script_face_api(AsterScript *,JSValue);
void script_faces_close(AsterScript *);
int script_font_set_init(AsterScript *);
bool script_font_set_due(const AsterScript *);
void script_font_set_close(AsterScript *);
AsterStatus script_fonts_after_layout(AsterScript *);
int script_intersection_init(AsterScript *);
void script_intersection_close(AsterScript *);
void script_intersection_node_free(ScriptNode *);
void script_intersection_node_mark(JSRuntime *,ScriptNode *,JS_MarkFunc *);
bool script_intersection_due(AsterScript *);
AsterStatus script_intersection_update(AsterScript *);
int script_resize_init(AsterScript *);
void script_resize_close(AsterScript *);
void script_resize_node_free(ScriptNode *);
void script_resize_node_mark(JSRuntime *,ScriptNode *,JS_MarkFunc *);
AsterStatus script_resize_deliver(AsterScript *,size_t *,bool *);
uint64_t script_resize_delay(AsterScript *);
AsterStatus script_drain_jobs(AsterScript *);
AsterStatus script_checkpoint_turn(AsterScript *);
AsterStatus script_idle_pump(void *, size_t *, uint64_t, bool);
uint64_t script_idle_delay(void *, bool *);
JSValue script_task_bridge(JSContext *, JSValueConst, int, JSValueConst *);
AsterStatus script_sync(AsterScript *);
void script_binding_changed(void *);
void script_safepoint(AsterScript *);
enum { COLLECTION_FORMS=6, COLLECTION_CONTROLS, COLLECTION_GROUP, COLLECTION_FORM_IMAGES, COLLECTION_DOCUMENT_NAMES, COLLECTION_BY_NAME,
       COLLECTION_IMAGES, COLLECTION_EMBEDS, COLLECTION_LINKS, COLLECTION_SCRIPTS, COLLECTION_BY_NS };
int script_named_get(JSContext *,AsterNode *,JSValueConst,JSAtom,JSPropertyDescriptor *);
int script_named_keys(JSContext *,AsterNode *,JSValueConst,JSPropertyEnum **,uint32_t *);
JSValue script_named_list(AsterScript *,AsterNode *,int,JSValueConst,int64_t,JSValueConst);
void script_node_class(AsterScript *, JSClassDef *);
void script_exotic_node_class(AsterScript *, JSClassDef *);
int script_dom_init(AsterScript *);
AsterStatus script_scalar_string(Aster *,AsterStringView *,HtmlBuffer *);
int script_link_init(AsterScript *,JSValueConst global);
int script_image_init(AsterScript *);
ScriptNode *script_playback_node(AsterScript *);
void script_playback_free(JSRuntime *,ScriptNode *);
void script_playback_mark(JSRuntime *,ScriptNode *,JS_MarkFunc *);
void script_playback_change(void *,AsterNode *,AsterNode *,bool);
void script_playback_close(AsterScript *);
int script_playback_init(AsterScript *);
int script_media_apis_init(AsterScript *);
void script_media_apis_destroy(AsterScript *);
const char *script_media_stream_uri(AsterScript *,JSValueConst,bool *out_is_video);
JSValue script_media_create_track(AsterScript *,const char *track_id,const char *stream_id,
                                  const char *kind,const char *label,const char *uri,
                                  uint32_t width,uint32_t height);
JSValue script_media_create_stream(AsterScript *,const char *stream_id,const char *uri,
                                   bool has_video,bool has_audio);
bool script_media_stream_add_track_js(AsterScript *,JSValueConst stream_obj,JSValueConst track_obj);
bool script_media_track_info(AsterScript *,JSValueConst track_obj,
                             const char **out_id,const char **out_stream_id,const char **out_kind);
#if ASTER_RTC_ENABLE
int script_rtc_init(AsterScript *);
void script_rtc_destroy(AsterScript *);
#endif
JSValue *script_text_track_slot(ScriptNode *);
typedef struct {ScriptNode binding; JSValue track;} ScriptTrackElement;
int script_tracks_init(AsterScript *);
void script_tracks_close(AsterScript *);
void script_track_membership(void *,AsterNode *,AsterNode *,bool);
JSValue script_track_records(JSContext *,JSValueConst,int,JSValueConst *);
int script_index_atom(JSContext *,JSAtom,uint32_t *);
JSValue script_media_url(JSContext *,AsterNode *,AsterStringView,bool,bool);
int script_canvas_init(AsterScript *,JSValueConst);
typedef struct CanvasPath CanvasPath;
typedef struct CanvasPaint CanvasPaint;
int script_canvas_paths_register(AsterScript *,JSValueConst global);
int script_canvas_round_rect(JSContext *,CanvasPath *,CanvasPaint *,int,JSValueConst *);
int script_canvas_gradients_register(AsterScript *,JSValueConst global);
JSValue script_canvas_gradient_new(JSContext *,bool radial,const double coords[6]);
int script_canvas_patterns_register(AsterScript *,JSValueConst global);
JSValue script_canvas_pattern_new(JSContext *,AsterNode *canvas,JSValueConst image,JSValueConst repetition);
CanvasPattern *script_canvas_pattern(JSValueConst);
JSValue script_canvas_identity(JSContext *,AsterNode *,JSValueConst);
CanvasGradient *script_canvas_gradient(JSValueConst);
AsterStatus script_canvas_color(JSContext *,JSValueConst,CanvasColor *,bool *);
AsterStatus script_canvas_color_str(Aster *,const char *,size_t,CanvasColor *,bool *);
CanvasPath *script_canvas_path(JSContext *,JSValueConst);
CanvasPath *script_canvas_path_opt(JSValueConst);
JSValue script_canvas_path_build(JSContext *,CanvasPath *,CanvasPaint *,int,JSValueConst *);
void script_release_activity(AsterScript *);
AsterStatus script_loading_checkpoint(AsterScript *);
AsterStatus script_namespace_init(AsterScript *);
int script_frames_init(AsterScript *);
int script_fps_init(AsterScript *,JSValueConst root);
void script_frames_destroy(AsterScript *);
AsterStatus script_frame_pump(void *,unsigned,size_t *,bool *);
uint64_t script_frame_delay(void *);
uint32_t script_frame_activity(const void *);
int script_tasks_init(AsterScript *);
void script_tasks_destroy(AsterScript *);
double script_performance_now(AsterScript *);
JSValue script_timing_bindings(AsterScript *);
void script_record_resource(void *,const char *,const char *,const ResourceTiming *);
void script_record_navigation(void *,const char *,const ResourceTiming *,unsigned);
typedef enum {NAV_INTERACTIVE,NAV_DCL_START,NAV_DCL_END,NAV_COMPLETE,NAV_LOAD_START,NAV_LOAD_END} ScriptNavigationPhase;
void script_navigation_phase(AsterScript *,ScriptNavigationPhase);
void script_timing_clear(AsterScript *);
enum {
    SCRIPT_LAZY_ABORT          = 1u << 0,
    SCRIPT_LAZY_STYLESHEETS    = 1u << 1,
    SCRIPT_LAZY_WEB_ANIMATIONS = 1u << 2,
    SCRIPT_LAZY_FONT_SET       = 1u << 3,
    SCRIPT_LAZY_IDB            = 1u << 4,
    SCRIPT_LAZY_NETWORK        = 1u << 5,
    SCRIPT_LAZY_WEBRTC         = 1u << 6,
    SCRIPT_LAZY_INTL           = 1u << 7
};
int script_lazy_builtins_init(AsterScript *);
int script_ensure_lazy_builtin(AsterScript *,uint32_t bit);
JSValue script_node_state_fn(JSContext *);
JSValue script_cssom_rule_style_fn(JSContext *);
int script_abort_materialize(AsterScript *);
int script_stylesheets_materialize(AsterScript *);
int script_web_animations_materialize(AsterScript *);
int script_font_set_materialize(AsterScript *);
int script_network_materialize(AsterScript *);
#ifdef ASTER_INDEXED_DB
int script_idb_materialize(AsterScript *);
#endif
#if ASTER_RTC_ENABLE
int script_rtc_materialize(AsterScript *);
#endif
int script_web_init(AsterScript *);
int script_motion_functions(AsterScript *,JSValue *,JSValue *);
AsterStatus script_motion_objects(AsterScript *,AsterNode *,bool,int,JSValue,uint32_t);
AsterStatus script_motion_events(AsterScript *,size_t *,bool *);
uint64_t script_motion_delay(AsterScript *);
void script_motion_destroy(AsterScript *);
int script_web_animations_init(AsterScript *);
void script_content_attribute(void *,struct AsterNode *,const char *,const char *,size_t);
int script_network_init(AsterScript *);
void script_network_checkpoint(AsterScript *);
void script_network_destroy(AsterScript *);
#if EMB_ENABLE
int script_emb_init(AsterScript *);
void script_emb_destroy(AsterScript *);
#endif
int script_input_init(AsterScript *);
JSValue script_event_bindings(AsterScript *);
typedef struct ScriptUIData ScriptUIData;
void script_ui_data_free(JSRuntime *,ScriptUIData *);
JSValue *script_ui_related(ScriptUIData *,int mask);
bool script_mouse_point(JSContext *,JSValueConst,double *,double *);
void script_ui_reset_offset(ScriptUIData *);
AsterNode *script_event_dispatch_target(JSContext *,JSValueConst);
void script_ui_data_mark(JSRuntime *,ScriptUIData *,JS_MarkFunc *);
ScriptUIData *script_event_ui(JSContext *,JSValueConst,int);
JSValue script_create_event(JSContext *,JSValueConst,JSAtom,double,bool,bool,bool,ScriptUIData *,int);
int script_ui_bindings(JSContext *,JSValueConst);
JSValue script_ui_from_init(JSContext *,JSValueConst new_target,int kind,int argc,JSValueConst *argv);
int script_ui_install_proto(JSContext *,JSValueConst proto,int kind);
bool script_ui_check_kind(JSContext *,JSValueConst self,int kind);
JSValue script_ui_modifier_state(JSContext *,JSValueConst self,int kind,JSValueConst key);
bool script_is_mouse_event(JSContext *,JSValueConst event);
JSValue script_event_new(AsterScript *,const char *,const DomUIEvent *,ScriptUIData *,int);
JSValue script_new_error_event(AsterScript *,JSValueConst,JSValueConst,JSValueConst,uint32_t,uint32_t);
JSValue script_call_error_handler(JSContext *,int,ScriptUIData *,JSValueConst,JSValueConst,JSValueConst);
JSValue script_report_handler_error(JSContext *,JSValueConst,int,JSValueConst *);
JSValue script_window_report_error(JSContext *,JSValueConst,int,JSValueConst *);
void script_report_uncaught(AsterScript *,const char *source,bool muted);
JSValue script_new_rejection_event(AsterScript *,JSValueConst promise,bool handled);
JSValue script_new_ui_event(AsterScript *,const char *,const DomUIEvent *);
JSValue script_dispatch_window_load(AsterScript *,JSValueConst window,JSValueConst event);
JSValue script_dispatch(AsterScript *,JSValueConst,JSValueConst,bool,bool);
bool script_event_stopped(JSValueConst event);
int script_controls_init(AsterScript *, JSValueConst node_state);
int script_select_init(AsterScript *,JSValueConst);
int script_attributes_init(AsterScript *,JSValueConst);
int script_dataset_init(AsterScript *);
int script_widgets_init(AsterScript *);
void script_widgets_destroy(AsterScript *);
AsterStatus script_widgets_checkpoint(AsterScript *);
int script_slot_init(AsterScript *);
void script_slot_destroy(AsterScript *);
bool script_slot_dispatch_ui_event(AsterScript *,AsterNode *,const char *,const DomUIEvent *,bool *);
int script_document_address_init(AsterScript *);
bool script_window_receiver(JSContext *,JSValueConst);
int script_encoding_init(JSContext *);
int script_base64_init(JSContext *);
JSValue script_base64_encode_bytes(JSContext *, const uint8_t *data, size_t len);
#if ASTER_SYSTEM_INTL
int script_intl_context_init(JSContext *, const char *preferred);
#endif
AsterStatus script_secure_context(void *script,bool secure);
int script_crypto_init(AsterScript *);
AsterStatus script_crypto_secure_context(AsterScript *,bool secure);
void script_crypto_destroy(AsterScript *);
bool script_crypto_has_pending(const AsterScript *);
size_t script_crypto_layout_check(size_t *history_offset);
int script_window_init(AsterScript *);
int script_navigator_plugins_init(AsterScript *);
JSValue script_navigator_collection(AsterScript *,bool plugins);
#ifdef ASTER_INDEXED_DB
int script_idb_init(AsterScript *);
void script_idb_destroy(AsterScript *);
void script_idb_checkpoint(AsterScript *);
#else
#define script_idb_init(s) 0
#define script_idb_destroy(s) ((void)0)
#define script_idb_checkpoint(s) ((void)0)
#endif
int script_dialog_init(AsterScript *);
AsterStatus script_toggle_or_close_task(AsterNode *,bool,bool);
int script_shadow_init(AsterScript *);
int script_tree_walker_init(AsterScript *,JSValueConst global);
int script_node_iterator_init(AsterScript *,JSValueConst global);
int script_node_filter(JSContext *,AsterNode *,uint32_t,JSValueConst,bool *active,JSValue *candidate);
struct DomLiveRange *script_live_range(JSContext *,JSValueConst);
int script_live_ranges_init(AsterScript *);
void script_selection_changed(AsterDocument *);
void script_selection_close(AsterScript *);
JSValue script_history_state(AsterScript *);
JSValue script_history_access(JSContext *,JSValueConst,int,JSValueConst *);
int script_media_init(AsterScript *);
JSValue script_media_access(JSContext *,JSValueConst,int,JSValueConst *);
AsterStatus script_media_tick(AsterScript *);
void script_media_close(AsterScript *);
int script_url_init(AsterScript *);
void script_blob_urls_destroy(AsterScript *);
AsterStatus script_blob_url_lookup(AsterScript *,const char *url,const unsigned char **data,size_t *length,AsterStringView *type);
JSValue script_blob_url_register(JSContext *,JSValueConst,int,JSValueConst *);
JSValue script_blob_url_revoke(JSContext *,JSValueConst,int,JSValueConst *);
JSValue script_blob_url_read(JSContext *,JSValueConst,int,JSValueConst *);
extern JSClassExoticMethods script_node_exotic;
void script_control_selection(AsterNode *,bool);
void script_controls_destroy(AsterScript *);
AsterStatus script_ui_event(void *,AsterNode *,const char *,const DomUIEvent *,bool *);
int script_stylesheets_init(AsterScript *,JSValueConst,JSValueConst);
int script_cssom_init(AsterScript *,JSValueConst node_state);
int script_caret_init(AsterScript *);
int script_geometry_init(AsterScript *);
JSValue script_new_dom_rect(JSContext *, double x, double y, double w, double h);
JSValue script_new_dom_rect_ro(JSContext *, double x, double y, double w, double h);
JSValue script_new_dom_point_from_init(JSContext *, JSValueConst init);
int script_matrix_init(AsterScript *);
int script_matrix_dictionary(JSContext *, JSValueConst val, bool validate, double out[6]);
int script_freeze_object(JSContext *, JSValueConst obj);
void script_iterator_close_on_exception(JSContext *, JSValueConst iter);
JSValue script_scroll(AsterScript *,AsterDocument *,AsterNode *,double,double,unsigned,const DomScrollIntoOptions *,JSValueConst resolve);
AsterStatus script_scroll_checkpoint(AsterScript *);
void script_scroll_destroy(AsterScript *);
AsterStatus script_window_load(AsterScript *);
AsterStatus script_visual_event(void *,const char *);
AsterStatus script_native_event(void *,AsterNode *,const char *,bool);
#if XML_ENABLE
int script_xml_init(AsterScript *);
JSValue script_xml_factory(AsterScript *,AsterDocument *,int,JSValueConst *,bool);
#endif
int script_documents_init(AsterScript *,JSValueConst node_state);
void script_collect_documents(AsterScript *,bool teardown);
void script_modules_init(AsterScript *);
AsterStatus script_import_url(AsterScript *,const char *,AsterStringView,HtmlBuffer *);
AsterStatus script_register_import_map(AsterScript *,const char *,const HtmlBuffer *);
AsterStatus script_module_integrity(AsterScript *,const char *,HtmlBuffer *);
AsterStatus script_verify_integrity(AsterStringView,const unsigned char *,size_t);
typedef struct {
    AsterStringView integrity; /* NULL data lets the module map supply integrity metadata. */
    AsterReferrerPolicy referrer_policy;
    bool credentials,preload;
} ScriptModuleFetch;
AsterStatus script_module_prepare_element(AsterScript *,const char *,const char *,size_t,bool,ScriptModuleFetch,ScriptModule **);
void script_module_release(ScriptModule *); /* Release a record returned by module preparation. */
AsterStatus script_module_link_event(AsterScript *,AsterNode *,ScriptModule *);
void script_import_map_destroy(AsterScript *);
int script_module_meta(AsterScript *,JSValueConst,const char *);
int script_track_module(AsterScript *, JSValueConst);
bool script_modules_checkpoint(AsterScript *);
void script_modules_destroy(AsterScript *);
void script_module_graph_init(AsterScript *);
void script_module_graph_destroy(AsterScript *);
void script_module_graph_cancel(AsterScript *);
typedef enum { SCRIPT_MODULE_JS = 0, SCRIPT_MODULE_JSON = 1 } ScriptModuleType;
const char *script_module_base(AsterScript *,const char *);
JSModuleDef *script_module_cached(AsterScript *,const char *);
JSModuleDef *script_module_cached_typed(AsterScript *,const char *,ScriptModuleType);
int script_parse_module_type(JSContext *,JSValueConst attributes);
AsterStatus script_module_prepare(AsterScript *,const char *,const char *,size_t,bool,ScriptModule **);
AsterStatus script_module_status(ScriptModule *,bool *);
const char *script_module_failed_resource(ScriptModule *);
JSValue script_module_evaluate(ScriptModule *);
AsterStatus script_module_submit(AsterScript *,const char *,const char *,size_t);
void script_loading_init(AsterScript *);
void script_loading_destroy(AsterScript *);
AsterStatus script_element_url(AsterScript *,const char *base,const char *base_override,AsterStringView,HtmlBuffer *);
AsterStatus script_module_url(AsterScript *,const char *base,const char *request,HtmlBuffer *);
bool script_javascript_mime(AsterStringView);
bool script_json_mime(AsterStringView);
void script_enter(AsterScript *);
void script_leave(AsterScript *);
void script_report_exception(AsterScript *);
void script_log(AsterScript *, bool error, const char *, size_t);
AsterStatus script_parse_fragment(AsterNode *,const char *,size_t,bool runnable_scripts,AsterNode **);
JSValue script_status(JSContext *, AsterStatus);
JSValue script_dom_error(JSContext *, const char *, const char *);
JSValue script_collection(JSContext *, JSValueConst, int, JSValueConst *);
JSValue script_nodelist_snapshot(JSContext *, JSValue *, uint32_t);
AsterNode *script_node(JSContext *, JSValueConst);
static inline AsterScript *script_context(JSContext *ctx) { return JS_GetContextOpaque(ctx); }
static inline ScriptNode *script_binding(AsterScript *s, JSValueConst val)
{
    if (!s) return NULL;
    ScriptNode *b = JS_GetOpaque(val, s->node_class);
    return b ? b : JS_GetOpaque(val, s->exotic_node_class);
}
static inline ScriptNode *script_binding2(JSContext *ctx, JSValueConst val)
{
    AsterScript *s = script_context(ctx);
    if (!s) { JS_ThrowTypeError(ctx, "Context has been detached"); return NULL; }
    ScriptNode *b = JS_GetOpaque(val, s->node_class);
    return b ? b : JS_GetOpaque2(ctx, val, s->exotic_node_class);
}
#if ASTER_INSPECTOR_ENABLE
typedef struct {
    const char *origin;
    size_t origin_len;
    size_t count;
    size_t bytes;
    size_t quota;
    bool session;
    bool mounted;
} ScriptStorageAreaInfo;
void script_storage_inspect(Aster *owner, void (*visitor)(void *, const ScriptStorageAreaInfo *), void *ctx);
#endif
#endif
