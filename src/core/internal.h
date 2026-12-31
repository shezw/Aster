/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_INTERNAL_H
#define ASTER_INTERNAL_H
#include "aster/aster.h"
#include "aster/input.h"
#include "aster/net.h"
#include <stdalign.h>
#include <string.h>
#if NET_ENABLE && HTTP_ENABLE
typedef struct WebHttpWait {
    struct WebHttpWait *previous, *next;
    void *context;
    AsterStatus (*admit)(void *);
    void (*rejected)(void *,AsterStatus);
    uint64_t deadline;
    bool queued;
} WebHttpWait;
#endif
typedef union AsterAllocation AsterAllocation;
union AsterAllocation {
    max_align_t alignment;
    struct { AsterAllocation *next, *prev; size_t size; Aster *owner; void *tag; } data;
};
typedef struct AsterTimer {
    struct AsterTimer *next;
    uint64_t id, due, interval;
    AsterTask task;
    void *context;
    bool cancelled;
} AsterTimer;
typedef struct AsterApp AsterApp;
typedef struct AsterResourceLoad AsterResourceLoad;
typedef struct AsterInputPacket AsterInputPacket;
struct CanvasRendererOps;
struct DomMutation;
struct AsterNode;
/* Embedded in a budgeted native request. Owner-thread only, zero-initialize.
 * Must remain alive until cancellation or dispatch. Dispatch unlinks before
 * invoking task, so the callback may free or requeue its own entry. */
