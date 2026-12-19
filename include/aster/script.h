/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SCRIPT_H
#define ASTER_SCRIPT_H
#include "document.h"
#include "storage.h"
#include "indexed_db.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct AsterScript AsterScript;
/* Link a fresh top-level context to the same private local storage profile.
 * Parent outlives child; both run on the same owner thread. Session areas
 * remain specific to each top-level context. */
AsterStatus aster_script_share_local_storage(Aster *child,Aster *parent);
/* Copy the opener's session areas into a newly created auxiliary context.
 * The snapshot is independent of subsequent writes. Call before installing JS. */
AsterStatus aster_script_copy_session_storage(Aster *child,Aster *parent);
typedef void (*AsterScriptLog)(void *, bool error, const char *, size_t);
typedef struct {
    const uint8_t *data;
    size_t size;
} AsterScriptBytecode;
/* Synchronous, non-reentrant lookup after loading a local external classic script.
 * Match the resolved name AND source contents to a trusted, build-time unit.
 * Return {0} for normal source evaluation. The returned bytes must be immutable
 * until script destruction and generated with the runtime's QuickJS build.
 * Never return bytecode obtained from an application file or remote input. */
typedef AsterScriptBytecode (*AsterClassicLookup)(void *context, const char *name,
                                                  const uint8_t *source, size_t length);
typedef struct {
    AsterScriptLog log;
    void *context;
    size_t stack_limit; /* Zero selects 256 KiB (or up to 8 MiB on Desktop tier when native stack headroom is verified); safely clamped to measured thread stack. */
    uint64_t execution_limit_ns; /* Zero selects a one-second uninterrupted turn. */
    AsterClassicLookup lookup_classic;
    /* Optional durable profile; NULL selects private instance-owned storage.
     * Session storage is always owned by its top-level context. */
    const AsterStorageProvider *local_storage;
    /* Lazily opened host profile, shared by related windows. It outlives their scripts. */
    AsterStatus (*open_indexed_db)(void *context,const AsterIdbProvider **out);
    void *indexed_db_context;
} AsterScriptConfig;
/* Initialization reports exceptions through log. NOMEM means allocation failure;
 * LIMIT means the execution deadline interrupted initialization. On failure the
 * output stays NULL and the document can be used for another creation attempt. */
AsterStatus aster_script_create(AsterDocument *, const AsterScriptConfig *, AsterScript **);
/* Report exceptions through log; INVALID for an uncaught JS exception,
 * NOMEM for failed allocation, LIMIT for an execution/resource limit.
 * For modules with remote dependencies, OK means accepted: pump the instance
 * to finish fetching/evaluation. Later errors go to log. Local graphs still
 * start evaluation before return; top-level await settles at checkpoints. */
AsterStatus aster_script_evaluate(AsterScript *, const char *source, size_t length,
                                  const char *filename, bool module);
/* Drain microtasks and queue Window rejection notifications. Pump the instance
 * to dispatch them and report uncanceled rejections through the log hook. */
AsterStatus aster_script_checkpoint(AsterScript *);
/* NULL target dispatches on the application's Window. */
AsterStatus aster_script_dispatch_event(AsterScript *, AsterNode *target, const char *type,
                                        bool bubbles, bool cancelable, bool *cancelled);
void aster_script_collect(AsterScript *);
AsterStatus aster_script_destroy(AsterScript *); /* BUSY inside a running script. */

typedef struct {
    size_t stack_limit;            /* Effective QuickJS stack guard in bytes. */
    size_t gc_threshold;           /* Initial QuickJS GC trigger threshold in bytes (not a heap cap). */
    size_t native_stack_available; /* Measured remaining native thread stack at creation, or 0 if unknown. */
    bool stack_clamped;            /* True when target/requested stack was safely clamped or fell back. */
} AsterScriptLimits;

AsterScriptLimits aster_script_limits(const AsterScript *);

typedef struct {
    uint64_t create_el_cnt, create_el_ns;
    uint64_t create_txt_cnt, create_txt_ns;
    uint64_t tree_mut_cnt, tree_mut_ns;
    uint64_t set_attr_cnt, set_attr_ns;
    uint64_t set_class_cnt, set_class_ns;
    uint64_t set_text_cnt, set_text_ns;
    uint64_t inner_html_cnt, inner_html_ns;
    uint64_t set_style_cnt, set_style_ns, set_style_var_cnt;
    uint64_t read_geom_cnt, read_geom_ns;
    uint64_t event_disp_cnt, event_marshal_ns, event_disp_ns, event_listener_ns;
    uint64_t sync_graph_cnt, sync_graph_ns;
    uint64_t gc_cnt, gc_ns;
    uint64_t str_bytes_in;
    uint64_t wrappers_created, wrappers_freed, wrappers_live;
    uint64_t qjs_malloc_size, qjs_malloc_count;
    uint64_t qjs_obj_count, qjs_obj_size, qjs_prop_count;
    uint64_t qjs_str_count, qjs_str_size, qjs_array_count, qjs_atom_count;
} AsterHotpathStats;

void aster_script_hotpath_enable(AsterScript *, bool enabled);
void aster_script_hotpath_reset(AsterScript *);
void aster_script_hotpath_snapshot(AsterScript *, AsterHotpathStats *out);
#ifdef __cplusplus
}
#endif
#endif