typedef struct AsterDeferred {
    struct AsterDeferred *next;
    Aster *queued_in;
    AsterTask task;
    void *context;
} AsterDeferred;
/* Optional per-sample instrumentation, owned by the host diagnostic. */
struct AsterUpdateProbe {
    uint64_t style_ns,layout_ns,style_nodes,input_ns,binding_ns,reads,dirty_reads;
    const char *read_reason;
    unsigned scope_merges,style_resolved,unstable_paragraphs,content_full_layouts;
    unsigned intrinsic_changes,fragment_changes,local_flex_rows;
    unsigned node_growths;
    size_t node_copy_bytes;
};
typedef struct AsterLock {
    void *handle;
    AsterLockKind requested;
    AsterLockKind effective;
    bool rw_native;
} AsterLock;
typedef struct AsterTurnContext {
    size_t max_microtasks;
    size_t microtasks_run;
    size_t tasks_run;
    size_t inputs_run;
    uint64_t turn_start_ns;
    uint64_t time_budget_ns;
    uint64_t turn_deadline_ns;
    uint64_t elapsed_ns;
    uint64_t max_input_latency_ns;
    bool prioritize_input;
    bool yielded;
    bool had_exception;
} AsterTurnContext;
struct Aster {
    struct StorageArea *storage_areas;
    Aster *storage_parent;
    void (*storage_close)(Aster *);
    Aster *presentation_owner; /* Only the single-window host's nested context stack. */
    AsterConfig config;
    char user_agent[256];
    AsterMemoryStats memory;
    AsterAllocation *allocations;
    AsterTimer *timers, *executing_timer;
    AsterApp *app;
    AsterResource *resources;
    AsterResourceLoad *resource_loads;
    unsigned native_resource_handles;
#if NET_ENABLE && HTTP_ENABLE
    WebHttpWait *http_wait_head, *http_wait_tail;
    uint64_t http_wait_deadline;
#endif
    void *graphics; /* Shared backend domain; owns primary/offscreen scenes. */
    void (*graphics_close)(void *graphics);
    void *acc2d_state;
    bool (*acc2d_alloc_bitmap)(void *acc2d_state, uint32_t width, uint32_t height, uint32_t usage,
                               uint32_t **out_pixels, void **out_surface,
                               void (**out_free)(void *, void *), void **out_free_ctx,
                               void (**out_mark_dirty)(void *));
    bool (*acc2d_decode_image)(void *acc2d_state, unsigned format, const void *data, size_t size,
                               uint32_t max_dim, uint8_t orientation,
                               uint32_t **out_pixels, uint32_t *out_w, uint32_t *out_h,
                               uint32_t *out_nat_w, uint32_t *out_nat_h, bool *out_downsampled,
                               void **out_surface,
                               void (**out_free)(void *, void *), void **out_free_ctx,
                               void (**out_mark_dirty)(void *));
    const struct CanvasRendererOps *canvas_renderer;
    void *canvases;
    void (*canvases_close)(Aster *);
#if ASTER_ENABLE_3D
    void *web3d_device;
    void (*web3d_close)(Aster *);
#endif
    void *view;
    void (*view_trim)(void *);
    AsterStatus (*view_pump)(void *,unsigned phase,size_t *remaining,bool *complete);
    AsterStatus (*view_input)(void *,const AsterInput *);
    uint64_t (*view_delay)(void *);
    void *text;
    void (*text_close)(void *text);
    void *emb;
    void (*emb_close)(void *emb);
    void (*emb_pump)(void *emb);
    void *media;
    void (*media_close)(void *media);
    void (*media_pump)(void *media);
    bool (*media_pending)(void *media);
#if ASTER_RTC_ENABLE
    void *rtc;
    void (*rtc_close)(void *rtc);
    void (*rtc_pump)(void *rtc);
    bool (*rtc_pending)(void *rtc);
#endif
    void *network;
    void (*network_close)(void *network);
    bool has_udp;
    AsterUdpTransport udp;
    void *documents;
    struct DomLiveRange *live_ranges;
    struct DomNodeIterator *node_iterators;
    struct DomManualMap *manual_assignments;
    void (*signal_slot)(void *,struct AsterNode *);
    uint64_t document_revision;
    bool dom_roots_changed;
    void (*observe_mutation)(void *,const struct DomMutation *);
    void (*binding_changed)(void *binding);
    void (*track_membership)(void *,struct AsterNode *,struct AsterNode *,bool);
    void (*content_attribute)(void *,struct AsterNode *,const char *,const char *,size_t);
    uint64_t binding_visits;
    struct AsterUpdateProbe *update_probe;
    uint64_t *binding_time_ns; /* Optional test probe for native Node property writes. */
    void (*documents_close)(Aster *);
    void *script;
    void (*script_close)(void *script);
    bool (*script_regexp_guard)(void *script, bool stack);
    AsterStatus (*script_checkpoint)(void *script);
    AsterStatus (*script_frame)(void *,unsigned phase,size_t *remaining,bool *complete);
    uint64_t (*script_frame_delay)(void *);
    uint64_t render_time;
    bool render_requested;
    unsigned render_phase;
    bool rendering;
    AsterInputPacket *input_head, *input_tail;
    AsterDeferred *deferred_head, *deferred_tail;
    size_t input_count;
    AsterInputHandler input_handler;
    void *input_context;
    uint64_t next_timer_id;
    size_t callback_depth;
    AsterStatus task_error; /* First native asynchronous failure, consumed by pump. */
    unsigned char task_cursor;
    bool closed, pumping, view_turn, shutdown_complete;
    /* Shared demand-paged PBT bundle store (appended at end for ABI stability). */
    void *pbt_store;
    void (*pbt_close)(Aster *);
    bool pbt_probed;
    /* Small-object free-list slab pools (16..192 B payloads, appended for ABI stability). */
    void *slab_avail[8];
    void *slab_all;
    uint64_t pump_epoch;
    /* Synchronous fork-join parallel section state (appended for ABI stability). */
    uint32_t parallel_depth;
    /* Platform-owned locks (opaque handles stored in Aster; lock storage lives
     * in platform-selected memory such as internal shared SRAM / OS heap). */
    AsterLock alloc_lock, vendor_lock;
    uint32_t load_active, load_started, load_completed;
#if ASTER_INSPECTOR_ENABLE
    struct AsterProfRecorder *prof_recorder;
#endif
    /* Dynamic frame rate state and telemetry (appended for ABI stability). */
    AsterFpsTier fps_tier, fixed_js_fps;
    bool fixed_js_frames;
    bool view_frame_has_last, js_frame_has_last;
    bool render_visual_due, last_render_visual_due;
    uint64_t view_frame_last_ns, js_frame_last_ns;
    uint32_t (*view_activity)(const void *);
    uint32_t (*script_activity)(const void *);
    AsterFpsObserver fps_observer;
    void *fps_observer_context;
    uint64_t last_pump_ns, last_render_ns, last_present_ns, last_input_ns, frame_count;
    uint32_t last_dirty_pixels;
    /* Optional per-turn scheduling budget context (appended for ABI stability). */
    AsterTurnContext *turn_ctx;
    bool (*script_checkpoint_pending)(void *script);
    AsterTimer *timers_tail;
    uint8_t input_streak;
    uint64_t last_input_dispatch_latency_ns;
    AsterStatus (*script_idle)(void *script, size_t *remaining, uint64_t idle_deadline_ns, bool timed_out_only);
    uint64_t (*script_idle_delay)(void *script, bool *has_timed_out);
#if ENABLE_IFRAME
    void *iframe_doc;
    void (*iframe_close)(void *doc);
    AsterStatus (*iframe_pump)(void *doc, size_t max_tasks);
    uint64_t (*iframe_delay)(void *doc);
    uint32_t (*iframe_activity)(const void *doc);
#endif
};
enum { ASTER_FRAME_EVENTS, ASTER_FRAME_CALLBACKS, ASTER_FRAME_LAYOUT, ASTER_FRAME_RESIZE };
/* Render operations share a frozen snapshot; performance.now/timers use the
 * actual monotonic clock, even when a quota splits a render across pumps. */
uint64_t aster_render_now_ns(const Aster *);
uint64_t aster_view_frame_delay_ns(const Aster *);
bool aster_view_frame_due(const Aster *);
void aster_view_frame_mark(Aster *, uint64_t now);
uint64_t aster_js_frame_delay_ns(const Aster *);
bool aster_js_frame_due(const Aster *, uint64_t now);
void aster_js_frame_mark(Aster *, uint64_t now);
void aster_js_frame_reset(Aster *);
void aster_frame_record_render(Aster *, uint64_t render_ns, uint32_t dirty_pixels);
void aster_resources_shutdown(Aster *instance);
const void *aster_resource_map(const AsterResource *resource);
void aster_app_shutdown(Aster *instance);
const char *aster_mounted_path(Aster *);
void aster_input_shutdown(Aster *instance);
AsterStatus aster_input_dispatch_one(Aster *instance);
AsterStatus aster_input_modal_one(Aster *,AsterStatus (*)(void *,const AsterInput *),void *);
/* Native async completion transport; these operations never allocate. */
AsterStatus aster_defer(Aster *, AsterDeferred *, AsterTask, void *);
bool aster_deferred_cancel(Aster *, AsterDeferred *);
void aster_deferred_dispatch_one(Aster *);
void aster_deferred_shutdown(Aster *);
void aster_wake(Aster *);
void resource_loads_shutdown(Aster *);
#if NET_ENABLE && HTTP_ENABLE
AsterStatus web_http_submit(Aster *,WebHttpWait *,uint64_t,void *,
                            AsterStatus (*admit)(void *),void (*rejected)(void *,AsterStatus));
void web_http_unqueue(Aster *,WebHttpWait *);
void web_http_admit_waiters(Aster *,size_t available);
#endif
#ifdef __cplusplus
extern "C" {
#endif
void *aster_allocate_tagged(Aster *instance, size_t bytes, void *tag);
void aster_free_tagged(Aster *instance, void *tag);
uint32_t aster_parallel_workers(const Aster *instance);
void aster_parallel_for(Aster *instance, uint32_t count, uint32_t min_grain,
                        void (*fn)(void *user, uint32_t begin, uint32_t end, uint32_t worker_id),
                        void *user);
bool aster_sync_available(const Aster *instance);
bool aster_sync_has_try_lock(const Aster *instance);
bool aster_lock_init(Aster *instance, AsterLock *lock, AsterLockKind kind);
void aster_lock_destroy(Aster *instance, AsterLock *lock);
void aster_lock_acquire(Aster *instance, AsterLock *lock);
void aster_lock_release(Aster *instance, AsterLock *lock);
bool aster_lock_try_acquire(Aster *instance, AsterLock *lock);
void aster_lock_read_acquire(Aster *instance, AsterLock *lock);
void aster_lock_read_release(Aster *instance, AsterLock *lock);
bool aster_sync_ensure_parallel_locks(Aster *instance);
void aster_sync_shutdown(Aster *instance);
bool aster_turn_yielded(const Aster *instance);
bool aster_turn_budget_exhausted(const Aster *instance);
bool aster_turn_input_pending(const Aster *instance);
uint64_t aster_turn_remaining_ns(const Aster *instance);
#ifdef __cplusplus
}
#endif
#endif
